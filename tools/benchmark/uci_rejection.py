"""Grouped offline UCI 481 evaluation. No model export, device or HID access."""
import argparse
from dataclasses import dataclass
import json
from pathlib import Path

import numpy as np

from .uci_gestures import predict, read_archive, windows

# Shape distances reduce sensitivity to a uniform change of contraction strength.
METRICS = ('l1', 'centered', 'rest_scaled')
EXPONENTS = (0., .5, 1.)
GOALS = (70, 80)


@dataclass(frozen=True)
class Policy:
    metric: str
    exponent: float
    threshold: float


@dataclass
class Trials:
    user: np.ndarray
    truth: np.ndarray  # 0 = omitted command, 1 = rest, 2..6 = registered
    baseline: np.ndarray
    distances: dict

    def subset(self, mask):
        return Trials(self.user[mask], self.truth[mask], self.baseline[mask],
                      {name: d[mask] for name, d in self.distances.items()})


def transform(x, rest, metric):
    if metric == 'l1':
        return x
    if metric == 'centered':
        # Retain a quarter of the common level for distinguishing rest.
        return x - .75 * x.mean(axis=1, keepdims=True)
    if metric == 'rest_scaled':
        activity = x - rest
        return activity / np.sqrt(1 + np.linalg.norm(activity, axis=1, keepdims=True))
    raise ValueError('unknown distance metric')


def templates(train_y, train_x, hidden):
    labels = np.array([k for k in range(1, 7) if k != hidden])
    groups = [train_x[train_y == k] for k in labels]
    if any(len(g) == 0 for g in groups):
        raise ValueError('missing registered class')
    return labels, groups, np.array([np.median(g, axis=0) for g in groups])


def nearest(x, centers, labels, metric):
    query = transform(x, centers[0], metric)
    bank = transform(centers, centers[0], metric)
    d = np.abs(query[:, None, :] - bank).sum(axis=2)
    first, second = np.sort(d, axis=1)[:, :2].T
    return np.column_stack((labels[d.argmin(axis=1)], first, second))


def trials(records):
    users = sorted({u for u, _ in records})
    if not users or set(records) != {(u, s) for u in users for s in (1, 2)}:
        raise ValueError('expected two sessions per user')
    people, truth, baseline = [], [], []
    distances = {name: [] for name in METRICS}
    for u in users:
        (train_y, train_x), (y, x) = records[u, 1], records[u, 2]
        for labels, values in ((train_y, train_x), (y, x)):
            if (not np.array_equal(np.unique(labels), np.arange(1, 7))
                    or values.shape != (len(labels), 8) or not np.isfinite(values).all()):
                raise ValueError('invalid UCI features or missing class')
        for hidden in range(2, 7):
            # No part of the omitted class contributes to rest, centers or radii.
            labels, groups, centers = templates(train_y, train_x, hidden)
            radii = np.array([1.5 * np.quantile(np.abs(g - c).sum(axis=1), .9)
                              for g, c in zip(groups, centers, strict=True)])
            baseline.append(predict(x, centers, labels, .15, radii))
            people.append(np.full(len(y), u))
            truth.append(np.where(y == hidden, 0, y))
            for name in METRICS:
                distances[name].append(nearest(x, centers, labels, name))
    return Trials(np.concatenate(people), np.concatenate(truth), np.concatenate(baseline),
                  {name: np.concatenate(parts) for name, parts in distances.items()})


def rank(distances, exponent):
    best, first, second = distances.T
    eligible = first < second
    value = np.full(len(first), np.inf)
    value[eligible] = first[eligible] / second[eligible]**exponent
    return best.astype(int), value


def score(data, metric, exponent):
    best, value = rank(data.distances[metric], exponent)
    value[best == 1] = np.inf  # Rest never issues a command.
    return best, value


def apply(data, policy):
    best, value = score(data, policy.metric, policy.exponent)
    return np.where(np.isfinite(value) & (value <= policy.threshold), best, 0)


def counts(y, pred):
    known, fire = y > 1, pred > 1
    return dict(active=int(known.sum()), correct=int((known & (y == pred)).sum()),
                wrong=int((known & fire & (y != pred)).sum()), silent=int((known & ~fire).sum()),
                unseen=int((y == 0).sum()), unseen_fired=int(((y == 0) & fire).sum()),
                rest=int((y == 1).sum()), rest_fired=int(((y == 1) & fire).sum()))


def calibrate(data, goal, metrics=METRICS):
    """Pick the smallest threshold reaching the target for each score family."""
    needed = (int((data.truth > 1).sum()) * goal + 99) // 100
    if not needed or not 0 < goal <= 100:
        raise ValueError('invalid calibration target')
    choices = []
    for name in metrics:
        for exponent in EXPONENTS:
            best, value = score(data, name, exponent)
            correct = value[(best == data.truth) & np.isfinite(value)]
            if len(correct) < needed:
                continue
            cutoff = float(np.partition(correct, needed-1)[needed-1])
            policy = Policy(name, exponent, cutoff)
            c = counts(data.truth, apply(data, policy))
            risk = (c['unseen_fired']/c['unseen'] + c['wrong']/c['active']
                    + c['rest_fired']/c['rest'])
            choices.append((risk, c['unseen_fired'], -c['correct'], policy))
    if not choices:
        raise ValueError('unreachable calibration target')
    return min(choices, key=lambda item: item[:3])[-1]


def grouped(data, goal, folds=6, metrics=METRICS):
    users = np.unique(data.user)
    if not 2 <= folds <= len(users):
        raise ValueError('invalid fold count')
    out = np.full(len(data.truth), -1)
    decisions = []
    for i in range(folds):
        test = np.isin(data.user, users[i::folds])
        calibration = data.subset(~test)
        policy = calibrate(calibration, goal, metrics)
        held = data.subset(test)
        out[test] = apply(held, policy)
        decisions.append(dict(fold=i+1, **vars(policy),
                              calibration=counts(calibration.truth, apply(calibration, policy)),
                              baseline=counts(held.truth, held.baseline),
                              result=counts(held.truth, out[test])))
    if (out < 0).any():
        raise ValueError('incomplete evaluation')
    return out, decisions


def paired(data, pred):
    # Equal weight per participant. Resample paired, fixed out-of-fold predictions,
    # never individual windows or the four repeated known-command trials.
    users = np.unique(data.user)
    draws = np.random.default_rng(481).integers(len(users), size=(10000, len(users)))
    result = {}
    for field, total, sign in [('unseen_fired', 'unseen', -1), ('correct', 'active', 1)]:
        changes = []
        for u in users:
            mask = data.user == u
            old = counts(data.truth[mask], data.baseline[mask])
            new = counts(data.truth[mask], pred[mask])
            changes.append(100 * (new[field] - old[field]) / old[total])
        delta = np.array(changes)
        bounds = np.quantile(delta[draws].mean(axis=1), [.025, .975])
        result[field] = dict(mean_delta_pp=float(delta.mean()), bootstrap_pp=bounds.tolist(),
                             better=int((delta*sign > 0).sum()), tied=int((delta == 0).sum()),
                             worse=int((delta*sign < 0).sum()))
    return result


def summary(name, c):
    print(f"{name:12} unseen {c['unseen_fired']}/{c['unseen']} "
          f"({100*c['unseen_fired']/c['unseen']:.2f}%)  "
          f"correct {c['correct']}/{c['active']} ({100*c['correct']/c['active']:.2f}%)  "
          f"wrong {c['wrong']}  silent {c['silent']}  rest {c['rest_fired']}/{c['rest']}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('archive', type=Path)
    parser.add_argument('--json', action='store_true', help='include fold counts and thresholds')
    args = parser.parse_args()
    sessions = read_archive(args.archive)
    report = {}
    for ms in (500, 250):
        data = trials({k: windows(v, ms) for k, v in sessions.items()})
        block = dict(baseline=counts(data.truth, data.baseline))
        if not args.json:
            print(f'UCI 481 · {ms} ms · 6 participant folds')
            summary('baseline', block['baseline'])
        for goal in GOALS:
            raw, _ = grouped(data, goal, metrics=('l1',))
            pred, folds = grouped(data, goal)
            block[goal] = dict(result=counts(data.truth, pred), folds=folds,
                               raw_l1=counts(data.truth, raw), paired=paired(data, pred))
            if not args.json:
                summary(f'L1 {goal}%', block[goal]['raw_l1'])
                summary(f'grouped {goal}%', block[goal]['result'])
        report[ms] = block
    if args.json:
        print(json.dumps(report, indent=2, allow_nan=False))


if __name__ == '__main__':
    main()

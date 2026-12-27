"""Offline, veto-only comparison of personal EMG channel correlations."""
from collections import Counter, defaultdict

import numpy as np

from .uci_early import EarlyAnalysis, change

BASES = ('evidence', 'guarded')
QUANTILES = {'corr99': .99, 'corr995': .995, 'corr999': .999}
CHECK_MS = 800


def signature(t, channels, end, duration):
    """Correlation over [end-duration, end). Collapse consecutive identical rows."""
    start = end-duration
    if not len(t) or start < t[0]:
        return None
    lo, hi = np.searchsorted(t, [start, end])
    if hi-lo < 8 or np.diff(np.r_[start, t[lo:hi], end]).max() > 50:
        return None
    x = channels[lo:hi]
    x = x[np.r_[True, (np.diff(x, axis=0) != 0).any(axis=1)]]
    if len(x) < 8 or not np.isfinite(x).all() or (np.ptp(x, axis=0) == 0).any():
        return None
    return np.corrcoef(x.T)


def labelled_windows(data, duration, stride):
    """Only for registration and calibration. Clip off 250 ms at both edges."""
    for run in np.split(data, np.flatnonzero(np.diff(data[:, -1]))+1):
        label = int(run[0, -1])
        if label not in range(2, 7):
            continue
        t = run[:, 0]
        for end in range(int(t[0])+250+duration, int(t[-1])-250+1, stride):
            sample = signature(t, run[:, 1:9], end, duration)
            if sample is not None:
                yield label, sample


def registration(data):
    groups = defaultdict(list)
    for label, sample in labelled_windows(data, 500, 500):
        groups[label].append(sample)
    return {k: np.mean(group, axis=0) for k, group in groups.items()}


def calibration_distances(data, bank):
    return [float(np.linalg.norm(sample-bank[k]))
            for k, sample in labelled_windows(data, CHECK_MS, 100) if k in bank]


def cutoffs(distances, held):
    excluded = set(held)
    pooled = [x for u, group in distances.items() if u not in excluded for x in group]
    if not pooled or not np.isfinite(pooled).all():
        raise ValueError('no valid correlation calibration')
    return {name: float(np.quantile(pooled, q)) for name, q in QUANTILES.items()}


def verify(t, channels, ends, commands, bank, thresholds):
    """P6 keeps its latch even on rejection. A veto cannot schedule a retry."""
    distances = np.full(len(ends), np.inf)
    for i in np.flatnonzero(commands):
        label = int(commands[i])
        sample = signature(t, channels, ends[i], CHECK_MS)
        if sample is not None and label in bank:
            distances[i] = np.linalg.norm(sample-bank[label])
    return {mode: np.where(np.isfinite(distances) & (distances <= limit), commands, 0)
            for mode, limit in thresholds.items()}


class Confusion:
    def __init__(self, bases=BASES, candidates=tuple(QUANTILES)):
        self.bases, self.candidates = bases, candidates
        self.folds = []
        self.paired = EarlyAnalysis(bases, candidates)
        self.errors = {mode: {kind: Counter() for kind in ('unseen', 'wrong', 'holdout_wrong')}
                       for mode in (*bases, *candidates)}
        self.people = defaultdict(Counter)
        self.registered = defaultdict(set)
        self.omitted = {}

    def finish_fold(self, held, thresholds):
        fired = {mode: sum(self.people[u][mode, 'unseen'] for u in held)
                 for mode in self.errors}
        self.folds.append(dict(thresholds=thresholds, unseen_fired=fired))

    def score(self, user, hidden, mode, t, labels, ends, events, counts):
        if mode not in self.errors:
            return
        sent = events > 1
        cuts = np.r_[0, np.flatnonzero(np.diff(labels))+1]
        runs = np.searchsorted(t[cuts], ends[sent], side='right')-1
        for run, command in zip(runs, events[sent], strict=True):
            true = int(labels[cuts[run]])
            if true not in range(2, 7):
                continue
            key = (user, mode, run)
            if hidden is None:
                self.registered[key].add(command)
            elif true == hidden:
                # Count each fired run once for the paired registration comparison.
                self.omitted.setdefault(key, (true, command))
            if true == command:
                continue
            kind = 'unseen' if true == hidden else 'wrong' if hidden is None else 'holdout_wrong'
            self.errors[mode][kind][f'{true}->{command}'] += 1
        if hidden is not None:
            self.people[user][mode, 'unseen'] += counts['unseen_fired']
            self.people[user][mode, 'clean'] += counts['clean']

    def report(self, totals):
        restored = {mode: defaultdict(Counter) for mode in self.errors}
        for key, (true, first) in self.omitted.items():
            sent = self.registered.get(key, set())
            outcome = ('correct' if true in sent else 'same_wrong' if first in sent
                       else 'other_wrong' if sent else 'silent')
            restored[key[1]][f'{true}->{first}'][outcome] += 1
        for mode, errors in self.errors.items():
            if sum(c.total() for c in restored[mode].values()) != totals['holdout'][mode].get('unseen_fired', 0):
                raise ValueError('unmatched unseen runs')
            for kind, group, key in (('unseen', 'holdout', 'unseen_commands'),
                                     ('wrong', 'all', 'wrong_commands'),
                                     ('holdout_wrong', 'holdout', 'wrong_commands')):
                if errors[kind].total() != totals[group][mode].get(key, 0):
                    raise ValueError('confusion count mismatch')
        paired = self.paired.report(totals['all'])
        for base in self.bases:
            for mode in self.candidates:
                pair = paired['comparisons'][f'{base}_to_{mode}']
                for name, sign in (('unseen', -1), ('clean', 1)):
                    pair[f'users_by_holdout_{name}_change'] = Counter(
                        change(sign*(p[mode, name]-p[base, name])) for p in self.people.values())
        return dict(folds=self.folds, command_errors=self.errors,
                    unseen_runs_when_registered=restored, **paired)

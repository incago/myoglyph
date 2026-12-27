"""Causal UCI 481 replay. Labels are used for scoring only on the held recording."""
import argparse
from collections import Counter
import json
from pathlib import Path
import subprocess

import numpy as np

from .uci_gestures import read_archive, windows
from .uci_early import EarlyAnalysis, GUARDS
from .uci_confusion import Confusion, QUANTILES, calibration_distances, cutoffs, registration, verify
from .uci_latency import Comparison, evidence
from .uci_rejection import GOALS, calibrate, nearest, rank, templates, trials
from . import uci_wrist

GATE = Path(__file__).resolve().parents[2]/'.build/gesture-gate'
WINDOW_MS, HOP_MS = 500, 100
MODES = ('raw', 'rest', 'change', 'vote')
EXPERIMENTS = ('startup', 'weighted', 'evidence')


def sliding(t, channels):
    """Trailing [end-500, end) windows on the recording clock, including gaps."""
    if (not len(t) or np.any(np.diff(t) <= 0) or not np.isfinite(t).all()
            or channels.shape != (len(t), 8) or not np.isfinite(channels).all()):
        raise ValueError('invalid recording')
    ends = np.arange(t[0]+WINDOW_MS, t[-1]+1, HOP_MS, dtype=np.int64)
    features = np.zeros((len(ends), 8))
    valid = np.zeros(len(ends), dtype=bool)
    for i, end in enumerate(ends):
        start = end-WINDOW_MS
        lo, hi = np.searchsorted(t, [start, end])
        if np.diff(np.r_[start, t[lo:hi], end]).max() <= 50:
            features[i] = np.log1p((channels[lo:hi]*1e6).std(axis=0))
            valid[i] = True
    return ends, features, valid


def classify(features, valid, training, hidden, policy, *, latency=False):
    labels, _, centers = templates(*training, hidden)
    distances = nearest(features, centers, labels, policy.metric)
    best, value = rank(distances, policy.exponent)
    # Only a confident rest can release the latch. Rejected windows have code 0.
    pred = np.where(valid, np.where(value <= policy.threshold, best, 0), -1)
    if latency:
        return pred, evidence(pred, distances, value, policy.threshold)
    return pred


def replay(ends, predictions, support=None, *, early=False):
    # One process per session. No ground truth crosses this boundary.
    args = [GATE]
    columns = [ends, predictions]
    if early and support is None:
        raise ValueError('early comparison requires evidence')
    experiments = EXPERIMENTS + GUARDS if early else EXPERIMENTS
    if support is not None:
        args.append('--early' if early else '--trace')
        columns.extend(support)
    request = ''.join(' '.join(map(str, row))+'\n' for row in zip(*columns, strict=True))
    output = subprocess.check_output(args, input=request, text=True)
    gates = np.array([line.split() for line in output.splitlines()], dtype=int)
    emitted = gates[:, :-2] if support is not None else gates
    width = 3 + len(experiments) + 2 if support is not None else 3
    if gates.shape != (len(ends), width) or (
            (emitted != 0) & ((emitted != predictions[:, None]) | (emitted < 2))).any():
        raise ValueError('invalid gate response')
    events = dict(raw=np.where(predictions > 1, predictions, 0),
                  rest=gates[:, 0], change=gates[:, 1], vote=gates[:, 2])
    if support is not None:
        events.update(zip(experiments, emitted[:, 3:].T, strict=True))
        return events, dict(vote=gates[:, -2], evidence=gates[:, -1])
    return events


def score_runs(t, labels, ends, events, hidden):
    """Attribute events at decision time, with no grace period or boundary reset."""
    totals, delays = Counter(), []
    cuts = np.r_[0, np.flatnonzero(np.diff(labels))+1, len(t)]
    times = ends[events > 1]
    commands = events[events > 1]
    totals['commands'] = len(commands)
    previous = None
    for i, (lo, hi) in enumerate(zip(cuts[:-1], cuts[1:], strict=True)):
        label = int(labels[lo])
        start, stop = t[lo], t[hi] if hi < len(t) else t[-1]+1
        left, right = np.searchsorted(times, [start, stop])
        sent = commands[left:right]
        if label in (0, 1, 7) or label == hidden:
            group = {0: 'unlabelled', 1: 'rest', 7: 'other'}.get(label, 'unseen')
            totals[group+'_runs'] += 1
            totals[group+'_fired'] += int(len(sent) > 0)
            totals[group+'_commands'] += len(sent)
            if label != 0:
                previous = None
            continue
        if label not in range(2, 7):
            raise ValueError('unexpected label')
        matches = np.flatnonzero(sent == label)
        totals['known'] += 1
        totals['silent'] += int(not len(sent))
        totals['missed'] += int(not len(matches))
        totals['wrong_first'] += int(len(sent) > 0 and sent[0] != label)
        totals['wrong_commands'] += len(sent)-len(matches)
        totals['duplicates'] += max(0, len(matches)-1)
        totals['repeated_runs'] += int(len(matches) > 1)
        if previous is not None and previous != label:
            totals['transitions'] += 1
            totals['transition_clean'] += int(len(matches) == len(sent) == 1)
            totals['previous_first'] += int(len(sent) > 0 and sent[0] == previous)
        previous = label
        if not len(matches) and i and labels[lo-1] == 0:
            # Diagnose early matching events without crediting unlabelled time.
            begin = max(start-1000, t[cuts[i-1]])
            early = commands[np.searchsorted(times, begin):left]
            totals['missed_with_early_match'] += int((early == label).any())
        if len(matches):
            totals['hit'] += 1
            totals['clean'] += int(len(sent) == 1)
            delays.append(int(times[left+matches[0]]-start))
    return totals, delays


def summarize(totals, delays):
    if totals['hit']+totals['missed'] != totals['known'] or len(delays) != totals['hit']:
        raise ValueError('inconsistent gesture counts')
    outside = sum(totals[k+'_commands'] for k in ('unseen', 'rest', 'other', 'unlabelled'))
    if totals['commands'] != totals['hit']+totals['duplicates']+totals['wrong_commands']+outside:
        raise ValueError('unaccounted commands')
    return dict(totals, median_ms=float(np.median(delays)) if delays else None,
                p95_ms=int(np.quantile(delays, .95, method='higher')) if delays else None)


def evaluate(sessions, goal=70, *, latency=False, early=False, confusion=False, wrist=False, split_seed=None):
    # Reproduce P3 calibration separately for each held group.
    records = {key: windows(a, WINDOW_MS) for key, a in sessions.items()}
    static = trials(records)
    users = np.unique(static.user)
    if split_seed is not None:
        # Shuffle whole people before calibration, never individual windows.
        users = np.random.default_rng(split_seed).permutation(users)
    confusion = confusion or wrist
    early = early or confusion
    latency = latency or early
    modes = MODES + EXPERIMENTS if latency else MODES
    if early:
        modes += GUARDS
        analysis = EarlyAnalysis()
    if confusion:
        modes += tuple(QUANTILES)
        audit = Confusion()
        banks = {u: registration(sessions[u, 1]) for u in users}
        calibration = {u: calibration_distances(sessions[u, 2], banks[u]) for u in users}
    if wrist:
        modes += uci_wrist.MODES
        wrist_audit = Confusion(('corr995',), uci_wrist.MODES)
        wrist_runs = uci_wrist.WristRuns()
    comparison = Comparison() if latency else None
    totals = {(group, mode): (Counter(), []) for group in ('all', 'holdout') for mode in modes}
    clean_histogram = {mode: Counter() for mode in modes}
    decisions = []
    invalid = steps = 0
    for i in range(6):
        held = users[i::6]
        policy = calibrate(static.subset(~np.isin(static.user, held)), goal)
        decisions.append(vars(policy))
        if confusion:
            thresholds = cutoffs(calibration, held)
        if wrist:
            contrast = uci_wrist.fit(records, users[~np.isin(users, held)])
        for u in held:
            data = sessions[u, 2]
            t = data[:, 0].astype(np.int64)
            ends, x, valid = sliding(t, data[:, 1:9])
            steps += len(ends)
            invalid += int((~valid).sum())
            for hidden in (None, 2, 3, 4, 5, 6):
                if latency:
                    pred, support = classify(x, valid, records[u, 1], hidden, policy, latency=True)
                    results, states = replay(ends, pred, support, early=early)
                    if confusion:
                        bank = {k: ref for k, ref in banks[u].items() if k != hidden}
                        results.update(verify(t, data[:, 1:9], ends, results['guarded'], bank, thresholds))
                        if hidden is None:
                            audit.paired.add(t, data[:, -1], ends, results)
                    if wrist:
                        refs = uci_wrist.references(records[u, 1], hidden)
                        results.update(uci_wrist.verify_pair(x, valid, results['corr995'], refs, contrast))
                        wrist_runs.add(t, data[:, -1], ends, hidden, results)
                        if hidden is None:
                            wrist_audit.paired.add(t, data[:, -1], ends, results)
                    if hidden is None:
                        comparison.add(t, data[:, -1], ends, pred, results, states)
                        if early:
                            analysis.add(t, data[:, -1], ends, results)
                else:
                    results = replay(ends, classify(x, valid, records[u, 1], hidden, policy))
                for mode, events in results.items():
                    counts, delays = score_runs(t, data[:, -1], ends, events, hidden)
                    if confusion:
                        audit.score(u, hidden, mode, t, data[:, -1], ends, events, counts)
                    if wrist:
                        wrist_audit.score(u, hidden, mode, t, data[:, -1], ends, events, counts)
                    if hidden is None:
                        clean_histogram[mode][counts['clean']] += 1
                    aggregate, times = totals['all' if hidden is None else 'holdout', mode]
                    aggregate.update(counts)
                    times.extend(delays)
        if confusion:
            audit.finish_fold(held, thresholds)
        if wrist:
            wrist_audit.finish_fold(held, dict(flexion_channel=contrast.high+1,
                                               ulnar_channel=contrast.low+1, gap=contrast.gap))
    report = dict(window_ms=WINDOW_MS, hop_ms=HOP_MS, calibration_goal=goal, steps=steps, invalid=invalid,
                  policies=decisions, users_by_clean_count=clean_histogram)
    if split_seed is not None:
        report['split_seed'] = split_seed
    for group in ('all', 'holdout'):
        report[group] = {mode: summarize(*totals[group, mode]) for mode in modes}
    if latency:
        report['comparison'] = comparison.report(report['all'])
    if early:
        report['early'] = analysis.report(report['all'])
    if confusion:
        report['confusion'] = audit.report(report)
    if wrist:
        report['wrist'] = {**wrist_runs.report(), **wrist_audit.report(report)}
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('archive', type=Path)
    parser.add_argument('--goal', type=int, choices=GOALS, default=70, help='P3 calibration target')
    parser.add_argument('--latency', action='store_true', help='compare P4 and P5 on identical runs')
    parser.add_argument('--early', action='store_true', help='include latency, gap analysis and P6 guards')
    parser.add_argument('--confusion', action='store_true', help='compare P7 correlation vetoes and error pairs')
    parser.add_argument('--wrist', action='store_true', help='compare P8 wrist flexion and ulnar deviation checks')
    parser.add_argument('--split-seed', type=int, help='shuffle participants before six-fold calibration')
    args = parser.parse_args()
    if args.split_seed is not None and args.split_seed < 0:
        parser.error('--split-seed must be nonnegative')
    if not GATE.is_file():
        parser.error('run ./scripts/test.sh first to build the C++ gate')
    report = evaluate(read_archive(args.archive), args.goal, latency=args.latency, early=args.early,
                      confusion=args.confusion, wrist=args.wrist, split_seed=args.split_seed)
    print(json.dumps(report, indent=2, allow_nan=False))


if __name__ == '__main__':
    main()

"""Post-replay scoring for unlabelled intervals. Never called by the classifier."""
from collections import Counter, defaultdict
from itertools import product

import numpy as np

BASELINES = ('vote', 'evidence')
GUARDS = ('switch800', 'switch900', 'guarded')


def bucket(ms):
    if ms is None:
        return 'no_boundary'
    for limit, name in ((100, '0_100'), (200, '101_200'), (500, '201_500'), (1000, '501_1000')):
        if ms <= limit:
            return name
    return 'over_1000'


def change(delta):
    return 'better' if delta > 0 else 'worse' if delta < 0 else 'same'


def intervals(t, labels, ends, events, boundaries):
    """Score commands at their decision times, with no tolerance or relabelling."""
    hits, gaps = {}, Counter()
    times = ends[events > 1]
    commands = events[events > 1]
    cuts = np.r_[0, np.flatnonzero(np.diff(labels))+1, len(t)]
    offsets = np.searchsorted(times, t[cuts[:-1]])
    for i, (lo, hi) in enumerate(zip(cuts[:-1], cuts[1:], strict=True)):
        label = int(labels[lo])
        left = offsets[i]
        right = offsets[i+1] if hi < len(t) else len(times)
        if label in range(2, 7):
            matches = np.flatnonzero(commands[left:right] == label)
            if len(matches):
                hits[i] = int(times[left+matches[0]]-t[lo])
        elif label == 0:
            for j in range(left, right):
                cmd = int(commands[j])
                prev = lo > 0 and labels[lo-1] == cmd
                following = hi < len(t) and labels[hi] == cmd
                relation = ('both' if prev and following else 'previous' if prev
                            else 'next' if following else 'neither')
                since = times[j]-t[lo] if lo else None
                until = t[hi]-times[j] if hi < len(t) else None
                boundaries[relation]['since_previous'][bucket(since)] += 1
                boundaries[relation]['until_next'][bucket(until)] += 1
                gaps[i, cmd, relation] += 1
    for (i, _, relation), count in gaps.items():
        if relation in ('previous', 'both'):
            boundaries[relation]['previous_run']['hit' if i-1 in hits else 'miss'] += count
        if relation in ('next', 'both'):
            boundaries[relation]['next_run']['hit' if i+1 in hits else 'miss'] += count
    return hits, gaps


class Pair:
    def __init__(self):
        self.delays = []
        self.changes = Counter()
        self.users = Counter()
        self.fast_users = Counter()
        self.gap_users = Counter()
        self.gap_changes = defaultdict(Counter)

    def add(self, baseline, candidate):
        old, before = baseline
        new, after = candidate
        self.users[change(len(new)-len(old))] += 1
        fast_delta = sum(t <= 500 for t in new.values()) - sum(t <= 500 for t in old.values())
        self.fast_users[change(fast_delta)] += 1
        self.gap_users[change(before.total()-after.total())] += 1
        self.changes['gained'] += len(new.keys()-old.keys())
        self.changes['lost'] += len(old.keys()-new.keys())
        for i in old.keys() & new.keys():
            self.delays.append((old[i], new[i]))
            self.changes['faster' if new[i] < old[i] else 'slower' if new[i] > old[i] else 'same'] += 1
        # Pair at most one old command per new command in the same gap/class.
        for key in before.keys() | after.keys():
            i, _, relation = key
            counts = self.gap_changes[relation]
            matched = min(before[key], after[key])
            counts['same_gap'] += matched
            removed = before[key]-matched
            gained = int(removed > 0 and relation in ('next', 'both')
                         and i+1 in new and i+1 not in old)
            counts['next_hit_gained'] += gained
            counts['absent'] += removed-gained
            counts['added'] += after[key]-matched

    def report(self):
        result = dict(changes=self.changes, users_by_hit_change=self.users,
                      users_by_500_ms_change=self.fast_users,
                      users_by_gap_reduction=self.gap_users, gaps=self.gap_changes,
                      both=len(self.delays))
        if self.delays:
            old, new = np.array(self.delays).T
            result['paired_ms'] = dict(baseline_median=float(np.median(old)),
                                       candidate_median=float(np.median(new)),
                                       median_delta=float(np.median(new-old)),
                                       mean_delta=float(np.mean(new-old)))
        return result


class EarlyAnalysis:
    def __init__(self, baselines=BASELINES, guards=GUARDS):
        self.boundaries = {mode: defaultdict(lambda: defaultdict(Counter))
                           for mode in baselines + guards}
        self.fast = Counter()
        self.pairs = {(base, mode): Pair() for base, mode in product(baselines, guards)}

    def add(self, t, labels, ends, events):
        session = {}
        for mode, boundaries in self.boundaries.items():
            session[mode] = intervals(t, labels, ends, events[mode], boundaries)
            self.fast[mode] += sum(delay <= 500 for delay in session[mode][0].values())
        for (base, mode), pair in self.pairs.items():
            pair.add(session[base], session[mode])

    def report(self, summaries):
        for mode, boundaries in self.boundaries.items():
            for side in ('since_previous', 'until_next'):
                if sum(row[side].total() for row in boundaries.values()) != summaries[mode].get('unlabelled_commands', 0):
                    raise ValueError('unaccounted gap commands')
        comparisons = {}
        for (base, mode), pair in self.pairs.items():
            for name, key in ((base, 'lost'), (mode, 'gained')):
                if len(pair.delays)+pair.changes[key] != summaries[name].get('hit', 0):
                    raise ValueError('inconsistent paired hits')
            comparisons[f'{base}_to_{mode}'] = pair.report()
        return dict(boundaries=self.boundaries, hits_within_500_ms=self.fast, comparisons=comparisons)

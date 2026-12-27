"""Offline diagnostics for matched P4/P5 trials. No labels enter evidence()."""
from collections import Counter, defaultdict

import numpy as np


def evidence(pred, distances, value, threshold):
    """Keep the original acceptance threshold for the triggering command."""
    best, first, second = distances.T
    usable = (pred >= 0) & (first < second)
    # Cold start only. A weak rest cannot release a held command in the gate.
    rest = (best == 1) & ((pred == 1) | ((first <= .7*second) & (value <= 2*threshold)))
    vote = (best > 1) & (first <= .8*second) & (value <= 1.5*threshold)
    support = np.where(usable & (rest | vote), best, 0).astype(int)
    strong = (support > 1) & (value <= .8*threshold)
    return support, strong.astype(int)


def outcome(start, stop, label, ends, pred, events, states, previous_unlabelled):
    """Return first correct delay or one observable reason, in priority order."""
    lo, hi = np.searchsorted(ends, [start, stop])
    hits = np.flatnonzero(events[lo:hi] == label)
    if len(hits):
        return int(ends[lo+hits[0]]-start), 'hit'
    if lo == hi or (pred[lo:hi] == -1).all():
        return None, 'no_data'
    if (states[lo:hi] == -1).all():
        return None, 'await_rest'
    if previous_unlabelled is not None:
        early = np.searchsorted(ends, max(previous_unlabelled, start-1000))
        if (events[early:lo] == label).any():
            return None, 'early_match'
    if lo and states[lo-1] == label and states[lo] == label:
        return None, 'already_held'
    if not (pred[lo:hi] == label).any():
        return None, 'no_candidate'
    return None, 'insufficient_votes'


class Comparison:
    """Pair identical registered runs within each full recording, never across users."""
    def __init__(self):
        self.by_label = {mode: defaultdict(Counter) for mode in ('vote', 'evidence')}
        self.by_user = {mode: defaultdict(Counter) for mode in self.by_label}
        self.paired = []
        self.changes = Counter()
        self.users = Counter()
        self.recovered, self.lost = Counter(), Counter()
        self.within_500 = Counter()

    def add(self, t, labels, ends, pred, events, states):
        cuts = np.r_[0, np.flatnonzero(np.diff(labels))+1, len(t)]
        user = {mode: Counter() for mode in self.by_label}
        for i, (lo, hi) in enumerate(zip(cuts[:-1], cuts[1:], strict=True)):
            label = int(labels[lo])
            if label not in range(2, 7):
                continue
            stop = t[hi] if hi < len(t) else t[-1]+1
            before = t[cuts[i-1]] if i and labels[lo-1] == 0 else None
            delays, reasons = {}, {}
            for mode in self.by_label:
                delay, reason = outcome(t[lo], stop, label, ends, pred, events[mode], states[mode], before)
                self.by_label[mode][label][reason] += 1
                user[mode][reason] += 1
                delays[mode] = delay
                reasons[mode] = reason
                if delay is not None and delay <= 500:
                    self.within_500[mode] += 1
            old, new = delays['vote'], delays['evidence']
            if old is not None and new is not None:
                self.paired.append((old, new))
                self.changes['faster' if new < old else 'slower' if new > old else 'same'] += 1
            elif old is not None:
                self.changes['lost'] += 1
                self.lost[reasons['evidence']] += 1
            elif new is not None:
                self.changes['recovered'] += 1
                self.recovered[reasons['vote']] += 1
            else:
                self.changes['missed_both'] += 1
        # Aggregate per-user counts without exporting identifiers or individual rows.
        delta = user['evidence']['hit'] - user['vote']['hit']
        self.users['better' if delta > 0 else 'worse' if delta < 0 else 'same'] += 1
        for mode, counts in user.items():
            for reason, count in counts.items():
                self.by_user[mode][reason][count] += 1

    def report(self, summaries):
        result = {}
        for mode, labels in self.by_label.items():
            totals = sum(labels.values(), Counter())
            if totals.total() != summaries[mode]['known'] or totals['hit'] != summaries[mode].get('hit', 0):
                raise ValueError('inconsistent diagnostic counts')
            result[mode] = dict(totals=totals, by_gesture=labels,
                                users_by_nonzero_count=self.by_user[mode])
        result['changes'] = dict(self.changes, both=len(self.paired))
        result.update(recovered_by_reason=self.recovered, lost_by_reason=self.lost,
                      users_by_hit_change=self.users, hits_within_500_ms=self.within_500)
        if self.paired:
            old, new = np.array(self.paired).T
            result['paired_ms'] = dict(vote_median=float(np.median(old)), evidence_median=float(np.median(new)),
                                       median_delta=float(np.median(new-old)), mean_delta=float(np.mean(new-old)))
        return result

"""Causal veto for wrist flexion (3) and ulnar deviation (6) after P7."""
from collections import Counter
from dataclasses import dataclass

import numpy as np

FLEXION, ULNAR = 3, 6
PAIR = (FLEXION, ULNAR)
MODES = ('population_only', 'midpoint_only', 'wrist')


@dataclass(frozen=True)
class Contrast:
    high: int
    low: int
    gap: float


def references(training, hidden=None):
    """One independent class median from the wearer's registration file."""
    labels, features = training
    return {k: np.median(features[labels == k], axis=0)
            for k in PAIR if k != hidden and np.any(labels == k)}


def fit(records, users):
    """Choose the strongest opposing channels on other wearers' first sessions."""
    differences = []
    for user in users:
        refs = references(records[user, 1])
        if len(refs) != 2:
            raise ValueError('incomplete wrist calibration')
        differences.append(refs[FLEXION]-refs[ULNAR])
    if not differences or not np.isfinite(differences).all():
        raise ValueError('invalid wrist calibration')
    delta = np.mean(differences, axis=0)
    high, low = int(delta.argmax()), int(delta.argmin())
    return Contrast(high, low, float(delta[high]-delta[low]))


def verify_pair(features, valid, commands, refs, contrast):
    """Only discard P7 events. Never substitute, delay or rearm a gesture."""
    results = {name: commands.copy() for name in MODES}
    high, low = contrast.high, contrast.low
    centers = {k: v[high]-v[low] for k, v in refs.items()}
    personal = centers[FLEXION]-centers[ULNAR] if all(k in centers for k in PAIR) else None
    for i in np.flatnonzero(np.isin(commands, PAIR)):
        label = commands[i]
        recent = features[max(0, i-7):i+1, [high, low]]
        if (contrast.gap <= 0 or not np.isfinite(contrast.gap)
                or label not in centers or len(recent) < 8 or not valid[i-7:i+1].all()
                or not np.isfinite(recent).all() or not np.isfinite(centers[label])):
            for output in results.values():
                output[i] = 0
            continue
        # Positive is a shift from this command towards its rival. Both time
        # scales must agree. Each row already describes a trailing 500 ms window.
        sign = 1 if label == ULNAR else -1
        medians = np.array([np.median(recent[-n:], axis=0) for n in (5, 8)])
        shift = np.min(sign*(medians[:, 0]-medians[:, 1]-centers[label]))
        population = shift >= contrast.gap/3
        midpoint = (personal is not None and personal >= contrast.gap/4
                    and shift >= personal/2)
        if population:
            results['population_only'][i] = 0
        if midpoint:
            results['midpoint_only'][i] = 0
        # If both movements are enrolled, their own separation takes priority.
        # A population guard can reject valid commands for atypical wearers.
        if midpoint or (personal is None and population):
            results['wrist'][i] = 0
    return results


class WristRuns:
    """Aggregate the same labelled runs with both classes enrolled or one omitted."""
    def __init__(self):
        self.full = {mode: {k: Counter() for k in PAIR} for mode in ('corr995', 'wrist')}
        self.registered = {k: Counter() for k in PAIR}
        self.omitted = {k: Counter() for k in PAIR}

    def add(self, t, labels, ends, hidden, events):
        if hidden is not None and hidden not in PAIR:
            return
        cuts = np.r_[0, np.flatnonzero(np.diff(labels))+1]
        offsets = np.r_[np.searchsorted(ends, t[cuts]), len(ends)]
        for i, start in enumerate(cuts):
            k = int(labels[start])
            if k not in PAIR or (hidden is not None and hidden != k):
                continue
            rival = ULNAR if k == FLEXION else FLEXION
            part = slice(offsets[i], offsets[i+1])
            flows = self.registered if hidden is None else self.omitted
            for mode in ('raw', 'vote', 'evidence', 'guarded', 'corr995', 'wrist'):
                flows[k][mode] += int((events[mode][part] == rival).any())
            if hidden is None:
                for mode in self.full:
                    sent = events[mode][part]
                    commands = sent[sent > 1]
                    if not len(commands):
                        outcome = 'silent'
                    elif len(commands) == 1 and commands[0] == k:
                        outcome = 'clean'
                    else:
                        outcome = 'rival' if rival in commands else 'other'
                    self.full[mode][k][outcome] += 1

    def report(self):
        return dict(registered=self.full, registered_rival_runs=self.registered,
                    omitted_rival_runs=self.omitted)

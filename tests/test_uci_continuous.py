"""Causal windows, command latching and event scoring on small numeric fixtures."""
import unittest

import numpy as np

from tools.benchmark.uci_continuous import classify, evaluate, replay, score_runs, sliding, summarize
from tools.benchmark.uci_rejection import Policy


class Continuous(unittest.TestCase):
    def test_full_replay_with_separate_registration_and_holdouts(self):
        # Each class alternates signs on its own channel. No pauses between classes.
        labels = np.repeat(np.arange(1, 7), 200)
        t = np.arange(len(labels))*10
        x = np.eye(8)[labels] * np.tile([1., -1.], len(t)//2)[:, None]
        sessions = {(u, s): np.column_stack((t, x*u*1e-6, labels))
                    for u in range(1, 7) for s in (1, 2)}
        report = evaluate(sessions)
        self.assertEqual(len(report['policies']), 6)
        self.assertEqual(report['users_by_clean_count']['vote'], {5: 6})
        self.assertEqual(report['all']['vote']['transition_clean'], 24)
        self.assertEqual(report['holdout']['vote']['known'], 120)
        self.assertEqual(report['holdout']['vote']['unseen_runs'], 30)
        self.assertEqual(report['holdout']['vote']['unseen_fired'], 0)
        traced = evaluate(sessions, latency=True)
        early = evaluate(sessions, early=True)
        self.assertEqual(early.pop('early')['comparisons']['evidence_to_guarded']['both'], 30)
        self.assertEqual(early['holdout']['guarded']['unseen_fired'], 0)
        for key in ('all', 'holdout', 'users_by_clean_count'):
            for mode in ('switch800', 'switch900', 'guarded'):
                del early[key][mode]
        self.assertEqual(traced, early)
        self.assertEqual(traced.pop('comparison')['changes']['both'], 30)
        self.assertEqual(traced['holdout']['evidence']['unseen_fired'], 0)
        for key in ('all', 'holdout', 'users_by_clean_count'):
            for mode in ('evidence', 'weighted', 'startup'):
                del traced[key][mode]
        self.assertEqual(report, traced)

    def test_causal_clock_and_gaps(self):
        t = np.arange(1101)
        x = np.ones((len(t), 8))
        x[500, 1] = 2
        ends, features, valid = sliding(t, x)
        self.assertEqual(ends.tolist(), list(range(500, 1101, 100)))
        self.assertTrue(valid.all())
        self.assertFalse(features[0].any())  # no sample from the future
        self.assertGreater(features[1, 1], 0)
        keep = (t < 520) | (t >= 590)
        _, _, valid = sliding(t[keep], x[keep])
        self.assertEqual(valid.tolist(), [True, False, False, False, False, False, True])
        with self.assertRaises(ValueError):
            sliding(t[::-1], x)

    def test_rest_rejection_and_missing_are_distinct(self):
        labels = np.arange(1, 7)
        centers = np.eye(8)[labels]
        features = np.stack((centers[0], centers[1], centers[2], centers[0], np.zeros(8)))
        pred = classify(features, np.array([1, 1, 1, 0, 1], bool), (labels, centers),
                        3, Policy('l1', 0., .25))
        self.assertEqual(pred.tolist(), [1, 2, 0, -1, 0])

    def test_gate_restarts_only_after_rest(self):
        labels = np.array([1]*3 + [2]*20 + [-1] + [2]*20 + [1]*3 + [2]*8)
        results = replay(np.arange(len(labels))*100, labels)
        self.assertEqual(np.count_nonzero(results['raw']), 48)
        for name in ('rest', 'change', 'vote'):
            self.assertEqual(np.count_nonzero(results[name]), 2)
        self.assertEqual(np.flatnonzero(results['vote']).tolist(), [10, 54])

    def test_boundary_accounting(self):
        # The command at 300 belongs to the unlabelled interval. Hidden gesture
        # 4, labelled rest and the rare label 7 each get their own denominator.
        t = np.arange(0, 1200, 100)
        labels = np.array([2, 2, 2, 0, 3, 3, 4, 4, 1, 7, 5, 5])
        sent = np.array([3, 2, 2, 3, 0, 0, 3, 3, 5, 3, 0, 5])
        counts, delays = score_runs(t, labels, t, sent, 4)
        summary = summarize(counts, delays)
        self.assertEqual(delays, [100, 100])
        for key, value in dict(known=3, hit=2, missed=1, silent=1, clean=1,
                               wrong_first=1, wrong_commands=1, duplicates=1,
                               transitions=1, transition_clean=0, missed_with_early_match=1,
                               unlabelled_commands=1, rest_commands=1, other_commands=1,
                               unseen_fired=1, unseen_commands=2).items():
            self.assertEqual(summary[key], value, key)

    def test_unlabelled_input_never_resets_the_gate(self):
        t = np.arange(30)*100
        estimates = np.array([1]*3 + [2]*27)
        emitted = replay(t, estimates)['vote']
        labels = np.array([1]*3 + [2]*10 + [0]*7 + [2]*10)
        counts, _ = score_runs(t, labels, t, emitted, None)
        self.assertEqual((counts['known'], counts['clean'], counts['missed']), (2, 1, 1))
        self.assertEqual(counts['unlabelled_commands'], 0)

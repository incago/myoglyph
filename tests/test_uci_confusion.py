"""Synthetic-only fixtures for channel correlation and paired error attribution."""
import unittest

import numpy as np

from tools.benchmark.uci_confusion import (
    Confusion, QUANTILES, cutoffs, registration, signature, verify,
)
from tools.benchmark.uci_continuous import evaluate


class Correlation(unittest.TestCase):
    def setUp(self):
        self.t = np.arange(110)*10
        self.x = np.random.default_rng(481).normal(size=(110, 8))

    def test_signature_is_causal_and_collapses_repeated_rows(self):
        x = self.x.copy()
        x[1:11] = x[0]
        ref = signature(self.t, x, 800, 800)
        np.testing.assert_allclose(ref, np.corrcoef(x[10:80].T))
        x[80:] = np.nan
        np.testing.assert_array_equal(ref, signature(self.t, x, 800, 800))
        np.testing.assert_array_equal(ref, signature(self.t[:80], x[:80], 800, 800))

    def test_missing_data_and_bad_channel_fail_closed(self):
        keep = (self.t < 210) | (self.t >= 300)
        self.assertIsNone(signature(self.t[keep], self.x[keep], 800, 800))
        self.assertIsNone(signature(self.t, self.x, 700, 800))
        self.assertIsNone(signature(self.t, np.tile(self.x[:1], (110, 1)), 800, 800))
        self.x[:, 0] = 1
        self.assertIsNone(signature(self.t, self.x, 800, 800))
        result = verify(self.t, self.x, np.array([800]), np.array([2]), {2: np.eye(8)}, {'check': 10.})
        self.assertEqual(result['check'].tolist(), [0])

    def test_only_registered_p6_commands_can_survive(self):
        ref = signature(self.t, self.x, 800, 800)
        ends = np.array([800, 900, 1000])
        events = np.array([2, 0, 3])
        verified = verify(self.t, self.x, ends, events, {2: ref}, {'strict': 0., 'loose': 100.})
        for result in verified.values():
            self.assertEqual(result.tolist(), [2, 0, 0])
        changed = self.x.copy()
        changed[:, 1] *= -1
        result = verify(self.t, changed, ends, events, {2: ref}, {'strict': 0.})
        self.assertFalse(result['strict'].any())
        self.assertEqual(events.tolist(), [2, 0, 3])

    def test_held_people_do_not_set_cutoffs(self):
        distances = {1: [100.], 2: [0.1, 0.4], 3: [0.2, 0.3], 4: [1.]}
        first = cutoffs(distances, [1, 4])
        distances[1] = [np.nan]
        distances[4] = [-100.]
        self.assertEqual(first, cutoffs(distances, [1, 4]))
        self.assertAlmostEqual(first['corr995'], .3985)
        with self.assertRaises(ValueError):
            cutoffs(distances, [1, 2, 3, 4])

    def test_registration_is_per_class_and_excludes_edges(self):
        data = np.column_stack((self.t, self.x, np.full(len(self.t), 2)))
        bank = registration(data)
        data[:25, 1:9] = 10
        data[75:, 1:9] = 10
        np.testing.assert_allclose(registration(data)[2], bank[2])
        np.testing.assert_allclose(bank[2], np.corrcoef(self.x[25:75].T))

    def test_command_counts_and_registered_outcome_use_same_run(self):
        t = np.arange(9)*100
        labels = np.array([3, 3, 0, 3, 3, 0, 4, 4, 4])
        normal = np.array([3, 0, 0, 6, 0, 0, 0, 0, 0])
        hidden = np.array([6, 6, 0, 6, 0, 5, 5, 0, 0])
        audit = Confusion()
        audit.score(1, 3, 'guarded', t, labels, t, hidden, dict(unseen_fired=2, clean=0))
        audit.score(1, None, 'guarded', t, labels, t, normal, {})
        modes = ('evidence', 'guarded', *QUANTILES)
        totals = {group: {m: {} for m in modes} for group in ('all', 'holdout')}
        totals['all']['guarded'] = dict(wrong_commands=1)
        totals['holdout']['guarded'] = dict(unseen_fired=2, unseen_commands=3, wrong_commands=1)
        report = audit.report(totals)
        errors = report['command_errors']['guarded']
        self.assertEqual(errors['unseen'], {'3->6': 3})
        self.assertEqual(errors['wrong'], {'3->6': 1})
        self.assertEqual(errors['holdout_wrong'], {'4->5': 1})
        self.assertEqual(report['unseen_runs_when_registered']['guarded']['3->6'],
                         {'correct': 1, 'same_wrong': 1})

    def test_all_folds_keep_existing_reports(self):
        y = np.repeat(np.arange(1, 7), 200)
        t = np.arange(len(y))*10
        x = (np.eye(8)[y]+.01)*np.tile([1., -1.], len(t)//2)[:, None]
        sessions = {(u, s): np.column_stack((t, x*u*1e-6, y))
                    for u in range(1, 7) for s in (1, 2)}
        result = evaluate(sessions, confusion=True)
        extended = evaluate(sessions, wrist=True)
        wrist = extended.pop('wrist')
        self.assertEqual(wrist['comparisons']['corr995_to_wrist']['both'], 30)
        self.assertEqual(extended['holdout']['wrist']['unseen_fired'], 0)
        for key in ('all', 'holdout', 'users_by_clean_count'):
            for mode in ('population_only', 'midpoint_only', 'wrist'):
                del extended[key][mode]
        self.assertEqual(result, extended)
        shuffled = evaluate(sessions, confusion=True, split_seed=481)
        self.assertEqual(shuffled['split_seed'], 481)
        order = np.random.default_rng(481).permutation(6)
        for pos, source in enumerate(order):
            self.assertEqual(shuffled['policies'][pos], result['policies'][source])
            self.assertEqual(shuffled['confusion']['folds'][pos], result['confusion']['folds'][source])
        report = result.pop('confusion')
        self.assertEqual(len(report['folds']), 6)
        self.assertEqual(result['all']['guarded']['clean'], 30)
        for mode in QUANTILES:
            self.assertEqual(result['holdout'][mode]['unseen_fired'], 0)
            for key in ('all', 'holdout', 'users_by_clean_count'):
                del result[key][mode]
        self.assertEqual(result, evaluate(sessions, early=True))

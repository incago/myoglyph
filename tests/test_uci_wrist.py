"""Synthetic checks for held-user exclusion and causal wrist verification."""
import unittest

import numpy as np

from tools.benchmark.uci_wrist import Contrast, MODES, WristRuns, fit, references, verify_pair


def profile(level):
    x = np.zeros(8)
    x[1] = level
    return x


class Wrist(unittest.TestCase):
    def setUp(self):
        self.axis = Contrast(1, 5, 3.)
        self.refs = {3: profile(1.5), 6: profile(0.)}
        self.valid = np.ones(12, dtype=bool)

    def trace(self, command, levels, refs=None, axis=None):
        x = np.stack([profile(level) for level in levels])
        original = np.full(len(x), command)
        result = verify_pair(x, self.valid[:len(x)], original,
                             self.refs if refs is None else refs, axis or self.axis)
        self.assertTrue((original == command).all())
        return result

    def test_calibration_uses_selected_people_and_first_registration_only(self):
        labels = np.array([3, 3, 6, 6])
        features = np.zeros((4, 8))
        features[:2, 2] = 4
        features[2:, 7] = 2
        records = {(u, s): (labels, features.copy()) for u in (1, 2, 3) for s in (1, 2)}
        records[1, 2][1][:] = np.nan
        records[3, 1][1][:] = np.nan
        self.assertEqual(fit(records, [1, 2]), Contrast(2, 7, 6.))
        with self.assertRaises(ValueError):
            fit(records, [1, 3])

    def test_omitted_reference_is_unavailable(self):
        y = np.array([3, 6])
        x = np.stack([profile(1.5), profile(0.)])
        x[0] = np.nan
        refs = references((y, x), hidden=3)
        self.assertEqual(set(refs), {6})
        result = self.trace(6, [.8]*8, refs)
        self.assertEqual(result['wrist'][-1], 6)
        result = self.trace(6, [1.1]*8, refs)
        self.assertEqual(result['population_only'][-1], 0)
        self.assertEqual(result['midpoint_only'][-1], 6)
        self.assertEqual(result['wrist'][-1], 0)

    def test_personal_midpoint_in_both_directions(self):
        for command, level in ((3, .7), (6, .8)):
            out = self.trace(command, [level]*8)
            self.assertEqual(out['population_only'][-1], command)
            self.assertEqual(out['midpoint_only'][-1], 0)
            self.assertEqual(out['wrist'][-1], 0)
        for gap in (.2, -1.):
            out = self.trace(6, [.6]*8, {3: profile(gap), 6: profile(0.)})
            self.assertEqual(out['wrist'][-1], 6)  # weak or reversed personal separation
        out = self.trace(6, [1.1]*8, {3: profile(3.), 6: profile(0.)})
        self.assertEqual(out['population_only'][-1], 0)
        self.assertEqual(out['wrist'][-1], 6)  # still on the personal ulnar side

    def test_both_scales_must_agree_without_future_samples(self):
        levels = [0.]*5 + [1.5]*7
        out = self.trace(6, levels)
        self.assertEqual(out['wrist'][7], 6)  # last five shifted, last eight not yet
        self.assertEqual(out['wrist'][9], 0)
        prefix = self.trace(6, levels[:8])
        np.testing.assert_array_equal(prefix['wrist'], out['wrist'][:8])
        self.assertEqual(self.trace(6, [1.5]*5 + [0.]*3)['wrist'][7], 6)

    def test_fail_closed_and_never_replace_or_retry(self):
        self.valid[3] = False
        commands = np.array([0]*7 + [3, 0, 2, 4, 5])
        x = np.stack([profile(1.5)]*12)
        result = verify_pair(x, self.valid, commands, self.refs, self.axis)
        for mode in MODES:
            self.assertEqual(result[mode].tolist(), [0]*9 + [2, 4, 5])
        self.valid[:] = True
        self.assertFalse(self.trace(3, [1.5]*7)['wrist'].any())
        self.assertFalse(self.trace(3, [1.5]*8, refs={})['wrist'].any())
        self.assertFalse(self.trace(3, [np.nan]*8)['wrist'].any())
        self.assertFalse(self.trace(3, [1.5]*8, axis=Contrast(1, 1, 0.))['wrist'].any())

    def test_pair_flow_counts_runs_not_commands(self):
        t = np.arange(9)*100
        y = np.array([3, 3, 3, 0, 6, 6, 0, 3, 3])
        modes = ('raw', 'vote', 'evidence', 'guarded', 'corr995', 'wrist')
        events = {m: np.array([6, 6, 0, 6, 3, 0, 3, 3, 0]) for m in modes}
        runs = WristRuns()
        for hidden in (None, 3, 6, 2):
            runs.add(t, y, t, hidden, events)
        report = runs.report()
        for kind in ('registered_rival_runs', 'omitted_rival_runs'):
            self.assertEqual(report[kind][3]['wrist'], 1)
            self.assertEqual(report[kind][6]['wrist'], 1)
        self.assertEqual(report['registered']['wrist'][3], {'rival': 1, 'clean': 1})

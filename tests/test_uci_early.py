"""Synthetic predictions and label boundaries for offline early-command scoring."""
from collections import Counter, defaultdict
import unittest

import numpy as np

from tools.benchmark.uci_continuous import replay
from tools.benchmark.uci_early import EarlyAnalysis, GUARDS, BASELINES, intervals, bucket


class Early(unittest.TestCase):
    def test_switch_waits_for_current_evidence_and_cancels_on_gap(self):
        p = np.array([1]*3 + [2]*8 + [3]*10 + [4]*9 + [-1] + [4]*12)
        t = np.arange(len(p))*100
        support = np.maximum(p, 0)
        strong = (p > 1).astype(int)
        events, states = replay(t, p, (support, strong), early=True)
        self.assertEqual(np.flatnonzero(events['evidence']).tolist(), [10, 18, 28])
        self.assertEqual(np.flatnonzero(events['switch800']).tolist(), [10, 19, 29])
        for mode in ('switch900', 'guarded'):
            self.assertEqual(np.flatnonzero(events[mode]).tolist(), [10, 20])
        prefix, _ = replay(t[:20], p[:20], (support[:20], strong[:20]), early=True)
        for mode in GUARDS:
            np.testing.assert_array_equal(prefix[mode], events[mode][:20])
        old, old_states = replay(t, p, (support, strong))
        for mode in old:
            np.testing.assert_array_equal(events[mode], old[mode])
        for mode in old_states:
            np.testing.assert_array_equal(states[mode], old_states[mode])

    def test_after_rest_short_burst_never_fires_on_expiry(self):
        p = np.array([1]*3 + [0]*5 + [2]*3 + [0]*6 + [1]*3 + [3]*8)
        support = p.copy()
        support[3:8] = 2
        events, _ = replay(np.arange(len(p))*100, p, (support, (p > 1).astype(int)), early=True)
        self.assertEqual(np.flatnonzero(events['switch900']).tolist(), [10, 27])
        self.assertEqual(np.flatnonzero(events['guarded']).tolist(), [27])

    def test_multiple_commands_edges_and_same_neighbours(self):
        t = np.arange(11)*100
        labels = np.array([0, 2, 0, 0, 0, 3, 0, 3, 1, 0, 0])
        events = np.array([2, 2, 2, 4, 3, 0, 3, 3, 0, 5, 0])
        sides = defaultdict(lambda: defaultdict(Counter))
        hits, gaps = intervals(t, labels, t, events, sides)
        self.assertEqual(hits, {1: 0, 5: 0})
        self.assertEqual(gaps.total(), 6)
        self.assertEqual(sides['next']['since_previous']['no_boundary'], 1)
        self.assertEqual(sides['neither']['until_next']['no_boundary'], 1)
        self.assertEqual(sides['previous']['since_previous']['0_100'], 1)
        self.assertEqual(sides['next']['until_next']['0_100'], 2)
        self.assertEqual(sides['both']['previous_run']['miss'], 1)
        self.assertEqual(sides['both']['next_run']['hit'], 1)
        self.assertEqual([bucket(v) for v in (100, 101, 200, 201, 501, 1001)],
                         ['0_100', '101_200', '101_200', '201_500', '501_1000', 'over_1000'])

    def test_one_new_hit_does_not_explain_two_missing_commands(self):
        t = np.arange(10)*100
        labels = np.array([2, 2, 0, 0, 0, 0, 3, 3, 3, 3])
        old = np.array([2, 0, 3, 3, 3, 0, 0, 0, 0, 0])
        new = np.array([0, 2, 3, 0, 0, 4, 3, 0, 0, 0])
        analysis = EarlyAnalysis()
        events = {mode: old if mode in BASELINES else new for mode in BASELINES+GUARDS}
        analysis.add(t, labels, t, events)
        scores = {mode: dict(unlabelled_commands=3, hit=1) for mode in BASELINES}
        scores.update({mode: dict(unlabelled_commands=2, hit=2) for mode in GUARDS})
        pair = analysis.report(scores)['comparisons']['evidence_to_guarded']
        self.assertEqual(pair['gaps']['next'], dict(same_gap=1, next_hit_gained=1, absent=1, added=0))
        self.assertEqual(pair['gaps']['neither']['added'], 1)
        self.assertEqual(pair['users_by_hit_change'], {'better': 1})
        self.assertEqual(pair['paired_ms']['median_delta'], 100)
        scores['vote']['unlabelled_commands'] = 2
        with self.assertRaises(ValueError):
            analysis.report(scores)

"""Synthetic numeric tests. No public or personal recordings are needed."""
import unittest

import numpy as np

from tools.benchmark.uci_continuous import replay
from tools.benchmark.uci_latency import Comparison, evidence, outcome
from tools.benchmark.uci_rejection import rank


class Latency(unittest.TestCase):
    def test_thresholds_ties_and_gaps(self):
        distances = np.array([[1, 2, 3], [1, 2, 2.5], [1, .9, 1], [2, .8, 1],
                              [3, 1.5, 2], [4, .9, 1], [5, 0, 0], [2, 0, 1], [2, 1.51, 2]])
        best, value = rank(distances, 0)
        pred = np.where(value <= 1, best, 0)
        pred[7] = -1
        support, strong = evidence(pred, distances, value, 1.)
        self.assertEqual(support.tolist(), [1, 0, 1, 2, 3, 0, 0, 0, 0])
        self.assertEqual(np.flatnonzero(strong).tolist(), [3])

    def test_trace_is_causal_and_preserves_p4(self):
        pred = np.array([0]*3+[2]*3+[0]*5+[2]*5+[-1]+[3]*10)
        support = np.array([1]*3+[2]*13+[0]+[3]*10)
        strong = (pred > 1).astype(int)
        t = np.arange(len(pred))*100
        events, states = replay(t, pred, (support, strong))
        self.assertEqual(np.flatnonzero(events['evidence']).tolist(), [11])
        self.assertFalse(events['startup'].any())  # not enough fully accepted votes
        self.assertFalse(events['weighted'].any())  # no ordinary initial rest
        self.assertTrue((states['evidence'][16:] == -1).all())
        self.assertTrue((states['vote'] == -1).all())
        for key, value in replay(t, pred).items():
            np.testing.assert_array_equal(value, events[key])
        prefix, _ = replay(t[:12], pred[:12], (support[:12], strong[:12]))
        np.testing.assert_array_equal(prefix['evidence'], events['evidence'][:12])

    def test_separate_startup_and_vote_changes(self):
        pred = np.array([0]*3+[2]*8+[-1]+[1]*3+[3]*3+[0]*4+[3])
        support = np.array([1]*3+[2]*8+[0]+[1]*3+[3]*8)
        events, _ = replay(np.arange(len(pred))*100, pred, (support, (pred > 1).astype(int)))
        self.assertFalse(events['vote'].any())
        self.assertEqual(np.flatnonzero(events['startup']).tolist(), [10])
        self.assertEqual(np.flatnonzero(events['weighted']).tolist(), [22])
        self.assertEqual(np.flatnonzero(events['evidence']).tolist(), [10, 22])

    def test_miss_priority_and_boundaries(self):
        ends = np.arange(0, 1500, 100)
        pred = np.zeros(len(ends), int)
        events = pred.copy()
        states = np.full(len(ends), -1)
        events[1] = 2
        events[14] = 2  # belongs to the next interval
        def reason():
            return outcome(1100, 1400, 2, ends, pred, events, states, 100)[1]
        self.assertEqual(reason(), 'await_rest')
        states[:] = 2
        self.assertEqual(reason(), 'early_match')
        events[1] = 0
        self.assertEqual(reason(), 'already_held')
        states[:] = 0
        self.assertEqual(reason(), 'no_candidate')
        pred[11] = 2
        self.assertEqual(reason(), 'insufficient_votes')
        pred[11:14] = -1
        self.assertEqual(reason(), 'no_data')

    def test_matched_delays_exclude_lost_and_recovered_runs(self):
        t = np.arange(12)*100
        labels = np.repeat([2, 3, 4, 5], 3)
        old = np.array([0, 0, 2, 3, 0, 0, 0, 0, 0, 0, 0, 0])
        new = np.array([0, 2, 0, 0, 0, 0, 0, 0, 4, 0, 0, 0])
        comp = Comparison()
        comp.add(t, labels, t, labels, dict(vote=old, evidence=new),
                 dict(vote=np.zeros(12), evidence=np.zeros(12)))
        report = comp.report({key: dict(known=4, hit=2) for key in ('vote', 'evidence')})
        self.assertEqual(report['changes'], dict(faster=1, both=1, lost=1, recovered=1, missed_both=1))
        self.assertEqual(report['paired_ms']['median_delta'], -100)
        self.assertEqual(report['users_by_hit_change'], {'same': 1})
        self.assertEqual(report['lost_by_reason'], {'insufficient_votes': 1})

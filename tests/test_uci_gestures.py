"""Small numeric fixtures only. Never download or train on public data in CI."""
import unittest

import numpy as np

from tools.benchmark.uci_gestures import evaluate, predict, windows


class Gestures(unittest.TestCase):
    def test_clock_and_exclusions(self):
        data = np.zeros((4001, 10))
        data[:, 0] = np.arange(len(data))
        data[:2001, -1] = 2
        data[3000:, -1] = 7
        self.assertEqual(windows(data, 500)[0].tolist(), [2, 2, 2])
        self.assertEqual(windows(np.delete(data, np.s_[400:500], 0), 500)[0].tolist(), [2, 2])

    def test_rejection(self):
        x = np.array([[0], [5], [8], [30]])
        pred = predict(x, np.array([[0], [10]]), np.array([1, 2]), 0.15, np.array([2, 2]))
        self.assertEqual(pred.tolist(), [1, 0, 2, 0])

    def test_holdout_and_user_exclusion(self):
        records = {}
        y = np.arange(1, 7)
        for u in (1, 2):
            x = y if u == 1 else y[::-1]
            for series in (1, 2):
                records[u, series] = y, x[:, None]
        self.assertEqual(evaluate(records, True, 0, False)[0]['correct'], 0)
        result, _ = evaluate(records, False, 0, True, True)
        self.assertEqual(result['correct'], 40)
        self.assertEqual(result['unseen'], 10)
        self.assertEqual(result['unseen_fired'], 0)

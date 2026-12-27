"""Numeric fixtures only. Do not load public recordings in the test suite."""
import unittest

import numpy as np

from tools.benchmark.uci_gestures import evaluate
from tools.benchmark.uci_rejection import (
    METRICS, Policy, apply, calibrate, counts, grouped, paired, trials,
)


def records():
    # Six distinguishable channel patterns and a recording-specific offset.
    y = np.repeat(np.arange(1, 7), 3)
    x = np.eye(8)[y] * 2 + np.tile([-.02, 0, .02], 6)[:, None]
    return {(u, s): (y.copy(), x + u/10 + (s-1)*u/100)
            for u in range(1, 7) for s in (1, 2)}


class Rejection(unittest.TestCase):
    def test_baseline_and_denominators(self):
        fixture = records()
        data = trials(fixture)
        expected, _ = evaluate(fixture, False, .15, True, True)
        self.assertEqual(counts(data.truth, data.baseline), expected)
        pred, folds = grouped(data, 80, folds=3)
        result = counts(data.truth, pred)
        self.assertEqual((result['unseen'], result['active'], result['rest']), (90, 360, 90))
        self.assertEqual(result['active'], sum(result[k] for k in ('correct', 'wrong', 'silent')))
        self.assertEqual(result['rest_fired'], 0)
        self.assertEqual(result['unseen_fired'], 0)
        for name in result:
            self.assertEqual(sum(f['result'][name] for f in folds), result[name])
        for f in folds:
            self.assertGreaterEqual(f['calibration']['correct'], .8*f['calibration']['active'])
        for changes in paired(data, pred).values():
            self.assertEqual(sum(changes[k] for k in ('better', 'tied', 'worse')), 6)

    def test_held_users_do_not_calibrate_their_fold(self):
        fixture = records()
        _, before = grouped(trials(fixture), 70, folds=3)
        # Both sessions of users 1 and 4 belong to evaluation fold 1.
        for u in (1, 4):
            fixture[u, 1][1][:] += .03
            # Corrupt one command only, so the other folds can still calibrate.
            y, x = fixture[u, 2]
            x[y == 3] = 0
        _, after = grouped(trials(fixture), 70, folds=3)
        for field in ('metric', 'exponent', 'threshold', 'calibration'):
            self.assertEqual(before[0][field], after[0][field])
        self.assertNotEqual(before[0]['result'], after[0]['result'])

    def test_omitted_class_cannot_fit_a_template(self):
        fixture = records()
        before = trials(fixture)
        labels, x = fixture[1, 1]
        x[labels == 2] += 1000
        after = trials(fixture)
        # First block is user 1 with gesture 2 removed from training.
        n = len(labels)
        for metric in METRICS:
            np.testing.assert_array_equal(before.distances[metric][:n], after.distances[metric][:n])
            self.assertFalse((after.distances[metric][:n, 0] == 2).any())
        np.testing.assert_array_equal(before.baseline[:n], after.baseline[:n])

    def test_reject_ties_and_unreachable_goals(self):
        fixture = records()
        for _, x in fixture.values():
            x[:] = 0
        data = trials(fixture)
        for name in METRICS:
            self.assertFalse(apply(data, Policy(name, 1., 10)).any())
        with self.assertRaisesRegex(ValueError, 'unreachable'):
            calibrate(data, 70)

    def test_input_guards(self):
        fixture = records()
        with self.assertRaises(ValueError):
            grouped(trials(fixture), 70, folds=1)
        fixture[2, 1][1][0, 0] = np.nan
        with self.assertRaisesRegex(ValueError, 'invalid UCI'):
            trials(fixture)
        del fixture[2, 2]
        with self.assertRaisesRegex(ValueError, 'two sessions'):
            trials(fixture)

"""Reproduce the synthetic Korean to English experiment through the C++ controller."""
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT/'tools'))
from emg_recorder.habits import identity
from emg_recorder.strokes import ALPHABET, ENGLISH, ENGLISH_SCHEMA, SCHEMA, read_strokes
from model_training.english import fit, partition


class CrossLanguage(unittest.TestCase):
    def test_controller_replay(self):
        with tempfile.TemporaryDirectory(dir=ROOT/'.build') as tmp:
            folder = Path(tmp)
            writer = identity('demo')

            def generate(seed, repeats, english):
                session = ('en-' if english else 'ko-') + str(seed)
                path = folder/session
                options = ['--english'] if english else ['--labels', ''.join(ALPHABET)]
                subprocess.run([sys.executable, ROOT/'tools/lab.py', 'strokes', '--mock',
                                '--writer', 'demo', '--session', session, '--repeat', str(repeats),
                                '--seed', str(seed), *options, path], check=True, stdout=subprocess.DEVNULL)
                rows = list(read_strokes(path, ENGLISH_SCHEMA if english else SCHEMA))
                for row, _ in rows:
                    self.assertEqual((row['source'], row['writer'], row['session']),
                                     ('mock', writer, session))
                return path, rows

            train, _ = generate(1, 5, True)
            control, english_rows = generate(317, 1, True)
            samples, held_out, source = partition([train], [control], writer)
            self.assertEqual((len(samples), len(held_out), source), (230, 46, 'mock'))
            model = folder/'model.g5e'
            model.write_bytes(fit(samples, writer, source, 15))

            def replay(rows, mode):
                inputs = ''.join(' '.join(map(str, x))+'\n' for _, x in rows)
                output = subprocess.check_output([ROOT/'.build/cross-language', model, mode],
                                                 input=inputs, text=True)
                results = [tuple(map(int, line.split())) for line in output.splitlines()]
                self.assertEqual(len(results), len(rows))
                return results

            # Truth is used only to score the results, never to pick the model.
            shared = {(17*i+9) % 56 for i in range(len(ENGLISH))}
            for seed, expected in [(401, 156), (402, 154), (403, 158)]:
                _, rows = generate(seed, 10, False)
                self.assertEqual(len(rows), 240)
                results = replay(rows, 'unconfirmed')
                ids, wrong, stale, drafts, early, reports = zip(*results)
                accepted = sum(i >= 0 for i in ids)
                self.assertEqual(accepted, expected)
                self.assertEqual(sum(drafts), expected)
                self.assertEqual((sum(wrong), sum(stale), sum(early), sum(reports)), (0, 0, 0, 0))
                for (row, _), guess in zip(rows, ids, strict=True):
                    if ALPHABET.index(row['label']) not in shared:
                        self.assertEqual(guess, -1)
                print(f'KO {seed} · accepted {accepted}/240, wrong model edits {sum(wrong)}, '
                      f'stale edits {sum(stale)}, English drafts {sum(drafts)}, reports {sum(reports)}')

            results = replay(english_rows, 'english-control')
            for (row, _), result in zip(english_rows, results, strict=True):
                self.assertEqual(result, (ENGLISH.index(row['label']), 0, 0, 1, 0, 2))
            print('EN 317 · 46 correct, 0 early reports, 92 confirmed virtual reports')


if __name__ == '__main__':
    unittest.main()

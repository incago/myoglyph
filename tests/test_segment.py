"""Offline checks for the continuous sensor log adapter. No recorder or radio."""
import json
from pathlib import Path
import random
import subprocess
import sys
import unittest

ROOT=Path(__file__).resolve().parents[1]


def run_lab(*options, data=''):
    return subprocess.run([sys.executable,ROOT/'tools/lab.py','segment',*options],
                          input=data,text=True,capture_output=True,timeout=10)


def sensor_stream(skip=None):
    rng=random.Random(739)
    for seq in range(200):
        if seq==skip:
            continue
        values=[[32768+rng.randint(-5,5) for _ in range(8)] for _ in range(16)]
        if 96<=seq<136:
            for row in values:
                row[5]+=rng.randint(-140,140)
        event=dict(sequence=seq,timestamp=seq*1000000//128,source_clock='device_emg_us',values=values)
        yield json.dumps(dict(schema='meta-neural-py.sensor.v1',kind='EMGBatch',event=event))


class Segment(unittest.TestCase):
    def test_mock(self):
        run=run_lab('--mock')
        self.assertEqual(run.returncode,0,run.stderr)
        events=[json.loads(line) for line in run.stdout.splitlines()]
        self.assertTrue(all(e['source']=='mock' for e in events))
        self.assertEqual([e['channel_mask'] for e in events if e['event']=='complete'],[2,40,1])
        self.assertNotIn('values',run.stdout)

    def test_continuous(self):
        run=run_lab('--format-confirmed','--notch','0',data='\n'.join(sensor_stream()))
        self.assertEqual(run.returncode,0,run.stderr)
        results=[json.loads(line) for line in run.stdout.splitlines()]
        self.assertEqual([e['event'] for e in results],['ready','start','complete'])
        self.assertEqual(results[-1]['start_us'],750000)
        self.assertEqual(results[-1]['channel_mask'],32)
        self.assertNotIn('values',run.stdout)
        run=run_lab('--format-confirmed',data='\n'.join(sensor_stream(skip=110)))
        self.assertEqual(run.returncode,0,run.stderr)
        self.assertIn('"gap"',run.stdout)
        self.assertNotIn('"complete"',run.stdout)

    def test_reject(self):
        self.assertNotEqual(run_lab().returncode,0)
        self.assertNotEqual(run_lab('--format-confirmed',data='').returncode,0)
        bad=json.loads(next(sensor_stream()))
        bad['event']['values'][2][4]=65536
        run=run_lab('--format-confirmed',data=json.dumps(bad))
        self.assertNotEqual(run.returncode,0)
        self.assertNotIn('65536',run.stderr+run.stdout)

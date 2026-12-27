"""Replayable generated strokes only. No SDK, trained weights, or device needed."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools'))
from emg_recorder.strokes import read_strokes
from model_training.train import split


class Wear(unittest.TestCase):
    def setUp(self):
        directory=tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.root=Path(directory.name)
        self.model=self.root/'mock.g5s'
        # Valid synthetic two-label network with a tie on every segment.
        self.model.write_bytes(b'G5S1'+bytes([0,1,0,2,0,1])+bytes(288+192))

    def lab(self,*args,ok=True):
        p=subprocess.run([sys.executable,ROOT/'tools/lab.py','stress','--model',self.model,*args],
                         text=True,capture_output=True,timeout=20)
        if ok:
            self.assertEqual(p.returncode,0,p.stderr)
            return json.loads(p.stdout)['profiles']
        self.assertNotEqual(p.returncode,0)
        self.assertFalse(p.stdout)
        return p.stderr

    def test_paired(self):
        profiles=self.lab('--repeat','2')
        self.assertEqual(len(profiles),8)
        tags=set()
        for name,profile in profiles.items():
            for i,session in enumerate(profile['sessions']):
                self.assertEqual(session['seed'],750+i)
                self.assertEqual(session['rejected']+session['missed'],24)
                self.assertEqual(session['accepted_extra'],0)
                tags.add(session['adc_tag'])
        self.assertEqual(len(tags),16)
        self.assertEqual(profiles['baseline']['totals']['rejected'],48)
        self.assertGreater(profiles['motion']['totals']['extra'],0)
        self.assertEqual(profiles['baseline'],self.lab('--repeat','2','--profile','baseline')['baseline'])

    def test_guarded(self):
        profiles=self.lab()
        clean=profiles['baseline']['sessions'][0]['guarded']
        self.assertEqual(clean['offset_eighths'],0)
        self.assertEqual(clean['rejected'],24)  # classifier ties stay rejected
        self.assertEqual(clean['blocked'],0)
        rotation=profiles['rotation']['sessions'][0]['guarded']
        self.assertEqual(rotation['offset_eighths'],4)
        self.assertEqual(rotation['correct']+rotation['wrong'],0)
        motion=profiles['motion']['sessions'][0]['guarded']
        self.assertGreater(motion['blocked_extra'],0)
        self.assertEqual(motion['blocked'],0)
        mixed=profiles['mixed']
        self.assertEqual(mixed['fit_failures'],1)
        self.assertIsNone(mixed['sessions'][0]['guarded']['offset_eighths'])

    def test_custom(self):
        mixed=self.lab('--mix','50','0','0','0','0','0')
        self.assertEqual(mixed['custom'],self.lab('--profile','rotation')['rotation'])
        self.lab('--mix','101','0','0','0','0','0',ok=False)
        self.lab('--mix','0','0','0','0','0','0','--level','0',ok=False)

    def test_no_effect(self):
        runs=self.lab('--level','0','--duration','28','--seed','4294967295','--labels','ㄱㅏ')
        self.assertTrue(all(profile==runs['baseline'] for profile in runs.values()))

    def test_export(self):
        a,b=self.root/'a',self.root/'b'
        self.lab('--features',a,'--profile','baseline')
        self.lab('--features',b,'--profile','rotation')
        rows=list(read_strokes(a))
        self.assertEqual(len(rows),24)
        self.assertTrue(all(row['source']=='mock' for row,x in rows))
        self.assertNotIn('packets',a.read_text())
        self.assertEqual(a.stat().st_mode&0o077,0)
        with self.assertRaisesRegex(ValueError,'session overlap'):
            split([a],[b],read_strokes)
        old=a.read_bytes()
        self.lab('--features',a,'--profile','baseline',ok=False)
        self.assertEqual(a.read_bytes(),old)
        dest=self.root/'bad'
        self.assertIn('unaligned',self.lab('--features',dest,'--profile','motion',ok=False))
        self.assertFalse(dest.exists())

    def test_packets(self):
        from emg_recorder.session import batches
        path=self.root/'adc.jsonl'
        args=['--mix','21','39','60','18','11','5','--labels','ㅎㅏ']
        trial=self.lab(*args)['custom']['sessions'][0]
        p=subprocess.run([sys.executable,ROOT/'tools/lab.py','stress',*args,'--packets',path,
                          '--model',self.root/'unused'],capture_output=True,timeout=20)
        self.assertEqual(p.returncode,0,p.stderr)
        with path.open() as f:
            with self.assertRaisesRegex(ValueError,'unsupported source'):
                list(batches(f))
        head,*rows=map(json.loads,path.read_text().splitlines())
        self.assertEqual(head['targets'][1],dict(label='ㅏ',start=191,stop=246))
        self.assertEqual(len(rows),302)
        tag=2166136261
        for seq,row in enumerate(rows):
            self.assertEqual(row['seq'],seq)
            self.assertEqual(row['us'],seq*1000000//128)
            self.assertEqual(len(row['adc']),128)
            for v in row['adc']:
                self.assertTrue(0<=v<=65535)
                tag=((tag^v)*16777619)&0xffffffff
        self.assertEqual(trial['adc_tag'],f'{tag:08x}')
        self.lab(*args,'--packets',path,ok=False)

    def test_reject(self):
        for args in [('--duration','27'),('--seed','-1'),('--level','101'),('--channel','0'),
                     ('--labels','한글'),('--labels','ㅎ'*25),('--repeat','65'),
                     ('--features',self.root/'bad')]:
            self.lab(*args,ok=False)
        raw=self.model.read_bytes()
        for data in [raw[:5]+b'\0'+raw[6:],b'G5M1'+raw[4:],raw[:-1]]:
            self.model.write_bytes(data)
            self.assertIn('synthetic',self.lab(ok=False))

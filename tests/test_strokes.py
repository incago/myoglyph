"""Continuous feature extraction, split guards, and fail-closed publication."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from test_segment import sensor_stream

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools'))
from emg_recorder.strokes import read_strokes
from model_training.train import split


class StrokeSession(unittest.TestCase):
    def setUp(self):
        work=tempfile.TemporaryDirectory()
        self.addCleanup(work.cleanup)
        self.root=Path(work.name)

    def lab(self,*args,data=''):
        return subprocess.run([sys.executable,ROOT/'tools/lab.py',*args],
                              input=data,text=True,capture_output=True,timeout=20)

    def test_mock(self):
        a,b=self.root/'a',self.root/'b'
        for path in (a,b):
            result=self.lab('strokes',path,'--session',path.name,'--mock','--labels','ㅎㅏㄴ')
            self.assertEqual(result.returncode,0,result.stderr)
        self.assertEqual(a.stat().st_mode&0o077,0)
        rows=list(read_strokes(a))
        self.assertEqual(''.join(d['label'] for d,x in rows),'ㅎㅏㄴ')
        self.assertTrue(all(len(x)==64 and max(x)==127 for d,x in rows))
        with self.assertRaisesRegex(ValueError,'duplicate'):
            split([a],[b],read_strokes)
        with self.assertRaisesRegex(ValueError,'session overlap'):
            split([a],[a],read_strokes)
        with self.assertRaises(ValueError):
            split([a],[b])
        self.assertNotIn('packets',a.read_text())

    def test_missing_and_extra(self):
        for i,(skip,letters) in enumerate([(110,'ㅏ'),(None,'ㅏㅏ')]):
            dest=self.root/str(i)
            args=['strokes',dest,'--session','session','--labels',letters,'--format-confirmed']
            result=self.lab(*args,data='\n'.join(sensor_stream(skip)))
            self.assertNotEqual(result.returncode,0)
            self.assertFalse(dest.exists())
        dest=self.root/'valid'
        result=self.lab('strokes',dest,'--session','ok','--labels','ㄱ','--format-confirmed',
                        data='\n'.join(sensor_stream()))
        self.assertEqual(result.returncode,0,result.stderr)
        record=json.loads(dest.read_text())
        self.assertEqual(record['start_us'],750000)
        record['features'][0]=128
        dest.write_text(json.dumps(record))
        with self.assertRaises(ValueError):
            list(read_strokes(dest))

    def test_alignment_sessions(self):
        model=self.root/'tie.g5s'
        model.write_bytes(b'G5S1'+bytes([0,1,0,2,0,1])+bytes(288+192))
        a,b=self.root/'reference',self.root/'worn'
        for i,path in enumerate((a,b)):
            made=self.lab('strokes',path,'--session',path.name,'--mock','--labels','ㅎㅏㄴㄱㅡㄹ',
                          '--seed',str(41+i))
            self.assertEqual(made.returncode,0,made.stderr)
        def compare(first,second):
            return self.lab('recognize','--mock','--model',model,'--align',first,second)
        ok=compare(a,b)
        self.assertEqual(ok.returncode,0,ok.stderr)
        for row in map(json.loads,ok.stdout.splitlines()):
            self.assertEqual(row['offset_eighths'],0)
            self.assertEqual(row['gate'],'pass')
            self.assertIsNone(row['prediction'])
        self.assertNotEqual(compare(a,a).returncode,0)
        data=list(map(json.loads,b.read_text().splitlines()))
        for key,value in [('label','ㄹ'),('source','recorded'),('features',[127]*64)]:
            bad=self.root/'invalid'
            rows=[dict(data[0],**{key:value}),*data[1:]]
            bad.write_text(''.join(json.dumps(row)+chr(10) for row in rows))
            failure=compare(a,bad)
            self.assertNotEqual(failure.returncode,0)
            self.assertEqual(failure.stdout,'')

    def test_wrong_model_or_source(self):
        path=self.root/'wrong.g5s'
        # Valid shape of a two-output CNN. Only the format/source differs.
        for magic in (b'G5S1',b'G5M1'):
            path.write_bytes(magic+bytes([0,1,0,2,0,1])+bytes(288+192))
            result=self.lab('recognize','--format-confirmed' if magic==b'G5S1' else '--mock',
                            '--model',path)
            self.assertNotEqual(result.returncode,0)
            self.assertEqual(result.stdout,'')

import json
from pathlib import Path
import random
import sys
import tempfile
import unittest

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from emg_recorder.session import batches,features,save,synth,read
from model_training.train import split
from data_visualizer.plot import render

class Lab(unittest.TestCase):
    def setUp(self):
        d=tempfile.TemporaryDirectory()
        self.addCleanup(d.cleanup)
        self.a=Path(d.name)/"a.jsonl"
        self.b=Path(d.name)/"b.jsonl"
        self.packets=list(synth("ㅎ",random.Random(1),0))

    def test_drop_and_stale(self):
        self.assertEqual(max(features(self.packets)),127)
        self.packets[2][0]=1
        with self.assertRaises(ValueError): features(self.packets)

    def test_wrong_type(self):
        self.packets[1][2][1]=True
        with self.assertRaises(ValueError): features(self.packets)

    def test_constant(self):
        with self.assertRaises(ValueError): features([[i,7812*i,[0]*128] for i in range(64)])

    def test_import(self):
        p=self.packets[0]
        e=dict(source_clock='device_emg_us',sequence=p[0],timestamp=p[1],values=[p[2][i:i+8] for i in range(0,128,8)],payload='discard')
        r=dict(schema='meta-neural-py.sensor.v1',kind='EMGBatch',event=e)
        self.assertEqual(next(batches([json.dumps(r)])),p)
        r['kind']='Discontinuity'
        with self.assertRaises(ValueError): next(batches([json.dumps(r)]))

    def test_privacy_and_no_overwrite(self):
        save(self.a,'do-not-export','mock',[('ㅎ',self.packets)])
        self.assertEqual(self.a.stat().st_mode&0o077,0)
        with self.assertRaises(FileExistsError): save(self.a,'foo','mock',[])
        render(self.a,self.b)
        self.assertNotIn("do-not-export",self.b.read_text())
        self.assertNotIn("/*DATA*/",self.b.read_text())
        self.assertEqual(next(read(self.a))[0]['label'],'ㅎ')

    def test_separate_calibration(self):
        from model_training.train import partition
        c=self.a.with_name('c.jsonl')
        d=self.a.with_name('d.jsonl')
        def session(path,seed,labels):
            rng=random.Random(seed)
            save(path,path.stem,'mock',[(ch,list(synth(ch,rng,i))) for i,ch in enumerate(labels)])
        session(self.a,1,'ㄱㅏ')
        session(self.b,2,'ㄱㅏㅣ')
        session(c,3,'ㄱㅏㅗ')
        session(d,2,'ㄱㅏㅣ')
        args=([self.a],[self.b])
        self.assertEqual(partition(*args,calibration=[c])[2],['ㄱ','ㅏ'])
        with self.assertRaisesRegex(ValueError,'session overlap'):
            partition(*args,calibration=[self.b])
        with self.assertRaisesRegex(ValueError,'duplicate raw'):
            partition(*args,calibration=[d])
        with self.assertRaisesRegex(ValueError,'same two'):
            partition(*args)

    def test_split_guards(self):
        save(self.a,'one','mock',[('ㅎ',self.packets)])
        save(self.b,'two','mock',[('ㅎ',self.packets)])
        with self.assertRaisesRegex(ValueError,'session overlap'): split([self.a],[self.a])
        with self.assertRaisesRegex(ValueError,'duplicate raw'): split([self.a],[self.b])
        c=self.a.with_suffix('.other')
        save(c,'three','recorded',[('ㅎ',self.packets)])
        with self.assertRaisesRegex(ValueError,'never mix'): split([self.a],[c])

"""Exercise the same G5E parser and classifier as the device."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
import zlib
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools'))
from emg_recorder.strokes import read_strokes
from emg_recorder.habits import identity
from model_training.english import partition, fit, evaluate
from manager import usb_link as usb


class English(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.folder = Path(tmp.name)
        self.train = self.folder/'train'
        self.test = self.folder/'test'
        self.model = self.folder/'model.g5e'
        self.writer = identity('demo')
        for path,repeat,seed in [(self.train,4,41),(self.test,1,103)]:
            self.lab('strokes',path,'--session',path.name,'--repeat',str(repeat),'--seed',str(seed))

    def lab(self,*args,ok=True):
        result = subprocess.run([sys.executable,ROOT/'tools/lab.py',*args,'--english','--mock','--writer','demo'],
                                text=True,capture_output=True,timeout=30)
        self.assertEqual(result.returncode==0,ok,result.stderr)
        return result.stdout

    def training(self):
        return partition([self.train],[self.test],self.writer)

    def test_fit_replay(self):
        cmd=[sys.executable,ROOT/'tools/lab.py','train-english','--writer','demo',
             '--train',self.train,'--test',self.test,'--out',self.model]
        stats=json.loads(subprocess.check_output(cmd,text=True))
        self.assertEqual((stats['classes'],stats['size']),(46,3126))
        self.assertGreaterEqual(stats['counts']['correct'],44)
        self.assertEqual(self.model.stat().st_mode&0o077,0)
        rows=self.lab('recognize','--model',self.model,'--labels','test-2@3!').splitlines()
        self.assertEqual(json.loads(rows[-1])['preview'],'test-2@3!')
        self.assertNotEqual(subprocess.run(cmd,capture_output=True).returncode,0)
        with self.assertRaises(ValueError):
            list(read_strokes(self.train))
        self.lab('recognize','--model',self.model,'--labels','한',ok=False)

    def test_split_guards(self):
        with self.assertRaisesRegex(ValueError,'writer'):
            partition([self.train],[self.test],identity('other'))
        with self.assertRaisesRegex(ValueError,'session'):
            partition([self.train],[self.train],self.writer)
        rows=self.train.read_text().splitlines()
        row=json.loads(rows[0])
        for change in [dict(session='other'),dict(session='other',source='recorded'),dict(label='한')]:
            self.test.write_text(json.dumps(dict(row,**change)))
            with self.assertRaises(ValueError):
                self.training()

    def test_unknown_and_ties(self):
        rows,test,source=self.training()
        known={0,1}
        data=fit([(i,x) for i,x in rows if i in known],self.writer,source,15)
        self.model.write_bytes(data)
        stats=evaluate(self.model,test,source,known)
        self.assertEqual(stats['counts']['unknown_rejected'],44)
        self.assertEqual(stats['counts']['correct'],2)
        with self.assertRaises(ValueError):
            fit(test,self.writer,source,15)
        x=test[0][1]
        self.model.write_bytes(fit([(i,x) for i in known]*3,self.writer,source,15))
        self.assertEqual(evaluate(self.model,test,source,known)['counts']['rejected'],2)

    def test_usb_and_recovery(self):
        rows,_,source=self.training()
        good=fit(rows,self.writer,source,15)
        changed=fit([((i+1)%46,x) for i,x in rows],self.writer,source,15)
        self.assertNotEqual(zlib.crc32(good),zlib.crc32(changed))
        events=[]
        batch=usb.samples(self.test,5)
        with usb.simulator(self.folder) as wire:
            client=usb.Client(wire,lambda **e:events.append(e))
            client.upload(5,good)
            self.assertEqual(client.info(5)['crc'],zlib.crc32(good))
            self.assertEqual(client.info(3)['slot'],0)
            for mode,data in [(3,good),(4,good),(5,good[:-1]),(5,good[:-1]+bytes([good[-1]^1]))]:
                with self.assertRaises(usb.LinkError):
                    client.upload(mode,data)
            client.upload(5,changed)
            self.assertEqual(client.info(5)['slot'],2)
            with self.assertRaises(usb.LinkError):
                usb.evaluate(client,5,[(0,batch[0][1][:64]+bytes(8))],client.emit)
            usb.evaluate(client,5,batch,client.emit)
            self.assertIn('복구',events[-1]['message'])
            self.assertEqual(client.info(5)['crc'],zlib.crc32(good))
            self.assertEqual(client.info(5)['slot'],1)

    def test_worker(self):
        rows,_,source=self.training()
        self.model.write_bytes(fit(rows,self.writer,source,15))
        events=[]
        (self.folder/'.build').mkdir()
        (self.folder/'.build/manager-usb').symlink_to(ROOT/'.build/manager-usb')
        with patch.object(usb,'ROOT',self.folder):
            for op,path in [('upload',self.model),('evaluate',self.test)]:
                usb.run(dict(op=op,mode=5,file=path,virtual=True,confirmed=True),False,None,
                        lambda **e:events.append(e))
        self.assertIn('46건',events[-1]['message'])
        self.assertEqual(events[-1]['board']['length'],3126)

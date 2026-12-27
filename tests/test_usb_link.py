import contextlib
from pathlib import Path
import struct
import sys
import tempfile
import unittest
from unittest.mock import patch
import zlib

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'tools'))
from manager import worker
from manager import usb_link as usb


def sample(label=1, kind=b'M'):
    return b'G5'+kind+b'1'+bytes([0,1,0,2,0,label])+bytes(288+192)


class USB(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.events = []

    @contextlib.contextmanager
    def client(self, *args):
        with usb.simulator(self.root, *args) as pipe:
            yield usb.Client(pipe, lambda **e: self.events.append(e))

    def test_settings_persist_and_lock(self):
        with self.client() as c:
            for bad in ((24,15),(121,30),(60,14),(50,121)):
                with self.assertRaises(usb.LinkError):
                    c.request(usb.SET, bytes(bad))
            self.assertEqual(c.info(1)['level'],65)
            c.request(usb.SET,bytes([120,15]))
        with self.client('locked') as c:
            state = c.info(1)
            self.assertEqual((state['level'], state['seconds'], state['unlocked']), (120,15,0))
            with self.assertRaisesRegex(usb.LinkError,'잠금'):
                c.request(usb.SET,bytes([25,30]))
            with self.assertRaisesRegex(usb.LinkError,'잠금'):
                c.upload(1,sample())

    def test_swap_recovery_isolation(self):
        with self.client() as c:
            c.upload(1,sample())
            c.upload(1,sample())
            self.assertEqual(c.info(1)['generation'],1)
            c.upload(1,sample(2))
            self.assertEqual(c.info(1)['slot'],2)
            c.upload(3,sample(kind=b'S'))
            self.assertEqual(c.info(3)['slot'],1)
            self.assertEqual(c.info(0)['slot'],0)
        (self.root/'1B').write_bytes(b'torn')
        with self.client() as c:
            state = c.info(1)
            self.assertEqual((state['damage'],state['slot'],state['crc']),(2,1,zlib.crc32(sample())))

    def test_bad_model_never_commits(self):
        with self.client() as c:
            c.upload(1,sample())
            for bad in (sample(0),sample(kind=b'S'),sample()[:-1],bytes(4163),sample()[:5]+b'\0'+sample()[6:]):
                with self.assertRaises(usb.LinkError):
                    c.upload(1,bad)
            c.request(usb.BEGIN,struct.pack('<BII',1,8,0))
            token = struct.pack('<I',c.seq)
            c.request(usb.DATA,token+bytes(12))
            with self.assertRaisesRegex(usb.LinkError,'검사값'):
                c.request(usb.COMMIT,token)
            self.assertEqual(c.info(1)['generation'],1)
            self.assertFalse((self.root/'1B').exists())

    def test_interruptions(self):
        with self.client() as c:
            c.upload(1,sample())
            for control in (b'\x01',b'\x02'):
                c.request(usb.BEGIN,struct.pack('<BII',1,32,0))
                token = struct.pack('<I',c.seq)
                c.request(usb.DATA,token+bytes(8))
                with self.assertRaises(usb.LinkError):
                    c.request(usb.DATA,token+bytes(8))
                with self.assertRaises(usb.LinkError):
                    c.request(usb.COMMIT,token)
                c.stream.write(control)
                with self.assertRaises(usb.LinkError):
                    c.request(usb.DATA,token+struct.pack('<I',4)+bytes(4))
                self.assertEqual(c.info(1)['generation'],1)
            c.upload(1,sample(2))
            self.assertEqual(c.info(1)['generation'],2)

    def test_framing_duplicate_and_retry(self):
        with self.client() as c:
            bad = usb.frame(struct.pack('<IBBB',42,usb.SET,75,25))
            c.stream.write(b'G5U1 '+bad[:-1]+b'z\nG5U1 '+bad+b'00\n'+b'x'*250+b'\n')
            self.assertEqual(c.info(1)['level'],65)
            receive = c.receive
            dropped = set()
            def lose_response(deadline, seq):
                answer = receive(deadline,seq)
                if len(answer) not in dropped:
                    dropped.add(len(answer))
                    return None
                return answer
            c.receive = lose_response
            c.upload(1,sample())
            self.assertEqual(c.info(1)['generation'],1)
            self.assertEqual(dropped,{0,4,21})
            c.receive = lambda *args: None
            with self.assertRaisesRegex(usb.LinkError,'다시 조회'):
                c.info(1)

    def test_real_port_preflight_and_interleaving(self):
        lines = worker.doctor.native(['demo']).splitlines()
        with self.client() as c:
            class Serial:
                def __init__(self, **kwargs):
                    self.pending = [b'untrusted\n',lines[0].encode()+b'\n']
                    self.sent = 0
                def __enter__(self):
                    return self
                def __exit__(self,*args):
                    pass
                def read_until(self,*args,**kwargs):
                    return self.pending.pop(0) if self.pending else c.stream.read_until(*args,**kwargs)
                def write(self,data):
                    self.sent += 1
                    self.pending.extend([lines[1].encode()+b'\n',b'G5R1 000000000000000000\n'])
                    return c.stream.write(data)
            serial = Serial()
            with patch.dict(sys.modules,serial=type('Module',(),{'Serial':lambda **kw:serial})), \
                 patch.object(worker.doctor,'ports',return_value=['/dev/cu.test']),patch.object(worker,'emit') as send:
                req=dict(action='link',op='info',mode=1,virtual=False,port='/dev/cu.test')
                worker.run(req)
                self.assertEqual(serial.sent,1)
                self.assertEqual(send.call_args.kwargs['board']['level'],65)
                self.assertEqual(send.call_count,3)
                self.assertNotIn('untrusted',str(send.call_args_list))
                with patch.object(usb.Client,'receive',return_value=None), self.assertRaises(worker.Problem):
                    worker.run(req)
                self.assertEqual(serial.sent,1)

    def test_worker_guards(self):
        req=dict(action='link',op='upload',mode=0,virtual=True,confirmed=True)
        for changes in ({},{'mode':1,'confirmed':False},{'virtual':False}):
            with self.assertRaises(worker.Problem):
                worker.run({**req,**changes},smoke=True)

    def test_labelled_rollback_persists(self):
        for mode,kind in ((1,b'M'),(3,b'S')):
            with self.client() as c:
                def labelled(id):
                    data=bytearray(sample(kind=kind))
                    data[11]=1
                    data[298+id*96]=1
                    return data
                old=labelled(0)
                c.upload(mode,old)
                c.upload(mode,labelled(1))
                batch=[(0,bytes([127,i])+bytes(62)) for i in (1,1,2,3)]
                usb.evaluate(c,mode,batch,c.emit)
                self.assertIn('4번째',self.events[-1]['message'])
                self.assertIn('복구',self.events[-1]['message'])
                self.assertEqual(self.events[-1]['board']['crc'],zlib.crc32(old))
            with self.client() as c:
                self.assertEqual(c.info(mode)['slot'],1)
                usb.evaluate(c,mode,batch,c.emit)
                self.assertIn('4건 중 4건',self.events[-1]['message'])
                c.upload(mode,labelled(1))
                self.assertEqual(c.info(mode)['slot'],2)

    def test_evaluation_guards(self):
        import json
        record=dict(schema='glass5ide.stroke.1',source='mock',session='demo',label='ㄱ',
                    start_us=0,end_us=400000,features=[127]+[0]*63)
        path=self.root/'sample.jsonl'
        path.write_text(json.dumps(record)+'\n')
        self.assertEqual(len(usb.samples(path,3)),1)
        for mode in (1,2):
            with self.assertRaises(usb.LinkError):
                usb.samples(path,mode)
        path.write_text(json.dumps(record)+'\n'+json.dumps(dict(record,session='other')))
        with self.assertRaises(usb.LinkError):
            usb.samples(path,3)
        with self.client('locked') as c, self.assertRaisesRegex(usb.LinkError,'잠금'):
            c.request(usb.EVALUATE,bytes([3,0,0,127])+bytes(63))
        with self.client() as c:
            c.upload(3,sample(kind=b'S'))
            with self.assertRaises(usb.LinkError):
                c.request(usb.EVALUATE,bytes([3,0,0])+bytes(64))
            with self.assertRaises(usb.LinkError):
                c.request(usb.EVALUATE,bytes([3,1,0,127])+bytes(63))

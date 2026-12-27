import json
import io
import tempfile
import zlib
from pathlib import Path
import random
import sys
import types
import unittest
from unittest.mock import patch
from types import SimpleNamespace
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
import doctor
from benchmark import health
from benchmark.device_report import boot

CURRENT="""I (1) mock: DataX pass
I (2) mock: EMG pass, 3 segments, mean 44 us, max 65 us, state 416 B
I (3) mock: G5P1 24 labels, synthetic 96: base 77 personal 84 fixed 7 harmed 0 rejected 6
I (4) mock: Live shift 4/8, fixed 9 aligned 70 live 80 of 96, duration 1450/1000
I (5) mock: Continuous pass, total 1456 us, history 9140 B
I (6) mock: G5M Recovered B, generation 1
I (7) mock: CNN INT8 pass, inference 130 us, weights 2619 B, hidden 384 B
I (8) mock: TCN INT8 pass, inference 99 us, weights 1779 B, hidden 256 B
"""


class Doctor(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.lines=doctor.native(['demo']).splitlines()

    def setUp(self):
        self.checks={}
        self.add=lambda name,state,detail:self.checks.update({name:(state,detail)})

    def test_boot_versions(self):
        result=boot(io.StringIO(CURRENT))
        self.assertTrue(result['passed'])
        self.assertEqual(result['checks']['storage']['status'],'Recovered B')
        self.assertFalse(boot(io.StringIO(CURRENT.replace('Recovered B','Storage error')))['passed'])
        self.assertFalse(boot(io.StringIO(CURRENT.replace(CURRENT.splitlines()[3],
            'W (4) mock: Live calibration unavailable for these synthetic prompts')))['passed'])
        for malformed in [CURRENT+CURRENT,CURRENT.replace('fixed 7','fixed 9'),CURRENT.replace('G5M','G5X')]:
            with self.assertRaises(ValueError):
                boot(io.StringIO(malformed))

    def test_real_formatter(self):
        raw=['ignored PIN 123456']+['\x1b[32mI (100) health: '+s+'\x1b[0m' for s in self.lines]
        rows=doctor.inspect_lines(raw,self.add)
        self.assertEqual(len(rows),3)
        self.assertNotIn('123456',json.dumps(rows))
        self.assertEqual(self.checks['실물 밴드 데이터'][0],'wait')
        self.assertEqual(self.checks['휴대폰 HID'][0],'ok')
        self.assertEqual(self.checks['합성 자가 검사'][0],'ok')

    def test_failure_states(self):
        line=self.lines[-1]
        for before,after,key in [('emg=78','emg=7813','합성 처리 시간'),('checks=127','checks=126','합성 자가 검사'),
                                 ('band=10','band=11','밴드 채널'),('armed=0','armed=1','입력 안전'),
                                 ('io=0','io=1','합성 모델 저장소')]:
            doctor.inspect_lines([line.replace(before,after)],self.add)
            self.assertEqual(self.checks[key][0],'fail')
        for bad in [line+' pin=123456',line.replace('secure=1','secure=0'),line.replace('band=10','band=99'),
                    line[:-5],line.replace('G5D1','G5D2')]:
            with self.assertRaises(ValueError):
                health.parse(bad)
        with self.assertRaises(ValueError):
            doctor.inspect_lines(self.lines+self.lines,self.add)
        rows=[health.parse(line),health.parse(line)]
        rows[0]['ms']=2**32-500
        health.board(rows,self.add)
        for row in rows:
            row.update(diag=0,checks=0,labels=0,cnn=0,tcn=0,emg=0,slot=-1,host=0,secure=0,hid=0,band=0)
        health.board(rows,self.add)
        self.assertEqual(self.checks['휴대폰 HID'][0],'wait')
        self.assertEqual(self.checks['합성 자가 검사'][0],'wait')

    def test_usb_selection_and_partial_reads(self):
        parts=iter([b'noise\n',self.lines[0][:12].encode(),self.lines[0][12:].encode()+b'\n'])
        class Fake:
            def __init__(self,**kwargs):
                self.port=kwargs['port']
            def __enter__(self):
                assert not self.dtr and not self.rts and self.port=='fake'
                return self
            def __exit__(self,*args):
                pass
            def read_until(self,*args,**kwargs):
                return next(parts)
        args=SimpleNamespace(port=None,seconds=3)
        with patch.dict(sys.modules,serial=types.SimpleNamespace(Serial=Fake)):
            with patch.object(doctor,'ports',return_value=['fake','other']):
                with self.assertRaises(doctor.PortChoiceError):
                    list(doctor.capture(args))
                args.port='fake'
                with patch.object(doctor.time,'monotonic',side_effect=[0,0,1,2,2.5,4]):
                    rows=doctor.inspect_lines(doctor.capture(args),self.add,live=True)
                self.assertEqual(rows[0]['ms'],2000)

    def test_channels(self):
        packets=list(doctor.session.synth('ㄱ',random.Random(42),0))
        for _,_,values in packets:
            values[0::8]=[99]*16
        packets[0][2][1]=65535
        record=dict(source='mock',session='example',packets=packets)
        doctor.channels([record],self.add)
        self.assertEqual(self.checks['채널 1'][0],'fail')
        self.assertEqual(self.checks['채널 2'][0],'warn')
        self.assertEqual(self.checks['채널 3'][0],'ok')
        with self.assertRaises(ValueError):
            doctor.channels([record,dict(record,source='recorded')],self.add)


    def test_profile_binding_and_source(self):
        with tempfile.TemporaryDirectory(dir=doctor.ROOT/'.build') as tmp:
            model=Path(tmp)/'model.g5s'
            profile=Path(tmp)/'profile.g5p'
            raw=b'G5S1'+bytes([1,1,0,2,0,1])+bytes([1])*(192+128+24)
            model.write_bytes(raw)
            ids=doctor.habits.digest(raw)+doctor.habits.identity('demo')
            active=bytes([100,0])+bytes([2])*64
            blob=b'G5P1'+bytes([1,0,0,0])+bytes.fromhex(ids)+active*2+bytes(22*66)
            profile.write_bytes(blob+zlib.crc32(blob).to_bytes(4,'little'))
            args=SimpleNamespace(model=model,profile=profile,writer='demo')
            doctor.model_check(args,'mock',self.add)
            self.assertEqual(self.checks['개인화 프로필'][0],'ok')
            with self.assertRaises(ValueError):
                doctor.model_check(args,'recorded',self.add)
            args.writer='other'
            with self.assertRaises(doctor.subprocess.CalledProcessError):
                doctor.model_check(args,'mock',self.add)

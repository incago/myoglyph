import io
import sys
from pathlib import Path
import unittest

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from benchmark.device_report import boot,power

LOG="""Ignored unrelated info
I (101) mock: DataX pass
I (102) mock: EMG pass, 3 segments, mean 32 us, max 48 us, state 408 B
I (103) mock: Continuous pass, total 12345 us, history 7000 B
I (104) mock: CNN INT8 pass, inference 100 us, weights 2619 B, hidden 384 B
I (105) mock: TCN INT8 pass, inference 99 us, weights 1779 B, hidden 256 B
"""


class DeviceReport(unittest.TestCase):
    def test_boot(self):
        result=boot(io.StringIO(LOG))
        self.assertTrue(result['passed'] and result['emg_within_packet_interval'])
        self.assertNotIn('unrelated',str(result))
        self.assertFalse(boot(io.StringIO(LOG.replace('TCN INT8 pass','TCN INT8 fail')))['passed'])
        self.assertFalse(boot(io.StringIO(LOG.replace('48 us','8000 us')))['emg_within_packet_interval'])
        for invalid in [LOG+LOG,LOG[:80],LOG.replace('3 segments','X segments')]:
            with self.assertRaises(ValueError):
                boot(io.StringIO(invalid))

    def test_trace(self):
        data='ms,mA,mV\n0,10,4000\n500,30,4000\n1500,10,4000\n'
        result=power(io.StringIO(data))
        self.assertEqual(result['mean_mA'],20)
        self.assertEqual(result['seconds'],1.5)
        self.assertAlmostEqual(result['used_mWh'],80*1.5/3600)
        for wrong in ['2000,10','500,10','1500,-5','1500,NaN']:
            with self.assertRaises(ValueError):
                power(io.StringIO(data.replace('1500,10',wrong)))

import contextlib
import importlib.util
import io
import sys
from pathlib import Path
import unittest
from types import SimpleNamespace

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'/'emg_recorder'))

@unittest.skipUnless(importlib.util.find_spec("meta_neural_py"),"optional macOS sensor adapter")
class MockSensor(unittest.IsolatedAsyncioTestCase):
    async def test_verified_stream(self):
        from live import capture, EMGBatch
        from meta_neural_py import EMGConfiguration, ClockDomain
        from session import features
        async def events():
            for i in range(320):
                yield EMGBatch(source_clock=ClockDomain.EMG,received_at=i/128,sequence=i,
                    timestamp=round(i*1e6/128),values=tuple((i+j,)*8 for j in range(16)),payload=b'')
        @contextlib.asynccontextmanager
        async def subscribe(streams):
            self.assertTrue(streams.emg and not streams.gestures)
            yield events()
        band=SimpleNamespace(band_verified=True,subscribe=subscribe,
            emg_configuration=EMGConfiguration(2048,8,16,16,0))
        saved=[]
        with contextlib.redirect_stdout(io.StringIO()):
            await capture(band,"ㅎ",lambda label,rows:saved.append((label,features(rows))))
        self.assertEqual(saved[0][0],"ㅎ")
        self.assertEqual(len(saved[0][1]),64)
        prompts=[]
        def guide(label,stage):
            prompts.append((label,stage))
        def accept(label,rows):
            prompts.append((label,rows[0][0],rows[-1][0]))
        with contextlib.redirect_stdout(io.StringIO()) as output:
            await capture(band,"ㅎ",accept,guide)
        self.assertEqual(output.getvalue(),"")
        self.assertEqual(prompts,[("ㅎ","prepare"),("ㅎ","write"),("ㅎ",256,319)])
        prompts.clear()
        band.band_verified=False
        with self.assertRaises(ValueError): await capture(band,"ㅎ",accept,guide)
        self.assertEqual(prompts,[])

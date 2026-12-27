import contextlib
import importlib.util
from pathlib import Path
import random
import sys
import tempfile
import unittest
from types import SimpleNamespace
from unittest.mock import patch

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from manager import worker as app


class Manager(unittest.TestCase):
    def test_scan_and_capture(self):
        rows=app.doctor.native(['demo']).splitlines()
        with patch.object(app.doctor,'ports',return_value=['/dev/cu.test','/dev/other']), \
             patch.object(app.doctor,'capture',return_value=iter(['private text',*rows])), \
             patch.object(app,'emit') as send:
            app.run(dict(action='scan',virtual=False))
            send.assert_called_once_with(ports=['/dev/cu.test'])
            app.run(dict(action='usb',virtual=False,port='/dev/cu.test'))
            self.assertEqual(send.call_count,4)
            self.assertEqual(send.call_args.kwargs['readings']['ms'],6000)
            self.assertNotIn('private text',str(send.call_args_list))

    def test_test_mode_isolated(self):
        with patch.object(app.subprocess,'run') as execute:
            for action in ('scan','usb','bank','flash','build','live','replay'):
                with self.assertRaises(app.Problem):
                    app.run(dict(action=action),smoke=True)
            execute.assert_not_called()

    def test_firmware_choices(self):
        with patch.object(app.package,'inspect',return_value={k:b'x' for k in app.package.FLASH.values()}) as inspect:
            for name,folder in [('base','firmware/build'),('ko','.build/ko'),('diagnostic','.build/diagnostic')]:
                app.image(app.edition(dict(edition=name)))
                inspect.assert_called_with(app.ROOT/folder,name=='diagnostic',name=='ko')
        for req in [{},dict(edition='../ko'),dict(edition='')]:
            with self.assertRaises(app.Problem):
                app.edition(req)

    def test_install_guards(self):
        req=dict(port='/dev/cu.test',edition='base',confirmed=True,virtual=False,digest='before')
        with patch.object(app.doctor,'ports',return_value=['/dev/cu.test']), \
             patch.object(app,'image',return_value=({},'after')), \
             patch.object(app.subprocess,'run') as execute:
            for changes in [dict(virtual=True),dict(confirmed=False),dict(port='/dev/cu.old'),{}]:
                with self.assertRaises(app.Problem):
                    app.flash(dict(req,**changes))
            execute.assert_not_called()

    def test_replay(self):
        with tempfile.TemporaryDirectory() as tmp, patch.object(app,'emit') as send, patch.object(app.time,'sleep'):
            path=Path(tmp)/'test.jsonl'
            with app.session.writer(path,'example','mock') as save:
                save('ㄱ',list(app.session.synth('ㄱ',random.Random(42),0)))
            app.run(dict(action='replay',file=str(path)))
            wave=send.call_args.kwargs['wave']
            self.assertEqual([len(row) for row in wave],[128]*8)
            self.assertEqual(send.call_args.kwargs['origin'],'합성 파일')


@unittest.skipUnless(importlib.util.find_spec("meta_neural_py"),"optional sensor adapter")
class ManagerSensor(unittest.IsolatedAsyncioTestCase):
    async def test_stop_on_gap_or_loss_of_trust(self):
        from meta_neural_py import EMGConfiguration, ClockDomain, EMGBatch
        for problem in ('ok','unverified','lost','gap'):
            sent=[]
            async def packets():
                for i in range(128):
                    if i==64 and problem=='lost':
                        band.band_verified=False
                    yield EMGBatch(source_clock=ClockDomain.EMG,received_at=i/128,
                                   sequence=i+int(i>=64 and problem=='gap'),timestamp=round(i*1e6/128),
                                   values=tuple((i+j,)*8 for j in range(16)),payload=b'')
            @contextlib.asynccontextmanager
            async def subscribe(streams):
                self.assertTrue(streams.emg and not streams.gestures)
                yield packets()
            band=SimpleNamespace(band_verified=problem!='unverified',subscribe=subscribe,
                                 emg_configuration=EMGConfiguration(2048,8,16,16,0))
            async def run():
                await app.stream(band,lambda **data:sent.append(data),windows=2)
            if problem=='ok':
                await run()
                self.assertEqual(len(sent),2)
            else:
                with self.assertRaises(app.Problem):
                    await run()
                self.assertEqual(len(sent),0 if problem=='unverified' else 1)

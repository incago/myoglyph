"""Build gates use mock metadata and no real firmware or user storage."""
import json
from pathlib import Path
import struct
import sys
import tempfile
import unittest

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from ci.package import inspect,FLASH


class Bundle(unittest.TestCase):
    def setUp(self):
        temp=tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.folder=Path(temp.name)
        config=dict(flash_files=FLASH,extra_esptool_args={'chip':'esp32s3'},flash_settings={'flash_size':'8MB'})
        (self.folder/'flasher_args.json').write_text(json.dumps(config))
        (self.folder/'CMakeCache.txt').write_text('GLASS5IDE_MOCK_CNN:BOOL=OFF\nMYOGLYPH_KO:BOOL=OFF')
        for name in FLASH.values():
            path=self.folder/name
            path.parent.mkdir(exist_ok=True)
            path.write_bytes(b'\xe9'+bytes(512))
        self.app=self.folder/FLASH['0x10000']
        self.app.write_bytes(self.app.read_bytes()+b'No language data bundled')
        self.table=self.folder/FLASH['0x8000']
        self.table.write_bytes(struct.pack('<HBBII20x',0x50aa,0,0,0x10000,0x177000))

    def test_allowlist(self):
        (self.folder/'personal.jsonl').write_bytes(b'private')
        self.assertEqual(set(inspect(self.folder,False)),set(FLASH.values())|{'flasher_args.json'})
        with self.assertRaises(ValueError):
            inspect(self.folder,True)
        self.app.write_bytes(b'\xe9MOCK CNN+TCN OK')
        with self.assertRaises(ValueError):
            inspect(self.folder,False)

    def test_language_isolation(self):
        with self.assertRaisesRegex(ValueError,'configuration'):
            inspect(self.folder,False,True)
        original=self.app.read_bytes()
        for marker in [b'rsefaqtdwczxvg','ㄱㄴㄷㄹ'.encode('utf-32le'),'전통 시잔'.encode('utf-32le')]:
            self.app.write_bytes(original+marker)
            with self.assertRaisesRegex(ValueError,'asset'):
                inspect(self.folder,False)

    def test_budget(self):
        self.app.write_bytes(b'\xe9'+bytes(0x170000))
        with self.assertRaisesRegex(ValueError,'headroom'):
            inspect(self.folder,False)
        self.table.write_bytes(bytes(32))
        with self.assertRaisesRegex(ValueError,'partition'):
            inspect(self.folder,False)

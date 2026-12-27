"""Check report lengths against actual HID short items in the firmware."""
import collections
from pathlib import Path
import re
import unittest

class Descriptor(unittest.TestCase):
    def test_report_bits(self):
        radio=(Path(__file__).parents[1]/"firmware/components/bluetooth_hid/radio.c").read_text()
        body=re.search(r"uint8_t map\[\] = \{([^}]+)",radio).group(1)
        data=bytes(int(x,0) for x in body.strip().split(',') if x.strip())
        size=count=report=depth=0
        bits=collections.Counter()
        offset=0
        while offset<len(data):
            head=data[offset]
            length=(0,1,2,4)[head&3]
            tag=head&0xfc
            offset+=1
            value=int.from_bytes(data[offset:offset+length],"little")
            offset+=length
            if tag==0x74: size=value
            if tag==0x94: count=value
            if tag==0x84: report=value
            if tag==0xa0: depth+=1
            if tag==0xc0: depth-=1
            if tag in (0x80,0x90): bits[tag,report]+=size*count
            self.assertGreaterEqual(depth,0)
        self.assertEqual(offset,len(data))
        self.assertEqual(depth,0)
        self.assertEqual(dict(bits),{(128,1):64,(128,2):32,(128,3):16,(144,1):8})

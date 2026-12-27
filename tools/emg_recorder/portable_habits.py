"""Compact, inference-only G5P1. Integers are little endian."""
import struct
import zlib
from . import habits


def encode(profile):
    if profile['source'] not in ('mock','recorded') or not profile['active']:
        raise ValueError('no active personal decision')
    blob=bytearray(b'G5P1'+bytes([int(profile['source']=='mock'),0,0,0]))
    blob+=bytes.fromhex(profile['model'])+bytes.fromhex(profile['writer'])
    for line in habits.parameters(profile).splitlines():
        blob+=struct.pack('<H64B',*map(int,line.split()))
    return blob+struct.pack('<I',zlib.crc32(blob))


def verify(data,model,writer):
    if (len(data)!=1660 or data[:8]!=b'G5P1\x01\0\0\0'
            or data[8:40]!=bytes.fromhex(habits.digest(habits.model_bytes(model)))
            or data[40:72]!=bytes.fromhex(habits.identity(writer))
            or zlib.crc32(data[:-4])!=int.from_bytes(data[-4:],'little')):
        raise ValueError('expected matching synthetic G5P1, model and writer')
    count=0
    for ms,*row in struct.iter_unpack('<H64B',data[72:-4]):
        if not ms and not any(row):
            continue
        if not 50<=ms<=1500 or not 0<max(row)<=127:
            raise ValueError('invalid G5P1 pattern')
        count+=1
    if count<2:
        raise ValueError('need at least two active patterns')

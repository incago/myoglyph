"""Inspect IDF flash layouts, then package a fixed allowlist. Never walk user data."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile
from zipfile import ZipFile, ZIP_DEFLATED

ROOT=Path(__file__).resolve().parents[2]
BUILD=ROOT/'.build'
FLASH={'0x0':'bootloader/bootloader.bin','0x8000':'partition_table/partition-table.bin',
       '0x10000':'myoglyph.bin'}


def require(ok,message):
    if not ok:
        raise ValueError(message)


def inspect(folder,diagnostic,korean=False):
    config=json.loads((folder/'flasher_args.json').read_text())
    require(config['flash_files']==FLASH and config['extra_esptool_args']['chip']=='esp32s3'
            and config['flash_settings']['flash_size']=='8MB','Unexpected StickS3 layout')
    cache=(folder/'CMakeCache.txt').read_text().splitlines()
    value='ON' if diagnostic else 'OFF'
    require(any(line.startswith('GLASS5IDE_MOCK_CNN:') and line.endswith('='+value)
                for line in cache),'Wrong build mode')
    if not diagnostic:
        option='ON' if korean else 'OFF'
        require('MYOGLYPH_KO:BOOL='+option in cache,'Wrong language configuration')
    files={name:(folder/name).read_bytes() for name in FLASH.values()}
    table=files[FLASH['0x8000']]
    require(len(table)<=4096 and len(table)%32==0,'Invalid partition table')
    partitions=[]
    for offset in range(0,len(table),32):
        magic,kind,subtype,start,size=struct.unpack_from('<HBBII',table,offset)
        if magic!=0x50aa:
            break
        if kind==0:
            partitions.append((subtype,start,size))
    require(partitions==[(0,0x10000,0x177000)],'Unexpected app partitions')
    app=files[FLASH['0x10000']]
    boot=files[FLASH['0x0']]
    require(boot[:1]==app[:1]==b'\xe9' and len(boot)<=0x8000,'Invalid boot or app image')
    capacity=partitions[0][2]
    require(len(app)*10<=capacity*9,'Less than 10% app headroom')
    require((b'MOCK CNN+TCN OK' in app)==diagnostic,'Diagnostic marker mismatch')
    if not diagnostic:
        for marker in (b'Set Korean 2-set first',b'rsefaqtdwczxvg',
                       'ㄱㄴㄷㄹ'.encode('utf-32le'),'전통 시잔'.encode('utf-32le'),
                       'ㅎㅏㄴㄱㅡㄹ'.encode('utf-32le')):
            require((marker in app)==korean,'Language asset mismatch')
        require((b'No language data bundled' in app)!=korean,'Unexpected writing screen')
    print(f'{folder.name} app {len(app)} B, {capacity-len(app)} B free')
    files['flasher_args.json']=json.dumps(config,sort_keys=True,indent=2).encode()
    return files


def main():
    parser=argparse.ArgumentParser()
    parser.add_argument('--check',action='store_true')
    parser.add_argument('--edition',choices=['base','ko'])
    args=parser.parse_args()
    files={}
    if args.edition:
        ko=args.edition=='ko'
        files=inspect(BUILD/'ko' if ko else ROOT/'firmware/build',False,ko)
        filename=f'myoglyph-{args.edition}.zip'
    else:
        # Existing CI bundle is for research only, never the default installer.
        for name,folder in [('standard',ROOT/'firmware/build'),('diagnostic',BUILD/'diagnostic')]:
            for path,data in inspect(folder,name=='diagnostic').items():
                files[name+'/'+path]=data
        filename='sticks3.zip'
        if not args.check:
            files['StickS3.html']=(BUILD/'StickS3.html').read_bytes()
    if args.check:
        return
    def git(*args):
        return subprocess.check_output(['git',*args],cwd=ROOT,text=True).strip()
    manifest=dict(product='MyoGlyph Firmware',edition=args.edition or 'research',commit=git('rev-parse','HEAD'),dirty=bool(git('status','--porcelain','--','.')),target='esp32s3',
                  sha256={path:hashlib.sha256(data).hexdigest() for path,data in files.items()})
    files['manifest.json']=json.dumps(manifest,indent=2,sort_keys=True).encode()
    with tempfile.TemporaryDirectory(dir=BUILD) as tmp:
        archive=Path(tmp)/filename
        with ZipFile(archive,'w',compression=ZIP_DEFLATED) as z:
            for path,data in files.items():
                z.writestr(path,data)
        with ZipFile(archive) as z:
            require(z.testzip() is None and set(z.namelist())==set(files),'Invalid archive')
        os.replace(archive,BUILD/archive.name)
    print('PASS ',BUILD/filename)


if __name__=='__main__':
    main()

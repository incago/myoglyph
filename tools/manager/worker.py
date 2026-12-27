"""Private stdin requests and allowlisted events for the Mac manager."""
import asyncio
import contextlib
import hashlib
import io
import json
import os
from pathlib import Path
import re
import signal
import subprocess
import sys
import tempfile
import time
from types import SimpleNamespace
from uuid import UUID

ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT/'tools'))
import doctor
from manager import usb_link
from benchmark import health
from ci import package
from emg_recorder import session


class Problem(Exception):
    pass


def emit(**data):
    print(json.dumps(data,ensure_ascii=False,allow_nan=False),flush=True)


def edition(req):
    name=req.get('edition')
    if name not in ('base','ko','diagnostic'):
        raise Problem('Select Base, Korean or Research firmware.')
    return name


def image(name):
    folder=ROOT/('firmware/build' if name=='base' else '.build/'+name)
    with contextlib.redirect_stdout(io.StringIO()):
        files=package.inspect(folder,name=='diagnostic',name=='ko')
    digest=hashlib.sha256()
    for name in package.FLASH.values():
        digest.update(hashlib.sha256(files[name]).digest())
    return files,digest.hexdigest()


def selected(port):
    if not port.startswith('/dev/cu.') or port not in doctor.ports():
        raise Problem('선택한 USB 장치를 찾을 수 없습니다. 케이블과 포트를 확인하세요.')
    return port


def flash(req):
    # Pin the exact files shown for confirmation, even if a build runs concurrently.
    if req.get('virtual',True) or req.get('confirmed') is not True:
        raise Problem('실제 장치와 설치 확인이 필요합니다.')
    port=selected(req['port'])
    files,digest=image(edition(req))
    if req.get('digest')!=digest:
        raise Problem('확인한 이미지가 바뀌었습니다. 다시 검사하세요.')
    with tempfile.TemporaryDirectory(dir=ROOT/'.build') as folder:
        args=[sys.executable,'-m','esptool','--chip','esp32s3','--port',port,
              '--baud','460800','write_flash','--flash_mode','dio','--flash_size','8MB','--flash_freq','80m']
        for offset,name in package.FLASH.items():
            path=Path(folder)/Path(name).name
            path.write_bytes(files[name])
            args.extend([offset,path])
        selected(port)
        subprocess.run(args,check=True,stdout=subprocess.DEVNULL,timeout=240)
    emit(message='설치 완료 · 재부팅 후 USB 상태를 확인하세요.')


def frame(packets):
    session.features(packets)
    samples=[v for _,_,row in packets for v in row]
    return [[max(samples[i+c:i+64:8],key=lambda x:abs(x-32768))
             for i in range(0,len(samples),64)] for c in range(8)]


async def stream(band,send,windows=60):
    from meta_neural_py import ClockDomain,EMGBatch,Streams
    if not band.band_verified:
        raise Problem('밴드 신뢰 확인 실패')
    async with band.subscribe(Streams(gestures=False,emg=True)) as events:
        pending=[]
        last=None
        for _ in range(windows*64):
            e=await asyncio.wait_for(anext(events),3)
            if (not band.band_verified or not band.emg_configuration or
                not band.emg_configuration.supported or not isinstance(e,EMGBatch) or e.source_clock!=ClockDomain.EMG or
                len(e.values)!=16 or any(len(row)!=8 for row in e.values)):
                raise Problem('신뢰 또는 8채널 신호 형식을 확인할 수 없어 중지했습니다.')
            if last and (e.sequence!=last[0]+1 or not 7000<=e.timestamp-last[1]<=8600):
                raise Problem('패킷 누락 또는 시각 불일치로 수신을 중지했습니다.')
            last=e.sequence,e.timestamp
            pending.append([*last,[x for row in e.values for x in row]])
            if len(pending)==64:
                send(wave=frame(pending),origin='밴드 직접 수신')
                pending=[]


async def live(device):
    from meta_neural_py import Band
    task=asyncio.current_task()
    asyncio.get_running_loop().add_signal_handler(signal.SIGTERM,task.cancel)
    async with Band(str(UUID(device))) as band:
        await stream(band,emit)


def run(req,smoke=False):
    action=req['action']
    if req.get('virtual',True) and action in ('usb','live','scan','flash'):
        raise Problem('가상 모드에서는 실제 연결을 사용할 수 없습니다.')
    if smoke and action not in ('demo','diagnose') and not (action=='link' and req.get('virtual') is True):
        raise Problem('시험 모드에서 허용되지 않는 작업입니다.')
    if action=='demo':
        for line in doctor.native(['demo']).splitlines():
            emit(readings=health.parse(line))
    elif action=='link':
        try:
            usb_link.run(req,smoke,selected,emit)
        except usb_link.LinkError as e:
            raise Problem(str(e)) from None
        except OSError:
            raise Problem('USB 연결과 파일을 확인하고 다시 조회하세요.') from None
    elif action=='scan':
        emit(ports=[p for p in doctor.ports() if p.startswith('/dev/cu.')])
    elif action=='usb':
        args=SimpleNamespace(port=selected(req['port']),seconds=30)
        last=None
        for line in doctor.capture(args):
            row=health.parse(line)
            if row:
                if last and not 0<(row['ms']-last['ms'])%2**32<2**31:
                    raise Problem('재부팅 또는 중복 상태가 감지되었습니다.')
                last=row
                emit(readings=row)
        if not last:
            raise Problem('G5D1 상태가 없습니다. 최신 펌웨어와 포트 점유를 확인하세요.')
    elif action=='diagnose':
        argv=['doctor','--demo'] if smoke or req['virtual'] else ['doctor','--port',selected(req['port'])]
        dest=ROOT/('.build/manager-test' if smoke else '.local/doctor')
        output=io.StringIO()
        old=sys.argv
        try:
            sys.argv=argv
            with contextlib.redirect_stdout(output):
                rc=doctor.main(dest)
        finally:
            sys.argv=old
        path=Path(output.getvalue().strip().splitlines()[-1])
        if path.parent.parent!=dest or not path.is_file():
            raise Problem('보고서를 만들 수 없습니다.')
        emit(message='진단 실패 항목을 확인하세요.' if rc else '진단 완료 · 보고서에서 미확인 항목도 확인하세요.',report=path.parent.name)
    elif action=='replay':
        origin=None
        for i,(record,_) in enumerate(session.read(req['file'])):
            if i>=60:
                break
            current=record['source'],record['session']
            if origin and current!=origin:
                raise Problem('서로 다른 세션이나 출처가 섞여 있습니다.')
            origin=current
            emit(wave=frame(record['packets']),origin='합성 파일' if origin[0]=='mock' else '실측 표기 파일')
            time.sleep(.5)
        if not origin:
            raise Problem('재생할 구간이 없습니다.')
    elif action=='live':
        try:
            asyncio.run(live(req['device']))
        except ImportError:
            raise Problem('선택 패키지 meta-neural-py가 필요합니다.') from None
        except (ValueError,TimeoutError):
            raise Problem('밴드 UUID와 수신 간격, 센서 표본을 확인하세요.') from None
    elif action=='profile':
        args=SimpleNamespace(model=Path(req['file']),profile=Path(req['profile']),writer=req['writer'])
        try:
            results=[]
            doctor.model_check(args,'mock' if req['source']=='mock' else 'recorded',
                               lambda name,state,detail: results.append(detail))
        except (ValueError,OSError,subprocess.CalledProcessError):
            raise Problem('파일, 별칭, 출처와 G5S·G5P 조합을 확인하세요.') from None
        emit(message=' / '.join(results))
    elif action=='bank':
        cmd=req['op']
        if cmd not in ('status','install','export'):
            raise Problem('모델 작업을 확인하세요.')
        argv=['./scripts/model-bank.sh',req['writer'],req['kind'],req['source'],cmd]
        if cmd!='status':
            argv.append(req['file'])
        result=subprocess.run(argv,capture_output=True,timeout=60)
        if result.returncode not in (0,5):
            raise Problem({2:'별칭은 영문, 숫자, 밑줄, 하이픈 1~48자로 입력하세요.',
                           4:'모델 형식 또는 출처가 맞지 않습니다.',6:'새 파일 이름을 지정하세요.'}.get(result.returncode,'모델 저장소를 확인하세요.'))
        match=re.fullmatch(r'active=(none|A|B) generation=(\d+) damaged=(\d+) bytes=(\d+)',result.stdout.decode().strip())
        if not match:
            raise Problem('모델 상태를 확인하지 못했습니다.')
        slot,generation,damaged,size=match.groups()
        emit(bank=[slot,generation,damaged,size],message='정상 모델 없음' if slot=='none' else '모델 검사 완료')
    elif action in ('build','inspect'):
        name=edition(req)
        if action=='build':
            cmd=['./scripts/diagnostic.sh'] if name=='diagnostic' else ['./scripts/firmware.sh',name]
            subprocess.run(cmd,stdout=subprocess.DEVNULL,check=True)
        files,digest=image(name)
        emit(digest=digest,size=len(files[package.FLASH['0x10000']]),message='이미지 검사 완료')
    elif action=='flash':
        flash(req)
    else:
        raise Problem('지원하지 않는 작업입니다.')


if __name__=='__main__':
    os.umask(0o077)
    os.chdir(ROOT)
    try:
        run(json.load(sys.stdin),'--smoke' in sys.argv)
    except Problem as e:
        emit(error=str(e))
    except (Exception,asyncio.CancelledError):
        emit(error='작업을 완료하지 못했습니다. 설치 환경, 연결 상태와 선택한 파일을 확인하세요.')

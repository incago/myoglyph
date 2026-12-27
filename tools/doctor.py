"""Read-only StickS3 checks. Reports never contain raw serial messages or ADC samples."""
import argparse
import html
import json
import math
import os
from pathlib import Path
import random
import subprocess
import sys
import tempfile
import time

from benchmark import health
from benchmark.device_report import boot
from emg_recorder import habits, session

ROOT = Path(__file__).resolve().parents[1]
LABEL = dict(ok='통과', fail='실패', warn='주의', wait='미확인')


class PortChoiceError(Exception):
    pass


def ports():
    from serial.tools import list_ports
    return sorted({p.device for p in list_ports.comports() if (p.vid,p.pid)==(0x303a,0x1001)})


def capture(args):
    import serial
    deadline = time.monotonic()+args.seconds
    while True:
        devices = ports()
        if args.port:
            devices = [p for p in devices if p==args.port]
        if len(devices)>1:
            raise PortChoiceError()
        if devices:
            break
        if time.monotonic()>=deadline:
            raise TimeoutError()
        time.sleep(.25)
    # Configure before opening. Do not send a command or toggle reset lines.
    stream = serial.Serial(port=None, baudrate=115200, timeout=.3, exclusive=True)
    stream.dtr = stream.rts = False
    stream.port = devices[0]
    start = time.monotonic()
    pending = bytearray()
    with stream:
        while time.monotonic()-start<args.seconds:
            chunk = stream.read_until(b'\n',size=1024)
            pending.extend(chunk)
            if len(pending)>4096:
                raise ValueError('line too long')
            if pending.endswith(b'\n'):
                yield pending.decode('utf8','replace')
                pending.clear()


def native(args=(),data=b''):
    build=ROOT/'.build'
    build.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=build) as tmp:
        exe=Path(tmp)/'doctor'
        subprocess.run([os.getenv('CXX','c++'),'-std=c++17','-Wall','-Wextra','-Werror',
                        '-I'+str(ROOT/'firmware/components'),ROOT/'tools/benchmark/doctor.cpp','-o',exe],
                       check=True,timeout=90,stderr=subprocess.DEVNULL)
        return subprocess.run([exe,*args],input=data,stdout=subprocess.PIPE,check=True,
                              timeout=10).stdout.decode('ascii')


def inspect_lines(lines,add,live=False):
    snapshots, messages = [], []
    for line in lines:
        if len(line)>4096:
            raise ValueError('line too long')
        if 'StickS3 display not detected' in line or 'Guru Meditation Error' in line or 'No buffer' in line:
            add('부팅','fail','화면 초기화 오류 또는 펌웨어 중단 감지')
        if 'mock: ' in line and not live:
            messages.append(line)
            if len(messages)>8:
                raise ValueError('multiple boots')
        row=health.parse(line)
        if row:
            snapshots.append(row)
            if len(snapshots)>10000:
                raise ValueError('too many snapshots')
    if snapshots:
        health.board(snapshots,add)
    if messages:
        summary=boot(messages)
        checks=summary['checks']
        good=summary['passed'] and summary['emg_within_packet_interval']
        add('합성 부팅 로그','ok' if good else 'fail',
            f"EMG 최대 {checks['emg']['max_us']} µs · CNN {checks['cnn']['inference_us']} µs · TCN {checks['tcn']['inference_us']} µs")
        for key,item in checks.items():
            if not item['passed']:
                add(key,'fail','부팅 검사 실패')
        if not snapshots:
            add('실시간 상태','wait','G5D1 상태 기록 없음 · 최신 이미지와 USB 연결 확인')
    if not snapshots and not messages:
        raise ValueError('missing data')
    return snapshots


def channels(records,add):
    low, high, clipped, sums, squares = [65535]*8,[0]*8,[0]*8,[0]*8,[0]*8
    first=None
    count=0
    for record in records:
        identity=record['source'],record['session']
        if first is None:
            first=identity
        if identity!=first:
            raise ValueError('mixed sessions')
        for _,_,values in record['packets']:
            for i,value in enumerate(values):
                j=i%8
                low[j]=min(low[j],value)
                high[j]=max(high[j],value)
                clipped[j]+=int(value in (0,65535))
                sums[j]+=value
                squares[j]+=value*value
            count+=16
    if not count:
        raise ValueError('no samples')
    source=first[0]
    add('EMG 파일','ok',f"{'합성' if source=='mock' else '실측 표기'} · {count//1024}개 구간 · 구간별 64패킷 연속성 확인")
    for i in range(8):
        spread=math.sqrt(max(0,squares[i]*count-sums[i]**2))/count
        stuck=high[i]==low[i]
        status='fail' if stuck else 'warn' if clipped[i] else 'ok'
        add(f'채널 {i+1}',status,f"범위 {low[i]}–{high[i]} · 표준편차 {spread:.1f} · ADC 양 끝값 {clipped[i]}회"+
            (' · 고정값, 접촉 및 수집 경로 확인' if stuck else ''))
    return source


def model_check(args,source,add):
    data=habits.model_bytes(args.model)
    if len(data)<8 or (source and data[5]!=int(source=='mock')):
        raise ValueError('source mismatch')
    content=len(data).to_bytes(2,'little')+data
    if args.profile:
        with args.profile.open('rb') as f:
            profile=f.read(1661)
        if len(profile)!=1660:
            raise ValueError('bad profile length')
        content+=bytes.fromhex(habits.digest(data)+habits.identity(args.writer))+profile
    labels,personal=map(int,native(data=content).split())
    add('로컬 모델','ok',f"{data[:4].decode('ascii')} · {'합성' if data[5] else '실측 표기'} · 자모 {labels}개")
    if personal:
        add('개인화 프로필','ok',f'G5P1 · 모델·사용자·출처·검사값 일치 · 자모 {personal}개')


def render(report):
    title='StickS3 연결 진단'
    rows=''.join(f'<tr><th>{html.escape(r["name"])}</th><td class="{r["state"]}">{LABEL[r["state"]]}</td><td>{html.escape(r["detail"])}</td></tr>'
                 for r in report['checks'])
    return f'''<!doctype html><html lang="ko"><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>{title}</title>
<style>body{{background:#f2f6f7;color:#203044;font:16px/1.6 system-ui;margin:5vw auto;max-width:900px;padding:0 12px}}
table{{background:white;border-collapse:collapse;width:100%}}th,td{{text-align:left;padding:12px;border-bottom:1px solid #dbe4e9}}
th{{width:22%}}td:nth-child(2){{white-space:nowrap;font-weight:bold}}.ok{{color:#00715f}}.fail{{color:#b02727}}
.warn{{color:#915000}}.wait{{color:#56677b}}@media(max-width:600px){{th,td{{padding:7px;font-size:13px}}}}</style>
<h1>{title}</h1><p>{report['source']} · {report['time']}</p>
<h2>{report['summary']}</h2><table>{rows}</table>
<p>합성 검사와 로컬 파일 분석은 실물 센서 수신이나 휴대폰 입력을 증명하지 않습니다.</p></html>'''


def main(report_root=None):
    parser=argparse.ArgumentParser(description=__doc__)
    mode=parser.add_mutually_exclusive_group(required=True)
    mode.add_argument('--list',action='store_true',help='USB 후보만 나열')
    mode.add_argument('--auto',action='store_true',help='USB 후보 한 대를 기다린 뒤 읽기')
    mode.add_argument('--port',help='목록의 USB 포트 선택')
    mode.add_argument('--log',type=Path,help='저장된 부팅 또는 상태 로그')
    mode.add_argument('--demo',action='store_true',help='장치 없는 합성 시연')
    parser.add_argument('--seconds',type=int,default=8,choices=range(3,121),metavar='3..120')
    parser.add_argument('--emg',type=Path,help='glass5ide.emg.1 JSONL')
    parser.add_argument('--model',type=Path)
    parser.add_argument('--profile',type=Path)
    parser.add_argument('--writer')
    args=parser.parse_args()
    if bool(args.profile)!=bool(args.writer) or (args.profile and not args.model):
        parser.error('--profile, --writer and --model must be supplied together')
    if args.demo and (args.emg or args.model):
        parser.error('demo uses generated data only')
    if args.list:
        try:
            print('\n'.join(ports()) or 'USB 후보 없음')
            return 0
        except (ImportError,OSError):
            print('ESP-IDF Python 환경과 USB 권한을 확인하세요.',file=sys.stderr)
            return 2
    checks=[]
    def add(name,state,detail):
        checks.append(dict(name=name,state=state,detail=detail))
    source='합성 시연 · 기기 없음' if args.demo else '저장 로그 · 출처 미검증' if args.log else 'USB 수신'
    rows=[]
    errors=(OSError,ValueError,TypeError,KeyError,IndexError,AttributeError,ImportError,subprocess.SubprocessError)
    try:
        if args.demo:
            rows=inspect_lines(native(['demo']).splitlines(),add)
        elif args.log:
            with args.log.open(encoding='utf8',errors='replace') as f:
                rows=inspect_lines(f,add)
        else:
            rows=inspect_lines(capture(args),add,live=True)
    except PortChoiceError:
        add('USB 선택','fail','후보가 여러 대입니다. --list로 확인한 뒤 --port로 한 대를 선택하세요.')
    except TimeoutError:
        add('USB 연결','fail','후보를 찾지 못했습니다. USB 데이터 케이블을 확인하고 --list를 실행하세요.')
    except ImportError:
        add('USB 환경','fail','ESP-IDF Python 환경의 pyserial 설치를 확인하세요.')
    except errors:
        add('상태 수집','fail','USB 후보 한 대와 포트 점유, 최신 펌웨어, 로그 형식 및 단일 부팅 여부를 확인하세요.')
    origin=None
    try:
        if args.demo:
            rng=random.Random(64)
            origin=channels((dict(source='mock',session='demo',packets=list(session.synth(c,rng,i)))
                             for i,c in enumerate(session.ALPHABET[:8])),add)
        elif args.emg:
            origin=channels((row for row,_ in session.read(args.emg)),add)
        else:
            add('8채널 검사','wait','--emg로 한 세션의 500 ms 구간 JSONL을 지정하세요.')
    except errors:
        add('EMG 파일','fail','형식, 출처 혼합, 패킷 누락 및 ADC 값을 확인하세요.')
    if args.model:
        try:
            model_check(args,origin,add)
        except errors:
            add('모델 호환성','fail','모델 형식, 파일 출처, G5S와 G5P의 사용자 및 모델 일치 여부를 확인하세요.')
    counts={k:sum(item['state']==k for item in checks) for k in LABEL}
    summary=' · '.join(f'{v} {counts[k]}' for k,v in LABEL.items())
    report=dict(source=source,time=time.strftime('%Y-%m-%d %H:%M:%S %z'),summary=summary,checks=checks,snapshots=rows)
    folder=report_root or ROOT/'.local/doctor'
    folder.mkdir(parents=True,exist_ok=True)
    run=Path(tempfile.mkdtemp(dir=folder,prefix=time.strftime('%Y%m%d-%H%M%S-')))
    (run/'report.json').write_text(json.dumps(report,ensure_ascii=False,indent=2),encoding='utf8')
    (run/'report.html').write_text(render(report),encoding='utf8')
    print(source,summary)
    for row in checks:
        if row['state']!='ok':
            print(LABEL[row['state']],row['name'],row['detail'])
    print(run/'report.html')
    return int(bool(counts['fail']))


if __name__=='__main__':
    raise SystemExit(main())

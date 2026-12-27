"""Local worker for the Mac app. One request on stdin, JSON events on stdout."""
import asyncio
from contextlib import contextmanager
import json
import math
import os
from pathlib import Path
import random
import re
import secrets
import signal
import subprocess
import sys
import tempfile
import time
from types import SimpleNamespace
from uuid import UUID

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
from emg_recorder.session import ALPHABET, read, synth, writer
from model_training.train import train


class Problem(Exception):
    """A message that is safe to display without file contents or identifiers."""


def emit(**event):
    print(json.dumps(event, ensure_ascii=False, allow_nan=False), flush=True)


def validate(ok, message):
    if not ok:
        raise Problem(message)


def title(value):
    validate(isinstance(value, str) and 0 < len(value.strip()) <= 48
             and value.isprintable(), "이름은 1~48자로 입력하세요.")
    return value.strip()


def child(folder, ident):
    validate(re.fullmatch('[a-f0-9]{32}', ident) and (folder / ident).is_dir()
             and not (folder / ident).is_symlink(), "항목을 찾을 수 없습니다.")
    return folder / ident


def metadata(folder):
    return json.loads((folder / "info.json").read_text(encoding="utf-8"))


def items(folder):
    return sorted((metadata(path) for path in folder.glob('*') if path.is_dir()
                   and not path.is_symlink() and re.fullmatch('[a-f0-9]{32}', path.name)),
                  key=lambda item: item['created'], reverse=True)


@contextmanager
def publish(parent, info):
    """Only make complete, validated jobs visible. Never overwrite past runs."""
    parent.mkdir(mode=0o700, parents=True, exist_ok=True)
    info.update(id=secrets.token_hex(16), created=time.time())
    with tempfile.TemporaryDirectory(dir=parent, prefix='.pending-') as tmp:
        folder=Path(tmp)
        yield folder
        (folder/'info.json').write_text(json.dumps(info, ensure_ascii=False), encoding='utf-8')
        folder.rename(parent / info['id'])


def profile(root, name):
    name=title(name)
    validate(all(p['name']!=name for p in items(root)), "같은 이름의 프로필이 있습니다.")
    info=dict(name=name)
    with publish(root,info):
        pass
    return info['id']


def wave(packets):
    # Min/max envelopes retain narrow transients. Raw values stay in the session.
    rows=[p[2] for p in packets]
    return [[v for row in rows for k in (0,64) for v in
             (min(row[k+c:k+64:8]),max(row[k+c:k+64:8]))] for c in range(8)]


def preview():
    # Illustrative eight-channel waveform, never stored as a labelled example.
    rng=random.Random(7)
    packets=[]
    for n in range(64):
        row=[]
        for t in range(n*16,n*16+16):
            for c in range(8):
                d=(t-160-80*c)/110
                scale=11+165*math.exp(-d*d)+48*math.exp(-((d-2)**2))
                row.append(32768+int(rng.uniform(-scale,scale)))
        packets.append((n,n*7812,row))
    return wave(packets)


def summary(info, samples):
    validate(samples, "저장할 온전한 신호 구간이 없습니다.")
    info.update(labels=''.join(samples), count=len(samples))


async def live(device, labels, append, guide):
    try:
        from emg_recorder.live import Band, capture
    except ImportError:
        raise Problem("실측 수집에는 선택 패키지 meta-neural-py가 필요합니다.") from None
    try:
        async with Band(str(UUID(device))) as band:
            await capture(band,labels,append,guide)
    except Exception:
        raise Problem("밴드 수집을 중단했습니다. 기존 등록과 신뢰 확인, Bluetooth 권한 및 신호 형식을 확인하세요.") from None


def collect(home, req, notify, pace=True):
    labels=req['labels']
    repeat=req['repeat']
    source=req['source']
    validate(labels and len(set(labels))==len(labels) and set(labels)<=set(ALPHABET)
             and type(repeat) is int and 1<=repeat<=20 and source in ('mock','recorded'),
             "자모와 반복 횟수를 확인하세요.")
    info=dict(name=title(req['name']),source=source)
    order=labels*repeat
    samples=[]
    with publish(home/'sessions',info) as folder:
        with writer(folder/'samples.jsonl',info['id'],source) as save:
            def guide(ch,stage):
                notify(stage=stage,label=ch,done=len(samples),total=len(order))
            def accept(ch,packets):
                save(ch,packets)
                samples.append(ch)
                notify(stage='saved',label=ch,done=len(samples),total=len(order),wave=wave(packets))
            if source=='mock':
                rng=random.Random(secrets.randbits(64))
                for i,ch in enumerate(order):
                    guide(ch,'prepare')
                    if pace: time.sleep(.12 if req.get("fast",True) else 2)
                    guide(ch,'write')
                    if pace: time.sleep(.13 if req.get("fast",True) else .5)
                    accept(ch,list(synth(ch,rng,i)))
            else:
                asyncio.run(live(req['device'],order,accept,guide))
        summary(info,samples)
    return info


def import_session(home, req):
    path=Path(req['path'])
    validate(path.is_file() and path.stat().st_size<=64*1024*1024, "64 MB 이하의 JSONL을 선택하세요.")
    info=dict(name=title(req['name']))
    samples=[]
    try:
        rows=read(path)
        first,_=next(rows)
        origin=first['session']
        validate(isinstance(origin,str) and len(origin)<=128, "세션 이름을 확인하세요.")
        info['source']=first['source']
        with publish(home/'sessions',info) as folder:
            # Preserve the original session ID for the trainer's split guard.
            with writer(folder/'samples.jsonl',origin,info['source']) as save:
                def add(row):
                    validate(row['session']==origin and row['source']==info['source'],
                             "파일 하나에는 같은 출처의 세션 하나만 넣으세요.")
                    validate(len(samples)<1000,"한 파일에 최대 1,000구간을 허용합니다.")
                    save(row['label'],row['packets'],saved_ns=row.get('saved_ns'))
                    samples.append(row['label'])
                add(first)
                for row,_ in rows:
                    add(row)
            summary(info,samples)
    except (StopIteration,ValueError,TypeError,KeyError,IndexError,AttributeError):
        raise Problem("glass5ide.emg.1 형식, 자모, 패킷 연속성과 ADC 값을 확인하세요.") from None
    return info


def fit(home,req,notify):
    left,right=req['train'],req['test']
    validation=req.get('calibrate',[])
    selection=left+right+validation
    epochs=req['epochs']
    validate(type(epochs) is int and 1<=epochs<=300, "학습 횟수는 1~300입니다.")
    validate(left and right and len(set(selection))==len(selection),
             "학습과 평가용 세션을 겹치지 않게 선택하세요.")
    folders=[child(home/'sessions',i) for i in selection]
    sessions=[metadata(d) for d in folders]
    validate(len({s['source'] for s in sessions})==1, "합성과 실측 데이터를 함께 학습할 수 없습니다.")
    validate(sum(s['count'] for s in sessions)<=4000, "한 번에 최대 4,000구간까지 학습할 수 있습니다.")
    files=[d/'samples.jsonl' for d in folders]
    info=dict(name=title(req['name']),training=left,testing=right,validation=validation,source=sessions[0]['source'])
    arch=req.get('arch','cnn')
    validate(arch in ('cnn','tcn'),"모델 종류를 확인하세요.")
    if 'pair' in req:
        info['pair']=req['pair']
    with publish(home/'models',info) as folder:
        out=folder/'artifacts'
        args=SimpleNamespace(train=files[:len(left)],test=files[len(left):len(left)+len(right)],
                             calibrate=files[len(left)+len(right):],epochs=epochs,out=out,
                             arch=arch,augment=req.get('augment',False),min_gap=req.get('min_gap',0))
        def progress(epoch,loss):
            notify(stage='epoch',arch=arch,done=epoch,total=epochs,loss=loss)
        try:
            report=train(args,progress)
        except ImportError:
            raise Problem("학습에는 .venv의 PyTorch와 NumPy가 필요합니다.") from None
        except ValueError as e:
            messages={'session overlap':'원본 세션이 양쪽에 중복됩니다.',
                      'duplicate raw window across splits':'학습과 평가에 동일한 파형이 있습니다.',
                      'both splits need the same two or more labels':'양쪽에 동일한 자모가 2개 이상 필요합니다.'}
            raise Problem(messages.get(str(e),'데이터와 모델 가중치를 확인하세요.')) from None
        notify(stage='verify',arch=arch)
        # Only compile the local export generated above. Imports are data only.
        binary=folder/'check'
        run=dict(check=True,timeout=120,stderr=subprocess.DEVNULL,stdout=subprocess.PIPE)
        try:
            subprocess.run(['/usr/bin/c++','-O2','-std=c++17','-I',ROOT/'firmware/components',
                            '-I',out,ROOT/'tools/benchmark/replay.cpp','-o',binary],**run)
            with (out/'vectors.txt').open('rb') as vectors:
                verified=subprocess.run([binary,out/'model.g5m'],stdin=vectors,**run)
            validate(f": {report['eval_windows']} matching windows," in verified.stdout.decode(),
                     "C++ 검증 구간 수가 일치하지 않습니다.")
            timing=re.search(rb'host median ns ([0-9]+)',verified.stdout)
            if timing:
                report['host_ns']=int(timing[1])
            binary.unlink()
        except (subprocess.SubprocessError,OSError):
            raise Problem("C++ 검증에 실패했습니다. Xcode Command Line Tools와 평가 데이터를 확인하세요.") from None
        info['report']={k:v for k,v in report.items() if k not in ('train_sessions','test_sessions','calibration_sessions')}
    return info


def learn_habits(home,req,notify):
    from emg_recorder.habits import identity
    style=req.get('style')
    validate(style in ('regular','fast','slow','files'),"필기 유형을 선택하세요.")
    previous=req.get('previous')
    prior=None
    generation=0
    if previous:
        folder=child(home/'habits',previous)
        record=metadata(folder)
        validate(record['style']==style,"같은 유형의 기록을 선택하세요.")
        generation=record['report']['version']
        prior=folder/'profile.g5h'
    feedback=req.get('feedback')
    if feedback is not None:
        validate(prior and req.get('confirmed') is True and record['report']['source']=='mock'
                 and record['report']['selected']!='base',"개인화가 적용된 합성 기록과 확인한 수정 파일이 필요합니다.")
        feedback=Path(feedback)
        validate(feedback.is_file() and feedback.suffix=='.jsonl' and 0<feedback.stat().st_size<=1024**2,
                 "1 MiB 이내의 자모 수정 JSONL 파일을 선택하세요.")
    if style=='files':
        validate(req.get('confirmed') is True,"사용자와 세 세션의 정답을 확인하세요.")
        writer=req.get('writer','')
        try:
            identity(writer)
        except ValueError:
            raise Problem("수집 때 사용한 영문·숫자·밑줄·붙임표 별칭을 입력하세요.") from None
        model=Path(req['model'])
        paths=[feedback or Path(req['train']),Path(req['validate']),Path(req['test'])]
        validate(model.suffix=='.g5s' and model.is_file(),"연속 필기용 G5S 모델을 선택하세요.")
        validate(all(p.is_file() and p.suffix=='.jsonl' and p.stat().st_size<=16*1024**2 for p in paths)
                 and len(set(p.resolve() for p in paths))==3,"서로 다른 JSONL 세션 세 개를 선택하세요. 파일당 최대 16 MiB입니다.")
    else:
        model=ROOT/'.build/fixture/model.g5s'
        writer='demo-'+style
    validate(model.is_file() and (ROOT/'.build/strokes').is_file(),
             "esp32 폴더에서 ./scripts/stroke-model.sh를 먼저 실행하세요.")

    def lab(*args):
        result=subprocess.run([sys.executable,'-E','-s',ROOT/'tools/lab.py',*args],
                              capture_output=True,text=True)
        if result.returncode:
            message=result.stderr.strip()
            if 'validation regressed' in message:
                raise Problem("검증 성능이 떨어져 새 기록을 저장하지 않았습니다.")
            if 'feedback' in message:
                raise Problem("수정 파일과 선택한 프로필이 맞지 않거나 기존 판정을 재현할 수 없습니다.")
            if 'overlap' in message or 'duplicate' in message:
                raise Problem("중복 세션이나 중복 표본이 있습니다. 새 세션으로 시도하세요.")
            raise Problem("모델, 사용자 별칭, 출처와 세션별 자모 구성을 확인하세요.")
        return result.stdout

    info=dict(style=style,previous=previous)
    with publish(home/'habits',info) as out, tempfile.TemporaryDirectory(dir=out) as tmp:
        if style!='files':
            seed={'regular':86000,'fast':86100,'slow':86200}[style]+generation*3
            paths=[]
            for i,n in enumerate((5,5,20)):
                if feedback and i==0:
                    paths.append(feedback)
                    continue
                notify(stage='generating',done=i,total=3)
                path=Path(tmp)/f'{i}.jsonl'
                lab('strokes',path,'--mock','--session',style+str(seed+i),'--writer',writer,
                    '--style',style,'--seed',str(seed+i),'--labels',ALPHABET*n)
                paths.append(path)
        notify(stage='validating')
        output=out/'profile.g5h'
        info['report']=json.loads(lab('habits',output,'--confirmed','--model',model,'--writer',writer,
            '--feedback' if feedback else '--train',paths[0],'--validate',paths[1],'--test',paths[2],*(['--previous',prior] if prior else [])))
        from emg_recorder.portable_habits import encode
        profile_data=json.loads(output.read_text())
        if profile_data['active']:
            (out/'profile.g5p').write_bytes(encode(profile_data))
        patterns=profile_data['patterns']
        info['durations']={k:round(v['ms']/v['n']) for k,v in patterns.items()}
    return info


def request(root,req,notify):
    action=req['action']
    if action=='create':
        pid=profile(root,req['name'])
    elif not items(root):
        validate(action=='library','먼저 프로필을 만들어 주세요.')
        pid=profile(root,'기본 사용자')
    else:
        pid=req.get('profile') or items(root)[0]['id']
    home=child(root,pid)
    selected=None
    demo=[]
    if action=='sample':
        session=child(home/'sessions',req['id'])
        index=req['index']
        with (session/'samples.jsonl').open() as f:
            for i,line in enumerate(f):
                if i==index:
                    row=json.loads(line)
                    return dict(stage='sample',wave=wave(row['packets']),label=row['label'],
                                saved=row['saved_ns']/1e9)
        raise Problem("구간을 찾을 수 없습니다.")
    if action=='collect':
        selected=collect(home,req,notify)
    elif action in ('demo','challenge'):
        plan=[('예제 · 학습',3,ALPHABET),('예제 · 평가',1,ALPHABET)]
        if action=='challenge':
            known='ㅎㅏㄴㄱㅡㄹ'
            plan=[('등록 자모 학습',12,known),('미등록 평가',8,known+'ㅁㅅㅊㅕㅗㅠ'),
                  ('거부 기준 보정',8,known+'ㅂㅈㅍㅑㅜㅣ')]
        for name,n,labels in plan:
            selected=collect(home,dict(name=name,source='mock',labels=labels,repeat=n),
                             lambda **event: None,pace=False)
            demo.append(selected['id'])
    elif action=='import':
        selected=import_session(home,req)
    elif action=='habits':
        selected=learn_habits(home,req,notify)
    elif action=='train':
        if req.get('arch')=='compare':
            pair=secrets.token_hex(16)
            for arch in ('cnn','tcn'):
                selected=fit(home,dict(req,arch=arch,pair=pair),notify)
        else:
            selected=fit(home,req,notify)
    elif action not in ('library','create'):
        raise Problem("지원하지 않는 작업입니다.")
    return dict(stage='library',profile=pid,profiles=items(root),sessions=items(home/'sessions'),
                wave=preview(),demo=demo,
                models=items(home/'models'),habits=items(home/'habits'),selected=selected['id'] if selected else None)


if __name__=='__main__':
    os.umask(0o077)
    def stop(*_):
        raise KeyboardInterrupt
    signal.signal(signal.SIGTERM, stop)
    root=ROOT/'.local/trainer'
    if len(sys.argv)==2 and re.fullmatch('test-[a-f0-9]{32}',sys.argv[1]):
        root=ROOT/'.build'/sys.argv[1]
    try:
        emit(**request(root,json.loads(sys.stdin.readline()),emit))
    except KeyboardInterrupt:
        pass
    except Problem as e:
        emit(stage='error',message=str(e))
    except Exception:
        emit(stage='error',message='작업에 실패했습니다. 파일 형식과 Mac 학습 환경을 확인하세요.')

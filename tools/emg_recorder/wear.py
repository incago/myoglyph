"""Reproducible, paired ADC stress tests. All data comes from the mock generator."""
from collections import Counter
from pathlib import Path
import hashlib
import json
import subprocess
from .session import ALPHABET
from .strokes import ROOT, SCHEMA

FACTORS=('rotation','spill','fatigue','contact','noise','motion')
PROFILES=('baseline',*FACTORS,'mixed')
METRICS=('correct','wrong','rejected','missed','extra','accepted_extra','faults')


FIT=('missing','weak','ambiguous','inconsistent','ready')
GATES=('pass','uncalibrated','weak','diffuse','stationary')
GUARDED=('correct','wrong','rejected','blocked','accepted_extra','blocked_extra','missed','extra','faults')


def register(sub):
    p=sub.add_parser('stress',help='test a mock G5S model with paired synthetic sessions')
    p.add_argument('--model',type=Path,default=ROOT/'.build/fixture/model.g5s')
    group=p.add_mutually_exclusive_group()
    group.add_argument('--profile',choices=(*PROFILES,'all'),default='all')
    group.add_argument('--mix',nargs=6,type=int,metavar=tuple(f.upper() for f in FACTORS),
                       help='custom levels in simulator slider order, 0..100')
    p.add_argument('--level',type=int)
    p.add_argument('--seed',type=int,default=750)
    p.add_argument('--repeat',type=int,default=1)
    p.add_argument('--duration',type=int,default=55,help='packets per gesture, 28..96')
    p.add_argument('--hum',type=int,choices=(0,50,60),default=60)
    p.add_argument('--notch',type=int,choices=(0,50,60),default=60)
    p.add_argument('--channel',type=int,choices=range(1,9),default=1)
    p.add_argument('--labels',default=ALPHABET)
    export=p.add_mutually_exclusive_group()
    export.add_argument('--packets',type=Path,help='generate one raw mock ADC sequence without a model')
    export.add_argument('--features',type=Path,help='export one profile as mock-only aligned strokes')


def packets(args,worker,request,factors):
    # Use a distinct schema so sensor importers reject these synthetic packets.
    proc=subprocess.run([worker],input=request+'\n',text=True,capture_output=True)
    lines=proc.stdout.splitlines()
    if proc.returncode or len(lines)!=80+(args.duration+56)*len(args.labels):
        raise ValueError('incomplete generated stream')
    header=dict(schema='glass5ide.wear.adc.1',source='mock',hz=2048,channels=8,batch=16,
                layout='sample-major',seed=args.seed,levels=dict(zip(FACTORS,factors)),
                hum=args.hum,channel=args.channel,targets=[])
    for i,label in enumerate(args.labels):
        first=80+i*(args.duration+56)
        header['targets'].append(dict(label=label,start=first,stop=first+args.duration))
    with args.packets.open('x',encoding='utf8') as f:
        print(json.dumps(header,ensure_ascii=False),file=f)
        for line in lines:
            seq,us,*adc=map(int,line.split())
            print(json.dumps(dict(source='mock',seq=seq,us=us,adc=adc),separators=(',',':')),file=f)
    print('Saved',len(lines),'mock ADC packets')


def stress(args):
    if args.mix:
        if args.level is not None or not all(0<=value<=100 for value in args.mix):
            raise ValueError('use six levels in 0..100 with --mix alone')
        args.profile='custom'
    elif args.level is None:
        args.level=50
    if (not args.mix and not 0<=args.level<=100) or not 28<=args.duration<=96:
        raise ValueError('level must be 0..100 and duration 28..96')
    if not 1<=args.repeat<=64 or not 0<=args.seed<=2**32-args.repeat:
        raise ValueError('expected 1..64 repeats with unsigned 32-bit seeds')
    if not 1<=len(args.labels)<=24 or not set(args.labels)<=set(ALPHABET):
        raise ValueError('expected 1..24 basic jamo')
    if (args.features or args.packets) and args.profile=='all':
        raise ValueError('select a single profile for export')
    if args.packets and args.repeat!=1:
        raise ValueError('packet export requires a single session')
    worker=ROOT/'.build/wear'
    if not worker.is_file():
        raise ValueError('run ./scripts/strokes.sh to build the generator')
    if not args.packets and not args.model.is_file():
        raise ValueError('run ./scripts/stroke-model.sh and check the mock G5S model path')
    profiles=PROFILES if args.profile=='all' else tuple(dict.fromkeys(('baseline',args.profile)))
    requests=[]
    trials=[]
    for name in profiles:
        for seed in range(args.seed,args.seed+args.repeat):
            factors=args.mix if name=='custom' else [args.level if name in (factor,'mixed') else 0 for factor in FACTORS]
            params=factors+[args.hum,args.notch,args.duration,args.channel-1,seed,len(args.labels)]
            requests.append(' '.join(map(str,params+[ALPHABET.index(c) for c in args.labels])))
            trials.append((name,seed,factors))
    if args.packets:
        return packets(args,worker,requests[-1],trials[-1][2])
    with args.model.open('rb') as f:
        model=f.read(8193)
    if len(model)>8192:
        raise ValueError('oversized model')
    result=subprocess.run([worker,args.model],input='\n'.join(requests)+'\n',capture_output=True,text=True)
    if result.returncode:
        raise ValueError('expected a synthetic .g5s model' if result.returncode==5 else 'synthetic test failed')
    lines=iter(result.stdout.splitlines())
    report=dict(schema='glass5ide.stress.1',source='mock',model_sha256=hashlib.sha256(model).hexdigest(),
                labels=args.labels,seed=args.seed,repeat=args.repeat,duration=args.duration,
                hum=args.hum,notch=args.notch,channel=args.channel,level=args.level,profiles={})
    rows=[]
    for name,seed,factors in trials:
        values=list(map(int,next(lines).split()))
        metrics=dict(zip(METRICS,values[1:],strict=True))
        fit,offset,*protected=map(int,next(lines).split())
        guarded=dict(zip(GUARDED,protected,strict=True))
        profile=report['profiles'].setdefault(name,dict(levels=dict(zip(FACTORS,factors)),
                    totals=Counter(),guarded_totals=Counter(),fit_failures=0,sessions=[]))
        profile['guarded_totals'].update(guarded)
        profile['fit_failures']+=FIT[fit]!='ready'
        profile['totals'].update(metrics)
        session=dict(seed=seed,adc_tag=f'{values[0]:08x}',**metrics,results=[])
        session['guarded']=dict(fit=FIT[fit],offset_eighths=offset if FIT[fit]=='ready' else None,**guarded)
        profile['sessions'].append(session)
        export=args.features and args.profile==name
        if export and (metrics['extra'] or metrics['missed'] or metrics['faults']):
            raise ValueError('unaligned synthetic movements, no features saved')
        for label in args.labels:
            start,end,pred,gap,decision,gate,*x=map(int,next(lines).split())
            outcome='missed' if pred==-2 else 'rejected' if pred==-1 else 'correct' if ALPHABET[pred]==label else 'wrong'
            session['results'].append(dict(expected=label,prediction=ALPHABET[pred] if pred>=0 else None,
                                           outcome=outcome,gap=gap,start_us=start,end_us=end,
                                           guarded_prediction=ALPHABET[decision] if decision>=0 else None,
                                           gate='missed' if decision==-2 else GATES[gate]))
            if export:
                # Group all variants of the same underlying seed in one split.
                rows.append(dict(schema=SCHEMA,source='mock',session=f'wear.v1.{seed}',label=label,
                                 start_us=start,end_us=end,features=x,profile=name,levels=profile['levels'],
                                 duration=args.duration,channel=args.channel,hum=args.hum,notch=args.notch))
    if rows:
        with args.features.open('x',encoding='utf8') as f:
            for row in rows:
                print(json.dumps(row,ensure_ascii=False),file=f)
    print(json.dumps(report,ensure_ascii=False,indent=2))

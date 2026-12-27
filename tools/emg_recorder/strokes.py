"""Independent, explicitly labelled variable-duration strokes. No raw packets saved."""
import json
from pathlib import Path
import random
import subprocess
import sys
import tempfile
from .session import ALPHABET, batches

SCHEMA='glass5ide.stroke.1'
ENGLISH_SCHEMA='glass5ide.stroke.en.1'
ENGLISH="abcdefghijklmnopqrstuvwxyz0123456789.,?!-_@/:'"
ROOT=Path(__file__).resolve().parents[2]


def read_strokes(path,schema=SCHEMA):
    vocabulary=ENGLISH if schema==ENGLISH_SCHEMA else ALPHABET
    with Path(path).open(encoding='utf8') as f:
        for line in f:
            row=json.loads(line)
            values=row['features']
            start,end=row['start_us'],row['end_us']
            if (row['schema']!=schema or row['source'] not in ('mock','recorded')
                    or not isinstance(row['session'],str) or not row['session'].strip()
                    or len(row['label'])!=1 or row['label'] not in vocabulary
                    or type(start) is not int or type(end) is not int or not 0<=start<end<2**64
                    or not isinstance(values,list) or len(values)!=64
                    or any(type(v) is not int or not 0<=v<=127 for v in values) or max(values)!=127):
                raise ValueError('invalid stroke features')
            yield row,values


def prompts(paths,source,profile=None):
    from itertools import islice
    pairs=[]
    sessions=set()
    for path in paths:
        rows=list(islice(read_strokes(path),7))
        if (''.join(row['label'] for row,_ in rows)!='ㅎㅏㄴㄱㅡㄹ'
                or any(row['source']!=source for row,_ in rows)
                or len({row['session'] for row,_ in rows})!=1
                or any(rows[i][0]['end_us']>rows[i+1][0]['start_us'] for i in range(5))):
            raise ValueError('expected six ordered ㅎㅏㄴㄱㅡㄹ prompts with matching source')
        if profile:
            from .habits import digest
            if (any(row.get('writer')!=profile['writer'] or digest(bytes(x)) in profile['samples']
                    for row,x in rows) or digest(rows[0][0]['session'].encode()) in profile['sessions']):
                raise ValueError('alignment writer mismatch or session reused')
        sessions.add(rows[0][0]['session'])
        pairs.append([x for _,x in rows])
    if len(sessions)!=2 or pairs[0]==pairs[1]:
        raise ValueError('use two independent reference and worn sessions')
    return pairs


def extract(args):
    binary=ROOT/'.build/strokes'
    if not binary.is_file():
        raise ValueError('build the extractor using ./scripts/strokes.sh')
    source='mock' if args.mock else 'recorded'
    from . import habits
    writer=habits.identity(args.writer) if args.writer is not None else None
    if not args.mock and args.style!='regular':
        raise ValueError('synthetic styles require --mock')
    english=getattr(args,'english',False)
    vocabulary=ENGLISH if english else ALPHABET
    labels=args.labels
    decode=args.command=='recognize'
    if english:
        if not writer:
            raise ValueError('English strokes require --writer')
        if decode:
            if args.align or args.habits:
                raise ValueError('Korean alignment and G5P cannot be used for English')
            with args.model.open('rb') as model:
                header=model.read(44)
            if header[:4]!=b'G5E1' or header[12:44].hex()!=writer:
                raise ValueError('expected G5E1 for the selected writer')
        if labels is None:
            if not args.mock and not decode:
                raise ValueError('specify ordered labels for recorded strokes')
            labels=vocabulary
    elif labels is None:
        raise ValueError('specify ordered jamo')
    repeat=getattr(args,'repeat',1)
    if not 1<=len(labels)*repeat<=4000:
        raise ValueError('expected 1 to 4000 labels')
    labels=labels*repeat
    profile=None
    if decode and args.habits:
        profile=habits.load(args.habits,habits.binding(args,source))
    aligned=prompts(args.align,source,profile) if decode and args.align else None
    if not decode and not args.session.strip():
        raise ValueError('expected session name')
    if (args.mock or not decode) and (not 1<=len(labels)<=4000 or not set(labels)<=set(vocabulary)):
        raise ValueError('expected 1 to 4000 supported labels in order')
    # Spool output to avoid a blocked pipe on long sessions. Publish only after
    # the final count and all detector events have been checked.
    with tempfile.TemporaryFile(mode='w+',dir=ROOT/'.build') as output:
        command=[binary,('english-' if english else '')+source]+([args.model] if decode else [])
        if aligned:
            command.append('--align')
        if profile:
            command.append('--habits')
        with subprocess.Popen(command,stdin=subprocess.PIPE,stdout=output,text=True) as worker:
            try:
                if aligned:
                    for series in aligned:
                        for x in series:
                            print(*x,file=worker.stdin)
                if profile:
                    worker.stdin.write(habits.parameters(profile))
                if args.mock:
                    style=('regular','fast','slow').index(args.style)
                    print(style,file=worker.stdin)
                    rng=random.Random(args.seed)
                    for ch in labels:
                        print(vocabulary.index(ch),rng.randint(*[(28,96),(29,41),(69,88)][style]),rng.getrandbits(32),file=worker.stdin)
                else:
                    for seq,us,values in batches(sys.stdin):
                        if any(type(n) is not int or not 0<=n<2**64 for n in (seq,us)):
                            raise ValueError('invalid sensor clock')
                        if any(type(n) is not int or not 0<=n<=65535 for n in values):
                            raise ValueError('invalid ADC value')
                        print(seq,us,*values,file=worker.stdin)
            except BaseException:
                worker.kill()
                raise
        if worker.returncode==6:
            raise ValueError('alignment failed, repeat the six prompts')
        if worker.returncode==5:
            raise ValueError('expected G5E1 matching the source' if english else 'expected a .g5s model matching the source')
        if worker.returncode:
            raise ValueError('incomplete or damaged stroke stream')
        output.seek(0)
        if decode:
            for line in output:
                start,end,ident,gap,*text=line.split()
                details={}
                if aligned:
                    offset,gate,*text=text
                    details=dict(offset_eighths=int(offset),gate=('pass','uncalibrated','weak','diffuse','stationary')[int(gate)])
                if profile:
                    base,*text=text
                    details.update(base_prediction=ALPHABET[int(base)] if int(base)>=0 else None,
                                   adapted=base!=ident,base_gap=int(gap))
                    if base!=ident:
                        gap=0
                print(json.dumps(dict(start_us=int(start),end_us=int(end),source=source,**details,
                    prediction=vocabulary[int(ident)] if int(ident)>=0 else None,
                    gap=int(gap),preview=text[0] if text else ''),ensure_ascii=False))
            return
        rows=[]
        for line in output:
            if len(rows)>=len(labels):
                raise ValueError('extra detected stroke')
            start,end,*features=map(int,line.split())
            rows.append(dict(schema=ENGLISH_SCHEMA if english else SCHEMA,session=args.session,source=source,label=labels[len(rows)],
                             start_us=start,end_us=end,features=features))
    if writer:
        for row in rows:
            row['writer']=writer
    if len(rows)!=len(labels):
        raise ValueError('detected stroke count does not match labels')
    with args.output.open('x',encoding='utf8') as f:
        for row in rows:
            print(json.dumps(row,ensure_ascii=False),file=f)
    print(f'Saved {len(rows)} {source} strokes')

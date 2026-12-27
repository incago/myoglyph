"""Local, opt-in learning from confirmed G5S strokes. Only explicit corrections may enter training."""
import hashlib
import json
from pathlib import Path
import re
import subprocess
from .strokes import ALPHABET, ROOT, SCHEMA as STROKE, read_strokes

SCHEMA='glass5ide.habits.1'


def register(sub):
    p=sub.add_parser('habits',help='learn a writer profile from confirmed stroke sessions')
    p.add_argument('output',type=Path)
    p.add_argument('--writer',required=True)
    p.add_argument('--model',type=Path,required=True)
    p.add_argument('--previous',type=Path)
    inputs=p.add_mutually_exclusive_group(required=True)
    inputs.add_argument('--train',nargs='+',type=Path)
    inputs.add_argument('--feedback',nargs='+',type=Path,help='confirmed corrections for --previous')
    for name in ('validate','test'):
        p.add_argument('--'+name,nargs='+',type=Path,required=True)
    p.add_argument('--confirmed',action='store_true',required=True,
                   help='labels and writer for these sessions were checked')


def identity(writer):
    if not writer or not re.fullmatch('[a-zA-Z0-9_-]{1,40}',writer):
        raise ValueError('use a local writer alias (letters, digits, _ or -)')
    return digest(writer.encode())


def digest(data):
    return hashlib.sha256(data).hexdigest()


def model_bytes(path):
    with path.open('rb') as f:
        data=f.read(8193)
    if len(data)>8192:
        raise ValueError('oversized G5S model')
    return data


def binding(args,source):
    return dict(schema=SCHEMA,writer=identity(args.writer),source=source,
                model=digest(model_bytes(args.model)))


def check_pattern(item):
    n,ms,sums=item['n'],item['ms'],item['sums']
    if (type(n) is not int or not 3<=n<=100000 or type(ms) is not int or not 50*n<=ms<=1500*n
            or not isinstance(sums,list) or len(sums)!=64
            or any(type(x) is not int or not 0<=x<=127*n for x in sums)):
        raise ValueError('invalid habit statistics')


def load(path,expected):
    with path.open(encoding='utf8') as f:
        profile=json.load(f)
    if not isinstance(profile,dict) or any(profile[k]!=v for k,v in expected.items()):
        raise ValueError('profile writer, source or G5S model mismatch')
    if type(profile['version']) is not int or profile['version']<1:
        raise ValueError('invalid profile version')
    patterns=profile['patterns']
    if (not isinstance(patterns,dict) or len(patterns)<2 or not set(patterns)<=set(ALPHABET)
            or profile['validated'] is not True):
        raise ValueError('invalid or unvalidated profile')
    active=profile['active']
    if not isinstance(active,dict) or not set(active)<=set(patterns):
        raise ValueError('invalid active profile')
    for item in [*patterns.values(),*active.values()]:
        check_pattern(item)
    for k in ('sessions','samples'):
        if not isinstance(profile[k],list) or not profile[k] or any(
                not isinstance(v,str) or not re.fullmatch('[a-f0-9]{64}',v) for v in profile[k]):
            raise ValueError('missing split history')
    return profile


def parameters(profile):
    lines=[]
    for ch in ALPHABET:
        item=profile['active'].get(ch)
        if item:
            n=item['n']
            values=[(x+n//2)//n for x in [item['ms'],*item['sums']]]
        else:
            values=[0]*65
        lines.append(' '.join(map(str,values)))
    return '\n'.join(lines)+'\n'


def predictions(args,profile,rows):
    data=parameters(profile)+''.join(' '.join(map(str,[ms,*x]))+'\n' for _,ms,x in rows)
    r=subprocess.run([ROOT/'.build/strokes',profile['source'],args.model,'--score'],
                     input=data,text=True,capture_output=True)
    if r.returncode or len(r.stdout.splitlines())!=len(rows):
        raise ValueError('invalid G5S model or feature batch')
    return [tuple(map(int,line.split())) for line in r.stdout.splitlines()]


def score(args,profile,rows):
    result=dict(total=len(rows),base=0,personal=0,fixed=0,harmed=0,rejected=0)
    for (ch,_,_),(a,b) in zip(rows,predictions(args,profile,rows)):
        expected=ALPHABET.index(ch)
        result['base']+=a==expected
        result['personal']+=b==expected
        result['fixed']+=a!=expected and b==expected
        result['harmed']+=a==expected and b!=expected
        result['rejected']+=a<0
    return result


def fit(args):
    if args.output.suffix!='.g5h':
        raise ValueError('use a new .g5h file')
    header=model_bytes(args.model)
    if header[:4] not in (b'G5S1',b'G5S2') or len(header)<10:
        raise ValueError('expected G5S')
    source='mock' if header[5] else 'recorded'
    expected=binding(args,source)
    prior=load(args.previous,expected) if args.previous else None
    profile=dict(prior,patterns={k:dict(v) for k,v in prior['patterns'].items()}) if prior else dict(
        **expected,patterns={},sessions=[],samples=[],version=0)
    sessions=set(profile['sessions'])
    samples=set(profile['samples'])

    feedback=getattr(args,'feedback',None)
    corrections=[]
    if feedback:
        from .portable_habits import encode
        if not prior or source!='mock' or not args.confirmed:
            raise ValueError('feedback requires a confirmed synthetic profile')
        pack_id=digest(encode(prior))

    def read(paths,correcting=False):
        records=[]
        for path in paths:
            session=None
            last=0
            for row,x in read_strokes(path,'glass5ide.feedback.1' if correcting else STROKE):
                if correcting:
                    old=row.get('prediction')
                    if (row.get('confirmed') is not True or row.get('profile')!=pack_id
                            or not isinstance(old,str) or len(old)!=1 or old not in ALPHABET
                            or old==row['label'] or row['label'] not in prior['active']
                            or len(corrections)>=256):
                        raise ValueError('invalid feedback or profile mismatch')
                    corrections.append(old)
                if row.get('writer')!=expected['writer'] or row['source']!=source:
                    raise ValueError('session writer or source mismatch')
                if session is None:
                    session=digest(row['session'].encode())
                    if session in sessions:
                        raise ValueError('session overlap')
                    sessions.add(session)
                fingerprint=digest(bytes(x))
                ms=(row['end_us']-row['start_us']+500)//1000
                if (session!=digest(row['session'].encode()) or row['start_us']<last
                        or not 50<=ms<=1500 or fingerprint in samples):
                    raise ValueError('duplicate or disordered stroke data')
                samples.add(fingerprint)
                last=row['end_us']
                records.append((row['label'],ms,x))
            if session is None:
                raise ValueError('empty session')
        return records

    train=read(feedback,True) if feedback else read(args.train)
    if feedback:
        # The recorded pre-correction decisions must replay under this exact profile.
        for old,(_,decision) in zip(corrections,predictions(args,prior,train)):
            if ALPHABET.index(old)!=decision:
                raise ValueError('feedback does not replay')
    validation=read(args.validate)
    test=read(args.test)
    patterns=profile['patterns']
    for ch,ms,x in train:
        item=patterns.setdefault(ch,dict(n=0,ms=0,sums=[0]*64))
        item['n']+=1
        item['ms']+=ms
        item['sums']=[v+w for v,w in zip(item['sums'],x)]
    labels=set(patterns)
    if (len(labels)<2 or not {ALPHABET.index(c) for c in labels}<=set(header[8:8+header[7]])
            or any({ch for ch,_,_ in part}!=labels for part in (validation,test))):
        raise ValueError('need at least two model labels and matching validation/test coverage')
    for item in patterns.values():
        check_pattern(item)
    profile['active']=patterns
    valid=score(args,profile,validation)
    if args.previous:
        valid['prior']=score(args,prior,validation)['personal']
    if feedback and valid['personal']>valid['prior']:
        old=predictions(args,prior,validation)
        new=predictions(args,profile,validation)
        if any(a==ALPHABET.index(ch) and b!=a for (ch,_,_),(_,a),(_,b) in zip(validation,old,new)):
            raise ValueError('validation regressed, profile not saved')
    if valid['harmed'] or valid['personal']<valid.get('prior',valid['base']):
        raise ValueError('validation regressed, profile not saved')
    # A tie does not warrant replacing the incumbent. Accumulate the new
    # confirmed statistics anyway, so a later round can learn from them.
    improved=valid['personal']>valid.get('prior',valid['base'])
    if not improved:
        profile['active']=prior['active'] if prior else {}
    # The test set is only measured after the validation decision.
    report=dict(version=profile['version']+1,source=source,
                selected='candidate' if improved else ('previous' if profile['active'] else 'base'),
                trained=sum(i['n'] for i in patterns.values()),validation=valid,
                test=score(args,profile,test))
    if feedback:
        pairs={}
        for old,(label,_,_) in zip(corrections,train):
            key=old+' → '+label
            pairs[key]=pairs.get(key,0)+1
        report['feedback']=pairs
        # In-sample replay is diagnostic only. Never use it for selection.
        report['feedback_repaired']=score(args,profile,train)['personal']
    if prior:
        report['test']['prior']=score(args,prior,test)['personal']
    profile.update(version=report['version'],validated=True,sessions=sorted(sessions),
                   samples=sorted(samples),report=report)
    with args.output.open('x',encoding='utf8') as f:
        json.dump(profile,f,ensure_ascii=False)
    print(json.dumps(report))

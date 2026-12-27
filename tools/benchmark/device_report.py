"""Read exported measurements only. Never open a port or echo unknown log lines."""
import argparse
import csv
import json
import math
import re
import sys

BOOT=[
    ('datax',r'DataX (pass|fail)',()),
    ('emg',r'EMG (pass|fail), (\d+) segments, mean (\d+) us, max (\d+) us, state (\d+) B',
     ('segments','mean_us','max_us','state_bytes')),
    ('continuous',r'Continuous (pass|fail), total (\d+) us, history (\d+) B',('total_us','history_bytes')),
    *[(name.lower(),name+r' INT8 (pass|fail), inference (\d+) us, weights (\d+) B, hidden (\d+) B',
       ('inference_us','weights_bytes','hidden_bytes')) for name in ('CNN','TCN')]
]


def boot(lines):
    messages=[]
    for line in lines:
        text=re.sub(r'\x1b\[[0-9;]*m','',line).strip()
        if 'mock: ' in text:
            messages.append(text.split('mock: ',1)[1])
            if len(messages)>8:
                raise ValueError('multiple diagnostics')
    result={}
    if len(messages) in (7,8):
        profile=re.fullmatch(r'G5P1 (\d+) labels, synthetic (\d+): base (\d+) personal (\d+) fixed (\d+) harmed (\d+) rejected (\d+)',messages.pop(2))
        if not profile:
            raise ValueError('missing profile')
        labels,total,base,personal,fixed,harmed,rejected=map(int,profile.groups())
        if not (labels<=24 and base<=total and personal+rejected<=total and
                fixed<=total-base and harmed<=base and personal==base+fixed-harmed):
            raise ValueError('invalid comparison')
        result['profile']=dict(passed=labels>=2 and total>0,labels=labels,total=total,
                               base=base,personal=personal,fixed=fixed,harmed=harmed,rejected=rejected)
        if len(messages)==7:
            msg=messages.pop(2)
            live=re.fullmatch(r'Live shift (-?\d+)/8, fixed (\d+) aligned (\d+) live (\d+) of (\d+), duration (\d+)/1000',msg)
            if live:
                shift,f,a,l,n,scale=map(int,live.groups())
                if not n or max(f,a,l)>n or not scale:
                    raise ValueError('invalid alignment')
                result['alignment']=dict(passed=True,shift=shift,aligned=a,live=l,total=n,scale=scale)
            elif msg=='Live calibration unavailable for these synthetic prompts':
                result['alignment']=dict(passed=False)
            else:
                raise ValueError('invalid calibration')
        elif labels:
            raise ValueError('missing calibration')
        bank=re.fullmatch(r'G5M (No saved model|No valid model|Storage error|Recovered [AB]|Model [AB] ready|Save failed|Model rejected), generation (\d+)',messages.pop(3))
        if not bank:
            raise ValueError('missing storage')
        result['storage']=dict(passed=bank[1] not in ('No valid model','Storage error','Save failed','Model rejected'),
                               status=bank[1],generation=int(bank[2]))
    if len(messages)!=len(BOOT):
        raise ValueError('incomplete diagnostic')
    for message,(name,pattern,keys) in zip(messages,BOOT):
        match=re.fullmatch(pattern,message)
        if not match:
            raise ValueError('unexpected or out-of-order diagnostic')
        result[name]=dict(passed=match[1]=='pass',**dict(zip(keys,map(int,match.groups()[1:]))))
    reading=result['emg']
    valid=all(r['passed'] for r in result.values()) and reading['segments']==3
    if reading['mean_us']>reading['max_us']:
        raise ValueError('invalid timing')
    return dict(kind='synthetic_boot',checks=result,passed=valid,
                emg_within_packet_interval=reading['max_us']*128<=1000000)


def power(lines,max_gap=1000):
    reader=csv.reader(lines,strict=True)
    if next(reader,None)!=['ms','mA','mV']:
        raise ValueError('expected ms,mA,mV')
    last=None
    charge=energy=peak=0.
    samples=0
    for row in reader:
        ms,ma,mv=map(float,row)
        if not all(math.isfinite(v) for v in (ms,ma,mv)) or ms<0 or ma<0 or mv<=0:
            raise ValueError('invalid sample')
        mw=ma*mv/1000
        if last is None:
            start=ms
        else:
            dt=ms-last[0]
            if not 0<dt<=max_gap:
                raise ValueError('time gap')
            charge+=(ma+last[1])*dt/2
            energy+=(mw+last[2])*dt/2
        samples+=1
        last=(ms,ma,mw)
        peak=max(peak,ma)
    if samples<2 or not math.isfinite(charge+energy):
        raise ValueError('invalid trace')
    elapsed=last[0]-start
    return dict(kind='discharge_trace',samples=samples,seconds=elapsed/1000,
                mean_mA=charge/elapsed,peak_mA=peak,used_mAh=charge/3600000,used_mWh=energy/3600000)


def main():
    parser=argparse.ArgumentParser()
    parser.add_argument('mode',choices=['boot','power'])
    parser.add_argument('--max-gap-ms',type=int,default=1000)
    args=parser.parse_args()
    try:
        result=boot(sys.stdin) if args.mode=='boot' else power(sys.stdin,args.max_gap_ms)
        print(json.dumps(result,allow_nan=False))
        if not result.get('passed',True) or not result.get('emg_within_packet_interval',True):
            return 1
        return 0
    except (ValueError,OverflowError,csv.Error):
        print('Check input format, one complete boot or a monotonic discharge trace.',file=sys.stderr)
        return 2


if __name__=='__main__':
    raise SystemExit(main())

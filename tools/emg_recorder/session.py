"""Local, opt-in labelled windows. No account, identity, decrypted transport or device ID fields."""
import json
from contextlib import contextmanager
import os
import random
import time
from pathlib import Path

ALPHABET = "ㄱㄴㄷㄹㅁㅂㅅㅇㅈㅊㅋㅌㅍㅎㅏㅑㅓㅕㅗㅛㅜㅠㅡㅣ"
FORMAT = [2048, 8, 16, 16, 0]  # Hz, channels, ADC bits, samples per packet, encoding
SCHEMA = "glass5ide.emg.1"


def batches(stream):
    """Read the sample view of a meta-neural-py sensor log. Do not retain transport bytes."""
    for line in stream:
        if len(line) > 65536:
            raise ValueError("oversized record")
        record = json.loads(line)
        if record["schema"] != "meta-neural-py.sensor.v1":
            raise ValueError("unsupported source")
        if record["kind"] == "Discontinuity":
            raise ValueError("discontinuous recording")
        if record["kind"] != "EMGBatch":
            continue
        e = record["event"]
        if e["source_clock"] != "device_emg_us" or len(e["values"]) != 16 or any(len(row)!=8 for row in e["values"]):
            raise ValueError("unexpected EMG shape or clock")
        yield [e["sequence"], e["timestamp"], [x for row in e["values"] for x in row]]


def features(packets):
    if len(packets)!=64:
        raise ValueError("need 64 packets")
    total = [0]*64
    prev = None
    for i,(seq,us,values) in enumerate(packets):
        if any(type(n) is not int or not 0<=n<2**64 for n in (seq,us)):
            raise ValueError("invalid counters")
        if i and (seq!=packets[i-1][0]+1 or not 7000<=us-packets[i-1][1]<=8600):
            raise ValueError("packet gap or replay")
        if len(values)!=128 or any(type(x) is not int or not 0<=x<=65535 for x in values):
            raise ValueError("malformed ADC data")
        for t in range(0,128,8):
            row = values[t:t+8]
            if prev is not None:
                for c in range(8):
                    total[i//8*8+c]+=abs(row[c]-prev[c])
            prev=row
    peak=max(total)
    if not peak:
        raise ValueError("constant signal")
    return [(n*127+peak//2)//peak for n in total]


def synth(label, rng, index):
    # Artificial channel/time patterns exercise all 24 labels. No physiological claims.
    k=ALPHABET.index(label)
    for p in range(64):
        seq=64*index+p
        adc=[]
        for _ in range(16):
            for c in range(8):
                amp=6+(220 if c==k%8 and p//8 in (k//8*3,k//8*3+1) else 0)
                adc.append(32768+rng.randint(-amp,amp))
        yield [seq,round(seq*1e6/128),adc]


@contextmanager
def writer(path, session, source):
    if not session.strip() or source not in ('mock','recorded'):
        raise ValueError("expected a session name and source")
    path=Path(path)
    path.parent.mkdir(parents=True,exist_ok=True)
    # Create exclusively and flush each complete example so an interruption preserves prior trials.
    with path.open('x',encoding='utf8') as f:
        os.chmod(path,0o600)
        def append(label,packets,*,saved_ns=None):
            if label not in ALPHABET or len(label)!=1:
                raise ValueError("one basic jamo required")
            features(packets)
            if saved_ns is None:
                saved_ns=time.time_ns()
            if type(saved_ns) is not int or not 0<=saved_ns<2**63:
                raise ValueError("invalid capture timestamp")
            data=dict(schema=SCHEMA,session=session,source=source,format=FORMAT,
                      label=label,saved_ns=saved_ns,packets=packets)
            f.write(json.dumps(data,ensure_ascii=False,separators=(',',':'))+'\n')
            f.flush()
        yield append


def save(path, session, source, examples):
    with writer(path,session,source) as append:
        for label,packets in examples:
            append(label,packets)


def read(path):
    with Path(path).open(encoding='utf8') as f:
        for line in f:
            d=json.loads(line)
            if (d['schema']!=SCHEMA or d['format']!=FORMAT or d['source'] not in ('mock','recorded')
                    or not d['session'].strip() or len(d['label'])!=1 or d['label'] not in ALPHABET):
                raise ValueError("invalid session")
            yield d,features(d['packets'])


def examples(args,stream):
    rng=random.Random(args.seed)
    labels=list(args.labels)*args.repeat
    if not labels or not set(labels)<=set(ALPHABET):
        raise ValueError("use basic jamo")
    if args.command=='mock':
        rng.shuffle(labels)
        for i,ch in enumerate(labels):
            yield ch,list(synth(ch,rng,i))
        return
    events=batches(stream)
    for i,ch in enumerate(labels):
        print(f"[{i+1}/{len(labels)}]  {ch}",flush=True)
        if args.command=='record':
            # Device-clock countdown for an already flowing pipe; do not buffer while waiting for Enter.
            for _ in range(256):
                if next(events,None) is None:
                    raise ValueError("source stopped during prompt")
            print("쓰기 • 0.5초",flush=True)
        from itertools import islice
        yield ch,list(islice(events,64))

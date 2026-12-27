"""Fit a small per-writer L1 nearest-centre model. Evaluate via the C++ engine."""
from collections import Counter, defaultdict
import json
from pathlib import Path
from statistics import median_low
import struct
import subprocess
import tempfile
import zlib

from emg_recorder.strokes import ENGLISH, ENGLISH_SCHEMA, ROOT, read_strokes
from emg_recorder.habits import identity


def partition(train, test, writer):
    source = None
    seen, sessions = set(), set()
    groups = []
    for paths in (train, test):
        samples = []
        for path in paths:
            session = None
            end = 0
            for row, x in read_strokes(path, ENGLISH_SCHEMA):
                if row.get('writer') != writer:
                    raise ValueError('writer mismatch')
                if source is None:
                    source = row['source']
                if row['source'] != source:
                    raise ValueError('mixed sources')
                name = row['session'].strip()
                if session is None:
                    if name in sessions:
                        raise ValueError('session reuse')
                    sessions.add(name)
                    session = name
                if name != session or row['start_us'] < end:
                    raise ValueError('mixed or overlapping session')
                end = row['end_us']
                vector = bytes(x)
                if vector in seen:
                    raise ValueError('duplicate sample')
                seen.add(vector)
                samples.append((ENGLISH.index(row['label']),vector))
            if not session:
                raise ValueError('empty session')
        groups.append(samples)
    return groups[0],groups[1],source


def fit(rows, writer, source, gap):
    by_id = defaultdict(list)
    for i,x in rows:
        by_id[i].append(x)
    if not 1 <= gap <= 100 or len(by_id)<2 or min(map(len,by_id.values()))<3:
        raise ValueError('need at least 2 classes, 3 training examples each and gap 1..100')
    data = bytearray(b'G5E1') + bytes([source=='mock',len(by_id),gap,0]) + bytes.fromhex(writer)
    entries = []
    for i, vectors in sorted(by_id.items()):
        center = bytes(median_low(column) for column in zip(*vectors))
        if not any(center):
            raise ValueError('degenerate training center')
        distances = sorted(sum(abs(a-b) for a,b in zip(x,center)) for x in vectors)
        # Training-only 90th percentile with a bounded noise allowance.
        radius = min(8128, 64 + 2*distances[(9*len(distances)-1)//10])
        entries.append((i,radius,center))
    # A small class can underestimate noise. Pool training classes only.
    floor = median_low(r for _,r,_ in entries)
    for i,radius,center in entries:
        data.extend(struct.pack('<BH',i,max(floor,radius)))
        data.extend(center)
    # Keep the checksum before its data. A trailing little-endian CRC
    # would make the outer USB checksum constant for every valid model.
    return data[:4] + struct.pack('<I',zlib.crc32(data[4:])) + data[4:]


def evaluate(model,rows,source,known):
    if not known.issubset({i for i,_ in rows}):
        raise ValueError('missing evaluation labels')
    lines = ''.join(' '.join(map(str,x))+'\n' for _,x in rows)
    result = subprocess.run([ROOT/'.build/strokes','english-'+source,model,'--evaluate'],
                            input=lines,text=True,capture_output=True)
    ids = list(map(int,result.stdout.split()))
    if result.returncode or len(ids)!=len(rows):
        raise ValueError('C++ evaluation failed, check scripts/strokes.sh')
    counts = Counter()
    stats = defaultdict(Counter)
    for (truth,_),guess in zip(rows,ids):
        if truth not in known:
            outcome = 'unknown_rejected' if guess<0 else 'unknown_accepted'
        else:
            outcome = 'correct' if guess==truth else 'rejected' if guess<0 else 'incorrect'
        counts[outcome]+=1
        stats[ENGLISH[truth]][outcome]+=1
    return dict(counts=counts,per_label=stats)


def train(args):
    writer = identity(args.writer)
    rows,test,source = partition(args.train,args.test,writer)
    data = fit(rows,writer,source,args.min_gap)
    with tempfile.TemporaryDirectory(dir=ROOT/'.build') as folder:
        tmp = Path(folder)/'candidate.g5e'
        tmp.write_bytes(data)
        report = evaluate(tmp,test,source,{i for i,_ in rows})
    with args.out.open('xb') as out:
        out.write(data)
    print(json.dumps(dict(source=source,classes=data[9],size=len(data),train=len(rows),
                          test=len(test),**report),ensure_ascii=False))

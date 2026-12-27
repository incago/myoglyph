"""Normalize the generated synthetic session into vocabulary order for e2e.cpp."""
import sys
from pathlib import Path

root=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(root/'tools'))
from emg_recorder.session import ALPHABET,read

rows={}
for row,_ in read(root/'.build/fixture/test.jsonl'):
    if row['source']!='mock' or row['label'] in rows:
        raise ValueError('expected one synthetic clip per label')
    rows[row['label']]=row['packets']
for label in ALPHABET:
    for _,_,values in rows[label]:
        print(*values)

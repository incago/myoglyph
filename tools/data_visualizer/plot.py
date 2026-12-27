"""Self-contained local HTML scope. Only export channel range envelopes, never session identifiers."""
from pathlib import Path
import json
from emg_recorder.session import read

def render(path, output):
    rows=[]
    for d,f in read(path):
        wave=[]
        for ch in range(8):
            samples=[x for _,_,a in d["packets"] for x in a[ch::8]]
            mid=sum(samples)//len(samples)
            wave.append([[min(samples[i:i+4])-mid,max(samples[i:i+4])-mid] for i in range(0,1024,4)])
        rows.append([d["label"],d["source"],wave,f])
    if not rows:
        raise ValueError("empty session")
    page=Path(__file__).with_name("scope.html").read_text()
    with output.open('x',encoding='utf8') as out:
        out.write(page.replace('/*DATA*/[]',json.dumps(rows,separators=(',',':')).replace('<','\\u003c')))

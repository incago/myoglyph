"""End-to-end, synthetic-only personal adaptation experiment."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT/'tools'))
from emg_recorder.session import ALPHABET

BUILD=ROOT/'.build'
MODEL=BUILD/'fixture/model.g5s'


def lab(*args):
    result=subprocess.run([sys.executable,ROOT/'tools/lab.py',*args],capture_output=True,text=True)
    if result.returncode:
        raise ValueError(result.stderr)
    return result.stdout


def evaluate(directory,style,seed):
    writer='demo-'+style
    def capture(i,count):
        path=directory/(style+str(i)+'.jsonl')
        lab('strokes',path,'--session',style+str(i),'--labels',ALPHABET*count,
            '--writer',writer,'--style',style,'--mock','--seed',str(seed+i))
        return path

    def learn(out,offset,prior=None):
        return json.loads(lab('habits',out,'--writer',writer,'--confirmed','--model',MODEL,
                              '--train',capture(offset,5),'--validate',capture(offset+1,5),
                              '--test',capture(offset+2,20),*(['--previous',prior] if prior else [])))
    initial=directory/(style+'-1.g5h')
    latest=directory/(style+'-2.g5h')
    first=learn(initial,0)
    second=learn(latest,3,initial)
    first['patterns']=json.loads(initial.read_text())['patterns']
    second['patterns']=json.loads(latest.read_text())['patterns']
    assert first['trained']==120 and second['trained']==240 and second['version']==2
    check=['recognize','--mock','--model',MODEL,'--style',style,'--labels',ALPHABET*2,
           '--seed',str(seed+6)]
    baseline=lab(*check)
    personal=lab(*check,'--habits',latest,'--writer',writer)
    for a,b in zip(map(json.loads,baseline.splitlines()),map(json.loads,personal.splitlines()),strict=True):
        assert a['prediction']==b['base_prediction']
        assert (a['prediction'] is None)==(b['prediction'] is None)
        assert b['adapted']==(a['prediction']!=b['prediction'])
    return dict(style=style,seed=seed,first=first,second=second)


def main():
    with tempfile.TemporaryDirectory(dir=BUILD) as d:
        rows=[evaluate(Path(d),name,86000+i*100) for i,name in enumerate(('regular','fast','slow'))]
    for row in rows:
        result=row['second']['test']
        print(row['style'],result)
        assert result['personal']>=result['base'] and result['harmed']==0
    assert sum(r['second']['test']['fixed'] for r in rows)>0
    template=Path(__file__).with_name('habits.html').read_text()
    (BUILD/'habits.html').write_text(template.replace('__MOCK_DATA__',json.dumps(rows)))
    for row in rows:
        for key in ('first','second'):
            del row[key]['patterns']
    (BUILD/'habits-report.json').write_text(json.dumps(rows,indent=2)+'\n')


if __name__=='__main__':
    main()

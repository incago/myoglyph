"""End-to-end synthetic checks. No trainer library or physical bands."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile
from types import SimpleNamespace

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools'))
from trainer.worker import Problem,request
from emg_recorder import habits
from emg_recorder.strokes import ALPHABET,read_strokes

BUILD=ROOT/'.build'


def simulated(tmp,prior):
    # Mac-only CI has no browser. Use a new synthetic capture for its UI smoke test.
    capture=tmp/'demo.jsonl'
    subprocess.run([sys.executable,ROOT/'tools/lab.py','strokes',capture,'--mock','--style','fast',
        '--writer','demo-fast','--session','feedback-smoke','--seed','173913','--labels',ALPHABET*5],
        check=True,stdout=subprocess.DEVNULL)
    records=list(read_strokes(capture))
    batch=[(r['label'],(r['end_us']-r['start_us']+500)//1000,x) for r,x in records]
    obj=json.loads(prior.read_text())
    args=SimpleNamespace(model=BUILD/'fixture/model.g5s')
    for (row,_),(_,decision) in zip(records,habits.predictions(args,obj,batch)):
        if decision>=0 and ALPHABET[decision]!=row['label']:
            row.update(schema='glass5ide.feedback.1',confirmed=True,prediction=ALPHABET[decision],
                       profile=habits.digest(prior.with_suffix('.g5p').read_bytes()))
            return row
    raise AssertionError('expected an ambiguous synthetic stroke')


def main():
    mac=sys.argv[1:]==['--mac']
    with tempfile.TemporaryDirectory(dir=BUILD) as folder:
        tmp=Path(folder)
        def run(**fields):
            return request(tmp/'trainer',fields,lambda **event:None)

        uid=run(action='library')['profile']
        initial=run(action='habits',style='fast')['selected']
        home=tmp/'trainer'/uid/'habits'
        previous=home/initial/'profile.g5h'
        before=previous.read_bytes()
        row=simulated(tmp,previous) if mac else json.loads((BUILD/'feedback-browser.jsonl').read_text())
        data=tmp/'edits.jsonl'
        req=dict(action='habits',style='fast',previous=initial,feedback=str(data),confirmed=True)

        def reject(**overrides):
            try:
                run(**dict(req,**overrides))
            except Problem:
                return
            raise AssertionError('invalid feedback accepted')

        for changes in [dict(confirmed=False),dict(profile='0'*64),dict(writer='1'*64),
                        dict(source='recorded'),dict(label=row['prediction']),
                        dict(prediction=next(ch for ch in ALPHABET if ch not in (row['label'],row['prediction']))),
                        dict(features=[1]*64),dict(schema='glass5ide.stroke.1')]:
            data.write_text(json.dumps(dict(row,**changes))+'\n')
            reject()
        data.write_text(json.dumps(row)+'\n')
        reject(confirmed=False)
        reject(previous=None)
        assert len(run(action='library')['habits'])==1
        latest=run(**req)['habits'][0]
        report=latest['report']
        assert report['feedback']=={row['prediction']+' → '+row['label']:1}
        assert report['trained']==121 and report['test']['total']==480
        assert report['validation']['personal']>=report['validation']['prior']
        if report['selected']=='previous':
            assert (home/latest['id']/'profile.g5p').read_bytes()==previous.with_suffix('.g5p').read_bytes()
        reject(previous=latest['id'])
        data.write_text(json.dumps(dict(row,session='renamed'))+'\n')
        reject(previous=latest['id'])
        assert len(run(action='library')['habits'])==2 and previous.read_bytes()==before
        if mac:
            (BUILD/'feedback-smoke.jsonl').write_text(json.dumps(row)+'\n')
        print('PASS · reviewed corrections, immutable prior, binding, replay, duplicate rejection',report)


if __name__=='__main__':
    main()

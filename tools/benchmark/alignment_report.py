"""Paired synthetic evaluation across speeds. Output JSON; no device or profile."""
from collections import Counter
import json
from pathlib import Path
import subprocess
import sys

LAB=Path(__file__).resolve().parents[1]/'lab.py'
CASES=[('baseline',0),('rotation',50),('rotation',87),('motion',50),('motion',85),
       ('mixed',30),('mixed',50)]
METRICS=('correct','wrong','rejected','missed','extra','accepted_extra','faults')


def evaluate(duration,name,level):
    seed=13000+duration*8
    command=[sys.executable,LAB,'stress','--profile',name,'--level',str(level),
             '--duration',str(duration),'--seed',str(seed),'--repeat','8']
    data=json.loads(subprocess.check_output(command))
    profile=data['profiles'][name]
    failures=Counter()
    before,after=Counter(),Counter()
    for session in profile['sessions']:
        guard=session['guarded']
        if guard['fit']!='ready':
            failures[guard['fit']]+=1
            if guard['accepted_extra'] or guard['correct'] or guard['wrong']:
                raise ValueError('uncalibrated trial emitted a prediction')
            continue
        before.update({key:session[key] for key in METRICS})
        after.update({key:guard[key] for key in METRICS})
    return dict(duration=duration,profile=name,level=level,seed=seed,repeat=data['repeat'],
                model_sha256=data['model_sha256'],before=profile['totals'],after=profile['guarded_totals'],
                fit_failures=failures,ready_only=dict(before=before,after=after))


def main():
    results=[evaluate(d,name,level) for d in (32,55,82) for name,level in CASES]
    if len({row['model_sha256'] for row in results})!=1:
        raise ValueError('model changed during paired tests')
    print(json.dumps(dict(schema='glass5ide.alignment.1',source='mock',runs=results),indent=2))


if __name__=='__main__':
    main()

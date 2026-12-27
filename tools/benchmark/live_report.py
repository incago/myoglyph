"""New synthetic captures only. Repeat each set under 15 paired perturbations."""
import subprocess
import sys
import tempfile
from pathlib import Path

root=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(root/'tools'))
from emg_recorder.strokes import ALPHABET,read_strokes


def main():
    build=root/'.build'
    binary=build/'live-report'
    subprocess.run(['c++','-std=c++17','-O2','-Ifirmware/components','-I.build/fixture',
                    'tools/benchmark/live_report.cpp','-o',binary],cwd=root,check=True)
    rows=[]
    with tempfile.TemporaryDirectory(dir=build) as folder:
        for seed in range(92300,92320):
            path=Path(folder)/f'{seed}.jsonl'
            subprocess.run([sys.executable,root/'tools/lab.py','strokes',path,'--mock',
                            '--session',f'live-{seed}','--style','fast','--seed',str(seed),
                            '--labels',ALPHABET*4],check=True,stdout=subprocess.DEVNULL)
            for row,x in read_strokes(path):
                ms=(row['end_us']-row['start_us']+500)//1000
                rows.append(' '.join(map(str,[ALPHABET.index(row['label']),ms,*x])))
    report=subprocess.run([binary],input='\n'.join(rows),text=True,capture_output=True,check=True)
    results=[list(map(int,line.split())) for line in report.stdout.splitlines()]
    assert len(results)==300
    print('shift eighths | time % | deferred sets | scored | fixed | aligned | live | harmed by tempo | rejected')
    for q in (-8,-4,0,4,8):
        for rate in (75,100,150):
            trials=[r for r in results if r[:2]==[q,rate]]
            print(q,rate,sum(not r[2] for r in trials),*(sum(r[i] for r in trials) for i in range(2,8)))
    print('all',sum(not r[2] for r in results),*(sum(r[i] for r in results) for i in range(2,8)))


if __name__=='__main__':
    main()

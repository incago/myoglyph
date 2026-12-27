"""Prepare synthetic diagnostic inputs. Never put user profiles in the shared fixture."""
import argparse
from pathlib import Path
import subprocess
import sys
import tempfile
from types import SimpleNamespace
from emg_recorder import habits
from emg_recorder.portable_habits import encode,verify
from emg_recorder.strokes import ROOT,ALPHABET,read_strokes

FIX=ROOT/'.build/fixture'
MODEL=FIX/'model.g5s'


def array(name,data):
    return 'inline constexpr uint8_t '+name+'[]={'+','.join(map(str,data))+'};\n'


def fixture(folder):
    def lab(*args):
        subprocess.run([sys.executable,ROOT/'tools/lab.py',*args],check=True,stdout=subprocess.DEVNULL)
    paths=[]
    for i,n in enumerate((5,5,4)):
        path=folder/f'{i}.jsonl'
        lab('strokes',path,'--mock','--session',f'profile-{i}','--writer','demo-fast',
            '--style','fast','--seed',str(86100+i),'--labels',ALPHABET*n)
        paths.append(path)
    profile=folder/'demo.g5h'
    lab('habits',profile,'--confirmed','--model',MODEL,'--writer','demo-fast',
        '--train',paths[0],'--validate',paths[1],'--test',paths[2])
    args=SimpleNamespace(model=MODEL,writer='demo-fast')
    obj=habits.load(profile,habits.binding(args,'mock'))
    data=encode(obj)
    verify(data,MODEL,args.writer)
    rows=[]
    for row,x in read_strokes(paths[2]):
        ms=(row['end_us']-row['start_us']+500)//1000
        rows.append('{%d,%d,{%s}}'%(ALPHABET.index(row['label']),ms,','.join(map(str,x))))
    header=array('modelID',data[8:40])+array('demoWriter',data[40:72])
    header+='inline constexpr Sample samples[]={\n'+',\n'.join(rows)+'};\n'
    (FIX/'habit_samples.hpp').write_text(header)
    (FIX/'habit_demo.hpp').write_text(array('packed',data))
    (FIX/'demo-fast.g5p').write_bytes(data)
    print('Synthetic G5P1',obj['report']['test'])


def main():
    p=argparse.ArgumentParser()
    p.add_argument('--fixture',action='store_true')
    p.add_argument('--profile',type=Path)
    p.add_argument('--writer')
    p.add_argument('--output',type=Path)
    a=p.parse_args()
    if a.fixture:
        if a.profile or a.writer or a.output:
            p.error('fixture takes no personal input')
        with tempfile.TemporaryDirectory(dir=ROOT/'.build') as tmp:
            fixture(Path(tmp))
        return
    if not (a.profile and a.writer and a.output):
        p.error('pass --profile, --writer and --output')
    if a.profile.suffix=='.g5h':
        profile=habits.load(a.profile,habits.binding(SimpleNamespace(model=MODEL,writer=a.writer),'mock'))
        data=encode(profile)
    else:
        data=a.profile.read_bytes()
    verify(data,MODEL,a.writer)
    if a.output==ROOT/'.build/profile-input/local_habit.hpp':
        a.output.write_text(array('packed',data)+array('localWriter',bytes.fromhex(habits.identity(a.writer))))
        return
    if a.output.suffix!='.g5p':
        p.error('expected .g5p output')
    with a.output.open('xb') as f:
        f.write(data)


if __name__=='__main__':
    try:
        main()
    except (ValueError,KeyError,TypeError,OSError) as e:
        raise SystemExit(str(e))

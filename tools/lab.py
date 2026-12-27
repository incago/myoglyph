#!/usr/bin/env python3
import argparse
import os
from pathlib import Path
import sys
import subprocess
from emg_recorder.session import ALPHABET,save,examples,batches

def segment(args):
    binary=Path(__file__).resolve().parents[1]/'.build'/'segment'
    if not binary.is_file():
        raise ValueError("run ./scripts/test.sh to build the EMG analyzer")
    source='mock' if args.mock else 'recorded'
    with subprocess.Popen([binary,source,str(args.notch)],stdin=subprocess.PIPE,text=True) as worker:
        try:
            if not args.mock:
                for seq,us,values in batches(sys.stdin):
                    if any(type(n) is not int or not 0<=n<2**64 for n in (seq,us)):
                        raise ValueError("invalid counters")
                    if any(type(x) is not int or not 0<=x<=65535 for x in values):
                        raise ValueError("invalid ADC")
                    print(seq,us,*values,file=worker.stdin)
        except (KeyError,TypeError,ValueError,OSError):
            worker.kill()
            raise ValueError("invalid or interrupted continuous EMG stream") from None
    if worker.returncode:
        raise ValueError("no valid calibration or analyzer failure")

def main():
    os.umask(0o077)
    parser=argparse.ArgumentParser(description="MyoGlyph · StickS3 personal EMG lab")
    sub=parser.add_subparsers(dest='command',required=True)
    for cmd in ('mock','record','import'):
        p=sub.add_parser(cmd)
        p.add_argument('output',type=Path)
        p.add_argument('--session',required=True)
        p.add_argument('--labels',default=ALPHABET if cmd=='mock' else None,required=cmd!='mock')
        p.add_argument('--repeat',type=int,default=1)
        p.add_argument('--seed',type=int,default=1)
        if cmd!='mock':
            p.add_argument('--format-confirmed',action='store_true',required=True)
    from emg_recorder import wear
    wear.register(sub)
    from emg_recorder import habits
    habits.register(sub)
    p=sub.add_parser('segment')
    source=p.add_mutually_exclusive_group(required=True)
    source.add_argument('--mock',action='store_true')
    source.add_argument('--format-confirmed',action='store_true')
    p.add_argument('--notch',type=int,choices=(0,50,60),default=60)
    p=sub.add_parser('train-english',help='fit and evaluate a G5E1 handwriting model')
    p.add_argument('--writer',required=True)
    p.add_argument('--train',type=Path,nargs='+',required=True)
    p.add_argument('--test',type=Path,nargs='+',required=True)
    p.add_argument('--out',type=Path,required=True)
    p.add_argument('--min-gap',type=int,default=15)
    p=sub.add_parser('strokes')
    p.add_argument('--english',action='store_true')
    p.add_argument('--repeat',type=int,default=1)
    source=p.add_mutually_exclusive_group(required=True)
    source.add_argument('--mock',action='store_true')
    source.add_argument('--format-confirmed',action='store_true')
    p.add_argument('output',type=Path)
    p.add_argument('--labels')
    p.add_argument('--session',required=True)
    p.add_argument('--seed',type=int,default=1)
    p.add_argument('--writer')
    p.add_argument('--style',choices=['regular','fast','slow'],default='regular')
    p=sub.add_parser('recognize')
    p.add_argument('--english',action='store_true')
    p.add_argument('--writer')
    p.add_argument('--style',choices=['regular','fast','slow'],default='regular')
    p.add_argument('--habits',type=Path)
    p.add_argument('--align',nargs=2,type=Path,metavar=('REFERENCE','WORN'),
                   help='separate ordered ㅎㅏㄴㄱㅡㄹ stroke sessions for automatic channel alignment')
    source=p.add_mutually_exclusive_group(required=True)
    source.add_argument('--mock',action='store_true')
    source.add_argument('--format-confirmed',action='store_true')
    p.add_argument('--model',type=Path,required=True)
    p.add_argument('--labels',help='synthetic signal only')
    p.add_argument('--seed',type=int,default=750)
    p=sub.add_parser('train')
    p.add_argument('--strokes',action='store_true')
    p.add_argument('--train',nargs='+',required=True)
    p.add_argument('--test',nargs='+',required=True)
    p.add_argument('--calibrate',nargs='+',help='Independent labelled sessions with known and unknown jamo')
    p.add_argument('--out',type=Path,required=True)
    p.add_argument('--epochs',type=int,default=60)
    p.add_argument('--arch',choices=('cnn','tcn'),default='cnn')
    p.add_argument('--augment',action='store_true')
    p.add_argument('--min-gap',type=int,default=0,help='Minimum relative top-two gap, 0..100')
    p=sub.add_parser('view')
    p.add_argument('path')
    p.add_argument('output',type=Path)
    args=parser.parse_args()
    if getattr(args,'epochs',1)<1 or getattr(args,'repeat',1)<1:
        parser.error('repeat and epochs must be positive')
    if args.command=='habits':
        habits.fit(args)
    elif args.command=='stress':
        wear.stress(args)
    elif args.command=='segment':
        segment(args)
    elif args.command in ('strokes','recognize'):
        if args.command=='recognize' and not args.labels and not args.english:
            args.labels='ㅎㅏㄴㄱㅡㄹ'
        from emg_recorder.strokes import extract
        extract(args)
    elif args.command=='train-english':
        from model_training.english import train
        train(args)
    elif args.command=='train':
        from model_training.train import train
        train(args)
    elif args.command=='view':
        from data_visualizer.plot import render
        render(args.path,args.output)
    else:
        save(args.output,args.session,'mock' if args.command=='mock' else 'recorded',examples(args,sys.stdin))
        print('Saved',args.output)

if __name__=='__main__':
    try:
        main()
    except (ValueError,KeyError,TypeError,OSError) as exc:
        raise SystemExit(str(exc))

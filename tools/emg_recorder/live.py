"""Optional macOS adapter. Only an already enrolled and verified session can stream."""
import argparse
import asyncio
from getpass import getpass
import os
from pathlib import Path
from uuid import UUID
from meta_neural_py import Band, Streams, EMGBatch, Discontinuity
if __package__:
    from .session import ALPHABET, writer
else:
    from session import ALPHABET, writer

async def capture(band,labels,append,guide=None):
    if not band.band_verified:
        raise ValueError("Band verification required")
    async with band.subscribe(Streams(gestures=False,emg=True)) as events:
        if not band.emg_configuration or not band.emg_configuration.supported:
            raise ValueError("Unsupported or unconfirmed EMG format")
        for label in labels:
            if guide:
                guide(label,"prepare")
            else:
                print(f"준비  {label}  ·  2초",flush=True)
            window=[]
            for i in range(320):
                event=await asyncio.wait_for(anext(events),timeout=3)
                if isinstance(event,Discontinuity) or not isinstance(event,EMGBatch) or not band.band_verified:
                    raise ValueError("Stream interrupted")
                if i==255:
                    if guide:
                        guide(label,"write")
                    else:
                        print(f"쓰기  {label}  ·  0.5초",flush=True)
                if i>=256:
                    window.append([event.sequence,event.timestamp,[v for row in event.values for v in row]])
            append(label,window)

async def main(args):
    if args.repeat<1 or not args.labels or not set(args.labels)<=set(ALPHABET):
        raise ValueError("Invalid labels")
    device=str(UUID(getpass("기존에 등록한 본인 밴드 UUID (화면에 숨김) ")))
    with writer(args.output,args.session,'recorded') as append:
        async with Band(device) as band:
            await capture(band,args.labels*args.repeat,append)
    print("수집 완료")

if __name__=='__main__':
    os.umask(0o077)
    p=argparse.ArgumentParser()
    p.add_argument("output",type=Path)
    p.add_argument("--session",required=True)
    p.add_argument("--labels",required=True)
    p.add_argument("--repeat",type=int,default=1)
    try:
        asyncio.run(main(p.parse_args()))
    except (Exception,KeyboardInterrupt) as exc:
        raise SystemExit(f"수집 중단 ({type(exc).__name__}). 마지막으로 완료된 구간까지 확인하세요.") from None

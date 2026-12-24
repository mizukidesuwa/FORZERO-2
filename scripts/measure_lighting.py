"""Observe cross-fades with identical inputs at adjacent in-game minutes.

Save unmodified client frames and report RGB differences. This is a review
aid, not a threshold, nor a replacement for moving footage.
"""
from __future__ import annotations

import argparse
import json
from pathlib import Path
import struct
import subprocess

from runtime_content import ROOT, checked, MAPS


def channels(path: Path):
    bmp=path.read_bytes()
    offset,=struct.unpack_from("<I",bmp,10)
    w,h,_,bits=struct.unpack_from("<iiHH",bmp,18)
    if bmp[:2]!=b"BM" or bits not in (24,32) or w!=960 or abs(h)!=540:
        raise ValueError("Unexpected capture format "+str(path))
    data=bmp[offset:offset+w*abs(h)*(bits//8)]
    return b"".join(data[i::bits//8] for i in range(3))


def inspect(build,site):
    out=build/"light-review"/site
    out.mkdir(parents=True,exist_ok=True)
    summary=[]
    for hour in (9,15):
        previous=None
        for t in range(60*hour-2,60*hour+3):
            folder=out/str(t)
            folder.mkdir(exist_ok=True)
            time=f"{t//60:02d}:{t%60:02d}"
            with (folder/"capture.log").open("wb") as log:
                subprocess.run([checked(build/"FORZERO 2.exe"),"--no-audio","--map="+site,"--width=960",
                    "--height=540","--present-mode=immediate","--camera=third","--quality=clear",
                    "--weather=day","--time="+time,"--script-inputs=baselines/hk-dam-r5/drive_inputs.jsonl",
                    "--capture-dir="+folder.as_posix(),"--capture-ticks=360","--exit-after-ticks=360","--trace-camera"],
                    check=True,cwd=ROOT,stdout=log,stderr=subprocess.STDOUT,timeout=60,
                    creationflags=getattr(subprocess,"CREATE_NO_WINDOW",0))
            if "time="+time not in (folder/"capture.log").read_text(encoding="utf8",errors="replace"):
                raise ValueError("Capture did not use selected time")
            rgb=channels(folder/"frame-01-tick360.bmp")
            if previous is not None:
                error=sum(abs(a-b) for a,b in zip(rgb,previous,strict=True))/len(rgb)
                summary.append({"minute":time,"mean_absolute_byte_delta":error})
                print(site,time,round(error,4),flush=True)
            previous=rgb
    (out/"observations.json").write_text(json.dumps(summary,indent=2),encoding="utf-8")


if __name__=="__main__":
    p=argparse.ArgumentParser()
    p.add_argument("--build",type=Path,default=ROOT/"build")
    p.add_argument("--map",choices=MAPS,default="shunde")
    args=p.parse_args()
    inspect(args.build.resolve(),args.map)

"""Record consecutive native frames and sample-accurate in-game audio.

The fixed-step driver emits two physics steps per video frame. Readback
and offline encoding times are not measurements of interactive performance.
"""
from __future__ import annotations

import argparse
from array import array
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory

from runtime_content import ROOT, checked, digest
from verify import FLAGS

# map, location, sun time, sky, vehicle, camera, first video frame, count, HUD
SHOTS=[
    ("tai-tam-tuk","香港大潭水坝","12:00","clear","bike","third",0,270,True),
    ("yuehai","深圳粤海","06:00","clear","bike","first",84,270,False),
    ("shunde","顺峰山","07:00","clear","bike","side",140,210,False),
    ("shunde2","栖霭湖","06:00","clear","bike","third",78,300,False),
    ("zzu","郑州大学","12:00","clear","trail","third",30,228,True),
    ("whut","武汉理工大学","17:55","clear","trail","third",90,192,True),
    ("gdut","广东工业大学","21:00","showers","trail","third",72,240,False),
    ("bloomsbury","伦敦布卢姆斯伯里","20:15","clear","bike","third",60,240,True),
    ("tai-tam-tuk","大坝阵雨","14:00","showers","bike","first",238,240,False),
    ("tai-tam-tuk","日落山弯","18:00","clear","bike","third",734,336,False),
]
FPS=60
RATE=48000
SAMPLES=RATE//FPS


def ffmpeg(path):
    if path: return checked(path)
    if name:=shutil.which("ffmpeg"): return Path(name)
    local=ROOT/"build/media-tools/imageio_ffmpeg/binaries"
    if name:=next(local.glob("ffmpeg-*.exe"),None): return checked(name)
    raise FileNotFoundError("Use --ffmpeg with an H.264 and AAC enabled FFmpeg")


def record(encoder:Path,build:Path,w:int,h:int,output:Path):
    exe=checked(build/"FORZERO 2.exe")
    source="baselines/hk-dam-r5/drive_inputs.jsonl"
    output.parent.mkdir(exist_ok=True,parents=True)
    chapters=[";FFMETADATA1","title=FORZERO 2　八地骑行"]
    frames=0
    audio=array("f")
    scenes=[]
    base=[str(encoder),"-hide_banner","-loglevel","error","-y"]
    with TemporaryDirectory(dir=output.parent,prefix="movie-") as tmp:
        tmp=Path(tmp)
        video=tmp/"video.mp4"
        stream=subprocess.Popen([*base,"-f","image2pipe","-framerate",str(FPS),"-c:v","bmp","-i","pipe:0",
            "-an","-vf","scale=out_color_matrix=bt709:out_range=tv,format=yuv420p","-colorspace","bt709",
            "-color_primaries","bt709","-color_trc","bt709","-c:v","libx264","-threads","4",
            "-crf","16","-preset","fast","-g",str(FPS*2),video],cwd=ROOT,stdin=subprocess.PIPE,creationflags=FLAGS)
        try:
            for index,(site,title,clock,sky,vehicle,camera,start,count,hud) in enumerate(SHOTS):
                ticks=range(2*start+2,2*(start+count)+1,2)
                print("Record",site,clock,vehicle,count,flush=True)
                chapters.extend(["[CHAPTER]",f"TIMEBASE=1/{FPS}",f"START={frames}",f"END={frames+count}",
                                 "title="+title])
                with TemporaryDirectory(dir=tmp,prefix="frames-") as directory:
                    d=Path(directory)
                    log=output.parent/f"shot-{index+1:02d}.log"
                    args=[exe,"--no-audio","--capture-ride","--script-inputs="+source,
                          f"--width={w}",f"--height={h}","--map="+site,"--vehicle="+vehicle,"--camera="+camera,
                          "--sky="+sky,"--time="+clock,"--quality=clear","--present-mode=immediate",
                          "--capture-dir="+d.as_posix(),"--capture-ticks="+",".join(map(str,ticks)),
                          "--exit-after-ticks="+str(ticks[-1])]
                    if hud: args.append("--capture-hud")
                    with log.open("wb") as out:
                        proc=subprocess.run(args,cwd=ROOT,stdout=out,stderr=subprocess.STDOUT,timeout=360,creationflags=FLAGS)
                    if proc.returncode: raise RuntimeError("Capture failed. See "+str(log))
                    raw=array("f",(d/"ride.f32").read_bytes())
                    if len(raw)!=(start+count)*SAMPLES: raise ValueError("Audio length mismatch")
                    sample=raw[start*SAMPLES:]
                    # Short de-click on either side of a cut, without changing duration.
                    for i in range(RATE//50):
                        fade=i/(RATE//50)
                        sample[i]*=fade
                        sample[-1-i]*=fade
                    audio.extend(sample)
                    frame_hash=hashlib.sha256()
                    for n,tick in enumerate(ticks,start=1):
                        data=(d/f"frame-{n:02d}-tick{tick}.bmp").read_bytes()
                        if int.from_bytes(data[18:22],"little")!=w or abs(int.from_bytes(data[22:26],"little",signed=True))!=h:
                            raise ValueError("Unexpected capture dimensions")
                        frame_hash.update(data)
                        stream.stdin.write(data)
                    scenes.append(dict(map=site,title=title,time=clock,sky=sky,vehicle=vehicle,camera=camera,
                                  hud=hud,firstTick=ticks[0],lastTick=ticks[-1],frame=frames,frames=count,
                                  nativeBmpStreamSHA256=frame_hash.hexdigest()))
                    frames+=count
            stream.stdin.close()
            if stream.wait(timeout=180): raise RuntimeError("Video encoding failed")
        finally:
            if stream.poll() is None:
                stream.terminate()
                stream.wait(timeout=15)
        peak=max(map(abs,audio))
        if not peak or len(audio)!=frames*SAMPLES: raise ValueError("Empty or misaligned audio")
        gain=.70/peak
        pcm=tmp/"mix.f32"
        if sys.byteorder=="big": audio.byteswap()
        pcm.write_bytes(audio.tobytes())
        info=tmp/"chapters.txt"
        info.write_text("\n".join(chapters)+"\n",encoding="utf-8")
        result=tmp/"ride.mp4"
        subprocess.run([*base,"-i",video,"-f","f32le","-ar",str(RATE),"-ac","1","-i",pcm,
                        "-f","ffmetadata","-i",info,"-map","0:v","-map","1:a","-map_metadata","2",
                        "-map_chapters","2","-c:v","copy","-af",f"volume={gain}","-c:a","aac",
                        "-b:a","160k","-movflags","+faststart",result],check=True,creationflags=FLAGS)
        subprocess.run([*base,"-xerror","-i",result,"-map","0:v","-map","0:a","-f","null",os.devnull],
                       check=True,creationflags=FLAGS)
        result.replace(output)
        manifest=dict(size=[w,h],fps=FPS,frames=frames,seconds=frames/FPS,audioRate=RATE,gain=gain,
                      inputSHA256=digest(ROOT/source),sha256=digest(output),scenes=scenes)
        output.with_suffix(".json").write_text(json.dumps(manifest,indent=2,ensure_ascii=False),encoding="utf-8")
        print(output,frames,"frames",frames/FPS,"seconds",output.stat().st_size,"bytes")


if __name__=="__main__":
    parser=argparse.ArgumentParser()
    parser.add_argument("--ffmpeg",type=Path)
    parser.add_argument("--build",type=Path,default=ROOT/"build")
    parser.add_argument("--height",type=int,choices=[540,720,900,1080],default=1080)
    args=parser.parse_args()
    record(ffmpeg(args.ffmpeg),args.build,args.height*16//9,args.height,ROOT/"build/ride-film/FORZERO-2-ride.mp4")

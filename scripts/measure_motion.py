"""Measure identical native rides. Samples are observations, never assertions on FPS."""
from __future__ import annotations

import argparse
import json
from pathlib import Path
import re
import subprocess
import statistics
from runtime_content import MAPS, ROOT, checked

OUT = ROOT/"build/motion"


def run(directory, label, weather, quality, scale, size, adapter, repeat, gpu="off", capture=False,
        site="tai-tam-tuk", clock=None, fxaa=None, visible=False):
    exe=checked(ROOT/directory/"FORZERO 2.exe")
    report=OUT/label
    report.mkdir(exist_ok=True,parents=True)
    name=f"{adapter}-{size[0]}-{weather}-{quality}-{scale}-{gpu}-{repeat}"
    if clock or site!="tai-tam-tuk": name+="-"+site+"-"+(clock or "12:00").replace(":","")
    args=[exe,"--map="+site,"--vehicle=bike","--no-audio",
          "--script-inputs=tools/render/ride.jsonl","--camera=third",
          "--present-mode=immediate","--weather="+weather,
          "--warmup-frames=120","--exit-after-frames=1221",
          f"--width={size[0]}",f"--height={size[1]}"]
    if quality!="legacy": args.append("--visible" if visible else "--headless")
    if clock: args+=["--time="+clock]
    if quality!="legacy": args += ["--quality="+quality,"--render-scale="+str(scale)]
    if fxaa:
        name+="-fxaa-"+fxaa
        args+=["--fxaa="+fxaa,"--isolate-script-input"]
    if gpu!="off": args+=["--profile-gpu="+gpu]
    if adapter=="low": args+=["--low-power"]
    if capture:
        (report/name).mkdir(exist_ok=True)
        args.extend(["--capture-dir="+(report/name).as_posix(),"--capture-ticks=360,620,1500,1950,2200,2440"])
    result=subprocess.run(args,cwd=ROOT,timeout=240,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,
                          creationflags=getattr(subprocess,"CREATE_NO_WINDOW",0))
    log=result.stdout.decode("utf-8",errors="replace")
    (report/(name+".log")).write_text(log,encoding="utf-8")
    if result.returncode or "exited cleanly" not in log: raise RuntimeError(name+" "+log[-500:])
    stats={m[1]:float(m[2]) for m in re.finditer(r"\b(\w+)=([0-9]+(?:\.[0-9]+)?)(?:ms|MiB)?(?=[\s\]])",log)}
    device=re.search(r"adapter=\[([^\]]+)\]",log)
    present=re.search(r"\bpresent=(\w+)",log)
    if clock and "time="+clock+" " not in log: raise RuntimeError("Unexpected time of day. See "+name)
    if fxaa and (f" fxaaQuality={fxaa} " not in log or stats.get("ticks")!=2442):
        raise RuntimeError("Unexpected FXAA level or ride duration. See "+name)
    summary={"adapter":device[1] if device else "unknown","size":size,"weather":weather,
             "map":site,"time":clock or "12:00","present":present[1] if present else "unknown",
             "quality":quality,"scale":scale,"mode":gpu,"stats":stats,"captures":capture}
    if fxaa: summary["fxaa"]=fxaa
    print(name,summary["adapter"],summary["present"],"mean/p95/p99",stats["mean"],stats["p95"],stats["p99"],flush=True)
    return summary


if __name__=="__main__":
    p=argparse.ArgumentParser()
    p.add_argument("--visible",action="store_true",help="Measure native presentation, required for legacy clients")
    p.add_argument("--build",default="build")
    p.add_argument("--name",default="current")
    p.add_argument("--quality",default="clear",help="Comma-separated presets, legacy is an unmodified executable")
    p.add_argument("--fxaa",choices=("off","low","medium","high","ultra","all"))
    p.add_argument("--scale",type=int,default=100)
    p.add_argument("--width",type=int,default=1600)
    p.add_argument("--height",type=int,default=900)
    p.add_argument("--adapter",choices=("high","low"),default="low")
    p.add_argument("--repeat",type=int,default=3)
    p.add_argument("--gpu",choices=("off","frame","stages"),default="off")
    p.add_argument("--weather",default="day,rain")
    p.add_argument("--time",help="Use a fixed time, e.g. 18:00")
    p.add_argument("--map",choices=MAPS,default="tai-tam-tuk")
    p.add_argument("--capture",action="store_true")
    options=p.parse_args()
    if "legacy" in options.quality.split(",") and not options.visible:
        p.error("Legacy clients require --visible because they may open a window")
    if options.fxaa and "legacy" in options.quality.split(","):
        p.error("--fxaa requires a build with FXAA levels")
    levels=("off","low","medium","high","ultra") if options.fxaa=="all" else (options.fxaa,)
    if options.time and not re.fullmatch(r"(?:[01][0-9]|2[0-3]):[0-5][0-9]",options.time):
        p.error("--time expects HH:MM")
    if not re.fullmatch(r"[\w-]+",options.name): raise ValueError("Invalid report folder")
    rows=[]
    for i in range(options.repeat):
        for weather in options.weather.split(","):
            for quality in options.quality.split(","):
                for level in levels:
                    rows.append(run(options.build,options.name,weather,quality,options.scale,
                            [options.width,options.height],options.adapter,i,options.gpu,options.capture,options.map,options.time,level,options.visible))
                    (OUT/options.name/"report.json").write_text(json.dumps(rows,indent=2),encoding="utf-8")
    for quality in options.quality.split(","):
        for weather in options.weather.split(","):
            for level in levels:
                group=[r["stats"] for r in rows if r["quality"]==quality and r["weather"]==weather and r.get("fxaa")==level]
                print(quality,weather,level or "",{k:statistics.median(r[k] for r in group) for k in ("mean","p50","p95","p99")})

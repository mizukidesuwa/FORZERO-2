"""Bundle unedited, aligned frame pairs and aggregate motion observations offline.

Run with --capture to compare the native standard and clear presets. Performance rows are optional. A matching native
before/after pair must use the same device, resolution, tick count and mode.
Never turn frame times into pass/fail thresholds.
"""
from __future__ import annotations
import argparse
from collections import defaultdict
import json
from pathlib import Path
import math
import statistics
import shutil
from zipfile import ZipFile, ZIP_DEFLATED, ZIP_STORED

from runtime_content import ROOT, MAPS, checked, digest
from release_version import COMPARISON
from render_samples import capture

MOTION=ROOT/"build/motion"
SCENES=ROOT/"build/native-scenes"
TICKS=(120,360,720)
PRESETS=("standard","clear")
LIGHTING={"day":("12:00","clear"),"rain":("12:00","rain"),"sunset":("17:50","cloudy"),"night":("21:00","clear")}
NAMES={"tai-tam-tuk":"香港大潭水坝","bloomsbury":"伦敦布卢姆斯伯里","yuehai":"深圳大学粤海校区",
       "whut":"武汉理工大学","shunde":"顺峰山公园","shunde2":"栖霭湖","gdut":"广东工业大学","zzu":"郑州大学"}
TIMES=("mean","p50","p95","p99")


def load(path):
    return json.loads(checked(path).read_text(encoding="utf-8"))


def measure(groups):
    rows=[]
    for (adapter,device,quality,weather,size,ticks),sample in groups.items():
        metrics={k:round(statistics.median(s[k] for s in sample),3) for k in TIMES}
        rows.append(dict(adapter=adapter,device=device,quality=quality,weather=weather,
                         size=size,ticks=ticks,repeat=len(sample),**metrics))
    return rows


def comparisons(after):
    groups=defaultdict(list)
    for tag,key in [("before","previous"),(after,"")]:
        for adapter in ("low","high"):
            src=MOTION/f"{tag}-{adapter}"/"report.json"
            if not src.is_file(): continue
            for r in load(src):
                if r["captures"] or r["mode"]!="off" or r["scale"]!=100: continue
                if r.get("map","tai-tam-tuk")!="tai-tam-tuk" or r.get("time","12:00")!="12:00": continue
                stats=r["stats"]
                device=r["adapter"]
                group=(adapter,device,key or r["quality"],r["weather"],tuple(r["size"]),int(stats["ticks"]))
                groups[group].append(stats)
    rows=measure(groups)
    for row in rows:
        if row["quality"] not in ("standard","clear","ultra","economy"): continue
        old=next((r for r in rows if r["quality"]=="previous" and all(row[k]==r[k]
                  for k in ("device","adapter","weather","size","ticks"))),None)
        if old:
            row["delta"]={k:round(100*(row[k]/old[k]-1),1) for k in TIMES}
    return rows


def capture_pairs(build, sites, lighting):
    SCENES.mkdir(parents=True,exist_ok=False)
    rows=[]
    for site in sites:
        for weather in (LIGHTING if lighting else ("day","rain")):
            clock,sky=LIGHTING[weather]
            traces=[]
            for preset in PRESETS:
                dest=SCENES/site/weather/preset
                capture(build,dest,site,[],clock,sky,TICKS,size=(1600,900),low_power=False,quality=preset)
                poses=[json.loads(line) for line in checked(dest/"motion.jsonl").read_text(encoding="utf8").splitlines()]
                if [p["tick"] for p in poses]!=list(range(2,TICKS[-1]+1,2)):
                    raise ValueError(f"Incomplete motion trace in {dest}")
                if "quality="+preset not in (dest/"capture.log").read_text(encoding="utf8",errors="replace"):
                    raise ValueError(f"Unexpected quality preset in {dest}")
                traces.append(poses)
            def deviation(field):
                diffs=[math.dist(a[field],b[field]) for a,b in zip(*traces,strict=True)]
                if any(not d<=1e-6 for d in diffs):
                    raise ValueError(f"Unaligned {field} for {site}/{weather}")
                peak=max(diffs)
                return dict(max=peak,mean=statistics.mean(diffs),tick=2*(1+diffs.index(peak)))
            rows.append(dict(id=site,weather=weather,presets=PRESETS,images=TICKS,frames=len(poses),
                             eyeMetres=deviation("eye"),backVector=deviation("back"),
                             positionMetres=deviation("position"),travel=poses[-1]["travel"]))
    (SCENES/"report.json").write_text(json.dumps(rows,indent=2)+"\n",encoding="utf8")


def paired_images(rows):
    if not isinstance(rows,list) or not rows:
        raise ValueError("Missing native comparison sequences")
    seen=defaultdict(set)
    pictures=[]
    for row in rows:
        if (not isinstance(row,dict) or row.get("presets")!=list(PRESETS) or
                row.get("images")!=list(TICKS) or row.get("frames")!=TICKS[-1]//2):
            raise ValueError("Re-capture native preset pairs with --capture")
        site,weather=row.get("id"),row.get("weather")
        if site not in MAPS or weather not in LIGHTING or weather in seen[site]:
            raise ValueError(f"Unknown or duplicate scene {site}/{weather}")
        seen[site].add(weather)
        for key in ("eyeMetres","backVector","positionMetres"):
            peak=row.get(key,{}).get("max")
            if type(peak) not in (float,int) or not 0<=peak<=1e-6:
                raise ValueError(f"Unaligned {key} for {site}/{weather}")
        paths=[[f"{site}/{weather}/{mode}/frame-{n:02d}-tick{tick}.bmp" for mode in PRESETS]
               for n,tick in enumerate(TICKS,start=1)]
        row["paths"]=paths
        pictures.extend(name for pair in paths for name in pair)
    if (any(weather!=seen[rows[0]["id"]] for weather in seen.values())
            or seen[rows[0]["id"]] not in (set(LIGHTING),{"day","rain"})):
        raise ValueError("Incomplete lighting coverage")
    return pictures


def make(bundle: bool,after: str,include_film=False,delivery=ROOT/"build/delivery"):
    rows=load(SCENES/"report.json")
    pictures=paired_images(rows)
    names=dict.fromkeys(row["id"] for row in rows)
    for name in pictures: checked(SCENES/name)
    metrics=comparisons(after)
    data={"scenes":rows,"names":{k:NAMES[k] for k in names},"metrics":metrics}
    if include_film:
        source=ROOT/"build/ride-film/FORZERO-2-ride.mp4"
        info=load(source.with_suffix(".json"))
        if info["sha256"]!=digest(source): raise ValueError("Video and chapters do not match")
        data["film"]=info
        for directory in (SCENES,delivery):
            directory.mkdir(parents=True,exist_ok=True)
            copy=directory/source.name
            shutil.copyfile(source,copy.with_suffix(".tmp"))
            copy.with_suffix(".tmp").replace(copy)
        pictures.append(source.name)
    template=Path(__file__).with_name("motion_report.html").read_text(encoding="utf-8")
    html=template.replace("/*__DATA__*/",json.dumps(data,ensure_ascii=False).replace("</","<\\/"))
    (SCENES/"index.html").write_text(html,encoding="utf-8")
    (SCENES/"timings.json").write_text(json.dumps(metrics,indent=2),encoding="utf-8")
    print(SCENES/"index.html",len(pictures)//2,"pairs",sum(r["frames"] for r in rows),"poses")
    print("max eye error (m)",max(r["eyeMetres"]["max"] for r in rows))
    for r in metrics: print(r["adapter"],r["quality"],r["weather"],r["repeat"],r["mean"],r["p95"],r.get("delta",""))
    if bundle:
        out=delivery/(COMPARISON+".zip")
        out.parent.mkdir(exist_ok=True,parents=True)
        temp=out.with_suffix(".tmp")
        with ZipFile(temp,"w",compression=ZIP_DEFLATED,compresslevel=4) as z:
            for name in ["index.html","report.json","timings.json",*pictures]:
                z.write(checked(SCENES/name),COMPARISON+"/"+name,
                        compress_type=ZIP_STORED if name.endswith((".png",".mp4")) else ZIP_DEFLATED)
        with ZipFile(temp) as z:
            if bad:=z.testzip(): raise ValueError(bad)
        temp.replace(out)
        print(out,out.stat().st_size)


if __name__=="__main__":
    p=argparse.ArgumentParser()
    p.add_argument("--capture",action="store_true",help="Record both presets into a fresh directory")
    p.add_argument("--lighting",action="store_true",help="Include sunset and night captures")
    p.add_argument("--maps",choices=MAPS,nargs="+",default=MAPS)
    p.add_argument("--build",type=Path,default=ROOT/"build")
    p.add_argument("--out",type=Path,default=SCENES)
    p.add_argument("--delivery-dir",type=Path,default=ROOT/"build/delivery")
    p.add_argument("--film",action="store_true",help="Attach the native recording built by record_ride.py")
    p.add_argument("--bundle",action="store_true",help="Also make a self-contained archive with the original captures")
    p.add_argument("--after",default="after",help="Prefix for paired directory labels, e.g. light-low and light-high")
    args=p.parse_args()
    if not args.after.replace("-","").replace("_","").isalnum():
        p.error("Use a report label, not a path")
    SCENES=args.out.resolve()
    if args.capture:
        capture_pairs(args.build, args.maps, args.lighting)
    make(args.bundle,args.after,args.film,args.delivery_dir.resolve())

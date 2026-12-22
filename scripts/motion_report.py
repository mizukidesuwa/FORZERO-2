"""Bundle unedited, aligned frame pairs and aggregate motion observations offline.

Run compare-scenes.mjs first. Performance rows are optional. A matching native
before/after pair must use the same device, resolution, tick count and mode.
Never turn frame times into pass/fail thresholds.
"""
from __future__ import annotations
import argparse
from collections import defaultdict
import json
from pathlib import Path
import statistics
import shutil
from zipfile import ZipFile, ZIP_DEFLATED, ZIP_STORED

from runtime_content import ROOT, MAPS, checked, digest
from release_version import COMPARISON

MOTION=ROOT/"build/motion"
SCENES=ROOT/"build/scene-comparison"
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
    for file in sorted(MOTION.glob("web-[0-9]*/*.json")):
        s=load(file)["summary"]
        if s["syncReadback"] or s["quality"]!="clear": continue
        groups[("web",s["meta"]["renderer"],"web",s["weather"],tuple(s["drawn"]),s["tick"])].append(s["frameMs"])
    rows=measure(groups)
    for row in rows:
        if row["quality"] not in ("standard","clear","ultra","economy"): continue
        old=next((r for r in rows if r["quality"]=="previous" and all(row[k]==r[k]
                  for k in ("device","adapter","weather","size","ticks"))),None)
        if old:
            row["delta"]={k:round(100*(row[k]/old[k]-1),1) for k in TIMES}
    return rows


def make(bundle: bool,after: str,include_film=False):
    rows=load(SCENES/"report.json")
    pairs=set()
    pictures=[]
    names=[]
    for row in rows:
        site=row["id"]
        weather=row["weather"]
        if site not in MAPS or weather not in ("day","rain","sunset","night") or (site,weather) in pairs:
            raise ValueError("Unrecognized scene "+site)
        pairs.add((site,weather))
        if site not in names: names.append(site)
        paths=[]
        for n,tick in enumerate(row["images"],start=1):
            tick=int(tick)
            paths.append([f"{site}/{weather}/web-{tick}.png",f"{site}/{weather}/frame-{n:02d}-tick{tick}.bmp"])
            pictures.extend(paths[-1])
        row["paths"]=paths
    for name in pictures: checked(SCENES/name)
    metrics=comparisons(after)
    data={"scenes":rows,"names":{k:NAMES[k] for k in names},"metrics":metrics}
    if include_film:
        source=ROOT/"build/ride-film/FORZERO-2-ride.mp4"
        info=load(source.with_suffix(".json"))
        if info["sha256"]!=digest(source): raise ValueError("Video and chapters do not match")
        data["film"]=info
        for directory in (SCENES,ROOT/"build/delivery"):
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
        out=ROOT/"build/delivery"/(COMPARISON+".zip")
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
    p.add_argument("--film",action="store_true",help="Attach the native recording built by record_ride.py")
    p.add_argument("--bundle",action="store_true",help="Also make a self-contained archive with the original captures")
    p.add_argument("--after",default="after",help="Prefix for paired directory labels, e.g. light-low and light-high")
    args=p.parse_args()
    if not args.after.replace("-","").replace("_","").isalnum():
        p.error("Use a report label, not a path")
    make(args.bundle,args.after,args.film)

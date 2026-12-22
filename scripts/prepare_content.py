"""Rehydrate the native runtime and regression fixtures independently of FORZERO 6.

The packs only contain generated, allowlisted files. Existing developer exports
are never replaced. --check detects any drift, --pack creates a NEW snapshot
directory from existing exports, without recalculating reference data.
"""
from __future__ import annotations

import argparse
from collections import defaultdict
import json
import os
from pathlib import Path
import shutil
from tempfile import NamedTemporaryFile
from zipfile import ZipFile, ZipInfo, ZIP_DEFLATED
from runtime_content import ROOT, MAPS, WORKSHOP, assets, checked, digest

PACKS = ROOT/"content"


def references():
    for name in ("drive-v8", "drive-v8-sources", "drive-grades"):
        yield f"build/{name}.json"
    for city in ("whut","yuehai"):
        yield f"build/city-map/{city}.json"
    for site in WORKSHOP:
        yield f"build/route-workshop/{site}.json"
    for site in (*MAPS,"impacts"):
        yield f"build/traffic-reference/{site}.json"
    yield "build/official-courses/ride.json"
    for vehicle in ("bike","trail"):
        for site in ("tai-tam-tuk","bloomsbury"):
            yield f"build/rivals/{site}-{vehicle}.bin"
        for route in ("tai-tam-tuk.f.pumping-station-flyover.forward.1","tai-tam-tuk.f.pumping-station-flyover.reverse.1",
                      "zzu.f.meihu.forward.2","zzu.f.meihu.reverse.3"):
            yield f"build/official-courses/R1.{route}.{vehicle}.txt"


def groups():
    parts=defaultdict(list)
    for name in assets():
        _,folder,tail=name.split("/",2)
        if folder=="maps":
            parts[tail.split("/",1)[0]].append(name)
        elif folder in {"traffic","vehicles","garage","city-map"}:
            parts["common"].append(name)
    parts["references"]=list(references())
    return parts


def pack(dest: Path):
    dest.mkdir(parents=True,exist_ok=False)
    manifest={}
    for part,names in groups().items():
        target=dest/(part+".zip")
        files={}
        with ZipFile(target,"w") as z:
            for name in sorted(names):
                path=checked(ROOT/name)
                info=ZipInfo(name)
                info.compress_type=ZIP_DEFLATED
                with path.open("rb") as src, z.open(info,"w") as dst:
                    shutil.copyfileobj(src,dst,1024*1024)
                files[name]=[path.stat().st_size,digest(path)]
        manifest[part]={"sha256":digest(target),"files":files}
        print(target.name,target.stat().st_size,flush=True)
    (dest/"index.json").write_text(json.dumps(manifest,indent=2,sort_keys=True)+"\n",encoding="utf-8")


def prepare(root=ROOT, *, verify=False, runtime_only=False):
    index=json.loads(checked(PACKS/"index.json").read_text(encoding="utf-8"))
    restored=0
    for part,names in groups().items():
        if runtime_only and part=="references": continue
        meta=index[part]
        if set(meta["files"])!=set(names): raise ValueError("Content index mismatch: "+part)
        missing=[]
        for name in names:
            target=root/name
            if not target.exists():
                missing.append(name)
            elif verify and digest(checked(target))!=meta["files"][name][1]:
                raise ValueError(f"Local export differs. Kept existing file: {target}")
        if not missing and not verify: continue
        source=checked(PACKS/(part+".zip"))
        if digest(source)!=meta["sha256"]: raise ValueError("Content archive has changed: "+str(source))
        with ZipFile(source) as z:
            if sorted(z.namelist())!=sorted(names): raise ValueError("Unexpected entries: "+part)
            for name in missing:
                target=root/name
                if not target.resolve().is_relative_to(root.resolve()):
                    raise ValueError("Outside project: "+str(target))
                size,expected=meta["files"][name]
                if z.getinfo(name).file_size!=size: raise ValueError("Unexpected file size: "+name)
                target.parent.mkdir(parents=True,exist_ok=True)
                with NamedTemporaryFile(dir=target.parent,delete=False) as tmp:
                    temp=Path(tmp.name)
                    try:
                        with z.open(name) as src: shutil.copyfileobj(src,tmp,1024*1024)
                        tmp.close()
                        if digest(temp)!=expected: raise ValueError("Unexpected SHA256: "+name)
                        try:
                            os.link(temp,target)
                            restored+=1
                        except FileExistsError:
                            if digest(target)!=expected: raise
                    finally:
                        tmp.close()
                        temp.unlink(missing_ok=True)
    for name in assets():
        checked(root/name)
    print(f"Content ready, restored {restored} files"+(", SHA256 verified" if verify else ""))


if __name__=="__main__":
    ap=argparse.ArgumentParser()
    ap.add_argument("--pack",type=Path,help="New output directory, existing directories are never overwritten")
    ap.add_argument("--check",action="store_true")
    ap.add_argument("--runtime-only",action="store_true")
    args=ap.parse_args()
    if args.pack: pack(args.pack)
    else: prepare(verify=args.check,runtime_only=args.runtime_only)

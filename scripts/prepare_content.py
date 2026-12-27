"""Rehydrate the native runtime and regression fixtures from the content packs.

Only untouched, byte-identical pre-feature worlds can be upgraded. Save the
original before replacement. --check reports drift, --pack creates a NEW snapshot
without recalculating any reference data.
"""
from __future__ import annotations

import argparse
from collections import defaultdict
from datetime import date, timedelta
import json
import os
from pathlib import Path
import shutil
import struct
from tempfile import NamedTemporaryFile, mkdtemp
import zlib
from zipfile import ZipFile, ZipInfo, ZIP_DEFLATED
from runtime_content import ROOT, MAPS, WORKSHOP, assets, checked, digest
from storage_policy import write_keep

PACKS = ROOT/"content"


def references():
    for name in ("drive-physics", "drive-grades"):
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


def needs_world_upgrade(path: Path) -> bool:
    with checked(path).open("rb") as src:
        header=src.read(164)
    return (len(header)==164 and header[:4]==b"FZWQ" and
            struct.unpack_from("<I",header,160)[0] in (0,1))


def upgrade_world(root: Path, target: Path, candidate: Path):
    """Only the feature word and the CRC covering it may change."""
    if target.resolve()!=root.resolve()/target.relative_to(root) or target.is_symlink():
        raise ValueError(f"Refusing to replace a linked map: {target}")
    before=target.read_bytes()
    after=candidate.read_bytes()
    if (len(before)!=len(after) or len(after)<168 or before[:8]!=after[:8] or
        before[12:160]!=after[12:160] or memoryview(before)[164:]!=memoryview(after)[164:] or
        struct.unpack_from("<I",before,160)[0]!=(after[160]&1) or after[163]!=1 or
        any(zlib.crc32(memoryview(buf)[12:])!=struct.unpack_from("<I",buf,8)[0]
            for buf in (before,after))):
        raise ValueError(f"World contains local changes. Kept original: {target}")
    scratch=root/"build/scratch"
    if scratch.resolve()!=root.resolve()/"build/scratch":
        raise ValueError(f"Refusing linked backup directory: {scratch}")
    scratch.mkdir(exist_ok=True,parents=True)
    backup=Path(mkdtemp(dir=scratch,prefix="world-upgrade-"+target.parent.name+"-"))/"world.fzwq"
    write_keep(backup.parent,root=root,reason=f"Original {target.parent.name} world before feature upgrade",
               expires=date.today()+timedelta(days=30),keep_blobs=True)
    with backup.open("xb") as saved:
        saved.write(before)
    if backup.read_bytes()!=before or target.read_bytes()!=before:
        raise ValueError(f"World changed during upgrade. Kept original: {target}")
    candidate.replace(target)
    print(f"Upgraded {target}. Previous world: {backup}",flush=True)


def restore_packs(root, parts, *, verify):
    index=json.loads(checked(PACKS/"index.json").read_text(encoding="utf-8"))
    restored=0
    for part,names in parts.items():
        meta=index[part]
        if set(meta["files"])!=set(names): raise ValueError("Content index mismatch: "+part)
        missing=[]
        upgrade=set()
        for name in names:
            target=root/name
            if not target.exists():
                missing.append(name)
            elif target.name=="world.fzwq" and needs_world_upgrade(target):
                if verify:
                    raise ValueError(f"Run prepare_content.py without --check to upgrade {target}")
                missing.append(name)
                upgrade.add(name)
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
                        if name in upgrade:
                            upgrade_world(root,target,temp)
                            restored+=1
                            continue
                        try:
                            os.link(temp,target)
                            restored+=1
                        except FileExistsError:
                            if digest(target)!=expected: raise
                    finally:
                        tmp.close()
                        temp.unlink(missing_ok=True)
    return restored


def prepare(root=ROOT, *, verify=False, runtime_only=False):
    parts=groups()
    if runtime_only:
        del parts["references"]
    restored=restore_packs(root,parts,verify=verify)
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

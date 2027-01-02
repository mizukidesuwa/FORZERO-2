"""Rebuild official maps from the source lists, with no previous game checkout or player data."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory

from runtime_content import ROOT, MAPS, assets, digest
from verify import evidence_dir

KIT = Path("tools/map-kit")
STEPS = ["export-maps", "roadside/export", "traffic/export", "city-map/export",
         "official-courses/export", "route-workshop/export", "rivals/export",
         "activities/export", "venues/export", "export-vehicles"]
SUPPORT = ["bake-content.mjs", "city-map/london.mjs", "city-map/approaches.mjs", "official-courses/designed.mjs",
           "traffic/compile-stations.mjs", "traffic/stations.mjs", "traffic/egret.mjs",
           "venues/marquee.json",
           *["roadside/"+name+".mjs" for name in
             ("props","clearance","rock-colliders","trunks","whut-trees","palms","puddles",
              "reservoir","reservoir.test","shore","shore.test","tai-tam-bay","tai-tam-bay.test","waterworks")]]
TABLES = ["world/roadside_landmarks", "world/city_map_labels", "world/map_traffic_fleet", "race/venues_data",
          "race/venue_beats", "race/course_layouts", "tools/arcade_reference", "render/arcade_kit"]


def sources():
    seen = set()
    for name in ("sources.txt", "production.txt"):
        yield KIT / name
        for line in (ROOT/KIT/name).read_text(encoding="utf8").splitlines():
            if not line or "\\" in line or ".." in line.split("/") or line.startswith("/") or ":" in line or line in seen:
                raise ValueError(f"Invalid or duplicate map source in {name}: {line}")
            seen.add(line)
            yield KIT / line
    for rel in [*SUPPORT, *(name+".mjs" for name in STEPS)]:
        yield Path("tools") / rel


def stage(folder):
    for rel in sources():
        src = ROOT/rel
        if not src.is_file() or src.is_symlink() or not src.resolve().is_relative_to(ROOT):
            raise ValueError(f"Missing map source: {src}")
        dest = folder/rel
        dest.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(src, dest)
    for name in TABLES:
        (folder/"src"/name).parent.mkdir(parents=True,exist_ok=True)
    # Use the pinned native font rasterizer only. Do not copy a developer's module tree.
    canvas = ROOT/"build/roadside/node_modules/@napi-rs"
    if not (canvas/"canvas/package.json").is_file():
        raise RuntimeError("Install @napi-rs/canvas@1.2.1 in build/roadside first (docs/VERIFY.md)")
    for pkg in canvas.glob("canvas*"):
        if not pkg.is_dir() or pkg.is_symlink() or not (pkg/"package.json").is_file():
            continue
        meta = json.loads((pkg/"package.json").read_text(encoding="utf8"))
        if meta["version"]=="1.2.1" and meta["name"]=="@napi-rs/"+pkg.name:
            shutil.copytree(pkg,folder/pkg.relative_to(ROOT))
    if not (folder/"build/roadside/node_modules/@napi-rs/canvas").is_dir():
        raise RuntimeError("The sign exporter requires @napi-rs/canvas 1.2.1")


def run(folder, report, name, args):
    print("Running",name,flush=True)
    env = {k:v for k,v in os.environ.items() if k.upper() not in {"NODE_OPTIONS","NODE_PATH"}}
    with (report/(name+".log")).open("wb") as log:
        result = subprocess.run(args,cwd=folder,stdout=log,stderr=subprocess.STDOUT,env=env)
    if result.returncode:
        raise RuntimeError(f"{name} failed, see {report/(name+'.log')}")


# Executed against regenerated files, with immutable reference inputs restored
# from the content archive. The JS exporters do not grade their own simulation.
RIDE_CHECKS = [
    ("drive", "drive"), ("grades", "grades"), ("official", "official"),
    ("official-ride", "official_ride"), ("all-bike", "official_bike", "--all"),
    ("all-trail", "official_bike", "--all", "--trail"),
    ("rivals", "rivals", "--reference"), ("activities", "activities"),
    ("workshop", "workshop", "--all"),
    ("traffic", "traffic", "assets/traffic", "build/traffic-reference"),
    ("traffic-objects", "traffic_objects"), ("city-map", "city_map"),
]


def check_rides(folder, report, baker):
    from prepare_content import references, restore_packs
    restore_packs(folder, {"references": list(references())}, verify=True)
    for name in ("assets/physics/ride.json", "tools/activities/reference.json",
                 "tools/activities/rejoin.json", "tools/activities/guides.json",
                 "tools/activities/pursuit-pass.json"):
        (folder/name).parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(ROOT/name,folder/name)
    # Check exact fixture freshness separately from the native ride tolerances.
    run(folder,report,"rejoin-reference",["node","tools/activities/export.mjs","--check"])
    for label, target, *args in RIDE_CHECKS:
        binary=baker.with_name("forzero_"+target+"_check"+baker.suffix)
        run(folder,report,"native-"+label,[binary,*args])


def check_tools(folder, report, baker):
    """Exercise generation and reference probes in the copied tree, never in the checkout."""
    run(folder, report, "reservoir", ["node", "--test", "tools/roadside/reservoir.test.mjs",
                                      "tools/roadside/shore.test.mjs","tools/roadside/tai-tam-bay.test.mjs"])
    tests = [
        ("assets", "scripts/verify-asset-authoring.mjs"),
        ("hong-kong", "scripts/generate-tai-tam-tuk.mjs", "--check"),
        ("registration", "scripts/verify-map-registration.mjs"),
        ("routes", "scripts/verify-maps.mjs"),
        ("harbor", "scripts/verify-maps.mjs", "harbor"),
        ("budgets", "scripts/verify-map-assets-perf.mjs", "--harbor", "--uploads"),
        ("campuses", "scripts/verify-dynamic-campus.mjs"),
        ("geometry", "lab/verify-geometry.mjs"),
        ("hlod", "lab/verify-hlod.mjs"),
        ("art", "lab/art/scenery.mjs", "--trial=prototype"),
        ("art-import", "lab/art/scenery.mjs", "--trial=glb", "--input=build/map-art/prototype/models"),
    ]
    for name, script, *args in tests:
        run(folder, report, name, ["node", KIT/script, *args])
    for name in ("hlod.json", "native-geometry.json"):
        shutil.copyfile(folder/KIT/"dist-v2/geometry"/name,report/name)
    def art_report(trial):
        # Trial IDs differ in both native file headers. Compare model and layout data.
        path = report/(trial+".json")
        shutil.copyfile(folder/"build/map-art"/trial/"report.json", path)
        data = json.loads(path.read_text(encoding="utf8"))
        for model in data["models"]:
            model["hashes"] = {model["file"]: model["hashes"][model["file"]]}
        return {key: data[key] for key in ("placed", "tracks", "footprints", "triangles", "models")}

    if art_report("prototype") != art_report("glb"):
        raise ValueError(f"GLB reimport differs from the prototype, see {report}")
    for site in MAPS:
        run(folder, report, "probe-"+site, [baker.with_name("forzero_asset_probe"+baker.suffix),site])
    (folder/"scripts").mkdir(exist_ok=True)
    shutil.copyfile(ROOT/"scripts/audit_collision.py",folder/"scripts/audit_collision.py")
    run(folder, report, "collisions", [sys.executable,"-B","-X","utf8","scripts/audit_collision.py"])
    check_rides(folder,report,baker)


def verify(folder, report, baker, checks):
    for step in STEPS:
        extra = ["--defer-bake"] if step in ("export-maps","roadside/export") else []
        run(folder, report, step.split("/")[0], ["node","tools/"+step+".mjs",*extra])
    run(folder, report, "bake", [baker])
    run(folder, report, "readback", [baker,"--check"])
    index = json.loads((ROOT/"content/index.json").read_text(encoding="utf8"))
    committed = {name: data[1] for group in index.values() for name,data in group["files"].items()}
    outputs = [name for name in assets() if name.startswith(("assets/maps/","assets/traffic/",
               "assets/city-map/","assets/vehicles/","assets/arcade/"))]
    # A new authored station must not disappear when the closed runtime list is packaged.
    unlisted = [p.name for p in (folder/"assets/traffic/stations").glob("*.json")
                if p.relative_to(folder).as_posix() not in outputs]
    if unlisted:
        raise ValueError(f"Missing traffic files in runtime_content.TRAFFIC_STATIONS: {unlisted}")
    outputs.extend("assets/maps/"+name+"/scene.fzmb" for name in MAPS)
    outputs.extend("src/"+name+".inc" for name in TABLES)
    def checksum(file):
        if not file.is_file():
            return None
        if file.suffix==".inc":
            return hashlib.sha256(file.read_bytes().replace(b"\r\n",b"\n")).hexdigest()
        return digest(file)
    rows = {}
    for name in outputs:
        actual = checksum(folder/name)
        expected = committed.get(name) or checksum(ROOT/name)
        rows[name] = dict(actual=actual,expected=expected,match=bool(actual and actual==expected))
    (report/"outputs.json").write_text(json.dumps(rows,indent=2)+"\n",encoding="utf8")
    bad = [name for name,row in rows.items() if not row["match"]]
    print(len(outputs)-len(bad),"of",len(outputs),"match",flush=True)
    if bad:
        raise ValueError("Changed or missing outputs: "+", ".join(bad))
    if checks:
        check_tools(folder,report,baker)
    print(f'Official map verification passed. Reports: {report}')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out",type=Path,help="Keep rebuilt sources and outputs in a new directory")
    parser.add_argument("--checks",action="store_true",help="Also exercise registration, routes, geometry, art, collisions and native rides")
    args=parser.parse_args()
    exe = "forzero_bake.exe" if os.name=="nt" else "forzero_bake"
    baker = next((d/exe for d in [ROOT/"build", ROOT/"build/Release"] if (d/exe).is_file()),None)
    if baker is None:
        parser.error("Build forzero_bake first")
    if args.checks:
        targets={"forzero_asset_probe",*("forzero_"+target+"_check" for _,target,*_ in RIDE_CHECKS)}
        missing=sorted(t for t in targets if not baker.with_name(t+baker.suffix).is_file())
        if missing:
            parser.error("Missing native checks: "+", ".join(missing))
    report=evidence_dir("map-production")
    if args.out:
        folder=args.out.resolve()
        folder.mkdir(parents=True,exist_ok=False)
        stage(folder)
        verify(folder,report,baker,args.checks)
    else:
        with TemporaryDirectory(prefix="map-build-") as tmp:
            folder=Path(tmp)
            stage(folder)
            verify(folder,report,baker,args.checks)


if __name__=="__main__":
    main()

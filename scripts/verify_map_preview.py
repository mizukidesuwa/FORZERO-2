"""Build and ride author-kit examples with the native desktop client."""
import argparse
from pathlib import Path
import json
import math
import os
import shutil
import subprocess
from tempfile import TemporaryDirectory
from zipfile import ZipFile

from verify import ROOT, BUILD, Report, rotate, FLAGS


def check_motion(folder, data, log):
    if "[OK] FORZERO 2 app exited cleanly" not in log.read_text(encoding="utf8",errors="replace"):
        raise ValueError("Client did not finish")
    rows = [json.loads(line) for line in (folder/"motion.jsonl").read_text().splitlines()]
    if len(rows)<150 or len(list(folder.glob("*.bmp")))!=3:
        raise ValueError("Incomplete motion or frames")
    x,z = data["spawn"]["point"]
    if math.dist((x,z),rows[0]["position"][::2])>.05:
        raise ValueError("Did not use authored spawn")
    if max(r["travel"] for r in rows)<3 or not all(math.isfinite(n) for r in rows for n in r["position"]):
        raise ValueError("No valid motion")
    if data["id"]=="fixture-deck" and not any(r["terrainContact"]["overDeck"] for r in rows):
        raise ValueError("Rider never climbed onto deck")


def main():
    os.environ["FORZERO_ROOT"]=str(ROOT)
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--visible",action="store_true",help="Include the native fullscreen preview")
    report=Report(parser.parse_args().visible)
    checker=BUILD/"forzero_map_package_check.exe"
    version=json.loads((ROOT/"version.json").read_text())["version"]
    package=BUILD/"map-kit"/f"FORZERO-2-map-kit-{version}.zip"
    kit=report.folder/"kit"
    with ZipFile(package) as z:
        z.extractall(kit)
    ride=["node",kit/"scripts/ride.mjs"]
    controls=report.folder/"gas.jsonl"
    controls.write_text("".join(json.dumps(dict(tick=i,tMs=i*1000/120,gas=True,gasPressure=1,
        brake=False,brakePressure=0,digitalBrake=False,steering=0,left=False,right=False,sprint=False))+"\n"
        for i in range(800)),encoding="utf8")
    if not report.run("stock",checker): return report.result()
    for file in [*sorted((kit/"examples").glob("*.json")),kit/"tai-tam-tuk.json"]:
        data=json.loads(file.read_text(encoding="utf8"))
        name=file.stem
        folder=report.folder/name
        folder.mkdir()
        ticks=760 if name=="deck" else 380
        if not report.run(name,*ride,file,"--visible" if report.visible else "--headless",
                          "--no-audio","--width=960","--height=540",
                          "--script-inputs="+str(controls),"--capture-dir="+str(folder),
                          "--trace-camera","--capture-hud","--capture-ticks=16,190,"+str(ticks-10),
                          "--exit-after-ticks="+str(ticks),
                          validate=lambda log:check_motion(folder,data,log)):
            continue
        ident="preview-tai-tam-tuk" if name=="tai-tam-tuk" else data["id"]
        out=BUILD/"map-preview"/("map-"+ident)
        report.run(name+"-world",checker,"--preview",out,*(["--deck-fixture"] if name=="deck" else []))
    # Exercise a second entrance and the fullscreen swapchain without the input script.
    fullscreen=report.folder/"fullscreen"
    if report.visible: fullscreen.mkdir()
    report.window_check("fullscreen",*ride,kit/"examples/deck.json","--no-audio","--fullscreen",
               "--preset=reset-1","--exit-after-frames=60","--capture-ticks=2",
               "--capture-dir="+str(fullscreen))
    # A single map can exercise every public emitter without adding any IDs to the game.
    catalog=json.loads((kit/"ASSETS.json").read_text(encoding="utf8"))["assets"]
    sample=json.loads((kit/"examples/straight.json").read_text(encoding="utf8"))
    sample.update(id="preview-catalog",assetVersion=9)
    sample["bounds"].update(minX=-650,maxX=650,minZ=-200,maxZ=800)
    for i,key in enumerate(catalog):
        item=json.loads(subprocess.check_output(["node",kit/"scripts/assets.mjs","example",key,"--json"],
                                               cwd=ROOT,creationflags=FLAGS,timeout=30))
        item.update(x=-510+170*(i%7),z=100+140*(i//7))
        sample["assets"].append(item)
    fixture=report.folder/"catalog.json"
    fixture.write_text(json.dumps(sample),encoding="utf8")
    if report.run("catalog-convert",*ride,fixture,"--convert-only"):
        report.run("catalog-world",checker,"--preview",BUILD/"map-preview/map-preview-catalog")
    # Maximum-length identities and same-revision stale pairs.
    case=json.loads((kit/"examples/straight.json").read_text(encoding="utf8"))
    case.update(id="a"*48,mapRevision="r"*64,rotation=0.5)
    file=report.folder/"long.json"
    out=BUILD/"map-preview"/("map-"+case["id"])
    file.write_text(json.dumps(case))
    if report.run("long",*ride,file,"--convert-only"):
        def verify_id(log):
            expected=case["id"]+"@"+case["mapRevision"]+" spawns=1 rotation=0.5"
            if expected not in log.read_text(): raise ValueError("Truncated identity")
        report.run("identity",checker,"--preview",out,validate=verify_id)
        with TemporaryDirectory(prefix="mismatch-",dir=report.folder) as tmp:
            shutil.copyfile(out/"scene.fzmesh",Path(tmp)/"scene.fzmesh")
            case["spawn"]["point"][0]+=10
            file=report.folder/"moved.json"
            file.write_text(json.dumps(case))
            if report.run("moved",*ride,file,"--convert-only"):
                shutil.copyfile(out/"world.fzwq",Path(tmp)/"world.fzwq")
                result=subprocess.run([checker,"--preview",tmp],capture_output=True,creationflags=FLAGS,timeout=30)
                (report.folder/"mismatch.log").write_bytes(result.stdout+result.stderr)
                if result.returncode!=1 or b"Preview mesh/world mismatch" not in result.stderr:
                    raise RuntimeError("Stale preview pair not rejected")
    code=report.result()
    if code==0: rotate(report.folder,series="map-preview")
    return code


if __name__=="__main__":
    raise SystemExit(main())

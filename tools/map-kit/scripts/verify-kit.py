"""Exercise the delivered author kit outside the source tree, without npm."""
import json
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
from zipfile import ZipFile

ROOT = Path(__file__).resolve().parents[3]
OUTPUT = ROOT / "build/map-kit"
VERSION = json.loads((ROOT / "version.json").read_text(encoding="utf-8"))["version"]


def verify(folder):
    def cli(*args, stdin=None, status=0):
        result = subprocess.run(
            ["node", "scripts/assets.mjs", *args, "--json"], cwd=folder, input=stdin,
            capture_output=True, encoding="utf-8", timeout=60,
        )
        if result.returncode != status:
            raise RuntimeError(f"{args}: {result.stderr} {result.stdout[:500]}")
        return json.loads(result.stdout)

    def load(name):
        return json.loads((folder / name).read_text(encoding="utf-8"))

    catalog = load("ASSETS.json")
    if not (catalog["version"] == load("MAP-KIT.json")["assetCatalogVersion"] == 9):
        raise RuntimeError("asset catalog version")
    if not ({row["id"] for row in cli("search", "public")} == set(catalog["assets"])):
        raise RuntimeError("asset search results")
    if not (cli("search", "public", "长椅")[0]["id"] == "park-bench"):
        raise RuntimeError("park bench search")
    for name in ["harbor", "cycle-crossing", "riverworks", "straight", "deck", "tai-tam-tuk"]:
        path = ("" if name == "tai-tam-tuk" else "examples/") + name + ".json"
        checked = cli("check", path)
        if not (checked["ok"] and checked["count"] == len(load(path)["assets"])):
            raise RuntimeError(f"Invalid map asset count for {name}")
    example = cli("example", "park-bench", "--map")
    if not (cli("check", "-", stdin=json.dumps(example))["ok"]):
        raise RuntimeError("valid map rejected")
    example["roads"] = []
    if cli("check", "-", stdin=json.dumps(example), status=1)["ok"]:
        raise RuntimeError("missing roads accepted")
    for key in ["park-bench", "emitLeapingCarp"]:
        path = Path(cli("preview", key)["path"])
        if not (path.parent == folder / "asset-preview" and key in path.read_text(encoding="utf-8")):
            raise RuntimeError("preview output")
    subprocess.run(["node", "scripts/verify-asset-authoring.mjs"], cwd=folder, check=True, timeout=90)
    print("Isolated ZIP passed 6 maps, CLI round trip, invalid road rejection and 2 standalone previews.")


if __name__ == "__main__":
    with ZipFile(OUTPUT / f"FORZERO-2-map-kit-{VERSION}.zip") as archive:
        names = archive.namelist()
        if not (len(names) == len(set(names)) and not any("node_modules/" in name for name in names)):
            raise RuntimeError("invalid kit entries")
        if not (archive.read("map-editor.html") == (OUTPUT / "map-editor.html").read_bytes()):
            raise RuntimeError("bundled editor differs")
        with TemporaryDirectory(prefix="forzero-map-kit-") as scratch:
            archive.extractall(scratch)
            verify(Path(scratch))

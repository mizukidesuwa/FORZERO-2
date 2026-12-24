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
    assert catalog["version"] == load("MAP-KIT.json")["assetCatalogVersion"] == 9
    assert {row["id"] for row in cli("search", "public")} == set(catalog["assets"])
    assert cli("search", "public", "长椅")[0]["id"] == "park-bench"
    for name in ["harbor", "cycle-crossing", "riverworks", "straight", "deck", "tai-tam-tuk"]:
        path = ("" if name == "tai-tam-tuk" else "examples/") + name + ".json"
        checked = cli("check", path)
        assert checked["ok"] and checked["count"] == len(load(path)["assets"]), name
    example = cli("example", "park-bench", "--map")
    assert cli("check", "-", stdin=json.dumps(example))["ok"]
    example["roads"] = []
    assert not cli("check", "-", stdin=json.dumps(example), status=1)["ok"]
    for key in ["park-bench", "emitLeapingCarp"]:
        path = Path(cli("preview", key)["path"])
        assert path.parent == folder / "asset-preview" and key in path.read_text(encoding="utf-8")
    subprocess.run(["node", "scripts/verify-asset-authoring.mjs"], cwd=folder, check=True, timeout=90)
    print("Isolated ZIP passed 6 maps, CLI round trip, invalid road rejection and 2 standalone previews.")


if __name__ == "__main__":
    with ZipFile(OUTPUT / f"FORZERO-2-map-kit-{VERSION}.zip") as archive:
        names = archive.namelist()
        assert len(names) == len(set(names)) and not any("node_modules/" in name for name in names)
        assert archive.read("map-editor.html") == (OUTPUT / "map-editor.html").read_bytes()
        with TemporaryDirectory(prefix="forzero-map-kit-") as scratch:
            archive.extractall(scratch)
            verify(Path(scratch))

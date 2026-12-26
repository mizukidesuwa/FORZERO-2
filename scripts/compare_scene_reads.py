"""Compare two immutable FZMB sources using one decoder in separate processes."""
import argparse
import json
from pathlib import Path
import statistics
import struct
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]


def probe(exe, scene, mode, error=None):
    proc = subprocess.run([str(exe), "--" + mode, str(scene)], cwd=ROOT,
                          capture_output=True, text=True, encoding="utf-8", timeout=60)
    if error is not None:
        if proc.returncode == 0 or not proc.stderr.startswith(error):
            raise RuntimeError(f"{mode} did not reject {scene} with {error}: {proc.stderr}")
        return proc.stderr.split(":", 1)[0].strip()
    if proc.returncode:
        raise RuntimeError(proc.stderr)
    lines = proc.stdout.splitlines()
    signature = next(s for s in lines if s.startswith("[SCENE] "))
    fields = next(s.split()[2:] for s in lines if s.startswith("[RESOURCE] "))
    return signature, {k: float(v) for k, v in (f.split("=", 1) for f in fields)}


def compare(exe, scene, repeat, scratch):
    modes = ("mapped", "buffered")
    signature = None
    samples = {m: [] for m in modes}
    for i in range(repeat):
        for mode in (modes if i % 2 == 0 else modes[::-1]):
            fingerprint, row = probe(exe, scene, mode)
            if signature and signature != fingerprint:
                raise RuntimeError(f"Scene result mismatch: {signature} vs {fingerprint}")
            signature = fingerprint
            samples[mode].append(row)
    # Only a header is needed to exercise both rejection paths. Original files
    # remain read-only. Full payload mutations are covered by map_package.
    scratch.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=scratch) as folder:
        bad = Path(folder) / "bad.fzmb"
        with scene.open("rb") as stream:
            header = bytearray(stream.read(176))
        for size, reason in ((12, "Invalid FZMB section length"),
                             (176, "Invalid FZMB magic or version")):
            struct.pack_into("<I", header, 4, 0xffffffff)
            bad.write_bytes(header[:size])
            for mode in modes:
                probe(exe, bad, mode, reason)
    return {"signature": signature, "samples": samples, "rejections_per_mode": 2,
            "median": {m: {k: statistics.median(x[k] for x in rows) for k in rows[0]}
                       for m, rows in samples.items()}}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", type=Path, default=ROOT / "build")
    parser.add_argument("--repeat", type=int, default=6)
    args = parser.parse_args()
    if args.repeat < 1:
        parser.error("--repeat must be positive")
    exe = (args.build / "forzero_asset_probe").resolve()
    results = {name: compare(exe, ROOT / "assets/maps" / name / "scene.fzmb", args.repeat,
                             ROOT / "build/scratch/engine-reads") for name in ("bloomsbury", "yuehai")}
    print(json.dumps(results, ensure_ascii=False, indent=2))


if __name__ == "__main__":
    main()

"""Re-score GI experiments against the same quantized dual-seed reference images."""
import argparse
import json
from pathlib import Path
import numpy as np
from PIL import Image

from lighting_reference import LUMA, game_pixels, metrics, read_capture, save


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("reference", type=Path)
    p.add_argument("output", type=Path)
    p.add_argument("variants", nargs="+", type=Path)
    p.add_argument("--same-transfer", action="store_true",
                   help="Compare two GI implementations with transfer lighting enabled in both")
    args = p.parse_args()
    report = json.loads((args.reference/"report.json").read_text(encoding="utf8"))
    args.output.mkdir(parents=True, exist_ok=False)
    results = []
    for row in report["captures"]:
        path = Path(row["capture"])
        base = read_capture(path)
        if base.get("transferLighting") != args.same_transfer or base.get("meshCrc") != row["meshCrc"]:
            raise ValueError(f"Unpaired base at {path}")
        relative = Path(row.get("relative", Path(path.parent.name)/path.name))
        if relative.is_absolute() or ".." in relative.parts:
            raise ValueError(f"Invalid relative capture path: {relative}")
        sub = relative.with_suffix("").with_suffix("")
        folder = args.reference/sub
        dest = args.output/sub
        dest.mkdir(parents=True)
        roi = np.asarray(Image.open(folder/"roi.png"))
        dark = roi == 255
        mask = roi != 0
        refs = [np.asarray(Image.open(folder/name), dtype=float) for name in ("reference.png", "repeat.png")]
        size = row["width"], row["height"]
        off = game_pixels(path, base["camera"], size)
        panels = [refs[0], off]
        for variant in args.variants:
            other = variant/relative
            if read_capture(other) != {**base, "transferLighting": True}:
                raise ValueError(f"Unexpected GI pair at {other}")
            on = game_pixels(other, base["camera"], size)
            errors = [metrics(on-r, mask)["mae"]-metrics(off-r, mask)["mae"] for r in refs]
            data = dict(variant=str(variant), map=row["map"], maeChange=errors,
                        darkLumaChange=metrics(on-off, dark).get("lumaBias"),
                        brighteningOver2=int(np.count_nonzero(dark & ((on-off) @ LUMA > 2))))
            print(data)
            results.append(data)
            panels.extend([on, 128+16*(on-off)])
        save(dest/"variants.png", np.concatenate(panels, axis=1))
    out = dict(source=str(args.reference), reference="8-bit PNG",
               baseTransfer=args.same_transfer, rows=results)
    (args.output/"report.json").write_text(json.dumps(out, indent=2), encoding="utf8")


if __name__ == "__main__":
    main()

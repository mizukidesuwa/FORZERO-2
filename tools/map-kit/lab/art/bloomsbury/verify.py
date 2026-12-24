"""Validate the checked-in London sheets and exercise PBF input without a full region extract."""
import json
from pathlib import Path
from tempfile import TemporaryDirectory

import osmium
import shapely as s

import checks
import geometry
import prepare


def main():
    with TemporaryDirectory(prefix="london-test-") as folder:
        pbf = Path(folder) / "sample.osm.pbf"
        header = osmium.io.Header()
        timestamp = "2026-12-15T21:21:14Z"
        header.set("osmosis_replication_timestamp", timestamp)
        with osmium.SimpleWriter(str(pbf), header=header) as output:
            for i, location in enumerate([geometry.origin, (0, 0)], start=1):
                output.add_node(osmium.osm.mutable.Node(id=i, location=tuple(location), tags={"natural": "tree"}))
        _, _, trees, date = prepare.extract(pbf)
        checks.require(date == timestamp and [(n, xy) for n, _, xy in trees] == [(1, [0, 0])], "PBF projection")
    source = Path(__file__).resolve().parents[3] / "src/data/bloomsbury-survey.json"
    data = json.loads(source.read_text(encoding="utf8"))
    checks.require(data["origin"] == geometry.origin and data["bounds"] == geometry.bounds, "Survey coordinates")
    layers = []
    for key in ("pavement", "walk", "grass"):
        polygons, area = checks.triangles(data[key])
        surface = s.union_all(polygons)
        checks.require(surface.is_valid and abs(area-surface.area) < 1e-5, "Invalid "+key)
        checks.require(all(other.intersection(surface).area < 1e-5 for other in layers), "Overlapping "+key)
        layers.append(surface)
        print(key, len(polygons), "triangles")
    print("Sample PBF and original survey sheets passed")


if __name__ == "__main__":
    main()

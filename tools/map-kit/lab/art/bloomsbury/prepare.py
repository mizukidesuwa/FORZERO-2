"""Convert a local Geofabrik Greater London extract into an offline trial survey."""

import argparse
import hashlib
import json
from pathlib import Path

import geometry
import osmium
from checks import validate


def near(point):
    """Keep extra space beyond the play boundary for clipping crossing ways."""
    return -0.149 < point.lon < -0.107 and 51.511 < point.lat < 51.536


def project(point):
    return [
        round((point.lon - geometry.origin[0]) * geometry.scale[0], 1),
        round((geometry.origin[1] - point.lat) * geometry.scale[1], 1),
    ]


def extract(source):
    lines, areas, trees = [], [], []
    tags = osmium.filter.KeyFilter(
        "highway",
        "natural",
        "leisure",
        "landuse",
        "building",
        "amenity",
        "place",
        "railway",
        "public_transport",
        "area:highway",
    )
    reader = (
        osmium.FileProcessor(str(source))
        .with_locations()
        .with_areas()
        .with_filter(tags)
    )
    timestamp = reader.header.get("osmosis_replication_timestamp")
    if not timestamp:
        raise ValueError("Missing OSM replication timestamp in PBF header")
    for item in reader:
        if item.is_way():
            if "highway" in item.tags and len(item.nodes) > 1 and near(item.nodes[0]):
                lines.append((item.id, dict(item.tags), list(map(project, item.nodes))))
        elif item.is_area():
            if len(item.tags) == 1 and "amenity" in item.tags:
                continue
            for outer in item.outer_rings():
                if near(outer[0]):
                    key = item.orig_id() if item.from_way() else -item.orig_id()
                    holes = [
                        list(map(project, inner)) for inner in item.inner_rings(outer)
                    ]
                    areas.append(
                        (key, dict(item.tags), list(map(project, outer)), holes)
                    )
        elif item.is_node() and item.tags.get("natural") == "tree" and near(item):
            trees.append((item.id, dict(item.tags), project(item)))
    return lines, areas, trees, timestamp


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path, help="Local Greater London .osm.pbf")
    parser.add_argument(
        "--out", type=Path, required=True, help="Directory for a new survey"
    )
    parser.add_argument(
        "--compare", type=Path, help="Require a byte match with this read-only survey"
    )
    args = parser.parse_args()
    if not args.source.is_file() or not args.source.name.endswith(".osm.pbf"):
        parser.error("Provide a local .osm.pbf file")
    if args.compare and not args.compare.is_file():
        parser.error("Missing reference survey")
    target = args.out / "bloomsbury-survey.json"
    if target.exists() or target.is_symlink():
        parser.error(f"Output already exists: {target}")
    with args.source.open("rb") as file:
        print(
            "PBF SHA-256", hashlib.file_digest(file, "sha256").hexdigest(), flush=True
        )
    lines, areas, trees, timestamp = extract(args.source)
    print(f"{timestamp}  Preparing street and building geometry", flush=True)
    result = geometry.build(lines, areas, trees, timestamp)
    validate(result, areas)
    payload = (
        json.dumps(result, ensure_ascii=False, separators=(",", ":"), allow_nan=False)
        + "\n"
    ).encode("utf-8")
    print("Survey SHA-256", hashlib.sha256(payload).hexdigest())
    if args.compare and payload != args.compare.read_bytes():
        raise SystemExit("Generated survey differs from reference. No output written.")
    args.out.mkdir(exist_ok=True, parents=True)
    with target.open("xb") as file:
        file.write(payload)
    print("Wrote", target)


if __name__ == "__main__":
    main()

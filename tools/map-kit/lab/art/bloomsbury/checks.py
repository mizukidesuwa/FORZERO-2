"""Validate reconstructed surfaces and continuous clearance along the full centre lines."""

from collections import defaultdict
from itertools import combinations, pairwise

import numpy as np
import shapely as s
from geometry import LANDMARKS, PRESERVE, boundary
from shapely import LineString, Point, Polygon


def require(condition, message):
    if not condition:
        raise ValueError(message)


def triangles(sheet):
    vertices = np.asarray(sheet["points"])
    indices = np.asarray(sheet["faces"])
    require(
        len(indices)
        and len(indices) % 3 == 0
        and indices.min() >= 0
        and indices.max() < len(vertices),
        "Bad mesh indices",
    )
    require(
        np.all(np.isfinite(vertices))
        and np.all(s.intersects_xy(boundary, *vertices.T)),
        "Vertex out of bounds",
    )
    faces = vertices[indices].reshape(-1, 3, 2)
    ab = faces[:, 1] - faces[:, 0]
    ac = faces[:, 2] - faces[:, 0]
    cross = ab[:, 0] * ac[:, 1] - ab[:, 1] * ac[:, 0]
    require(cross.max() < 0, "Invalid triangle winding or area")
    return s.polygons(faces), -cross.sum() / 2


def check_buildings(blocks, areas):
    source = defaultdict(list)
    for key, tags, outer, holes in areas:
        if tags.get("building") and len(outer) >= 4:
            source[key].append((tags, Polygon(outer, holes)))
    shapes = []
    missing = set(LANDMARKS + PRESERVE)
    for block in blocks:
        key = block["id"]
        missing.discard(key)
        walls = block["walls"]
        shape = Polygon(walls[0], walls[1:])
        require(
            shape.is_valid
            and shape.exterior.is_ccw
            and all(not ring.is_ccw for ring in shape.interiors),
            f"Invalid walls on {key}",
        )
        roof, area = triangles(block)
        require(
            abs(area - shape.area) < 1e-6 and s.coverage_union_all(roof).equals(shape),
            f"Roof differs from walls on {key}",
        )
        require(
            any(
                t["building"] == block["kind"]
                and t.get("name", "") == block["name"]
                and p.intersects(shape)
                for t, p in source[key]
            ),
            f"Source mismatch on {key}",
        )
        shapes.append(shape)
    require(not missing, f"Missing landmarks {missing}")
    print(len(shapes), "blocks,", sum(len(p.interiors) for p in shapes), "holes")
    return shapes


def clearance(data, buildings, road, walk):
    paved = road.union(walk)
    s.prepare(road)
    s.prepare(paved)
    walls = s.STRtree(buildings)
    trees = s.STRtree(s.points(data["trees"]))
    require(len(trees) > 0, "Extract contains no trees")
    stats = defaultdict(list)
    for key, kind, half, pts, name in data["lines"]:
        line = LineString(pts)
        require(
            line.is_valid
            and line.length > 0
            and half > 0
            and all(a != b for a, b in pairwise(pts)),
            f"Invalid way {key}",
        )
        require((paved if kind == "path" else road).covers(line), f"Unpaved way {key}")
        wall = line.distance(buildings[walls.nearest(line)])
        trunk = line.distance(trees.geometries[trees.nearest(line)])
        require(wall > half + 0.03, f"Wall clearance on {key} = {wall - half:.4f} m")
        require(trunk >= half + 0.25, f"Tree clearance on {key} = {trunk - half:.4f} m")
        stats[kind].append((wall, wall - half, trunk - half, key))
        if key in (1232962030, 4253497, 4253295, 1515047052):
            print(f"Way {key} {name}    wall {wall:.4f} m    half-width {half:.2f} m")
    for kind in ("city", "street", "path"):
        rows = stats[kind]
        nearest = min(rows)
        print(
            f"{kind}  {len(rows)} lines, closest wall {nearest[0]:.4f} m on {nearest[3]}, minimum margins  wall {min(v[1] for v in rows):.4f} m, tree {min(v[2] for v in rows):.4f} m"
        )


def validate(data, areas):
    layers = {}
    for key in ("pavement", "walk", "grass"):
        polygons, area = triangles(data[key])
        surface = s.coverage_union_all(polygons)
        if not surface.is_valid:
            surface = s.union_all(polygons)
        require(
            surface.is_valid and abs(area - surface.area) < 1e-5,
            f"Invalid mesh for {key}",
        )
        layers[key] = surface
    buildings = check_buildings(data["blocks"], areas)
    layers["buildings"] = s.union_all(buildings)
    require(
        abs(sum(p.area for p in buildings) - layers["buildings"].area) < 1e-5,
        "Overlapping buildings",
    )
    for a, b in combinations(layers, 2):
        require(
            layers[a].intersection(layers[b]).area < 1e-5,
            f"Overlap between {a} and {b}",
        )
    for key, constructor in [("parks", Polygon), ("trees", Point)]:
        for coords in data[key]:
            obj = constructor(coords)
            require(
                obj.is_valid and boundary.covers(obj), f"Invalid or out of bounds {key}"
            )
    clearance(data, buildings, layers["pavement"], layers["walk"])

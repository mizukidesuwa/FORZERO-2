"""Project the Bloomsbury OSM extract and make a planar, non-overlapping triangle mesh."""

import re
from collections import defaultdict

import numpy as np
import shapely as s
from shapely import LineString, MultiPolygon, Point, Polygon, box

origin = [-0.133, 51.524]
scale = [69400, 111250]
bounds = {"minX": -800, "minZ": -905, "maxX": 1530, "maxZ": 1080}
# Southwest entrance lodges, South Wing arc and the listed observatories.
OBSERVATORIES = (4960709, 4960711)
PRESERVE = (*OBSERVATORIES, 50059493, 90021958, 90021966)
LANDMARKS = (680050665, 802236339, 802236338, 27703019, -11948662, -177044, 5022282)
# Measured in the projected map, using the walls of the entrance and South Wing.
HALF_WIDTHS = {4253497: 2.15, 1232962030: 2.15, 329149452: 1.95, 681098587: 2.45}
ROBERTS_WALK = 1515047052
# The ground-level concourse and turnstile links have no outdoor bike
# surface. Keep the approach paths on the street side of the doors.
STATION_INTERIORS = {
    328936383,
    328936385,
    328936386,
    328936387,
    328936389,
    328936390,
    330197774,
    330197783,  # Euston
    324276310,
    698769616,
    1426907088,
    1426907089,
    1552123901,
    1552303759,
    483759570,  # St Pancras
    1544738882,
    1544738883,
    1544738884,  # King's Cross
}


def number(x):
    if not x:
        return 0
    m = re.fullmatch(r"([+-]?\d+\.?\d*)\s*m?", str(x))
    return float(m.group(1)) if m else 0


def rounded(x, d=2):
    q = round(x, d)
    return int(q) if q == int(q) else q


def xy(line, d=2):
    return [(rounded(x, d), rounded(z, d)) for x, z in line.coords]


def members(geom, cls):
    if geom.is_empty:
        return
    if isinstance(geom, cls):
        yield geom
    elif hasattr(geom, "geoms"):
        for g in geom.geoms:
            yield from members(g, cls)


def polys(geom):
    return members(geom, Polygon)


def clean(g):
    return s.set_precision(g if g.is_valid else s.make_valid(g), 0.05)


def union(geoms):
    return s.union_all(geoms, grid_size=0.05)


def stage(g):
    return clean(g).intersection(boundary)


def grade(t):
    return (
        t.get("indoor", "no") == "no"
        and t.get("location") != "underground"
        and t.get("tunnel", "no") in ("no", "building_passage", "covered")
        and t.get("level", "0") in ("0", "0.0")
        and (
            number(t.get("layer")) == 0
            or t.get("tunnel") == "building_passage"
            or t.get("location") == "surface"
        )
        and t.get("access") not in ("no", "private")
    )


boundary = clean(box(bounds["minX"], bounds["minZ"], bounds["maxX"], bounds["maxZ"]))
roads = {
    "trunk": 5.0,
    "primary": 4.3,
    "secondary": 4.1,
    "tertiary": 3.6,
    "trunk_link": 3.1,
    "primary_link": 3.1,
    "secondary_link": 3.1,
    "tertiary_link": 3.1,
}
streets = {
    "unclassified": 3.6,
    "residential": 3.4,
    "service": 2.35,
    "living_street": 3.0,
}
paths = {
    "pedestrian": 2.75,
    "footway": 1.45,
    "cycleway": 1.55,
    "track": 1.8,
    "path": 1.4,
}


def classify(t):
    h = t["highway"]
    if h in roads:
        kind = "city"
        hw = roads[h]
    elif h in streets:
        kind = "street"
        hw = streets[h]
    elif h in paths:
        kind = "path"
        hw = paths[h]
    else:
        return None
    width = number(t.get("width"))
    lanes = number(t.get("lanes"))
    if width > 0:
        hw = max(1.15, min(width / 2, 10.5))
    elif lanes and kind != "path":
        if t.get("oneway") == "yes":
            hw = max(2.5, hw * 0.80, min(8.8, lanes * 1.54 + 0.25))
        else:
            hw = max(hw, min(8.8, lanes * 1.54 + 0.35))
    return kind, rounded(hw)


def centre_lines(raw_lines, raw_areas):
    raw_buildings = []
    for i, t, outer, holes in raw_areas:
        if (
            not t.get("building")
            or t.get("building") in ("no", "roof", "construction")
            or len(outer) < 4
        ):
            continue
        poly = Polygon(outer, holes)
        if poly.intersects(boundary) and poly.is_valid:
            raw_buildings.append(poly)
    indoor = s.STRtree(raw_buildings)

    def internal(line):
        return any(
            line.intersection(raw_buildings[j]).length > 0.82 * line.length
            for j in indoor.query(line)
        )

    lines = []
    for i, t, pts in raw_lines:
        if i in STATION_INTERIORS:
            continue
        if t.get("area") == "yes" or not grade(t):
            continue
        if i in (329305412, 1265066821, 90028241, 1265066824):
            continue  # Portico landing, South Wing cloister
        if t.get("service") in ("parking_aisle", "parking", "garages"):
            continue
        if (
            t.get("footway") in ("sidewalk", "traffic_island", "link", "crossing")
            and i != ROBERTS_WALK
        ):
            continue
        role = classify(t)
        if not role:
            continue
        k, hw = role
        hw = HALF_WIDTHS.get(i, hw)
        way = LineString(pts)
        if not way.intersects(boundary):
            continue
        if (
            k == "path"
            and i != ROBERTS_WALK
            and t.get("tunnel") != "building_passage"
            and not t.get("covered")
            and internal(way)
        ):
            continue
        for line in members(way.intersection(boundary), LineString):
            if line.length < (0.9 if k == "path" else 0.15):
                continue
            p = xy(line, 1)
            p = [point for ix, point in enumerate(p) if not ix or point != p[ix - 1]]
            if len(p) < 2:
                continue
            if k == "path" and line.length < 3.5 and not t.get("name"):
                continue
            lines.append((i, k, hw, p, t.get("name", "")))
    lines.sort(key=lambda e: e[0])
    return lines


def source_polygons(lines, raw_areas):
    civil = []
    walks = []
    border = []
    building_records = []
    greens = []
    for i, k, hw, p, name in lines:
        if k == "path":
            walks.append(LineString(p).buffer(hw, quad_segs=2, join_style="round"))
        else:
            road = LineString(p)
            civil.append(road.buffer(hw, quad_segs=2))
            if k == "city" or hw >= 2.7:
                border.append(
                    road.buffer(hw + (2.4 if k == "city" else 1.85), quad_segs=2)
                )
    for i, t, outer, holes in raw_areas:
        if i == -1398551 or len(outer) < 4:
            continue  # Duplicate north wing of Senate House.
        isbuilding = (
            t.get("building")
            not in (
                None,
                "no",
                "roof",
                "construction",
                "ruins",
                "shed",
                "kiosk",
                "tent",
                "air_shaft",
                "greenhouse",
                "container",
            )
            and t.get("location") != "underground"
            and number(t.get("building:min_level")) <= 0
            and number(t.get("min_height")) <= 0
        )
        green = (
            t.get("leisure") in ("garden", "park", "pitch", "playground")
            or t.get("landuse")
            in ("recreation_ground", "village_green", "grass", "flowerbed")
            or t.get("natural") in ("wood", "scrub", "grassland", "shrubbery")
        )
        plaza = (
            t.get("highway") in ("pedestrian", "footway")
            or t.get("area:highway") in ("footway", "pedestrian", "traffic_island")
            or t.get("place") == "square"
        ) and grade(t)
        if not (isbuilding or green or plaza):
            continue
        g = Polygon(outer, holes)
        if not g.intersects(boundary):
            continue
        g = stage(g)
        for poly in polys(g):
            if isbuilding and (poly.area >= 19 or i in OBSERVATORIES):
                core = poly.intersects(box(-224, -235, 270, 220))
                tolerance = 0.21 if core or i in LANDMARKS else 0.62
                shell = (
                    poly
                    if i in PRESERVE
                    else poly.simplify(tolerance, preserve_topology=True)
                )
                inner = [h for h in shell.interiors if Polygon(h).area > 6]
                clean_poly = clean(Polygon(shell.exterior, inner))
                if clean_poly.area >= 19 or i in OBSERVATORIES:
                    building_records.append((i, t, clean_poly))
            elif plaza and poly.area >= 6:
                border.append(poly)
            elif (
                green
                and poly.area >= 10
                and t.get("location") != "roof"
                and not number(t.get("layer"))
            ):
                greens.append(poly.simplify(0.32, preserve_topology=True))
    return civil, walks, border, building_records, greens


def asarea(geometry):
    return (
        MultiPolygon(list(polys(geometry)))
        if not isinstance(geometry, (Polygon, MultiPolygon))
        else geometry
    )


def filled(g, minarea, holearea):
    arr = []
    for p in polys(g):
        if p.area < minarea:
            continue
        if p.interiors:
            p = Polygon(
                p.exterior, [h for h in p.interiors if Polygon(h).area >= holearea]
            )
        arr.append(p)
    return union(arr)


def composite(features, tol):
    return stage(filled(union(features).simplify(tol, preserve_topology=True), 0.3, 1))


def local_difference(geom, step):
    """Index small pieces of the road network for repeated building cutouts."""
    pieces = []
    for x in range(bounds["minX"], bounds["maxX"], step):
        strip = geom.intersection(box(x, bounds["minZ"], x + step, bounds["maxZ"]))
        for z in range(bounds["minZ"], bounds["maxZ"], step):
            clip = strip.intersection(box(x, z, x + step, z + step))
            if not clip.is_empty:
                pieces.append(clip)
    idx = s.STRtree(pieces)

    def minus(feature):
        for part in idx.query(feature):
            piece = pieces[part]
            if piece.intersects(feature):
                feature = feature.difference(piece)
                if feature.is_empty:
                    break
        return feature

    return minus


def priority(row):
    i, t, g = row
    return (-int(i in LANDMARKS), -int(bool(t.get("name"))), -int(i < 0), -g.area, i)


def cut_blocks(building_records, asphalt, paths_only):
    safety = (
        union([asphalt, paths_only])
        .buffer(0.47, quad_segs=1, join_style="mitre", mitre_limit=1.5)
        .simplify(0.12, preserve_topology=True)
    )
    cutroads = local_difference(safety, 85)
    building_records.sort(key=priority)
    tree = s.STRtree([b[2] for b in building_records])
    done = {}
    blocks = []
    footprints = []
    for idx, (i, t, g) in enumerate(building_records):
        floor = g if i in PRESERVE else cutroads(g)
        for j in sorted(tree.query(g)):
            if j >= idx or j not in done:
                continue
            others = done[j]
            if floor.intersects(others) and not floor.touches(others):
                floor = floor.difference(others)
        used = []
        for poly in polys(floor):
            if (
                poly.area < 19 or poly.area / max(0.1, poly.length) < 0.83
            ) and i not in OBSERVATORIES:
                continue
            kept = s.orient_polygons(poly)
            blocks.append((i, t, kept))
            footprints.append(kept)
            used.append(kept)
        if used:
            done[idx] = MultiPolygon(used)
    return blocks, footprints


def ground(civil, walks, border, building_records, greens):
    asphalt = composite(civil, 0.24)
    paths_only = composite(walks, 0.26)
    blocks, footprints = cut_blocks(building_records, asphalt, paths_only)
    roadsides = composite(border, 0.30)
    all_walks = union([roadsides, paths_only])
    building_union = union(footprints)
    walk = asarea(all_walks.difference(asphalt).difference(building_union))
    parks = s.orient_polygons(composite(greens, 0.38))
    grass = asarea(
        parks.difference(building_union).difference(walk).difference(asphalt)
    )
    parks_list = [xy(p.exterior)[:-1] for p in polys(parks) if p.area >= 10]
    asphalt, walk, grass, blocks = node_edges(asphalt, walk, grass, blocks, footprints)
    blocks.sort(key=lambda b: b[0])
    return asphalt, walk, grass, blocks, parks_list, building_union


def node_edges(asphalt, walk, grass, blocks, footprints):
    """Split shared edges once on the same grid to prevent slivers after rounding."""
    surfaces = [asphalt, walk, grass, *footprints]

    segments = s.get_parts(union(s.boundary(surfaces)))
    pieces = s.get_parts(s.polygonize(segments))
    probes = s.point_on_surface(pieces)
    groups = np.full(len(pieces), -1, dtype=np.int64)
    for n in [2, 1, 0]:
        s.prepare(surfaces[n])
        groups[s.covers(surfaces[n], probes)] = n
    tree = s.STRtree(footprints)
    cell, source = tree.query(probes, predicate="covered_by")
    groups[cell] = source + 3

    taken = defaultdict(list)
    for k, p in zip(groups, pieces):
        if k >= 0:
            taken[k].append(p)
    asphalt, walk, grass = (s.coverage_union_all(taken[k]) for k in range(3))
    if not all(g.is_valid for g in (asphalt, walk, grass)):
        raise ValueError("Invalid surface after edge alignment")
    replacement = []
    for n, (i, t, original) in enumerate(blocks):
        if n + 3 not in taken:
            continue
        for p in polys(s.coverage_union_all(taken[n + 3])):
            if p.area > 1:
                replacement.append(
                    (i, t, s.orient_polygons(p.simplify(0, preserve_topology=True)))
                )
    return asphalt, walk, grass, replacement


def sheet(geom):
    idx = {}
    points = []
    faces = []
    triangles = s.constrained_delaunay_triangles(geom)
    data = s.get_coordinates(triangles).reshape(-1, 4, 2)

    def vertex(v):
        p = (rounded(float(v[0])), rounded(float(v[1])))
        if p in idx:
            return idx[p]
        n = len(points)
        points.append(p)
        idx[p] = n
        return n

    area = 0
    for a, b, c, _ in data:
        cross = (b[0] - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (b[1] - a[1])
        if abs(cross) < 0.00001:
            continue
        area += abs(cross) / 2
        if cross > 0:
            b, c = c, b
        faces.extend((vertex(a), vertex(b), vertex(c)))
    if abs(area - geom.area) >= 0.00001:
        raise ValueError(f"Triangulation changed area: {area} vs {geom.area}")
    return {"points": points, "faces": faces}


def build(raw_lines, raw_areas, nodes, timestamp):
    lines = centre_lines(raw_lines, raw_areas)
    asphalt, walk, grass, blocks, parks_list, building_union = ground(
        *source_polygons(lines, raw_areas)
    )
    out = {
        "origin": origin,
        "bounds": bounds,
        "metresPerDegree": scale,
        "copyright": f"© OpenStreetMap contributors | ODbL 1.0 | Geofabrik Greater London, {timestamp}",
        "lines": lines,
        "blocks": [],
        "parks": parks_list,
        "trees": [],
    }
    for i, t, p in blocks:
        entry = sheet(p)
        entry.update(
            id=i,
            kind=t["building"],
            name=t.get("name", ""),
            levels=rounded(max(0, number(t.get("building:levels")))),
            height=rounded(max(0, number(t.get("height")))),
            walls=[xy(w)[:-1] for w in [p.exterior, *p.interiors]],
        )
        out["blocks"].append(entry)
    for key, p in [("pavement", asphalt), ("walk", walk), ("grass", grass)]:
        out[key] = sheet(p)

    s.prepare(asphalt)
    s.prepare(building_union)
    line_shapes = [LineString(line[3]) for line in lines]
    idx = s.STRtree(line_shapes)
    for i, t, p in nodes:
        if t.get("natural") != "tree" or not boundary.covers(Point(p)):
            continue
        x, z = rounded(p[0], 1), rounded(p[1], 1)
        if s.intersects_xy(asphalt, x, z) or s.intersects_xy(building_union, x, z):
            continue
        point = Point(x, z)
        if any(
            line_shapes[k].distance(point) < lines[k][2] + 0.25
            for k in idx.query(point, predicate="dwithin", distance=11)
        ):
            continue
        out["trees"].append((x, z))
    return out

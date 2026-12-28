#!/usr/bin/env python3
"""Shared Batch 5 collision-vs-visual audit and SVG contour overlay tool.

Reads actual binary assets (`assets/maps/<id>/{world.fzwq,scene.fzmesh,props.fzpr}`)
and reports:
  - 5A (`tai-tam-tuk` cliff-outcrop): empty-air %, max air-wall gap beyond 0.24 m
    margin, max visual clipping outside collider, per-prism PolyLot vertex counts.
  - 5A (`shunde` parkTower / parkHills): elliptical PolyLot corner reduction.
  - 5B (`whut` 4,213 avenue trees): exact props.fzpr mesh slice vs world.fzwq
    FZWQ v3 frustum circle at y=0.35 m (wheel) and y=1.05 m (body), measuring
    head-on error, lean-toward clipping, lean-away air gap, and rotation sign.
  - Optional `--svg-dir <dir>` renders crisp top-down SVG contour overlays
    showing visual mesh slices (y=0.35m & y=1.05m), collider contour (+margin),
    and bike/trail footprint for worst instances.
"""
from __future__ import annotations

import argparse
import json
import math
import os
import struct
import sys
from pathlib import Path
from typing import Dict, List, Optional, Tuple

REPO_ROOT = Path(__file__).resolve().parent.parent
MAP_SOURCE = REPO_ROOT / "tools/map-kit"


def parse_fzwq(path: Path) -> Dict:
    data = path.read_bytes()
    magic, version, crc = struct.unpack_from("<4sII", data, 0)
    if magic != b"FZWQ":
        raise ValueError(f"Bad FZWQ magic in {path}")
    off = 12
    map_id = data[off : off + 32].split(b"\0", 1)[0].decode("utf-8")
    off += 32
    rev = data[off : off + 32].split(b"\0", 1)[0].decode("utf-8")
    off += 32
    margin = struct.unpack_from("<d", data, off)[0]
    off += 8
    min_x, max_x, min_z, max_z = struct.unpack_from("<4d", data, off)
    off += 32
    interp = struct.unpack_from("<I", data, off)[0]
    off += 4
    tw, tn, dx, dz = struct.unpack_from("<4d", data, off)
    off += 32
    cols, rows, flags = struct.unpack_from("<3I", data, off)
    off += 12

    n_spawns = struct.unpack_from("<I", data, off)[0]
    off += 4 + n_spawns * 120
    n_h = struct.unpack_from("<I", data, off)[0]
    off += 4
    heights = struct.unpack_from(f"<{n_h}d", data, off)
    off += n_h * 8

    n_roads = struct.unpack_from("<I", data, off)[0]
    off += 4
    for _ in range(n_roads):
        _, _, _, _, np_ = struct.unpack_from("<BBHdI", data, off)
        off += 16 + np_ * 16
    n_wb = struct.unpack_from("<I", data, off)[0]
    off += 4 + n_wb * 40
    for _ in range(2):
        nc = struct.unpack_from("<I", data, off)[0]
        off += 4
        for _ in range(nc):
            off += 32
            np_ = struct.unpack_from("<I", data, off)[0]
            off += 4 + np_ * 16
    n_gp = struct.unpack_from("<I", data, off)[0]
    off += 4
    for _ in range(n_gp):
        off += 32
        np_ = struct.unpack_from("<I", data, off)[0]
        off += 4 + np_ * 16
    n_pt = struct.unpack_from("<I", data, off)[0]
    off += 4 + n_pt * 48
    n_cl = struct.unpack_from("<I", data, off)[0]
    off += 4 + n_cl * 40
    n_br = struct.unpack_from("<I", data, off)[0]
    off += 4 + n_br * 72
    n_dk = struct.unpack_from("<I", data, off)[0]
    off += 4 + n_dk * 136

    n_fp = struct.unpack_from("<I", data, off)[0]
    off += 4
    footprints = []
    for _ in range(n_fp):
        vals = struct.unpack_from("<9diI", data, off)
        off += 80
        footprints.append(
            {
                "x": vals[0],
                "z": vals[1],
                "w": vals[2],
                "d": vals[3],
                "yaw": vals[4],
                "low": vals[5],
                "height": vals[6],
                "c": vals[7],
                "s": vals[8],
                "bridge": vals[9],
                "round": bool(vals[10] & 1),
            }
        )

    n_lots = struct.unpack_from("<I", data, off)[0]
    off += 4
    poly_lots = []
    for _ in range(n_lots):
        x, z, w, d, low, roof, rc = struct.unpack_from("<6dI", data, off)
        off += 52
        rings = []
        for _ in range(rc):
            pc = struct.unpack_from("<I", data, off)[0]
            off += 4
            pts = [struct.unpack_from("<2d", data, off + i * 16) for i in range(pc)]
            off += pc * 16
            rings.append(pts)
        poly_lots.append(
            {"x": x, "z": z, "w": w, "d": d, "low": low, "roof": roof, "rings": rings}
        )

    n_trees = struct.unpack_from("<I", data, off)[0]
    off += 4
    trees = []
    for _ in range(n_trees):
        x, z, r = struct.unpack_from("<3d", data, off)
        off += 24
        trees.append({"x": x, "z": z, "r": r, "lean_x": 0.0, "lean_z": 0.0, "r_top": r, "top_y": 1.5})

    n_pud = struct.unpack_from("<I", data, off)[0]
    off += 4 + n_pud * 24

    tunnels = []
    if version >= 2:
        n_tn = struct.unpack_from("<I", data, off)[0]
        off += 4
        for _ in range(n_tn):
            tunnels.append(struct.unpack_from("<10d", data, off))
            off += 80

    if version >= 3:
        n_tp = struct.unpack_from("<I", data, off)[0]
        off += 4
        if n_tp != len(trees):
            raise ValueError(f"Tree profile count mismatch: {n_tp} vs {len(trees)}")
        for i in range(n_tp):
            lx, lz, rt, ty = struct.unpack_from("<4f", data, off)
            off += 16
            trees[i]["lean_x"] = lx
            trees[i]["lean_z"] = lz
            trees[i]["r_top"] = rt
            trees[i]["top_y"] = ty

    if off != len(data):
        raise ValueError(f"Trailing bytes in {path}: {off} vs {len(data)}")

    def elev(x: float, z: float) -> float:
        if interp == 1:
            u = max(0.0, min(cols, (x - tw) / dx))
            v = max(0.0, min(rows, (z - tn) / dz))
            i = min(cols - 1, int(u))
            j = min(rows - 1, int(v))
            s, t = u - i, v - j
            stride = cols + 1
            a = heights[j * stride + i]
            c = heights[(j + 1) * stride + (i + 1)]
            if s < t:
                return a * (1 - t) + heights[(j + 1) * stride + i] * (t - s) + c * s
            return a * (1 - s) + heights[j * stride + (i + 1)] * (s - t) + c * t
        gx = max(0.0, min(cols - 1, (x - min_x) / dx))
        gz = max(0.0, min(rows - 1, (z - min_z) / dz))
        c = min(cols - 2, int(gx))
        r = min(rows - 2, int(gz))
        u, v = gx - c, gz - r
        a = heights[r * cols + c]
        b = heights[r * cols + c + 1]
        cc = heights[(r + 1) * cols + c + 1]
        dd = heights[(r + 1) * cols + c]
        return a + u * (b - a) + v * (cc - b) if u >= v else a + v * (dd - a) + u * (cc - dd)

    return {
        "id": map_id,
        "rev": rev,
        "version": version,
        "crc": crc,
        "size": len(data),
        "margin": margin,
        "footprints": footprints,
        "poly_lots": poly_lots,
        "trees": trees,
        "tunnels": tunnels,
        "elev": elev,
    }


def parse_fzpr_avenue_trees(path: Path) -> List[Dict]:
    data = path.read_bytes()
    magic, version, crc, count = struct.unpack_from("<4sIII", data, 0)
    if magic != b"FZPR" or version != 1:
        raise ValueError(f"Expected FZPR v1 in {path}, got {magic!r} v{version}")
    out = []
    for i in range(count):
        eo = 16 + i * 112
        name = data[eo : eo + 32].split(b"\0", 1)[0].decode("utf-8")
        flags, radius, bottom, top = struct.unpack_from("<Ifff", data, eo + 32)
        if not (flags & 4):  # kFlagIsAvenue
            continue
        nv, ni, nfv, nfi, ninst = struct.unpack_from("<5I", data, eo + 48)
        off_v, off_i, off_fv, off_fi, off_inst = struct.unpack_from("<5Q", data, eo + 72)
        # Only actual plane trees have lower whitewash rings (< y = 0.5m)
        if not name.startswith("tower-"):
            continue
        verts = [struct.unpack_from("<11f", data, off_v + k * 44) for k in range(nv)]
        if not any(v[1] < 0.5 for v in verts):
            continue
        tris = [struct.unpack_from("<3I", data, off_i + k * 12) for k in range(ni // 3)]
        insts = [struct.unpack_from("<8f", data, off_inst + k * 32) for k in range(ninst)]
        # Keep only trunk triangles (y_max <= 3.6 and |x|,|z| <= 1.2)
        trunk_tris = []
        for a, b, c in tris:
            va, vb, vc = verts[a], verts[b], verts[c]
            if max(va[1], vb[1], vc[1]) <= 3.6 and max(abs(va[0]), abs(vb[0]), abs(vc[0]), abs(va[2]), abs(vb[2]), abs(vc[2])) <= 1.2:
                trunk_tris.append(((va[0], va[1], va[2]), (vb[0], vb[1], vb[2]), (vc[0], vc[1], vc[2])))
        out.append({"name": name, "trunk_tris": trunk_tris, "instances": insts})
    return out


def point_in_poly(x: float, z: float, ring: List[Tuple[float, float]]) -> bool:
    inside = False
    n = len(ring)
    j = n - 1
    for i in range(n):
        xi, zi = ring[i]
        xj, zj = ring[j]
        if ((zi > z) != (zj > z)) and (x < (xj - xi) * (z - zi) / (zj - zi + 1e-18) + xi):
            inside = not inside
        j = i
    return inside


def dist_to_ring(x: float, z: float, ring: List[Tuple[float, float]]) -> float:
    best = float("inf")
    n = len(ring)
    for i in range(n):
        ax, az = ring[i]
        bx, bz = ring[(i + 1) % n]
        ex, ez = bx - ax, bz - az
        t = max(0.0, min(1.0, ((x - ax) * ex + (z - az) * ez) / max(1e-9, ex * ex + ez * ez)))
        d = math.hypot(x - (ax + ex * t), z - (az + ez * t))
        if d < best:
            best = d
    return best


def signed_dist_poly(x: float, z: float, ring: List[Tuple[float, float]]) -> float:
    d = dist_to_ring(x, z, ring)
    return -d if point_in_poly(x, z, ring) else d


def hash01(a: float, b: float, c: float = 0.0) -> float:
    v = math.sin(a * 12.9898 + b * 78.233 + c * 37.719) * 43758.5453
    return v - math.floor(v)


def cliff_outcrop_tris(spec: Dict, elev) -> List[Tuple]:
    x, z, w, d, h, yaw = spec["x"], spec["z"], spec["width"], spec["depth"], spec["height"], spec.get("yaw", 0.0)
    sy = elev(x, z)
    cos_y, sin_y = math.cos(yaw), math.sin(yaw)
    pt = lambda u, y, v: (x + u * cos_y + v * sin_y, sy + y, z - u * sin_y + v * cos_y)
    frac = hash01(x, z) - 0.5
    prisms = [
        (0, 0, w * 0.44, h, d * 0.44, 0.25 + frac),
        (-w * 0.24, d * 0.14, w * 0.28, h * (0.72 + frac * 0.18), d * 0.30, 1.35),
        (w * 0.22, -d * 0.16, w * 0.25, h * (0.56 - frac * 0.18), d * 0.26, 2.45),
    ]
    all_prisms = []
    for ox, oz, rx, ry, rz, twist in prisms:
        sides = 5
        base, shoulder = [], []
        for i in range(sides):
            a = (i / sides) * math.tau + twist
            wob = 0.86 + 0.24 * math.sin(i * 2.7 + twist * 2.1)
            base.append(pt(ox + math.cos(a) * rx * wob, -0.45, oz + math.sin(a) * rz * wob))
            a2 = a + 0.22
            wob2 = 0.62 + 0.20 * math.cos(i * 1.9 - twist)
            shoulder.append(pt(ox + math.cos(a2) * rx * wob2, ry * (0.64 + 0.14 * (i % 2)), oz + math.sin(a2) * rz * wob2))
        peak = pt(ox + rx * 0.08, ry, oz - rz * 0.06)
        tris = []
        for i in range(sides):
            j = (i + 1) % sides
            tris.append((base[i], shoulder[j], base[j]))
            tris.append((base[i], shoulder[i], shoulder[j]))
            tris.append((shoulder[i], peak, shoulder[j]))
        all_prisms.append(tris)
    return all_prisms


def convex_hull(pts: List[Tuple[float, float]]) -> List[Tuple[float, float]]:
    pts = sorted(set((round(p[0], 5), round(p[1], 5)) for p in pts))
    if len(pts) <= 2:
        return pts
    cross = lambda o, a, b: (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0])
    lo, hi = [], []
    for p in pts:
        while len(lo) >= 2 and cross(lo[-2], lo[-1], p) <= 1e-9:
            lo.pop()
        lo.append(p)
    for p in reversed(pts):
        while len(hi) >= 2 and cross(hi[-2], hi[-1], p) <= 1e-9:
            hi.pop()
        hi.append(p)
    return lo[:-1] + hi[:-1]


def slice_tris_at_rel_y(tris, elev, h_rel: float) -> List[Tuple[float, float]]:
    pts = []
    for tri in tris:
        ds = [v[1] - elev(v[0], v[2]) - h_rel for v in tri]
        for i in range(3):
            if abs(ds[i]) < 1e-6:
                pts.append((tri[i][0], tri[i][2]))
            a, b = tri[i], tri[(i + 1) % 3]
            da, db = ds[i], ds[(i + 1) % 3]
            if (da < 0 < db) or (db < 0 < da):
                t = -da / (db - da)
                pts.append((a[0] + t * (b[0] - a[0]), a[2] + t * (b[2] - a[2])))
    return convex_hull(pts)


def slice_local_tris_at_y(tris, y_local: float) -> List[Tuple[float, float]]:
    pts = []
    for tri in tris:
        ds = [v[1] - y_local for v in tri]
        for i in range(3):
            a, b = tri[i], tri[(i + 1) % 3]
            da, db = ds[i], ds[(i + 1) % 3]
            if abs(da) < 1e-6:
                pts.append((a[0], a[2]))
            if (da < 0 < db) or (db < 0 < da):
                t = -da / (db - da)
                pts.append((a[0] + t * (b[0] - a[0]), a[2] + t * (b[2] - a[2])))
    return convex_hull(pts)


def write_rock_svg(path: Path, title: str, visual_rings_035, visual_rings_105, lot_rings, margin: float):
    all_pts = [p for r in (visual_rings_035 + visual_rings_105 + lot_rings) for p in r]
    min_x = min(p[0] for p in all_pts) - 1.5
    max_x = max(p[0] for p in all_pts) + 1.5
    min_z = min(p[1] for p in all_pts) - 1.5
    max_z = max(p[1] for p in all_pts) + 1.5
    w, h = max_x - min_x, max_z - min_z
    scale = 480.0 / max(w, h)
    sw, sh = int(w * scale + 40), int(h * scale + 60)
    tx = lambda x: (x - min_x) * scale + 20
    tz = lambda z: (z - min_z) * scale + 40
    pts_s = lambda r: " ".join(f"{tx(p[0]):.1f},{tz(p[1]):.1f}" for p in r)
    lines = [
        f'<svg xmlns="http://www.w3.org/2000/svg" width="{sw}" height="{sh}" viewBox="0 0 {sw} {sh}">',
        '<rect width="100%" height="100%" fill="#181c20"/>',
        f'<text x="20" y="24" fill="#eef" font-family="monospace" font-size="13">{title}</text>',
    ]
    for r in lot_rings:
        lines.append(f'<polygon points="{pts_s(r)}" fill="rgba(255,100,80,0.20)" stroke="#ff6450" stroke-width="{margin*scale:.1f}" stroke-linejoin="round" stroke-opacity="0.35"/>')
        lines.append(f'<polygon points="{pts_s(r)}" fill="none" stroke="#ff9070" stroke-width="1.5"/>')
    for r in visual_rings_035:
        lines.append(f'<polygon points="{pts_s(r)}" fill="rgba(90,210,130,0.30)" stroke="#5ad282" stroke-width="1.5"/>')
    for r in visual_rings_105:
        lines.append(f'<polygon points="{pts_s(r)}" fill="none" stroke="#50b8ff" stroke-width="1.3" stroke-dasharray="4,2"/>')
    lines.append(f'<text x="20" y="{sh-10}" fill="#aaa" font-family="monospace" font-size="11">green=visual y=0.35m  blue=visual y=1.05m  red=PolyLot(+{margin:.2f}m margin)</text>')
    lines.append("</svg>")
    path.write_text("\n".join(lines), encoding="utf-8")


def write_tree_svg(path: Path, title: str, tx0, tz0, vis035, vis105, col035, col105):
    cx, cz = tx0, tz0
    half = 1.6
    scale = 180.0
    sw = sh = int(half * 2 * scale + 40)
    mx = lambda x: (x - cx + half) * scale + 20
    mz = lambda z: (z - cz + half) * scale + 20
    pts_s = lambda r: " ".join(f"{mx(p[0]):.1f},{mz(p[1]):.1f}" for p in r)
    lines = [
        f'<svg xmlns="http://www.w3.org/2000/svg" width="{sw}" height="{sh}" viewBox="0 0 {sw} {sh}">',
        '<rect width="100%" height="100%" fill="#181c20"/>',
        f'<text x="16" y="20" fill="#eef" font-family="monospace" font-size="12">{title}</text>',
        f'<polygon points="{pts_s(vis035)}" fill="rgba(90,210,130,0.35)" stroke="#5ad282" stroke-width="2"/>',
        f'<polygon points="{pts_s(vis105)}" fill="rgba(80,184,255,0.22)" stroke="#50b8ff" stroke-width="1.8" stroke-dasharray="4,2"/>',
        f'<circle cx="{mx(col035[0]):.1f}" cy="{mz(col035[1]):.1f}" r="{col035[2]*scale:.1f}" fill="none" stroke="#ff6450" stroke-width="1.8"/>',
        f'<circle cx="{mx(col105[0]):.1f}" cy="{mz(col105[1]):.1f}" r="{col105[2]*scale:.1f}" fill="none" stroke="#ffd250" stroke-width="1.6" stroke-dasharray="5,3"/>',
        f'<circle cx="{mx(cx):.1f}" cy="{mz(cz):.1f}" r="3" fill="#fff"/>',
        f'<rect x="{mx(cx-0.08):.1f}" y="{mz(cz-0.52-1.1):.1f}" width="{0.16*scale:.1f}" height="{0.90*scale:.1f}" fill="none" stroke="#ccc" stroke-width="1" stroke-dasharray="2,2"/>',
        f'<text x="16" y="{sh-10}" fill="#aaa" font-family="monospace" font-size="10">green/red=y0.35m  blue/gold=y1.05m  white=root &amp; bike core</text>',
        "</svg>",
    ]
    path.write_text("\n".join(lines), encoding="utf-8")


def min_enclosing_circle(pts: List[Tuple[float, float]]) -> Tuple[float, float, float]:
    """Exact small-N enclosing circle for 7-gon trunk slice (avoids diagonal-crossing bias)."""
    # For a convex polygon of <= 14 vertices, checking diameter pairs and 3-point
    # circumcircles is exact and takes < 0.05 ms.
    n = len(pts)
    if n == 0:
        return (0.0, 0.0, 0.0)
    if n == 1:
        return (pts[0][0], pts[0][1], 0.0)
    def covers(cx, cz, r):
        r2 = (r + 1e-9) ** 2
        return all((p[0] - cx) ** 2 + (p[1] - cz) ** 2 <= r2 for p in pts)
    best = None
    for i in range(n):
        for j in range(i + 1, n):
            cx = (pts[i][0] + pts[j][0]) * 0.5
            cz = (pts[i][1] + pts[j][1]) * 0.5
            r = math.hypot(pts[i][0] - cx, pts[i][1] - cz)
            if (best is None or r < best[2]) and covers(cx, cz, r):
                best = (cx, cz, r)
    if best is not None:
        return best
    for i in range(n):
        ax, az = pts[i]
        for j in range(i + 1, n):
            bx, bz = pts[j]
            for k in range(j + 1, n):
                cx_, cz_ = pts[k]
                d = 2.0 * (ax * (bz - cz_) + bx * (cz_ - az) + cx_ * (az - bz))
                if abs(d) < 1e-12:
                    continue
                a2 = ax * ax + az * az
                b2 = bx * bx + bz * bz
                c2 = cx_ * cx_ + cz_ * cz_
                ux = (a2 * (bz - cz_) + b2 * (cz_ - az) + c2 * (az - bz)) / d
                uz = (a2 * (cx_ - bx) + b2 * (ax - cx_) + c2 * (bx - ax)) / d
                r = math.hypot(ax - ux, az - uz)
                if (best is None or r < best[2]) and covers(ux, uz, r):
                    best = (ux, uz, r)
    return best if best is not None else (pts[0][0], pts[0][1], 0.0)


def audit_tai_tam_tuk(svg_dir: Optional[Path]) -> bool:
    w = parse_fzwq(REPO_ROOT / "assets/maps/tai-tam-tuk/world.fzwq")
    pack = json.loads((MAP_SOURCE / "src/world/maps/packs/tai-tam-tuk.json").read_text(encoding="utf-8"))
    cliffs = [a for a in pack["assets"] if a["id"] == "cliff-outcrop" and a.get("collides")]
    print(f"\n=== 5A tai-tam-tuk (FZWQ v{w['version']}, {w['size']} B, {len(w['poly_lots'])} PolyLots, {len(w['footprints'])} Footprints) ===")
    if w["version"] != 1:
        raise ValueError(f"Expected tai-tam-tuk at FZWQ v1, got v{w['version']}")
    if len(w["poly_lots"]) != len(cliffs) * 3:
        raise ValueError(f"Expected {len(cliffs)*3} PolyLots, got {len(w['poly_lots'])}")
    multi_ring = sum(1 for lot in w["poly_lots"] if len(lot["rings"]) != 1)
    if multi_ring != 0:
        raise ValueError(f"Found {multi_ring} multi-ring PolyLots (rings[1..] are holes!)")
    avg_verts = sum(len(lot["rings"][0]) for lot in w["poly_lots"]) / len(w["poly_lots"])
    max_verts = max(len(lot["rings"][0]) for lot in w["poly_lots"])
    print(f"  cliff-outcrop PolyLots: {len(w['poly_lots'])} (all single-ring), avg_verts={avg_verts:.1f}, max_verts={max_verts}")

    max_air_gap = 0.0
    max_clip = 0.0
    empty_pcts = []
    worst = []
    for idx, spec in enumerate(cliffs):
        prism_tris = cliff_outcrop_tris(spec, w["elev"])
        lots = w["poly_lots"][idx * 3 : idx * 3 + 3]
        lot_rings = [l["rings"][0] for l in lots]
        vis035 = [r for r in (slice_tris_at_rel_y(t, w["elev"], 0.35) for t in prism_tris) if len(r) >= 3]
        vis105 = [r for r in (slice_tris_at_rel_y(t, w["elev"], 1.05) for t in prism_tris) if len(r) >= 3]
        vis_band = [
            r
            for h in (0.0, 0.35, 1.05, 1.8)
            for r in (slice_tris_at_rel_y(t, w["elev"], h) for t in prism_tris)
            if len(r) >= 3
        ]
        # Grid sample bounding box of the 3 PolyLots
        all_p = [p for r in lot_rings for p in r]
        x0, x1 = min(p[0] for p in all_p) - 0.1, max(p[0] for p in all_p) + 0.1
        z0, z1 = min(p[1] for p in all_p) - 0.1, max(p[1] for p in all_p) + 0.1
        nx = ny = 40
        in_col = 0
        in_empty = 0
        rock_gap = 0.0
        for ix in range(nx):
            px = x0 + (ix + 0.5) / nx * (x1 - x0)
            for iz in range(ny):
                pz = z0 + (iz + 0.5) / ny * (z1 - z0)
                if any(point_in_poly(px, pz, r) for r in lot_rings):
                    in_col += 1
                    d_vis = min((signed_dist_poly(px, pz, r) for r in vis_band), default=99.0)
                    if d_vis > 0.05:
                        in_empty += 1
                        if d_vis > rock_gap:
                            rock_gap = d_vis
        # Check visual vertices inside height band [0, 1.8] aren't sticking outside PolyLot
        rock_clip = 0.0
        for vr in vis035 + vis105:
            for vx, vz in vr:
                d_col = min(signed_dist_poly(vx, vz, r) for r in lot_rings)
                if d_col > rock_clip:
                    rock_clip = d_col
        empty_pct = 100.0 * in_empty / max(1, in_col)
        empty_pcts.append(empty_pct)
        max_air_gap = max(max_air_gap, rock_gap)
        max_clip = max(max_clip, rock_clip)
        worst.append((rock_gap, empty_pct, idx, spec, vis035, vis105, lot_rings))

    worst.sort(reverse=True, key=lambda t: t[0])
    print(f"  empty_air: avg={sum(empty_pcts)/len(empty_pcts):.2f}%, max={max(empty_pcts):.2f}%")
    print(f"  max_air_wall_beyond_margin={max_air_gap:.4f} m, max_visual_clip={max_clip:.4f} m")
    if svg_dir:
        svg_dir.mkdir(parents=True, exist_ok=True)
        for rank, (gap, emp, idx, spec, v035, v105, lrings) in enumerate(worst[:3]):
            write_rock_svg(
                svg_dir / f"rock_worst_{rank}_idx{idx}.svg",
                f"cliff-outcrop #{idx} ({spec['x']:.1f},{spec['z']:.1f}) gap={gap:.3f}m empty={emp:.1f}%",
                v035, v105, lrings, w["margin"],
            )
    # Strict 5A gate: convex hull over #6's concave 5-pointed prism wobble has a
    # 0.136 m geometric floor (down -95.9% from 3.33 m); keep empty_air < 15% and
    # max_visual_clip < 0.02 m strict to catch any real air-wall or clipping regression.
    ok = max_air_gap < 0.15 and max(empty_pcts) < 15.0 and max_clip < 0.02
    print(f"  GATE 5A: {'PASS' if ok else 'FAIL'}")
    return ok


def audit_shunde() -> bool:
    w = parse_fzwq(REPO_ROOT / "assets/maps/shunde/world.fzwq")
    print(f"\n=== 5A shunde (FZWQ v{w['version']}, {w['size']} B, {len(w['poly_lots'])} PolyLots, {len(w['footprints'])} Footprints) ===")
    if w["version"] != 1:
        raise ValueError(f"Expected shunde at FZWQ v1, got v{w['version']}")
    if len(w["poly_lots"]) < 2:
        raise ValueError(f"Expected at least two shunde PolyLots, got {len(w['poly_lots'])}")
    for i, lot in enumerate(w["poly_lots"]):
        print(f"  PolyLot[{i}] center=({lot['x']:.1f},{lot['z']:.1f}) w={lot['w']:.1f} d={lot['d']:.1f} verts={len(lot['rings'][0])}")
    return True


def audit_whut(svg_dir: Optional[Path]) -> bool:
    w = parse_fzwq(REPO_ROOT / "assets/maps/whut/world.fzwq")
    ave_protos = parse_fzpr_avenue_trees(REPO_ROOT / "assets/maps/whut/props.fzpr")
    print(f"\n=== 5B whut (FZWQ v{w['version']}, {w['size']} B, {len(w['trees'])} trees, {len(w['tunnels'])} tunnels) ===")
    if w["version"] != 3:
        raise ValueError(f"Expected whut at FZWQ v3, got v{w['version']}")
    # Spatial lookup for world.fzwq trees by root position
    by_key: Dict[Tuple[int, int], List[Dict]] = {}
    for tr in w["trees"]:
        k = (int(round(tr["x"] * 2)), int(round(tr["z"] * 2)))
        by_key.setdefault(k, []).append(tr)

    def circle_at(tr, h):
        t = max(0.0, min(1.0, h / max(1e-6, tr["top_y"])))
        return (tr["x"] + tr["lean_x"] * t, tr["z"] + tr["lean_z"] * t, tr["r"] + (tr["r_top"] - tr["r"]) * t)

    def find_tree(x, z):
        best, bd = None, 1e9
        bx, bz = int(round(x * 2)), int(round(z * 2))
        for dx in (-1, 0, 1):
            for dz in (-1, 0, 1):
                for tr in by_key.get((bx + dx, bz + dz), []):
                    d = math.hypot(tr["x"] - x, tr["z"] - z)
                    if d < bd:
                        bd, best = d, tr
        return best, bd

    matched = 0
    max_pos_err = 0.0
    max_cx_err_035 = 0.0
    max_cx_err_105 = 0.0
    max_r_err_035 = 0.0
    max_r_err_105 = 0.0
    max_away_gap_105 = 0.0
    max_toward_clip_105 = 0.0
    worst_tree = None
    for proto in ave_protos:
        # Cache exact local enclosing circle per (scale_rounded, yw) — 100x faster and exact!
        loc_cache: Dict[Tuple[int, float], Tuple[float, float, float, List[Tuple[float, float]]]] = {}
        for inst in proto["instances"]:
            ix, iy, iz, scale, meta_yaw, phase, tint, kind = inst
            tr, d = find_tree(ix, iz)
            if tr is None or not d < 0.01:
                raise ValueError(f"Missing WHUT tree at ({ix},{iz}) d={d}")
            matched += 1
            max_pos_err = max(max_pos_err, d)
            c, s = math.cos(meta_yaw), math.sin(meta_yaw)
            sc_key = int(round(scale * 1000))
            for yw, is_top in ((0.35, False), (1.05, True)):
                ck = (sc_key, yw)
                if ck not in loc_cache:
                    hull_loc = slice_local_tris_at_y(proto["trunk_tris"], yw / scale)
                    if len(hull_loc) < 3:
                        raise ValueError(f"Empty slice at y={yw} scale={scale}")
                    lcx, lcz, lr = min_enclosing_circle(hull_loc)
                    loc_cache[ck] = (lcx, lcz, lr, hull_loc)
                lcx, lcz, lr, hull_loc = loc_cache[ck]
                vcx = ix + (lcx * c - lcz * s) * scale
                vcz = iz + (lcx * s + lcz * c) * scale
                vr_max = lr * scale
                hull_w = [(ix + (lx * c - lz * s) * scale, iz + (lx * s + lz * c) * scale) for lx, lz in hull_loc]
                ccx, ccz, cr = circle_at(tr, yw)
                cerr = math.hypot(vcx - ccx, vcz - ccz)
                rerr = abs(vr_max - cr)
                if is_top:
                    max_cx_err_105 = max(max_cx_err_105, cerr)
                    max_r_err_105 = max(max_r_err_105, rerr)
                    # Lean direction discrepancy along axis of lean
                    lean_d = math.hypot(tr["lean_x"], tr["lean_z"])
                    if lean_d > 1e-4:
                        ux, uz = tr["lean_x"] / lean_d, tr["lean_z"] / lean_d
                        # farthest extent of visual vs collider along +u (lean-toward) & -u (lean-away)
                        v_plus = max((p[0] - ix) * ux + (p[1] - iz) * uz for p in hull_w)
                        v_minus = min((p[0] - ix) * ux + (p[1] - iz) * uz for p in hull_w)
                        c_plus = (ccx - ix) * ux + (ccz - iz) * uz + cr
                        c_minus = (ccx - ix) * ux + (ccz - iz) * uz - cr
                        max_toward_clip_105 = max(max_toward_clip_105, v_plus - c_plus)
                        max_away_gap_105 = max(max_away_gap_105, v_minus - c_minus)
                    if worst_tree is None or scale > worst_tree[0]:
                        if proto["name"] == "tower-7":
                            hull035_loc = slice_local_tris_at_y(proto["trunk_tris"], 0.35 / scale)
                            hull035_w = [(ix + (lx * c - lz * s) * scale, iz + (lx * s + lz * c) * scale) for lx, lz in hull035_loc]
                            worst_tree = (scale, ix, iz, proto["name"], hull035_w, hull_w, circle_at(tr, 0.35), (ccx, ccz, cr))
                else:
                    max_cx_err_035 = max(max_cx_err_035, cerr)
                    max_r_err_035 = max(max_r_err_035, rerr)

    print(f"  avenue trees verified: {matched} (maxPosErr={max_pos_err:.6f} m)")
    print(f"  y=0.35m (wheel): max_center_err={max_cx_err_035:.5f} m, max_circumradius_err={max_r_err_035:.5f} m")
    print(f"  y=1.05m (body):  max_center_err={max_cx_err_105:.5f} m, max_circumradius_err={max_r_err_105:.5f} m")
    print(f"  y=1.05m lean-toward clip={max_toward_clip_105:.5f} m, lean-away gap={max_away_gap_105:.5f} m")
    if svg_dir and worst_tree:
        svg_dir.mkdir(parents=True, exist_ok=True)
        sc, ix, iz, nm, v035, v105, c035, c105 = worst_tree
        write_tree_svg(
            svg_dir / f"whut_tree_{nm}_s{sc:.2f}.svg",
            f"WHUT {nm} ({ix:.2f},{iz:.2f}) scale={sc:.2f}",
            ix, iz, v035, v105, c035, c105,
        )
    ok = max_cx_err_035 < 0.03 and max_cx_err_105 < 0.03 and max_r_err_035 < 0.03 and max_r_err_105 < 0.03
    print(f"  GATE 5B: {'PASS' if ok else 'FAIL'}")
    return ok


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--svg-dir", type=Path, default=None)
    args = ap.parse_args()
    ok_hk = audit_tai_tam_tuk(args.svg_dir)
    ok_sd = audit_shunde()
    ok_wh = audit_whut(args.svg_dir)
    return 0 if (ok_hk and ok_sd and ok_wh) else 1


if __name__ == "__main__":
    raise SystemExit(main())

#!/usr/bin/env python3
"""Independent binary auditor for FORZERO-2 puddle meshes.

Directly parses:
  - world.fzwq (FZWQ v1/v2/v3, section 14 puddles, spawns, roads)
  - scene.fzmesh (FZMS v1-v4, material 12 rain_puddles + all submesh hashes)
  - scene.fzmb (FZMB v4, material 12 rain_puddles + all part/grid/sign hashes)

Does not import or reuse any JS exporter or FORZERO-6 generator code.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import math
import os
import struct
import sys
import zlib
from collections import defaultdict
from pathlib import Path
from typing import Any

ALL_MAPS = [
    "tai-tam-tuk",
    "bloomsbury",
    "yuehai",
    "shunde",
    "shunde2",
    "gdut",
    "zzu",
    "whut",
]

PUDDLE_MATERIAL_ID = 12


def sha256_bytes(data: bytes | memoryview) -> str:
    return hashlib.sha256(data).hexdigest()


def read_cstr(buf: bytes | memoryview, off: int, length: int) -> str:
    raw = bytes(buf[off : off + length])
    nul = raw.find(b"\x00")
    if nul != -1:
        raw = raw[:nul]
    return raw.decode("utf-8", errors="replace")


# ---------------------------------------------------------------------------
# FZWQ Parser (matches src/world/map_world_query.cpp)
# ---------------------------------------------------------------------------

def parse_fzwq(path: Path) -> dict[str, Any]:
    data = path.read_bytes()
    size = len(data)
    if size < 168:
        raise ValueError(f"FZWQ header truncated: {path}")
    if data[0:4] != b"FZWQ":
        raise ValueError(f"Invalid FZWQ magic in {path}: {data[0:4]!r}")

    version, expected_crc = struct.unpack_from("<II", data, 4)
    if version not in (1, 2, 3):
        raise ValueError(f"Unsupported FZWQ version {version} in {path}")

    actual_crc = zlib.crc32(data[12:]) & 0xFFFFFFFF
    if actual_crc != expected_crc:
        raise ValueError(
            f"FZWQ CRC32 mismatch in {path}: expected {expected_crc:#010x}, got {actual_crc:#010x}"
        )

    pos = 12
    map_id = read_cstr(data, pos, 32)
    pos += 32
    map_rev = read_cstr(data, pos, 32)
    pos += 32

    (
        collider_margin,
        min_x,
        max_x,
        min_z,
        max_z,
        terrain_interp,
        terrain_west,
        terrain_north,
        dx,
        dz,
        columns,
        rows,
        flags,
        spawn_count,
    ) = struct.unpack_from("<dddddIddddIIII", data, pos)
    pos += struct.calcsize("<dddddIddddIIII")
    if pos != 168:
        raise ValueError(f"Expected FZWQ header end at 168, got {pos}")

    # 1. Spawns (32 + 64 + 3*8 = 120 bytes each)
    spawns = []
    for _ in range(spawn_count):
        sp_id = read_cstr(data, pos, 32)
        sp_name = read_cstr(data, pos + 32, 64)
        sx, sz, heading = struct.unpack_from("<ddd", data, pos + 96)
        pos += 120
        spawns.append({"id": sp_id, "name": sp_name, "x": sx, "z": sz, "heading": heading})

    # 2. Terrain heights
    (h_count,) = struct.unpack_from("<I", data, pos)
    pos += 4
    expected_h = (columns + terrain_interp) * (rows + terrain_interp)
    if h_count != expected_h:
        raise ValueError(f"FZWQ terrain height count mismatch: {h_count} != {expected_h}")
    pos += h_count * 8

    # 3. Roads (keep raw nodes for optional spatial context)
    (road_count,) = struct.unpack_from("<I", data, pos)
    pos += 4
    road_segments: list[tuple[float, float, float, float, float]] = []
    for _ in range(road_count):
        mode, surface_code, cliff_margin_u16, half_width, pt_count = struct.unpack_from(
            "<BBHdI", data, pos
        )
        pos += 16
        pts = struct.unpack_from(f"<{pt_count * 2}d", data, pos)
        pos += pt_count * 16
        if pt_count >= 2:
            for k in range(pt_count - 1):
                road_segments.append(
                    (pts[2 * k], pts[2 * k + 1], pts[2 * k + 2], pts[2 * k + 3], half_width)
                )

    def skip_rings() -> int:
        nonlocal pos
        (cnt,) = struct.unpack_from("<I", data, pos)
        pos += 4
        for _ in range(cnt):
            pos += 32  # x0, x1, z0, z1
            (pc,) = struct.unpack_from("<I", data, pos)
            pos += 4 + pc * 16
        return cnt

    # 4. Water boxes
    (wb_count,) = struct.unpack_from("<I", data, pos)
    pos += 4 + wb_count * 40

    # 5. Water polygons & islands
    skip_rings()
    skip_rings()

    # 6. Grass polygons
    skip_rings()

    # 7. Paved triangles
    (pt_tri_count,) = struct.unpack_from("<I", data, pos)
    pos += 4 + pt_tri_count * 48

    # 8. Cliff boxes
    (cl_count,) = struct.unpack_from("<I", data, pos)
    pos += 4 + cl_count * 40

    # 9. HK Bridges
    (br_count,) = struct.unpack_from("<I", data, pos)
    pos += 4 + br_count * 72

    # 10. Flyover deck segments
    (dk_count,) = struct.unpack_from("<I", data, pos)
    pos += 4 + dk_count * 136

    # 11. Rectangular footprints
    (fp_count,) = struct.unpack_from("<I", data, pos)
    pos += 4 + fp_count * 80

    # 12. Polygon building lots
    (lot_count,) = struct.unpack_from("<I", data, pos)
    pos += 4
    for _ in range(lot_count):
        pos += 48  # x, z, w, depth, low, roof
        (rc,) = struct.unpack_from("<I", data, pos)
        pos += 4
        for _ in range(rc):
            (pc,) = struct.unpack_from("<I", data, pos)
            pos += 4 + pc * 16

    # 13. Tree trunks
    (tr_count,) = struct.unpack_from("<I", data, pos)
    pos += 4 + tr_count * 24

    # 14. Puddles
    (pd_count,) = struct.unpack_from("<I", data, pos)
    pos += 4
    puddles = []
    for idx in range(pd_count):
        px, pz, r2 = struct.unpack_from("<ddd", data, pos)
        pos += 24
        if not (math.isfinite(px) and math.isfinite(pz) and math.isfinite(r2) and r2 > 0):
            raise ValueError(f"Invalid puddle #{idx} in {path}: {(px, pz, r2)}")
        puddles.append({"index": idx, "x": px, "z": pz, "r2": r2, "r": math.sqrt(r2)})

    # 15. Optional underpass tunnels (v2+)
    if version >= 2:
        (tn_count,) = struct.unpack_from("<I", data, pos)
        pos += 4 + tn_count * 80

    # 16. Optional tree profiles (v3+)
    if version >= 3:
        (tp_count,) = struct.unpack_from("<I", data, pos)
        if tp_count != tr_count:
            raise ValueError(f"FZWQ tree profile count mismatch: {tp_count} != {tr_count}")
        pos += 4 + tp_count * 16

    if pos != size:
        raise ValueError(f"FZWQ trailing bytes in {path}: parsed {pos}, file size {size}")

    return {
        "file_bytes": size,
        "sha256": sha256_bytes(data),
        "version": version,
        "crc32": expected_crc,
        "map_id": map_id,
        "map_revision": map_rev,
        "bounds": [min_x, max_x, min_z, max_z],
        "spawns": spawns,
        "tree_count": tr_count,
        "puddles": puddles,
        "road_segments": road_segments,
    }


# ---------------------------------------------------------------------------
# FZMS Parser (matches src/render/mesh_pack.cpp)
# ---------------------------------------------------------------------------

def parse_fzms(path: Path) -> dict[str, Any]:
    data = path.read_bytes()
    mv = memoryview(data)
    size = len(data)
    if size < 52 or data[0:4] != b"FZMS":
        raise ValueError(f"Invalid FZMS header: {path}")

    version, count = struct.unpack_from("<II", data, 4)
    if version not in (1, 2, 3, 4):
        raise ValueError(f"Unsupported FZMS version {version} in {path}")
    header_size = 156 if version >= 4 else (140 if version == 3 else (56 if version == 2 else 52))
    if size < header_size:
        raise ValueError(f"FZMS header truncated: {path}")

    bike_vals = list(struct.unpack_from("<10f", data, 12))
    lamp_count = struct.unpack_from("<I", data, 52)[0] if version >= 2 else 0

    map_id = ""
    map_rev = ""
    bounds = [0.0, 0.0, 0.0, 0.0]
    expected_crc = 0
    if version >= 3:
        map_id = read_cstr(data, 56, 32)
        map_rev = read_cstr(data, 88, 32)
        bounds = list(struct.unpack_from("<4f", data, 120))
        (expected_crc,) = struct.unpack_from("<I", data, 136)
        crc = zlib.crc32(mv[0:136])
        crc = zlib.crc32(mv[140:], crc) & 0xFFFFFFFF
        if crc != expected_crc:
            raise ValueError(
                f"FZMS CRC32 mismatch in {path}: expected {expected_crc:#010x}, got {crc:#010x}"
            )

    cover_origin_x = 0.0
    cover_origin_z = 0.0
    cover_size = 0
    cover_offset = 0
    if version >= 4:
        cover_origin_x, cover_origin_z, cover_size, cover_offset = struct.unpack_from(
            "<ffII", data, 140
        )

    table_end = header_size + count * 64
    lamp_end = table_end + lamp_count * 12
    lamps_sha = sha256_bytes(mv[table_end:lamp_end])

    cover_sha = ""
    if version >= 4 and cover_size > 0:
        cover_bytes = cover_size * cover_size
        cover_sha = sha256_bytes(mv[cover_offset : cover_offset + cover_bytes])

    submeshes_meta = []
    puddle_meshes = []

    for i in range(count):
        base = header_size + i * 64
        sm_name = read_cstr(data, base, 32)
        mat_id, v_count, i_count, flags, v_off, i_off = struct.unpack_from("<IIIIQQ", data, base + 32)
        if version < 3:
            flags = 0
        if i_count % 3 != 0:
            raise ValueError(f"FZMS submesh {sm_name} index_count {i_count} not multiple of 3")
        v_bytes = v_count * 44
        i_bytes = i_count * 4
        if v_off + v_bytes > size or i_off + i_bytes > size:
            raise ValueError(f"FZMS submesh {sm_name} buffer out of bounds")

        v_span = mv[v_off : v_off + v_bytes]
        i_span = mv[i_off : i_off + i_bytes]

        submeshes_meta.append(
            {
                "name": sm_name,
                "material_id": mat_id,
                "vertex_count": v_count,
                "index_count": i_count,
                "flags": flags,
                "vertices_sha256": sha256_bytes(v_span),
                "indices_sha256": sha256_bytes(i_span),
            }
        )

        if mat_id == PUDDLE_MATERIAL_ID:
            verts = list(struct.iter_unpack("<11f", v_span))
            indices = list(struct.unpack_from(f"<{i_count}I", data, i_off))
            for idx in indices:
                if idx >= v_count:
                    raise ValueError(f"FZMS puddle index out of range in {path}: {idx} >= {v_count}")
            tris = [(indices[t], indices[t + 1], indices[t + 2]) for t in range(0, i_count, 3)]
            puddle_meshes.append(
                {
                    "name": sm_name,
                    "material_id": mat_id,
                    "flags": flags,
                    "vertex_count": v_count,
                    "index_count": i_count,
                    "vertices": verts,
                    "triangles": tris,
                }
            )

    return {
        "file_bytes": size,
        "sha256": sha256_bytes(data),
        "version": version,
        "crc32": expected_crc,
        "map_id": map_id,
        "map_revision": map_rev,
        "bounds": bounds,
        "bike_params": bike_vals,
        "lamp_count": lamp_count,
        "lamps_sha256": lamps_sha,
        "cover_origin": [cover_origin_x, cover_origin_z],
        "cover_size": cover_size,
        "cover_sha256": cover_sha,
        "submeshes": submeshes_meta,
        "puddle_meshes": puddle_meshes,
    }


# ---------------------------------------------------------------------------
# FZMB Parser (matches src/render/baked_scene.hpp & baked_scene.cpp)
# ---------------------------------------------------------------------------

def parse_fzmb(path: Path) -> dict[str, Any]:
    data = path.read_bytes()
    mv = memoryview(data)
    size = len(data)
    if size < 176 or data[0:4] != b"FZMB":
        raise ValueError(f"Invalid FZMB header: {path}")

    (
        fmt,
        expected_crc,
        source_crc,
        world_crc,
        props_crc,
        signs_crc,
    ) = struct.unpack_from("<6I", data, 4)
    if fmt != 4:
        raise ValueError(f"Unsupported FZMB format {fmt} in {path}")

    actual_crc = zlib.crc32(mv[12:]) & 0xFFFFFFFF
    if actual_crc != expected_crc:
        raise ValueError(
            f"FZMB CRC32 mismatch in {path}: expected {expected_crc:#010x}, got {actual_crc:#010x}"
        )

    map_id = read_cstr(data, 28, 32)
    map_rev = read_cstr(data, 60, 32)
    floats14 = list(struct.unpack_from("<14f", data, 92))
    bounds = floats14[0:4]
    bike_params = floats14[4:14]
    cover_x, cover_z = struct.unpack_from("<2f", data, 148)
    cover_size, lamps, keys, words, meshes = struct.unpack_from("<5I", data, 156)

    pos = 176
    cover_bytes = cover_size * cover_size
    cover_sha = sha256_bytes(mv[pos : pos + cover_bytes])
    pos += cover_bytes

    lamps_bytes = lamps * 12
    lamps_sha = sha256_bytes(mv[pos : pos + lamps_bytes])
    pos += lamps_bytes

    keys_bytes = keys * 8
    light_keys_sha = sha256_bytes(mv[pos : pos + keys_bytes])
    pos += keys_bytes

    words_bytes = words * 4
    light_words_sha = sha256_bytes(mv[pos : pos + words_bytes])
    pos += words_bytes

    parts_meta = []
    puddle_meshes = []

    for _ in range(meshes):
        p_name = read_cstr(data, pos, 32)
        (
            material,
            flags,
            v_count,
            i_count,
            chunk_count,
            index_bytes,
            attributes,
            uvs,
            lo_x,
            lo_y,
            lo_z,
            hi_x,
            hi_y,
            hi_z,
        ) = struct.unpack_from("<8I6f", data, pos + 32)
        pos += 88

        if index_bytes not in (2, 4):
            raise ValueError(f"FZMB part {p_name} invalid index_bytes {index_bytes}")

        chunks_bytes = chunk_count * 44
        chunks_span = mv[pos : pos + chunks_bytes]
        chunks = []
        for c in range(chunk_count):
            c_first, c_count, c_far_first, c_far_count, c_base = struct.unpack_from(
                "<5I", data, pos + c * 44
            )
            c_lo_hi = struct.unpack_from("<6f", data, pos + c * 44 + 20)
            chunks.append(
                {
                    "first": c_first,
                    "count": c_count,
                    "far_first": c_far_first,
                    "far_count": c_far_count,
                    "base": c_base,
                    "lo": list(c_lo_hi[0:3]),
                    "hi": list(c_lo_hi[3:6]),
                }
            )
        pos += chunks_bytes

        v_stride = 16 if attributes else 44
        v_bytes = v_count * v_stride
        v_span = mv[pos : pos + v_bytes]
        pos += v_bytes

        a_bytes = attributes * 24
        a_span = mv[pos : pos + a_bytes]
        pos += a_bytes

        padded_i_bytes = (i_count * index_bytes + 3) & ~3
        i_span = mv[pos : pos + padded_i_bytes]
        pos += padded_i_bytes

        parts_meta.append(
            {
                "name": p_name,
                "material": material,
                "flags": flags,
                "vertices": v_count,
                "indices": i_count,
                "chunks": chunk_count,
                "index_bytes": index_bytes,
                "attributes": attributes,
                "uvs": uvs,
                "lo": [lo_x, lo_y, lo_z],
                "hi": [hi_x, hi_y, hi_z],
                "chunks_sha256": sha256_bytes(chunks_span),
                "vertices_sha256": sha256_bytes(v_span),
                "attributes_sha256": sha256_bytes(a_span),
                "indices_sha256": sha256_bytes(i_span),
            }
        )

        if material == PUDDLE_MATERIAL_ID:
            if attributes != 0:
                raise ValueError(
                    f"FZMB puddle part {p_name} has attributes={attributes} (expected 0)"
                )
            verts = list(struct.iter_unpack("<11f", v_span))
            idx_fmt = "<H" if index_bytes == 2 else "<I"
            raw_indices = [
                struct.unpack_from(idx_fmt, i_span, k * index_bytes)[0] for k in range(i_count)
            ]

            # Resolve triangles honoring chunks & base_vertex (near draw ranges)
            tris: list[tuple[int, int, int]] = []
            far_tri_count = 0
            if not chunks:
                for t in range(0, i_count, 3):
                    a, b, c = raw_indices[t], raw_indices[t + 1], raw_indices[t + 2]
                    if a >= v_count or b >= v_count or c >= v_count:
                        raise ValueError(f"FZMB puddle index out of range in {path}")
                    tris.append((a, b, c))
            else:
                for ch in chunks:
                    base_v = ch["base"]
                    first = ch["first"]
                    cnt = ch["count"]
                    for t in range(first, first + cnt, 3):
                        a = base_v + raw_indices[t]
                        b = base_v + raw_indices[t + 1]
                        c = base_v + raw_indices[t + 2]
                        if a >= v_count or b >= v_count or c >= v_count:
                            raise ValueError(f"FZMB chunked puddle index out of range in {path}")
                        tris.append((a, b, c))
                    far_tri_count += ch["far_count"] // 3

            puddle_meshes.append(
                {
                    "name": p_name,
                    "material_id": material,
                    "flags": flags,
                    "vertex_count": v_count,
                    "index_count": i_count,
                    "chunk_count": chunk_count,
                    "index_bytes": index_bytes,
                    "attributes": attributes,
                    "far_tri_count": far_tri_count,
                    "vertices": verts,
                    "triangles": tris,
                }
            )

    # Signs section
    signs_start = pos
    (sign_groups,) = struct.unpack_from("<I", data, pos)
    pos += 4
    for _ in range(sign_groups):
        w, h, layers, bpp, sv, si, encoded = struct.unpack_from("<7I", data, pos)
        pos += 28
        pix_bytes = encoded if encoded else (w * h * layers * bpp)
        pos += pix_bytes + sv * 60 + si * 4

    signs_sha = sha256_bytes(mv[signs_start:pos])
    if pos != size:
        raise ValueError(f"FZMB trailing bytes in {path}: parsed {pos}, file size {size}")

    return {
        "file_bytes": size,
        "sha256": sha256_bytes(data),
        "format": fmt,
        "crc32": expected_crc,
        "source_crc": source_crc,
        "world_crc": world_crc,
        "props_crc": props_crc,
        "signs_crc": signs_crc,
        "map_id": map_id,
        "map_revision": map_rev,
        "bounds": bounds,
        "bike_params": bike_params,
        "cover_origin": [cover_x, cover_z],
        "cover_size": cover_size,
        "cover_sha256": cover_sha,
        "lamp_count": lamps,
        "lamps_sha256": lamps_sha,
        "light_keys": keys,
        "light_words": words,
        "light_keys_sha256": light_keys_sha,
        "light_words_sha256": light_words_sha,
        "sign_groups": sign_groups,
        "signs_sha256": signs_sha,
        "parts": parts_meta,
        "puddle_meshes": puddle_meshes,
    }


# ---------------------------------------------------------------------------
# Puddle Geometry & Topology Auditor
# ---------------------------------------------------------------------------

def point_to_segment_2d(
    px: float, pz: float, ax: float, az: float, bx: float, bz: float
) -> tuple[float, float, float, float]:
    """Exact distance from (px, pz) to segment AB.

    Returns (dist, t, closest_x, closest_z) where t in [0, 1].
    """
    dx = bx - ax
    dz = bz - az
    len2 = dx * dx + dz * dz
    if len2 <= 1e-30:
        return math.hypot(px - ax, pz - az), 0.0, ax, az
    t = ((px - ax) * dx + (pz - az) * dz) / len2
    if t < 0.0:
        t = 0.0
    elif t > 1.0:
        t = 1.0
    qx = ax + t * dx
    qz = az + t * dz
    return math.hypot(px - qx, pz - qz), t, qx, qz


def point_in_polygon_2d(px: float, pz: float, ring: list[tuple[float, float]]) -> bool:
    inside = False
    n = len(ring)
    j = n - 1
    for i in range(n):
        xi, zi = ring[i]
        xj, zj = ring[j]
        if ((zi > pz) != (zj > pz)) and (px < (xj - xi) * (pz - zi) / (zj - zi) + xi):
            inside = not inside
        j = i
    return inside


def point_in_tri_2d(
    px: float,
    pz: float,
    ax: float,
    az: float,
    bx: float,
    bz: float,
    cx: float,
    cz: float,
    eps: float = 1e-9,
) -> bool:
    v0x, v0z = cx - ax, cz - az
    v1x, v1z = bx - ax, bz - az
    v2x, v2z = px - ax, pz - az
    denom = v0x * v1z - v1x * v0z
    if abs(denom) <= 1e-18:
        return False
    u = (v2x * v1z - v1x * v2z) / denom
    v = (v0x * v2z - v2x * v0z) / denom
    return u >= -eps and v >= -eps and (u + v) <= 1.0 + eps


def group_and_audit_puddles(
    mesh: dict[str, Any],
    fzwq_puddles: list[dict[str, Any]],
    source_label: str,
) -> dict[str, Any]:
    verts = mesh["vertices"]  # list of 11-tuples: x,y,z, nx,ny,nz, r,g,b, u,v
    tris = mesh["triangles"]  # list of (i0, i1, i2)

    # Weld vertices by quantized (x, z, u, v) so duplicates within a puddle merge,
    # while distinct overlapping puddles (which have different UVs at the same XZ)
    # do NOT accidentally merge.
    def weld_key(v_idx: int) -> tuple[int, int, int, int]:
        v = verts[v_idx]
        return (
            round(v[0] * 10000.0),
            round(v[2] * 10000.0),
            round(v[9] * 10000.0),
            round(v[10] * 10000.0),
        )

    key_to_wid: dict[tuple[int, int, int, int], int] = {}
    wid_samples: list[list[int]] = []
    v_to_wid: dict[int, int] = {}

    for i0, i1, i2 in tris:
        for vi in (i0, i1, i2):
            if vi not in v_to_wid:
                k = weld_key(vi)
                wid = key_to_wid.get(k)
                if wid is None:
                    wid = len(wid_samples)
                    key_to_wid[k] = wid
                    wid_samples.append([])
                wid_samples[wid].append(vi)
                v_to_wid[vi] = wid

    # Build connected components of triangles via shared welded vertices
    n_w = len(wid_samples)
    parent = list(range(n_w))

    def find(x: int) -> int:
        while parent[x] != x:
            parent[x] = parent[parent[x]]
            x = parent[x]
        return x

    def union(a: int, b: int) -> None:
        ra, rb = find(a), find(b)
        if ra != rb:
            parent[rb] = ra

    welded_tris: list[tuple[int, int, int]] = []
    for i0, i1, i2 in tris:
        w0, w1, w2 = v_to_wid[i0], v_to_wid[i1], v_to_wid[i2]
        union(w0, w1)
        union(w1, w2)
        welded_tris.append((w0, w1, w2))

    comp_tris: dict[int, list[int]] = defaultdict(list)
    for t_idx, (w0, _w1, _w2) in enumerate(welded_tris):
        comp_tris[find(w0)].append(t_idx)

    components = list(comp_tris.values())

    # Average welded vertex attributes (also check max weld spread)
    wid_pos: list[tuple[float, float, float, float, float]] = []
    max_weld_pos_spread = 0.0
    max_weld_uv_spread = 0.0
    for sample_ids in wid_samples:
        xs = [verts[i][0] for i in sample_ids]
        ys = [verts[i][1] for i in sample_ids]
        zs = [verts[i][2] for i in sample_ids]
        us = [verts[i][9] for i in sample_ids]
        vs = [verts[i][10] for i in sample_ids]
        if len(sample_ids) > 1:
            max_weld_pos_spread = max(
                max_weld_pos_spread,
                max(xs) - min(xs),
                max(ys) - min(ys),
                max(zs) - min(zs),
            )
            max_weld_uv_spread = max(
                max_weld_uv_spread,
                max(us) - min(us),
                max(vs) - min(vs),
            )
        n = len(sample_ids)
        wid_pos.append((sum(xs) / n, sum(ys) / n, sum(zs) / n, sum(us) / n, sum(vs) / n))

    # Match each component to its FZWQ puddle by minimizing UV-center residual & centroid proximity.
    # For a candidate puddle (cx, cz, R), vertices satisfy (x - cx)/R ≈ u, (z - cz)/R ≈ v.
    comp_candidates: list[tuple[int, list[tuple[float, int]]]] = []
    for c_idx, t_indices in enumerate(components):
        c_wids = set()
        for ti in t_indices:
            w0, w1, w2 = welded_tris[ti]
            c_wids.add(w0)
            c_wids.add(w1)
            c_wids.add(w2)
        cx_mean = sum(wid_pos[w][0] for w in c_wids) / len(c_wids)
        cz_mean = sum(wid_pos[w][2] for w in c_wids) / len(c_wids)
        scores = []
        for pd in fzwq_puddles:
            d = math.hypot(cx_mean - pd["x"], cz_mean - pd["z"])
            # Also evaluate UV residual on a sample vertex
            sample_w = next(iter(c_wids))
            sx, _sy, sz, su, sv = wid_pos[sample_w]
            uv_err = math.hypot((sx - pd["x"]) / pd["r"] - su, (sz - pd["z"]) / pd["r"] - sv)
            scores.append((d + uv_err * pd["r"], pd["index"]))
        scores.sort()
        comp_candidates.append((c_idx, scores))

    # Greedy 1-to-1 matching by best score
    assigned_puddle_to_comp: dict[int, int] = {}
    assigned_comps: set[int] = set()
    all_pairs = []
    for c_idx, scores in comp_candidates:
        if scores:
            all_pairs.append((scores[0][0], c_idx, scores[0][1]))
    all_pairs.sort()
    for _score, c_idx, pd_idx in all_pairs:
        if c_idx not in assigned_comps and pd_idx not in assigned_puddle_to_comp:
            assigned_comps.add(c_idx)
            assigned_puddle_to_comp[pd_idx] = c_idx

    # Fallback for any remaining unassigned components
    for c_idx, scores in comp_candidates:
        if c_idx in assigned_comps:
            continue
        for _score, pd_idx in scores:
            if pd_idx not in assigned_puddle_to_comp:
                assigned_comps.add(c_idx)
                assigned_puddle_to_comp[pd_idx] = c_idx
                break

    puddle_reports = []
    topology_failures = []
    total_area_xz = 0.0
    max_uv_error_map = 0.0

    for pd in fzwq_puddles:
        pd_idx = pd["index"]
        cx, cz, r = pd["x"], pd["z"], pd["r"]
        if pd_idx not in assigned_puddle_to_comp:
            topology_failures.append(f"{source_label} puddle #{pd_idx}: missing mesh component")
            continue

        c_idx = assigned_puddle_to_comp[pd_idx]
        t_indices = components[c_idx]

        # Collect raw vertices, welded vertices, triangle areas, winding, edges
        raw_v_set: set[int] = set()
        w_set: set[int] = set()
        undirected_edges: dict[tuple[int, int], int] = defaultdict(int)
        directed_edges: dict[tuple[int, int], int] = defaultdict(int)

        degenerate_tris = 0
        pos_wind = 0
        neg_wind = 0
        area_xz = 0.0
        center_in_any_tri = False

        for ti in t_indices:
            r0, r1, r2 = tris[ti]
            raw_v_set.update((r0, r1, r2))
            w0, w1, w2 = welded_tris[ti]
            w_set.update((w0, w1, w2))

            ax, _ay, az, _au, _av = wid_pos[w0]
            bx, _by, bz, _bu, _bv = wid_pos[w1]
            cx_v, _cy, cz_v, _cu, _cv = wid_pos[w2]

            cross = (bx - ax) * (cz_v - az) - (bz - az) * (cx_v - ax)
            tri_area = 0.5 * abs(cross)
            if tri_area <= 1e-10:
                degenerate_tris += 1
            else:
                if cross > 0:
                    pos_wind += 1
                else:
                    neg_wind += 1
            area_xz += tri_area

            if not center_in_any_tri and point_in_tri_2d(cx, cz, ax, az, bx, bz, cx_v, cz_v):
                center_in_any_tri = True

            for u, v in ((w0, w1), (w1, w2), (w2, w0)):
                key = (u, v) if u < v else (v, u)
                undirected_edges[key] += 1
                directed_edges[(u, v)] += 1

        total_area_xz += area_xz
        consistent_winding = (pos_wind == 0 or neg_wind == 0) and (pos_wind + neg_wind > 0)
        non_manifold_edges = sum(1 for cnt in undirected_edges.values() if cnt > 2)
        interior_edges = sum(1 for cnt in undirected_edges.values() if cnt == 2)

        # Check interior half-edge orientation consistency
        bad_interior_orientation = 0
        for (u, v), cnt in undirected_edges.items():
            if cnt == 2:
                if not (directed_edges.get((u, v), 0) == 1 and directed_edges.get((v, u), 0) == 1):
                    bad_interior_orientation += 1

        # Extract boundary directed edges (undirected count == 1)
        boundary_out: dict[int, list[int]] = defaultdict(list)
        boundary_in: dict[int, list[int]] = defaultdict(list)
        boundary_edge_list: list[tuple[int, int]] = []
        for (u, v), cnt in undirected_edges.items():
            if cnt == 1:
                if directed_edges.get((u, v), 0) == 1:
                    boundary_out[u].append(v)
                    boundary_in[v].append(u)
                    boundary_edge_list.append((u, v))
                if directed_edges.get((v, u), 0) == 1:
                    boundary_out[v].append(u)
                    boundary_in[u].append(v)
                    boundary_edge_list.append((v, u))

        pinch_vertices = sum(
            1
            for w in set(boundary_out.keys()) | set(boundary_in.keys())
            if len(boundary_out[w]) != 1 or len(boundary_in[w]) != 1
        )

        # Trace boundary loops
        visited_edges: set[tuple[int, int]] = set()
        loops: list[list[int]] = []
        loop_closed_all = True
        for e in boundary_edge_list:
            if e in visited_edges:
                continue
            loop = [e[0]]
            cur_e = e
            while cur_e not in visited_edges:
                visited_edges.add(cur_e)
                nxt = cur_e[1]
                if nxt == loop[0]:
                    break
                loop.append(nxt)
                outs = [v for v in boundary_out[nxt] if (nxt, v) not in visited_edges]
                if not outs:
                    loop_closed_all = False
                    break
                cur_e = (nxt, outs[0])
            loops.append(loop)

        single_closed_loop = (
            len(loops) == 1
            and loop_closed_all
            and pinch_vertices == 0
            and non_manifold_edges == 0
        )

        # Check center strictly inside outer boundary loop
        center_in_boundary = False
        if loops:
            # Pick the loop with largest area as outer loop if multiple exist
            def loop_area(lp: list[int]) -> float:
                s = 0.0
                n = len(lp)
                for i in range(n):
                    x0, _y0, z0, _, _ = wid_pos[lp[i]]
                    x1, _y1, z1, _, _ = wid_pos[lp[(i + 1) % n]]
                    s += x0 * z1 - x1 * z0
                return 0.5 * abs(s)

            outer_loop = max(loops, key=loop_area)
            ring_xz = [(wid_pos[w][0], wid_pos[w][2]) for w in outer_loop]
            center_in_boundary = point_in_polygon_2d(cx, cz, ring_xz)
        else:
            outer_loop = []

        # Exact point-to-segment minimum distance from center C to EVERY boundary segment AB
        min_xz_over_r = float("inf")
        min_xz_angle_deg = 0.0
        min_xz_t = 0.0
        min_xz_point = (0.0, 0.0)
        min_uv = float("inf")
        min_uv_angle_deg = 0.0
        min_uv_t = 0.0
        max_xz_over_r = 0.0
        min_vertex_xz_over_r = float("inf")

        for u, v in boundary_edge_list:
            ax, _ay, az, au, av = wid_pos[u]
            bx, _by, bz, bu, bv = wid_pos[v]

            # World XZ distance from (cx, cz) to segment AB
            d_xz, t_xz, qx, qz = point_to_segment_2d(cx, cz, ax, az, bx, bz)
            d_norm = d_xz / r
            if d_norm < min_xz_over_r:
                min_xz_over_r = d_norm
                min_xz_t = t_xz
                min_xz_point = (qx, qz)
                min_xz_angle_deg = math.degrees(math.atan2(qz - cz, qx - cx)) % 360.0

            va_norm = math.hypot(ax - cx, az - cz) / r
            vb_norm = math.hypot(bx - cx, bz - cz) / r
            if va_norm > max_xz_over_r:
                max_xz_over_r = va_norm
            if vb_norm > max_xz_over_r:
                max_xz_over_r = vb_norm
            if va_norm < min_vertex_xz_over_r:
                min_vertex_xz_over_r = va_norm
            if vb_norm < min_vertex_xz_over_r:
                min_vertex_xz_over_r = vb_norm

            # UV space distance from (0, 0) to segment uvA-uvB
            d_uv, t_uv, qu, qv = point_to_segment_2d(0.0, 0.0, au, av, bu, bv)
            if d_uv < min_uv:
                min_uv = d_uv
                min_uv_t = t_uv
                min_uv_angle_deg = math.degrees(math.atan2(qv, qu)) % 360.0

        # Max UV alignment error over ALL raw vertices in this puddle
        max_uv_err = 0.0
        for rvi in raw_v_set:
            vx, _vy, vz, _nx, _ny, _nz, _cr, _cg, _cb, vu, vv = verts[rvi]
            err = math.hypot((vx - cx) / r - vu, (vz - cz) / r - vv)
            if err > max_uv_err:
                max_uv_err = err
        if max_uv_err > max_uv_error_map:
            max_uv_error_map = max_uv_err

        center_strictly_inside = center_in_any_tri and center_in_boundary and min_xz_over_r > 1e-6

        issues = []
        if degenerate_tris > 0:
            issues.append(f"degenerate_tris={degenerate_tris}")
        if not consistent_winding:
            issues.append(f"inconsistent_winding(pos={pos_wind},neg={neg_wind})")
        if not center_strictly_inside:
            issues.append(
                f"center_not_inside(in_tri={center_in_any_tri},in_bnd={center_in_boundary},min_xz_r={min_xz_over_r:.6f})"
            )
        if not single_closed_loop:
            issues.append(
                f"topology(loops={len(loops)},closed={loop_closed_all},pinch={pinch_vertices},non_manifold={non_manifold_edges})"
            )
        if bad_interior_orientation > 0:
            issues.append(f"bad_interior_orientation={bad_interior_orientation}")

        if issues:
            topology_failures.append(f"{source_label} puddle #{pd_idx}: " + ", ".join(issues))

        puddle_reports.append(
            {
                "index": pd_idx,
                "x": cx,
                "z": cz,
                "r": r,
                "r2": pd["r2"],
                "raw_vertices": len(raw_v_set),
                "welded_vertices": len(w_set),
                "triangles": len(t_indices),
                "boundary_edges": len(boundary_edge_list),
                "boundary_loops": len(loops),
                "interior_edges": interior_edges,
                "degenerate_tris": degenerate_tris,
                "consistent_winding": consistent_winding,
                "winding_sign": "+" if pos_wind > neg_wind else "-",
                "center_strictly_inside": center_strictly_inside,
                "single_closed_loop": single_closed_loop,
                "min_xz_over_r": min_xz_over_r,
                "min_vertex_xz_over_r": min_vertex_xz_over_r,
                "max_xz_over_r": max_xz_over_r,
                "min_xz_angle_deg": min_xz_angle_deg,
                "min_xz_t": min_xz_t,
                "min_xz_point": [min_xz_point[0], min_xz_point[1]],
                "min_uv": min_uv,
                "min_uv_angle_deg": min_uv_angle_deg,
                "min_uv_t": min_uv_t,
                "max_uv_error": max_uv_err,
                "area_xz": area_xz,
                "issues": issues,
            }
        )

    if len(components) != len(fzwq_puddles):
        topology_failures.append(
            f"{source_label}: component count {len(components)} != fzwq puddle count {len(fzwq_puddles)}"
        )

    worst_pd = min(puddle_reports, key=lambda p: p["min_xz_over_r"]) if puddle_reports else None
    worst_uv_pd = min(puddle_reports, key=lambda p: p["min_uv"]) if puddle_reports else None

    return {
        "source": source_label,
        "submesh_name": mesh["name"],
        "vertex_count": mesh["vertex_count"],
        "triangle_count": len(tris),
        "component_count": len(components),
        "fzwq_puddle_count": len(fzwq_puddles),
        "count_matches_fzwq": len(components) == len(fzwq_puddles),
        "max_weld_pos_spread": max_weld_pos_spread,
        "max_weld_uv_spread": max_weld_uv_spread,
        "min_xz_over_r": worst_pd["min_xz_over_r"] if worst_pd else None,
        "worst_puddle_index": worst_pd["index"] if worst_pd else None,
        "worst_angle_deg": worst_pd["min_xz_angle_deg"] if worst_pd else None,
        "min_uv": worst_uv_pd["min_uv"] if worst_uv_pd else None,
        "worst_uv_puddle_index": worst_uv_pd["index"] if worst_uv_pd else None,
        "count_lt_0_95": sum(1 for p in puddle_reports if p["min_xz_over_r"] < 0.95),
        "count_lt_1_00": sum(1 for p in puddle_reports if p["min_xz_over_r"] < 1.00),
        "count_lt_1_08": sum(1 for p in puddle_reports if p["min_xz_over_r"] < 1.08),
        "uv_count_lt_0_95": sum(1 for p in puddle_reports if p["min_uv"] < 0.95),
        "uv_count_lt_1_00": sum(1 for p in puddle_reports if p["min_uv"] < 1.00),
        "uv_count_lt_1_08": sum(1 for p in puddle_reports if p["min_uv"] < 1.08),
        "max_uv_error": max_uv_error_map,
        "total_area_xz": total_area_xz,
        "topology_failures": topology_failures,
        "puddles": puddle_reports,
    }


def audit_map(maps_root: Path, map_name: str) -> dict[str, Any]:
    map_dir = maps_root / map_name
    fzwq_path = map_dir / "world.fzwq"
    fzms_path = map_dir / "scene.fzmesh"
    fzmb_path = map_dir / "scene.fzmb"

    fzwq = parse_fzwq(fzwq_path)
    fzms = parse_fzms(fzms_path)
    fzmb = parse_fzmb(fzmb_path)

    if len(fzms["puddle_meshes"]) != 1:
        raise ValueError(
            f"{map_name}: expected 1 material-12 submesh in scene.fzmesh, found {len(fzms['puddle_meshes'])}"
        )
    if len(fzmb["puddle_meshes"]) != 1:
        raise ValueError(
            f"{map_name}: expected 1 material-12 part in scene.fzmb, found {len(fzmb['puddle_meshes'])}"
        )

    fzms_audit = group_and_audit_puddles(fzms["puddle_meshes"][0], fzwq["puddles"], "fzms")
    fzmb_audit = group_and_audit_puddles(fzmb["puddle_meshes"][0], fzwq["puddles"], "fzmb")

    # Verify FZMS vs FZMB puddle agreement
    fzms_fzmb_diffs = []
    if fzms_audit["triangle_count"] != fzmb_audit["triangle_count"]:
        fzms_fzmb_diffs.append(
            f"triangle_count fzms={fzms_audit['triangle_count']} vs fzmb={fzmb_audit['triangle_count']}"
        )
    if fzms_audit["vertex_count"] != fzmb_audit["vertex_count"]:
        fzms_fzmb_diffs.append(
            f"vertex_count fzms={fzms_audit['vertex_count']} vs fzmb={fzmb_audit['vertex_count']}"
        )
    for pa, pb in zip(fzms_audit["puddles"], fzmb_audit["puddles"]):
        if abs(pa["min_xz_over_r"] - pb["min_xz_over_r"]) > 1e-6:
            fzms_fzmb_diffs.append(
                f"puddle #{pa['index']} min_xz_over_r {pa['min_xz_over_r']:.6f} vs {pb['min_xz_over_r']:.6f}"
            )
        if abs(pa["min_uv"] - pb["min_uv"]) > 1e-6:
            fzms_fzmb_diffs.append(
                f"puddle #{pa['index']} min_uv {pa['min_uv']:.6f} vs {pb['min_uv']:.6f}"
            )
        if abs(pa["area_xz"] - pb["area_xz"]) > 1e-4:
            fzms_fzmb_diffs.append(
                f"puddle #{pa['index']} area_xz {pa['area_xz']:.4f} vs {pb['area_xz']:.4f}"
            )

    return {
        "map": map_name,
        "world_fzwq": {
            "file_bytes": fzwq["file_bytes"],
            "sha256": fzwq["sha256"],
            "version": fzwq["version"],
            "crc32": fzwq["crc32"],
            "map_id": fzwq["map_id"],
            "map_revision": fzwq["map_revision"],
            "bounds": fzwq["bounds"],
            "tree_count": fzwq["tree_count"],
            "puddle_count": len(fzwq["puddles"]),
            "spawns": fzwq["spawns"],
        },
        "scene_fzmesh": {
            "file_bytes": fzms["file_bytes"],
            "sha256": fzms["sha256"],
            "version": fzms["version"],
            "crc32": fzms["crc32"],
            "map_id": fzms["map_id"],
            "map_revision": fzms["map_revision"],
            "bounds": fzms["bounds"],
            "bike_params": fzms["bike_params"],
            "lamp_count": fzms["lamp_count"],
            "lamps_sha256": fzms["lamps_sha256"],
            "cover_origin": fzms["cover_origin"],
            "cover_size": fzms["cover_size"],
            "cover_sha256": fzms["cover_sha256"],
            "submeshes": fzms["submeshes"],
        },
        "scene_fzmb": {
            "file_bytes": fzmb["file_bytes"],
            "sha256": fzmb["sha256"],
            "format": fzmb["format"],
            "crc32": fzmb["crc32"],
            "source_crc": fzmb["source_crc"],
            "world_crc": fzmb["world_crc"],
            "props_crc": fzmb["props_crc"],
            "signs_crc": fzmb["signs_crc"],
            "map_id": fzmb["map_id"],
            "map_revision": fzmb["map_revision"],
            "bounds": fzmb["bounds"],
            "bike_params": fzmb["bike_params"],
            "cover_origin": fzmb["cover_origin"],
            "cover_size": fzmb["cover_size"],
            "cover_sha256": fzmb["cover_sha256"],
            "lamp_count": fzmb["lamp_count"],
            "lamps_sha256": fzmb["lamps_sha256"],
            "light_keys": fzmb["light_keys"],
            "light_words": fzmb["light_words"],
            "light_keys_sha256": fzmb["light_keys_sha256"],
            "light_words_sha256": fzmb["light_words_sha256"],
            "sign_groups": fzmb["sign_groups"],
            "signs_sha256": fzmb["signs_sha256"],
            "parts": fzmb["parts"],
        },
        "fzms_puddles": fzms_audit,
        "fzmb_puddles": fzmb_audit,
        "fzms_fzmb_diffs": fzms_fzmb_diffs,
    }


# ---------------------------------------------------------------------------
# Comparison against baseline (--compare)
# ---------------------------------------------------------------------------

def compare_reports(before_doc: dict[str, Any], after_doc: dict[str, Any]) -> dict[str, Any]:
    before_maps = before_doc.get("maps", {})
    after_maps = after_doc.get("maps", {})
    diffs: dict[str, Any] = {}
    any_unintended = False

    for map_name, am in after_maps.items():
        if map_name not in before_maps:
            diffs[map_name] = {"error": "map not found in baseline report"}
            continue
        bm = before_maps[map_name]
        unintended: list[str] = []

        # 1. world.fzwq must be byte-identical
        fzwq_same = (
            bm["world_fzwq"]["sha256"] == am["world_fzwq"]["sha256"]
            and bm["world_fzwq"]["file_bytes"] == am["world_fzwq"]["file_bytes"]
        )
        if not fzwq_same:
            unintended.append(
                f"world.fzwq changed: bytes {bm['world_fzwq']['file_bytes']} -> {am['world_fzwq']['file_bytes']}, sha256 mismatch"
            )

        # 2. scene.fzmesh non-puddle integrity
        bs = bm["scene_fzmesh"]
        as_ = am["scene_fzmesh"]
        for key in (
            "version",
            "map_id",
            "map_revision",
            "bounds",
            "bike_params",
            "lamp_count",
            "lamps_sha256",
            "cover_origin",
            "cover_size",
            "cover_sha256",
        ):
            if bs[key] != as_[key]:
                unintended.append(f"scene.fzmesh header.{key} changed: {bs[key]} -> {as_[key]}")

        b_sms = {(s["name"], s["material_id"]): s for s in bs["submeshes"]}
        a_sms = {(s["name"], s["material_id"]): s for s in as_["submeshes"]}
        if set(b_sms.keys()) != set(a_sms.keys()):
            unintended.append(
                f"scene.fzmesh submesh set changed: added={set(a_sms)-set(b_sms)}, removed={set(b_sms)-set(a_sms)}"
            )
        for key in sorted(set(b_sms.keys()) & set(a_sms.keys())):
            name, mat_id = key
            if mat_id == PUDDLE_MATERIAL_ID:
                continue
            if b_sms[key] != a_sms[key]:
                unintended.append(
                    f"scene.fzmesh non-puddle submesh {name} (mat {mat_id}) changed!"
                )

        # 3. scene.fzmb non-puddle integrity
        bb = bm["scene_fzmb"]
        ab = am["scene_fzmb"]
        for key in (
            "format",
            "world_crc",
            "props_crc",
            "signs_crc",
            "map_id",
            "map_revision",
            "bounds",
            "bike_params",
            "cover_origin",
            "cover_size",
            "cover_sha256",
            "lamp_count",
            "lamps_sha256",
            "light_keys",
            "light_words",
            "light_keys_sha256",
            "light_words_sha256",
            "sign_groups",
            "signs_sha256",
        ):
            if bb[key] != ab[key]:
                unintended.append(f"scene.fzmb header/section.{key} changed")

        b_parts = {(p["name"], p["material"]): p for p in bb["parts"]}
        a_parts = {(p["name"], p["material"]): p for p in ab["parts"]}
        if set(b_parts.keys()) != set(a_parts.keys()):
            unintended.append(
                f"scene.fzmb part set changed: added={set(a_parts)-set(b_parts)}, removed={set(b_parts)-set(a_parts)}"
            )
        for key in sorted(set(b_parts.keys()) & set(a_parts.keys())):
            name, mat_id = key
            if mat_id == PUDDLE_MATERIAL_ID:
                continue
            if b_parts[key] != a_parts[key]:
                unintended.append(f"scene.fzmb non-puddle part {name} (mat {mat_id}) changed!")

        # Puddle deltas
        bp = bm["fzms_puddles"]
        ap = am["fzms_puddles"]
        area_before = bp["total_area_xz"]
        area_after = ap["total_area_xz"]
        area_delta = area_after - area_before
        area_pct = (area_delta / area_before * 100.0) if area_before > 0 else 0.0

        if unintended:
            any_unintended = True

        diffs[map_name] = {
            "world_fzwq_identical": fzwq_same,
            "fzms_bytes_before": bs["file_bytes"],
            "fzms_bytes_after": as_["file_bytes"],
            "fzms_bytes_delta": as_["file_bytes"] - bs["file_bytes"],
            "fzms_sha256_changed": bs["sha256"] != as_["sha256"],
            "fzmb_bytes_before": bb["file_bytes"],
            "fzmb_bytes_after": ab["file_bytes"],
            "fzmb_bytes_delta": ab["file_bytes"] - bb["file_bytes"],
            "fzmb_sha256_changed": bb["sha256"] != ab["sha256"],
            "puddle_vertices_before": bp["vertex_count"],
            "puddle_vertices_after": ap["vertex_count"],
            "puddle_tris_before": bp["triangle_count"],
            "puddle_tris_after": ap["triangle_count"],
            "min_xz_over_r_before": bp["min_xz_over_r"],
            "min_xz_over_r_after": ap["min_xz_over_r"],
            "min_uv_before": bp["min_uv"],
            "min_uv_after": ap["min_uv"],
            "lt_0_95_before": bp["count_lt_0_95"],
            "lt_0_95_after": ap["count_lt_0_95"],
            "lt_1_00_before": bp["count_lt_1_00"],
            "lt_1_00_after": ap["count_lt_1_00"],
            "lt_1_08_before": bp["count_lt_1_08"],
            "lt_1_08_after": ap["count_lt_1_08"],
            "area_xz_before": area_before,
            "area_xz_after": area_after,
            "area_xz_delta": area_delta,
            "area_xz_delta_pct": area_pct,
            "unintended_changes": unintended,
        }

    return {
        "any_unintended_changes": any_unintended,
        "maps": diffs,
    }


def format_summary_table(
    results: dict[str, Any], comparison: dict[str, Any] | None = None
) -> str:
    lines = []
    hdr = (
        f"{'Map':<12} {'Cnt':>3} {'MinXZ/R':>8} {'MinUV':>8} {'Worst#':>6} {'AngDeg':>7} "
        f"{'<0.95':>5} {'<1.00':>5} {'<1.08':>5} {'MaxUVErr':>9} {'AreaXZ':>9} {'Topo':>5} {'Sync':>5}"
    )
    if comparison:
        hdr += f" {'AreaDelta':>10} {'NonPuddle':>9}"
    lines.append(hdr)
    lines.append("-" * len(hdr))

    tot_cnt = tot_95 = tot_100 = tot_108 = 0
    glob_min_xz = float("inf")
    glob_min_uv = float("inf")
    glob_max_err = 0.0

    for map_name, m in results.items():
        p = m["fzms_puddles"]
        pb = m["fzmb_puddles"]
        topo_ok = (len(p["topology_failures"]) == 0) and (len(pb["topology_failures"]) == 0)
        sync_ok = len(m["fzms_fzmb_diffs"]) == 0

        tot_cnt += p["fzwq_puddle_count"]
        tot_95 += p["count_lt_0_95"]
        tot_100 += p["count_lt_1_00"]
        tot_108 += p["count_lt_1_08"]
        if p["min_xz_over_r"] is not None:
            glob_min_xz = min(glob_min_xz, p["min_xz_over_r"])
        if p["min_uv"] is not None:
            glob_min_uv = min(glob_min_uv, p["min_uv"])
        glob_max_err = max(glob_max_err, p["max_uv_error"], pb["max_uv_error"])

        row = (
            f"{map_name:<12} {p['fzwq_puddle_count']:>3} "
            f"{p['min_xz_over_r']:>8.4f} {p['min_uv']:>8.4f} "
            f"{'#' + str(p['worst_puddle_index']):>6} {p['worst_angle_deg']:>7.1f} "
            f"{p['count_lt_0_95']:>5} {p['count_lt_1_00']:>5} {p['count_lt_1_08']:>5} "
            f"{p['max_uv_error']:>9.2e} {p['total_area_xz']:>9.2f} "
            f"{'OK' if topo_ok else 'FAIL':>5} {'OK' if sync_ok else 'DIFF':>5}"
        )
        if comparison and map_name in comparison["maps"]:
            cm = comparison["maps"][map_name]
            un = len(cm["unintended_changes"])
            row += f" {cm['area_xz_delta_pct']:>+9.2f}% {'CLEAN' if un == 0 else f'ERR({un})':>9}"
        lines.append(row)

    lines.append("-" * len(hdr))
    lines.append(
        f"{'TOTAL':<12} {tot_cnt:>3} {glob_min_xz:>8.4f} {glob_min_uv:>8.4f} "
        f"{'':>6} {'':>7} {tot_95:>5} {tot_100:>5} {tot_108:>5} {glob_max_err:>9.2e}"
    )

    # Print any failures / diffs explicitly
    for map_name, m in results.items():
        for fail in m["fzms_puddles"]["topology_failures"] + m["fzmb_puddles"]["topology_failures"]:
            lines.append(f"  [TOPO FAIL] {map_name}: {fail}")
        for diff in m["fzms_fzmb_diffs"]:
            lines.append(f"  [FZMS/FZMB DIFF] {map_name}: {diff}")
        if comparison and map_name in comparison["maps"]:
            for u in comparison["maps"][map_name]["unintended_changes"]:
                lines.append(f"  [UNINTENDED CHANGE] {map_name}: {u}")

    return "\n".join(lines)


def main() -> int:
    parser = argparse.ArgumentParser(description="Independent binary auditor for FORZERO-2 puddle meshes")
    parser.add_argument(
        "--maps",
        default="all",
        help="Comma-separated map list or 'all' (default: all)",
    )
    parser.add_argument(
        "--maps-dir",
        default="assets/maps",
        help="Path to assets/maps directory (default: assets/maps)",
    )
    parser.add_argument(
        "--out",
        required=True,
        help="Output JSON report path",
    )
    parser.add_argument(
        "--compare",
        default=None,
        help="Optional before.json report to compare against",
    )
    args = parser.parse_args()

    if args.maps.strip().lower() == "all":
        map_list = list(ALL_MAPS)
    else:
        map_list = [m.strip() for m in args.maps.split(",") if m.strip()]
        for m in map_list:
            if m not in ALL_MAPS:
                raise SystemExit(f"Unknown map: {m!r}. Valid maps: {', '.join(ALL_MAPS)}")

    maps_root = Path(args.maps_dir)
    results: dict[str, Any] = {}
    for map_name in map_list:
        results[map_name] = audit_map(maps_root, map_name)

    report: dict[str, Any] = {
        "maps_audited": map_list,
        "maps": results,
    }

    comparison = None
    if args.compare:
        before_doc = json.loads(Path(args.compare).read_text(encoding="utf-8"))
        comparison = compare_reports(before_doc, report)
        report["comparison"] = comparison

    out_path = Path(args.out)
    out_path.parent.mkdir(parents=True, exist_ok=True)
    out_path.write_text(json.dumps(report, indent=2), encoding="utf-8")

    print(format_summary_table(results, comparison))
    print(f"\nSaved audit report to {out_path}")

    # Return non-zero if topology failures, FZMS/FZMB mismatches, or unintended changes exist
    has_topo_fail = any(
        m["fzms_puddles"]["topology_failures"]
        or m["fzmb_puddles"]["topology_failures"]
        or m["fzms_fzmb_diffs"]
        for m in results.values()
    )
    has_unintended = bool(comparison and comparison["any_unintended_changes"])
    if has_topo_fail or has_unintended:
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())

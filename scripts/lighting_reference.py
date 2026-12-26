"""Render paired game captures with Mitsuba 3.10, independent of the client."""
from __future__ import annotations

import argparse
import json
import math
from pathlib import Path
import struct
import time
import zlib

import drjit as dr
import mitsuba as mi
import numpy as np
from PIL import Image

from runtime_content import MAPS, ROOT

mi.set_variant("scalar_rgb")
LUMA = np.array([.2126, .7152, .0722])


def geometry(folder, meta, info, radius):
    """FZMS v4/v5 + FZPR v1. Only read from explicitly selected local assets."""
    data = (folder/"scene.fzmesh").read_bytes()
    magic, version, count = struct.unpack_from("<4sII", data)
    if magic != b"FZMS" or version not in (4, 5):
        raise ValueError("Unsupported mesh")
    crc, = struct.unpack_from("<I", data, 136)
    if crc != zlib.crc32(memoryview(data)[140:], zlib.crc32(data[:136])):
        raise ValueError("Mesh checksum mismatch")
    if version == 5:
        name, revision = struct.unpack_from("<52s68s", data, 156)
    else:
        name, revision = struct.unpack_from("<32s32s", data, 56)
    if (name.rstrip(b"\0").decode() != meta["map"] or revision.rstrip(b"\0").decode() != meta["revision"]
            or meta.get("meshCrc", crc) != crc):
        raise ValueError("Mesh and capture do not match")
    info.update(meshCrc=crc, identity="crc" if "meshCrc" in meta else "id+revision only",
                triangles=0, instances=0, propRadiusM=radius)

    def read_mesh(nv, ni, vo, io):
        v = np.frombuffer(data, "<f4", nv*11, vo).reshape(nv, 11)
        f = np.frombuffer(data, "<u4", ni, io).reshape(-1, 3)
        if not np.isfinite(v).all() or f.max() >= nv:
            raise ValueError("Invalid vertex/index data")
        return v, f

    for i in range(count):
        label, mat, nv, ni, _, vo, io = struct.unpack_from(
            "<32sIIIIQQ", data, (156 if version == 4 else 280) + i*64)
        if label.startswith(b"bike_") or mat == 12 or not ni:
            continue  # local-space vehicle parts and coplanar rain decals
        v, f = read_mesh(nv, ni, vo, io)
        yield mat, v[:, :3], v[:, 6:9], f

    if version == 5:
        return
    data = (folder/"props.fzpr").read_bytes()
    magic, version, crc, count = struct.unpack_from("<4sIII", data)
    if magic != b"FZPR" or version != 1 or zlib.crc32(memoryview(data)[12:]) != crc:
        raise ValueError("Invalid FZPR")
    info.update(propsCrc=crc)
    eye = np.array(meta["camera"]["eye"])
    for i in range(count):
        flags, nv, ni, n, vo, io, off = struct.unpack_from(
            "<I12xII8xI4xQQ16xQ", data, 16+i*112+32)
        if not ni or not n:
            continue
        v, f = read_mesh(nv, ni, vo, io)
        inst = np.frombuffer(data, "<f4", n*8, off).reshape(n, 8)
        if not np.isfinite(inst).all():
            raise ValueError("Invalid prop instance")
        inst = inst[np.linalg.norm(inst[:, [0, 2]]-eye[[0, 2]], axis=1) <= radius]
        if not len(inst):
            continue
        info["instances"] += len(inst)
        for batch in np.array_split(inst, math.ceil(len(inst)*nv/250000)):
            yaw = batch[:, 4:5]
            c, s = np.cos(yaw), np.sin(yaw)
            xyz = v[None, :, :3]*batch[:, None, 3:4]
            x, z = xyz[:, :, 0].copy(), xyz[:, :, 2].copy()
            xyz[:, :, 0], xyz[:, :, 2] = x*c-z*s, x*s+z*c
            xyz += batch[:, None, :3]
            tint = v[None, :, 6:9]*batch[:, None, 6:7]
            faces = f[None, :, :] + nv*np.arange(len(batch), dtype=np.uint32)[:, None, None]
            yield (3 if flags & 2 else 0), xyz.reshape(-1, 3), tint.reshape(-1, 3), faces.reshape(-1, 3)


def scene(meta, folder, info, width, height, radius):
    cam = meta["camera"]
    right, up, back = np.array([cam[k] for k in ("right", "up", "back")])
    if (not np.allclose(np.cross(up, back), right, atol=1e-5)
            or abs(cam["tanHalfX"]/cam["tanHalfY"]-width/height) > 1e-4):
        raise ValueError("Unsupported camera basis or aspect ratio")
    # Mitsuba looks along +Z, with +X pointing left on the film.
    pose = np.eye(4)
    pose[:3, :3] = np.column_stack((-right, up, -back))
    pose[:3, 3] = cam["eye"]
    sensor = dict(type="perspective", fov_axis="x", fov=math.degrees(2*math.atan(cam["tanHalfX"])),
                  near_clip=cam["near"], far_clip=cam["far"], to_world=mi.ScalarTransform4f(pose),
                  film=dict(type="hdrfilm", width=width, height=height, rfilter=dict(type="box")))
    # The shader multiplies albedo by direct * cos(theta). The diffuse BRDF
    # in the reference divides irradiance by pi, so restore that factor here.
    sun = dict(type="directional", direction=(-np.array(meta["sun"])).tolist(),
               irradiance=dict(type="rgb", value=(np.pi*np.array(meta["direct"])).tolist()))
    mu = np.cos(np.pi*(np.arange(128)+.5)/128)[:, None]
    blend = np.maximum(0, mu)**.385
    sky = (1-blend)*meta["skyLow"]+blend*meta["skyHigh"]
    sky = np.where(mu > 0, sky, meta["fillLow"])
    sky = np.repeat(sky[:, None, :], 256, axis=1).astype(np.float32)
    config = dict(type="scene", sensor=sensor, sun=sun, sky=dict(type="envmap", bitmap=mi.Bitmap(sky)),
                  integrator=dict(type="aov", aovs="d:depth", beauty=dict(type="path", max_depth=5)))
    table = meta["materials"] if meta["surfaceResponse"] else {}
    for i, (mat, xyz, color, faces) in enumerate(geometry(folder, meta, info, radius)):
        m = table.get(str(mat), {})
        mesh = mi.Mesh(f"part{i}", True)
        mesh.from_fields(np.ascontiguousarray(faces), np.ascontiguousarray(xyz),
                         dr.scalar.TensorXf(), dr.scalar.TensorXf())
        color = np.clip(color, 0, 1)**2.2*m.get("diffuse", 1.)
        mesh.add_attribute("vertex_albedo", np.ascontiguousarray(color, dtype=np.float32))
        bsdf = dict(type="principled", base_color=dict(type="mesh_attribute", name="vertex_albedo"),
                    roughness=m.get("roughness", .55), specular=m.get("reflectance", .04)/.08,
                    clearcoat=m.get("coat", 0.))
        mesh.set_bsdf(mi.load_dict(dict(type="twosided", nested=bsdf)))
        config[f"part{i}"] = mesh
        info["triangles"] += len(faces)
    return mi.load_dict(config)


def display(hdr, depth, meta):
    """Match the AgX transform in tone.frag.glsl, with homogeneous aerial fog."""
    density = meta["extinction"] if meta["skyLighting"] else meta["fogDensity"]
    t = np.exp(-depth[:, :, None]*density)
    linear = hdr*t + (1-t)*meta["fog"]
    agx = [[.842479062, .042328242, .042375655], [.0784336, .878468636, .0784336],
           [.079223745, .079166127, .879142974]]
    inv = [[1.196879005, -.052896852, -.052971636], [-.098020881, 1.15190313, -.09804345],
           [-.099029744, -.098961177, 1.151073673]]
    v = np.maximum(1e-6, linear*meta["exposure"]) @ agx
    x = (np.clip(np.log2(v), -12.47393, 4.026069)+12.47393)/16.5
    rgb = np.clip(np.polyval([15.5, -40.14, 31.96, -6.868, .4298, .1191, -.00232], x) @ inv, 0, 1)
    grade = (rgb-.48)*.38+(rgb-(rgb @ LUMA)[:, :, None])*.24
    return np.clip(rgb+rgb*(1-rgb)*grade, 0, 1)*255


def read_capture(path):
    meta = json.loads(path.read_text(encoding="utf-8"))
    if meta["version"] != 1:
        raise ValueError("Unsupported lighting version")
    # Older version-1 captures predate temporal reconstruction.
    for key in ("temporal", "historyReused", "historyProbe"):
        meta.setdefault(key, False)
    return meta


def game_pixels(path, cam, size):
    with Image.open(path.with_name(path.name.removesuffix(".lighting.json")+".bmp")) as im:
        if im.size != (cam["width"], cam["height"]):
            raise ValueError("Screenshot dimensions differ from parameters")
        return np.asarray(im.convert("RGB").resize(size, Image.Resampling.BOX), dtype=float)


def metrics(delta, mask):
    selected = delta[mask]
    if not len(selected):
        return {"pixels": 0}
    error = np.abs(selected)
    return dict(pixels=len(selected), mae=float(error.mean()), rmse=float(np.sqrt((error**2).mean())),
                p95=float(np.percentile(error, 95)), lumaBias=float(np.mean(selected @ LUMA)))


def save(path, data):
    Image.fromarray(np.rint(np.clip(data, 0, 255)).astype(np.uint8)).save(path)


def compare(path, args):
    started = time.perf_counter()
    meta = read_capture(path)
    cam = meta["camera"]
    name = meta["map"]
    folder = args.mesh.get(name)
    if folder is None:
        if name not in MAPS:
            raise ValueError(f"Supply --mesh {name}=<compiled preview directory>")
        folder = ROOT/"assets/maps"/name
    if cam["width"] % args.scale or cam["height"] % args.scale:
        raise ValueError("Scale must divide both dimensions")
    size = w, h = cam["width"]//args.scale, cam["height"]//args.scale
    info = dict(map=name, revision=meta["revision"], width=w, height=h, capture=str(path))
    relative = path.relative_to(args.input)
    info["relative"] = str(relative)
    candidate = None
    if args.after:
        after = args.after/relative
        other = read_capture(after)
        if meta.get("transferLighting") or not other.get("transferLighting"):
            raise ValueError("Expected GI off then GI on")
        if {**meta, "transferLighting": True} != other:
            raise ValueError(f"Capture pair changed more than GI at {after}")
        candidate = game_pixels(after, cam, size)
        info["afterCapture"] = str(after)
    game = game_pixels(path, cam, size)
    world = scene(meta, folder, info, w, h, args.prop_radius)
    output = args.out/relative.with_suffix("").with_suffix("")
    output.mkdir(parents=True, exist_ok=False)

    def trace(seed):
        rendered = np.array(mi.render(world, spp=args.spp, seed=seed))
        if not np.isfinite(rendered).all() or rendered.shape != (h, w, 4):
            raise ValueError("Invalid render")
        depth = rendered[:, :, 3]
        return display(rendered[:, :, :3], depth, meta), depth

    reference, depth = trace(args.seed)
    y, x = np.mgrid[:h, :w]
    # Restrict the second measure to geometry away from the HUD margins and
    # the lower centre occupied by the third-person rider. This is not a matte.
    roi = ((depth > 0) & (y >= .18*h) & (y < .8*h) & (x >= .14*w) & (x < .86*w) &
           ((y < .42*h) | (np.abs(x-.5*w) > .14*w)))
    dark = roi & (reference @ LUMA <= np.percentile(reference[roi] @ LUMA, 25)) if roi.any() else roi
    masks = {"all": np.ones_like(roi), "geometryROI": roi, "darkROI": dark}
    save(output/"reference.png", reference)
    save(output/"roi.png", roi.astype(float)*140+dark*115)
    panels = [reference]

    def report(label, pixels):
        diff = pixels-reference
        info[label] = {key: metrics(diff, mask) for key, mask in masks.items()}
        error = np.abs(diff)*3
        panels.extend([pixels, error])
        save(output/(label+"-error-x3.png"), error)

    report("game", game)
    if candidate is not None:
        report("after", candidate)
        diff = candidate-game
        info["giDelta"] = {key: metrics(diff, mask) for key, mask in masks.items()}
        info["darkBrighteningOver2"] = int(np.count_nonzero(dark & (diff @ LUMA > 2)))
        save(output/"gi-delta-x16.png", 128+16*diff)
    if args.second_seed is not None:
        repeat, _ = trace(args.second_seed)
        save(output/"repeat.png", repeat)
        save(output/"noise-x3.png", np.abs(repeat-reference)*3)
        info["seedDifference"] = {key: metrics(repeat-reference, mask) for key, mask in masks.items()}
        info["repeatGame"] = {key: metrics(game-repeat, mask) for key, mask in masks.items()}
        if candidate is not None:
            info["repeatAfter"] = {key: metrics(candidate-repeat, mask) for key, mask in masks.items()}
    save(output/"comparison.png", np.concatenate(panels, axis=1))
    info["seconds"] = time.perf_counter()-started
    return info


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input", type=Path)
    parser.add_argument("out", type=Path)
    parser.add_argument("--after", type=Path, help="Paired GI-on capture directory")
    parser.add_argument("--mesh", action="append", default=[], metavar="ID=FOLDER")
    parser.add_argument("--scale", type=int, default=3)
    parser.add_argument("--spp", type=int, default=16)
    parser.add_argument("--seed", type=int, default=7)
    parser.add_argument("--second-seed", type=int, help="Repeat tracing with a distinct seed on identical ROI")
    parser.add_argument("--threads", type=int, default=2)
    parser.add_argument("--prop-radius", type=float, default=224.)
    args = parser.parse_args()
    if min(args.scale, args.spp, args.threads, args.prop_radius) <= 0 or args.seed < 0:
        parser.error("Invalid render settings")
    if args.second_seed is not None and (args.second_seed < 0 or args.second_seed == args.seed):
        parser.error("Use two distinct nonnegative seeds")
    args.mesh = {name: Path(folder) for name, folder in (x.split("=", 1) for x in args.mesh)}
    dr.set_thread_count(args.threads)
    files = sorted(args.input.rglob("*.lighting.json"))
    if not files:
        parser.error("No lighting captures")
    args.out.mkdir(parents=True, exist_ok=False)
    result = dict(renderer=mi.__version__, variant=mi.variant(), spp=args.spp, seed=args.seed,
                  maxDepth=5, secondSeed=args.second_seed, captures=[])
    for path in files:
        row = compare(path, args)
        result["captures"].append(row)
        (args.out/"report.json").write_text(json.dumps(result, indent=2), encoding="utf-8")
        print(path, row["triangles"], row["game"]["geometryROI"], row["seconds"], flush=True)


if __name__ == "__main__":
    main()

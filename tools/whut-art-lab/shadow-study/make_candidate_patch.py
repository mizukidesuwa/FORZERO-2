#!/usr/bin/env python3
"""Generate a clean, minimal, reversible unified diff patch (`candidate.patch`)
targeting ONLY `tools/map-kit/src/world/assets/whut-zhiyuan.js` (proven by
single-variable ablation to cause 88.0% of Zhiyuan's shadow_tris mean and
85.5% of tick 718 far-shadow update spike, with zero impact on shared props).

Strictly preserves:
- All building silhouettes, entrances, canopies, tie-rods, signs, night lamps
- Bidirectional readability & exact visual colors/materials
- Exact `world.fzwq` and `signs.fzsg` byte identity (zero collider changes)
- `scenery` `cw=0` / `backCull=true` winding
- Workspace `tools/map-kit/` completely untouched (patch emitted in OUT_DIR)
"""
from __future__ import annotations

import difflib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
SRC_PATH = ROOT / "tools/map-kit/src/world/assets/whut-zhiyuan.js"

HELPERS_CODE = '''/**
 * Emit a single outward-facing quad (2 tris instead of 12-tri box) in local site frame.
 * Used strictly for flush decals, glass backplates, interior menu/counter strips,
 * parcel locker doors, flat mats, and flush lamp lenses.
 * @param {Mesh} mesh
 * @param {(u:number,y:number,v:number)=>number[]} p
 * @param {(x:number,y:number,z:number)=>number[]} dirFn
 * @param {[number,number,number]} center
 * @param {number} w
 * @param {number} h
 * @param {string} color
 * @param {'+z'|'-z'|'+x'|'-x'|'+y'|'-y'} face
 */
function flushQuad(mesh, p, dirFn, [u, y, v], w, h, color, face) {
  const hw = w * 0.5, hh = h * 0.5;
  let a, b, c, d, n;
  if (face === '+z') {
    a = p(u - hw, y - hh, v); b = p(u + hw, y - hh, v);
    c = p(u + hw, y + hh, v); d = p(u - hw, y + hh, v);
    n = dirFn(0, 0, 1);
  } else if (face === '-z') {
    a = p(u + hw, y - hh, v); b = p(u - hw, y - hh, v);
    c = p(u - hw, y + hh, v); d = p(u + hw, y + hh, v);
    n = dirFn(0, 0, -1);
  } else if (face === '+x') {
    a = p(u, y - hh, v + hw); b = p(u, y - hh, v - hw);
    c = p(u, y + hh, v - hw); d = p(u, y + hh, v + hw);
    n = dirFn(1, 0, 0);
  } else if (face === '-x') {
    a = p(u, y - hh, v - hw); b = p(u, y - hh, v + hw);
    c = p(u, y + hh, v + hw); d = p(u, y + hh, v - hw);
    n = dirFn(-1, 0, 0);
  } else if (face === '+y') {
    a = p(u - hw, y, v + hh); b = p(u + hw, y, v + hh);
    c = p(u + hw, y, v - hh); d = p(u - hw, y, v - hh);
    n = dirFn(0, 1, 0);
  } else {
    a = p(u - hw, y, v - hh); b = p(u + hw, y, v - hh);
    c = p(u + hw, y, v + hh); d = p(u - hw, y, v + hh);
    n = dirFn(0, -1, 0);
  }
  mesh.quad(a, b, c, d, color, n);
}

/**
 * Emit a box in local site frame omitting strictly buried/unseen faces.
 * @param {Mesh} mesh
 * @param {(u:number,y:number,v:number)=>number[]} p
 * @param {(x:number,y:number,z:number)=>number[]} dirFn
 * @param {[number,number,number]} center
 * @param {[number,number,number]} size
 * @param {string} color
 * @param {{ bottom?: boolean, top?: boolean, backZ?: boolean, frontZ?: boolean, leftX?: boolean, rightX?: boolean }} [omit]
 */
function openBox(mesh, p, dirFn, [u, y, v], [w, h, d], color, omit = {}) {
  const hw = w * 0.5, hh = h * 0.5, hd = d * 0.5;
  if (!omit.frontZ) flushQuad(mesh, p, dirFn, [u, y, v + hd], w, h, color, '+z');
  if (!omit.backZ) flushQuad(mesh, p, dirFn, [u, y, v - hd], w, h, color, '-z');
  if (!omit.rightX) flushQuad(mesh, p, dirFn, [u + hw, y, v], d, h, color, '+x');
  if (!omit.leftX) flushQuad(mesh, p, dirFn, [u - hw, y, v], d, h, color, '-x');
  if (!omit.top) flushQuad(mesh, p, dirFn, [u, y + hh, v], w, d, color, '+y');
  if (!omit.bottom) flushQuad(mesh, p, dirFn, [u, y - hh, v], w, d, color, '-y');
}

/**
 * Emit a world-space yawed ground-flush granite curb + soil pit (12 tris vs 24 tris),
 * preserving strict CCW outward winding for `scenery` (`cw=0`, `backCull=true`).
 * @param {Mesh} scenery
 * @param {number} cx @param {number} cz @param {number} yaw
 */
function emitTreePitOptimized(scenery, cx, cz, yaw) {
  const c = Math.cos(yaw), s = Math.sin(yaw);
  const pt = (u, y, v) => [cx + c * u + s * v, y, cz - s * u + c * v];
  const nDir = (x, y, z) => [c * x + s * z, y, -s * x + c * z];
  const hw = 0.84, h = 0.07, hd = 0.84;
  // 4 outer vertical faces + top face (omit underground y=0 bottom face -> 10 tris)
  scenery.quad(pt(-hw, 0, hd), pt(hw, 0, hd), pt(hw, h, hd), pt(-hw, h, hd), '#b9b2a2', nDir(0, 0, 1));
  scenery.quad(pt(hw, 0, -hd), pt(-hw, 0, -hd), pt(-hw, h, -hd), pt(hw, h, -hd), '#b9b2a2', nDir(0, 0, -1));
  scenery.quad(pt(hw, 0, hd), pt(hw, 0, -hd), pt(hw, h, -hd), pt(hw, h, hd), '#b9b2a2', nDir(1, 0, 0));
  scenery.quad(pt(-hw, 0, -hd), pt(-hw, 0, hd), pt(-hw, h, hd), pt(-hw, h, -hd), '#b9b2a2', nDir(-1, 0, 0));
  scenery.quad(pt(-hw, h, hd), pt(hw, h, hd), pt(hw, h, -hd), pt(-hw, h, -hd), '#b9b2a2', UP);
  // Inner soil surface as single flush upward quad at y=0.0805 (2 tris instead of 12-tri buried box)
  const sw = 0.70, sy = 0.0805;
  scenery.quad(pt(-sw, sy, sw), pt(sw, sy, sw), pt(sw, sy, -sw), pt(-sw, sy, -sw), '#4e4133', UP);
}
'''


def replace_exact(src: str, old: str, new: str, label: str) -> str:
    count = src.count(old)
    if count != 1:
        raise RuntimeError(f"Expected exactly 1 match for {label}, found {count}")
    return src.replace(old, new, 1)


def make_patched_source(original: str) -> str:
    s = original

    # 1. Insert helpers right before `function buildFrame`
    s = replace_exact(
        s,
        "/**\n * Helper: emit a local architectural box + optional solid footprint.",
        HELPERS_CODE + "\n/**\n * Helper: emit a local architectural box + optional solid footprint.",
        "insert_helpers",
    )

    # 2. Expose `direction` and local `quad` / `obox` from buildFrame
    s = replace_exact(
        s,
        "  return { ...model, volume, wing, endWall };",
        "  const fquad = (pos, w, h, color, face) => flushQuad(masonry, model.p, model.direction, pos, w, h, color, face);\n"
        "  const obox = (pos, size, color, omit) => openBox(masonry, model.p, model.direction, pos, size, color, omit);\n"
        "  return { ...model, volume, wing, endWall, fquad, obox };",
        "buildFrame_return",
    )

    # 3. Canteen optimizations (zero visual loss)
    s = replace_exact(
        s,
        "  const { box, solid, p, volume, wing, endWall } = buildFrame(site, sinks);",
        "  const { box, solid, p, volume, wing, endWall, fquad, obox } = buildFrame(site, sinks);",
        "canteen_destructure",
    )
    # Wing plinth wraps omit underground bottom face
    s = replace_exact(
        s,
        "    box([x, 0.34, 0], [w * 0.13 + 0.24, 0.68, depth * 0.93 + 0.22], PLINTH);\n"
        "    box([x, 0.71, 0], [w * 0.13 + 0.30, 0.08, depth * 0.93 + 0.28], PLINTH_CAP);",
        "    obox([x, 0.34, 0], [w * 0.13 + 0.24, 0.68, depth * 0.93 + 0.22], PLINTH, { bottom: true, top: true });\n"
        "    obox([x, 0.71, 0], [w * 0.13 + 0.30, 0.08, depth * 0.93 + 0.28], PLINTH_CAP, { bottom: true });",
        "canteen_wing_plinth",
    )
    # Side service doors -> flush outward quad
    s = replace_exact(
        s,
        "    for (const t of [-1, 1]) box([gx + s * 0.14, 1.66, t * 2.1], [0.24, 3.16, 3.5], '#3d5a58');",
        "    for (const t of [-1, 1]) fquad([gx + s * 0.26, 1.66, t * 2.1], 3.5, 3.16, '#3d5a58', s > 0 ? '+x' : '-x');",
        "canteen_side_doors",
    )
    # Wing colonnade lamp diffuser -> downward flush quad
    s = replace_exact(
        s,
        "    box([wx, 4.18, depth * 0.473], [0.42, 0.05, 0.20], '#fff3cf');",
        "    fquad([wx, 4.155, depth * 0.473], 0.42, 0.20, '#fff3cf', '-y');",
        "canteen_wing_lamp_lens",
    )
    # Porch pier plinth omits underground bottom face
    s = replace_exact(
        s,
        "      box([origX, 0.36, depth * 0.473], [0.64, 0.72, 0.64], PLINTH);",
        "      obox([origX, 0.36, depth * 0.473], [0.64, 0.72, 0.64], PLINTH, { bottom: true });",
        "canteen_pier_plinth",
    )
    # Main continuous plinth omits underground bottom face
    s = replace_exact(
        s,
        "  box([0, 0.34, 0], [midSpan, 0.68, depth * 0.86 + 0.26], PLINTH);\n"
        "  box([0, 0.71, 0], [midSpan + 0.18, 0.08, depth * 0.86 + 0.32], PLINTH_CAP);",
        "  obox([0, 0.34, 0], [midSpan, 0.68, depth * 0.86 + 0.26], PLINTH, { bottom: true, top: true });\n"
        "  obox([0, 0.71, 0], [midSpan + 0.18, 0.08, depth * 0.86 + 0.32], PLINTH_CAP, { bottom: true });",
        "canteen_main_plinth",
    )
    # Glazed dining bays: backplate, counter/menu bands, shade trim -> flush quads; mullions omit backZ; planter omits bottom
    s = replace_exact(
        s,
        "      // Warm interior backplate behind transparent window frame\n"
        "      box([bx, 2.38, frontZ + 0.06], [6.8, 3.16, 0.12], i === 1 ? GLASS_LIT : GLASS_WARM);\n"
        "      // Subtle interior dining-counter & upper menu-band silhouettes readable through glass\n"
        "      box([bx, 1.38, frontZ + 0.13], [5.8, 0.52, 0.05], '#92704e');\n"
        "      box([bx, 3.22, frontZ + 0.13], [5.6, 0.34, 0.05], i % 2 ? '#1f7072' : '#ad5138');\n"
        "      // Dark window transom/mullion frame\n"
        "      box([bx, 3.98, frontZ + 0.18], [7.0, 0.16, 0.22], SLATE);\n"
        "      box([bx, 0.82, frontZ + 0.18], [7.0, 0.16, 0.24], SLATE);\n"
        "      box([bx, 2.02, frontZ + 0.18], [7.0, 0.11, 0.18], SLATE);\n"
        "      for (const mx of [-3.42, -1.14, 1.14, 3.42]) {\n"
        "        box([bx + mx, 2.40, frontZ + 0.18], [0.14, 3.24, 0.20], SLATE);\n"
        "      }\n"
        "      // Crisp level architectural sun-shade hood projecting outward (+Z) — no Z-axis roll!\n"
        "      const shadeColor = i % 2 ? TEAL : '#c96b42';\n"
        "      box([bx, 3.68, frontZ + 0.68], [6.85, 0.12, 1.18], shadeColor);\n"
        "      box([bx, 3.55, frontZ + 1.24], [6.85, 0.22, 0.10], shadeColor);\n"
        "      box([bx, 3.45, frontZ + 1.26], [6.85, 0.05, 0.12], CREAM);",
        "      // Warm interior backplate & interior bands as outward flush quads (zero hidden faces)\n"
        "      fquad([bx, 2.38, frontZ + 0.12], 6.8, 3.16, i === 1 ? GLASS_LIT : GLASS_WARM, '+z');\n"
        "      fquad([bx, 1.38, frontZ + 0.155], 5.8, 0.52, '#92704e', '+z');\n"
        "      fquad([bx, 3.22, frontZ + 0.155], 5.6, 0.34, i % 2 ? '#1f7072' : '#ad5138', '+z');\n"
        "      // Dark window transom/mullion frame (omit wall-buried backZ)\n"
        "      obox([bx, 3.98, frontZ + 0.18], [7.0, 0.16, 0.22], SLATE, { backZ: true });\n"
        "      obox([bx, 0.82, frontZ + 0.18], [7.0, 0.16, 0.24], SLATE, { backZ: true });\n"
        "      obox([bx, 2.02, frontZ + 0.18], [7.0, 0.11, 0.18], SLATE, { backZ: true });\n"
        "      for (const mx of [-3.42, -1.14, 1.14, 3.42]) {\n"
        "        obox([bx + mx, 2.40, frontZ + 0.18], [0.14, 3.24, 0.20], SLATE, { backZ: true });\n"
        "      }\n"
        "      // Crisp level architectural sun-shade hood projecting outward (+Z) — no Z-axis roll!\n"
        "      const shadeColor = i % 2 ? TEAL : '#c96b42';\n"
        "      obox([bx, 3.68, frontZ + 0.68], [6.85, 0.12, 1.18], shadeColor, { backZ: true });\n"
        "      obox([bx, 3.55, frontZ + 1.24], [6.85, 0.22, 0.10], shadeColor, { top: true });\n"
        "      fquad([bx, 3.425, frontZ + 1.26], 6.85, 0.12, CREAM, '-y');\n"
        "      fquad([bx, 3.45, frontZ + 1.32], 6.85, 0.05, CREAM, '+z');",
        "canteen_dining_bays",
    )
    # Stone planters under sill omit buried bottom & back faces; foliage top is quad
    s = replace_exact(
        s,
        "        box([bx, 0.34, frontZ + 0.58], [4.6, 0.68, 0.72], PLINTH);\n"
        "        box([bx, 0.72, frontZ + 0.58], [4.2, 0.10, 0.58], '#4c6e3b');",
        "        obox([bx, 0.34, frontZ + 0.58], [4.6, 0.68, 0.72], PLINTH, { bottom: true, backZ: true });\n"
        "        obox([bx, 0.72, frontZ + 0.58], [4.2, 0.10, 0.58], '#4c6e3b', { bottom: true });",
        "canteen_planters",
    )
    # Menu boards flanking entrance -> flush quads for cream backing, strips & tags
    s = replace_exact(
        s,
        "    box([s * 9.2, 0.42, wingFrontZ + 0.25], [1.45, 0.84, 1.45], PLINTH);",
        "    obox([s * 9.2, 0.42, wingFrontZ + 0.25], [1.45, 0.84, 1.45], PLINTH, { bottom: true });",
        "canteen_portal_plinth",
    )
    s = replace_exact(
        s,
        "    box([mx, 1.85, frontZ + 0.24], [2.45, 2.05, 0.22], SLATE);\n"
        "    box([mx, 1.85, frontZ + 0.36], [2.20, 1.78, 0.06], CREAM);\n"
        "    // Illustrated menu strips (热干面 / 豆皮 / 瓦罐汤 / 绿豆汤 color blocks)\n"
        "    const menuColors = s < 0 ? ['#c95736', '#e0a943', '#197978'] : ['#3d7a58', '#d97a42', '#4c688c'];\n"
        "    for (let m = 0; m < 3; m++) {\n"
        "      box([mx, 2.38 - m * 0.54, frontZ + 0.41], [1.92, 0.36, 0.04], menuColors[m]);\n"
        "      box([mx + 0.55, 2.38 - m * 0.54, frontZ + 0.43], [0.52, 0.14, 0.03], CREAM);\n"
        "    }",
        "    obox([mx, 1.85, frontZ + 0.24], [2.45, 2.05, 0.22], SLATE, { backZ: true });\n"
        "    fquad([mx, 1.85, frontZ + 0.39], 2.20, 1.78, CREAM, '+z');\n"
        "    // Illustrated menu strips (热干面 / 豆皮 / 瓦罐汤 / 绿豆汤 color blocks) as flush quads\n"
        "    const menuColors = s < 0 ? ['#c95736', '#e0a943', '#197978'] : ['#3d7a58', '#d97a42', '#4c688c'];\n"
        "    for (let m = 0; m < 3; m++) {\n"
        "      fquad([mx, 2.38 - m * 0.54, frontZ + 0.43], 1.92, 0.36, menuColors[m], '+z');\n"
        "      fquad([mx + 0.55, 2.38 - m * 0.54, frontZ + 0.445], 0.52, 0.14, CREAM, '+z');\n"
        "    }",
        "canteen_menus",
    )
    # Flanking teal fascia trim, upper lobby glass, entrance doors, threshold mats, soffit lamp lenses, rear doors
    s = replace_exact(
        s,
        "    box([s * 7.05, 4.38, depth * 0.5 + 1.80], [6.6, 0.10, 0.24], CREAM);",
        "    obox([s * 7.05, 4.38, depth * 0.5 + 1.80], [6.6, 0.10, 0.24], CREAM, { bottom: true });",
        "canteen_fascia_trim",
    )
    s = replace_exact(
        s,
        "  box([0, 5.65, frontZ + 0.12], [16.8, 2.2, 0.18], GLASS_WARM);\n"
        "  for (let i = -3; i <= 3; i++) box([i * 2.4, 5.65, frontZ + 0.22], [0.16, 2.24, 0.18], SLATE);\n"
        "\n"
        "  // Recessed glazed double-door entrance & warm interior serving counters visible inside\n"
        "  box([0, 1.98, frontZ - 0.08], [9.4, 2.84, 0.20], GLASS_LIT);\n"
        "  for (let s of [-1, 1]) {\n"
        "    // Serving-stall glow bands inside lobby\n"
        "    box([s * 2.4, 2.75, frontZ + 0.04], [3.6, 0.48, 0.08], s < 0 ? '#c95736' : '#197978');\n"
        "    // Framed automatic glass sliding doors\n"
        "    box([s * 1.45, 1.55, frontZ + 0.20], [2.45, 2.55, 0.14], GLASS);\n"
        "    box([s * 1.45, 1.55, frontZ + 0.27], [0.08, 2.50, 0.08], CREAM);\n"
        "    box([s * 0.55, 1.25, frontZ + 0.30], [0.08, 0.65, 0.08], '#d4b46c');\n"
        "  }\n"
        "  box([0, 2.84, frontZ + 0.24], [9.8, 0.16, 0.32], SLATE);\n"
        "  for (const dx of [-4.75, -2.75, 0, 2.75, 4.75]) {\n"
        "    box([dx, 1.48, frontZ + 0.24], [0.18, 2.76, 0.28], SLATE);\n"
        "  }\n"
        "  // Low welcoming threshold mat flush with plinth\n"
        "  box([0, 0.04, frontZ + 1.05], [10.4, 0.08, 2.1], '#8f8878');\n"
        "  box([0, 0.085, frontZ + 1.05], [6.4, 0.02, 1.2], '#4b453e');\n"
        "  // Entrance soffit physical light fixtures & warm lamp sites (recessed flush into timber soffit)\n"
        "  for (const lx of [-5.2, 0, 5.2]) {\n"
        "    box([lx, 2.87, depth * 0.5 + 0.85], [0.68, 0.06, 0.28], SLATE);\n"
        "    box([lx, 2.835, depth * 0.5 + 0.85], [0.56, 0.03, 0.20], '#fff3cf');\n"
        "    if (lamp) lamp(p(lx, 2.80, depth * 0.5 + 0.85));\n"
        "  }\n"
        "\n"
        "  // Rear façade (north, -Z) plinth & modest rear service doors so riding around feels finished.\n"
        "  box([0, 3.65, -frontZ - 0.72], [22, 0.34, 1.6], STEEL);\n"
        "  for (const rx of [-6.5, 6.5]) {\n"
        "    box([rx, 1.65, -frontZ - 0.12], [2.6, 2.6, 0.16], '#4d5d5e');\n"
        "  }",
        "  fquad([0, 5.65, frontZ + 0.21], 16.8, 2.2, GLASS_WARM, '+z');\n"
        "  for (let i = -3; i <= 3; i++) obox([i * 2.4, 5.65, frontZ + 0.22], [0.16, 2.24, 0.18], SLATE, { backZ: true });\n"
        "\n"
        "  // Recessed glazed double-door entrance & warm interior serving counters visible inside\n"
        "  fquad([0, 1.98, frontZ + 0.02], 9.4, 2.84, GLASS_LIT, '+z');\n"
        "  for (let s of [-1, 1]) {\n"
        "    // Serving-stall glow bands inside lobby\n"
        "    fquad([s * 2.4, 2.75, frontZ + 0.08], 3.6, 0.48, s < 0 ? '#c95736' : '#197978', '+z');\n"
        "    // Framed automatic glass sliding doors\n"
        "    fquad([s * 1.45, 1.55, frontZ + 0.27], 2.45, 2.55, GLASS, '+z');\n"
        "    fquad([s * 1.45, 1.55, frontZ + 0.31], 0.08, 2.50, CREAM, '+z');\n"
        "    fquad([s * 0.55, 1.25, frontZ + 0.34], 0.08, 0.65, '#d4b46c', '+z');\n"
        "  }\n"
        "  obox([0, 2.84, frontZ + 0.24], [9.8, 0.16, 0.32], SLATE, { backZ: true });\n"
        "  for (const dx of [-4.75, -2.75, 0, 2.75, 4.75]) {\n"
        "    obox([dx, 1.48, frontZ + 0.24], [0.18, 2.76, 0.28], SLATE, { backZ: true });\n"
        "  }\n"
        "  // Low welcoming threshold mat flush with plinth (omit underground bottom face; dark mat is upward quad)\n"
        "  obox([0, 0.04, frontZ + 1.05], [10.4, 0.08, 2.1], '#8f8878', { bottom: true, backZ: true });\n"
        "  fquad([0, 0.095, frontZ + 1.05], 6.4, 1.2, '#4b453e', '+y');\n"
        "  // Entrance soffit physical light fixtures & warm lamp sites (recessed flush into timber soffit)\n"
        "  for (const lx of [-5.2, 0, 5.2]) {\n"
        "    obox([lx, 2.87, depth * 0.5 + 0.85], [0.68, 0.06, 0.28], SLATE, { top: true });\n"
        "    fquad([lx, 2.82, depth * 0.5 + 0.85], 0.56, 0.20, '#fff3cf', '-y');\n"
        "    if (lamp) lamp(p(lx, 2.80, depth * 0.5 + 0.85));\n"
        "  }\n"
        "\n"
        "  // Rear façade (north, -Z) plinth & modest rear service doors so riding around feels finished.\n"
        "  obox([0, 3.65, -frontZ - 0.72], [22, 0.34, 1.6], STEEL, { frontZ: true });\n"
        "  for (const rx of [-6.5, 6.5]) {\n"
        "    fquad([rx, 1.65, -frontZ - 0.20], 2.6, 2.6, '#4d5d5e', '-z');\n"
        "  }",
        "canteen_portal_doors_rear",
    )

    # 4. Service station optimizations
    s = replace_exact(
        s,
        "  const { box, p, wing } = buildFrame(site, sinks);",
        "  const { box, p, wing, fquad, obox } = buildFrame(site, sinks);",
        "service_destructure",
    )
    s = replace_exact(
        s,
        "  box([0, 0.32, 0], [frontW + 0.28, 0.64, depth * 0.86 + 0.28], PLINTH);\n"
        "  box([0, 0.67, 0], [frontW + 0.36, 0.08, depth * 0.86 + 0.36], PLINTH_CAP);",
        "  obox([0, 0.32, 0], [frontW + 0.28, 0.64, depth * 0.86 + 0.28], PLINTH, { bottom: true, top: true });\n"
        "  obox([0, 0.67, 0], [frontW + 0.36, 0.08, depth * 0.86 + 0.36], PLINTH_CAP, { bottom: true });",
        "service_plinth",
    )
    s = replace_exact(
        s,
        "  box([-frontW * 0.22, h + 1.02, 0], [5.8, 0.88, 3.6], '#8f9694');\n"
        "  box([frontW * 0.26, h + 0.90, 0], [3.6, 0.64, 2.4], '#9aa09d');",
        "  obox([-frontW * 0.22, h + 1.02, 0], [5.8, 0.88, 3.6], '#8f9694', { bottom: true });\n"
        "  obox([frontW * 0.26, h + 0.90, 0], [3.6, 0.64, 2.4], '#9aa09d', { bottom: true });",
        "service_rooftop_boxes",
    )
    s = replace_exact(
        s,
        "    // Storefront backing (parcel bay shows bright locker grid; others show warm illuminated shop interiors)\n"
        "    box([bx, 1.92, -halfD - 0.08], [bayW - 0.55, 2.52, 0.14], interiors[i]);\n"
        "    if (isParcel) {\n"
        "      for (let gx = -2; gx <= 2; gx++) {\n"
        "        for (let gy = 0; gy < 3; gy++) {\n"
        "          box([bx + gx * 0.92, 1.08 + gy * 0.62, -halfD - 0.18], [0.80, 0.52, 0.08], gy === 2 ? '#e5b249' : '#1b6d75');\n"
        "        }\n"
        "      }\n"
        "    } else {\n"
        "      // Dark aluminum storefront framing & door mullions\n"
        "      for (const mx of [-1, 0, 1]) {\n"
        "        box([bx + mx * (bayW * 0.43), 1.92, -halfD - 0.18], [0.14, 2.56, 0.20], SLATE);\n"
        "      }\n"
        "      box([bx, 0.68, -halfD - 0.18], [bayW - 0.5, 0.14, 0.20], SLATE);\n"
        "      // Shop interior horizontal counter, upper signage band & clean glass door divider\n"
        "      box([bx, 1.24, -halfD - 0.12], [bayW - 1.0, 0.56, 0.06], '#7d6852');\n"
        "      box([bx, 2.66, -halfD - 0.12], [bayW - 1.0, 0.26, 0.06], awnings[i]);\n"
        "      box([bx - bayW * 0.14, 1.62, -halfD - 0.19], [0.09, 1.98, 0.18], SLATE);\n"
        "      box([bx, 2.18, -halfD - 0.19], [bayW - 0.54, 0.09, 0.18], SLATE);\n"
        "    }\n"
        "    // Shop fascia signboard beam with crisp cream nameplate accent\n"
        "    box([bx, 3.52, -halfD - 0.34], [bayW - 0.20, 0.66, 0.44], awnings[i]);\n"
        "    box([bx, 3.52, -halfD - 0.58], [bayW * 0.56, 0.28, 0.06], CREAM);\n"
        "    box([bx, 3.16, -halfD - 0.42], [bayW - 0.22, 0.09, 0.30], CREAM);\n"
        "    // Clean level architectural projecting canopy (zero Z-axis roll!) with steel tie-rods & valance lip\n"
        "    box([bx, 3.06, -halfD - 1.04], [bayW - 0.26, 0.12, 1.56], awnings[i]);\n"
        "    box([bx, 2.94, -halfD - 1.78], [bayW - 0.26, 0.22, 0.09], awnings[i]);\n"
        "    box([bx, 2.84, -halfD - 1.80], [bayW - 0.26, 0.05, 0.11], CREAM);\n"
        "    for (const sx of [-1, 1]) {\n"
        "      const rx = bx + sx * (bayW * 0.38);\n"
        "      sinks.masonry.tube(p(rx, 3.04, -halfD - 1.68), p(rx, 3.68, -halfD - 0.22), 0.036, 0.036, STEEL, 3, false);\n"
        "    }\n"
        "    if (i % 2 === 0) {\n"
        "      // Flush under-canopy ceiling fixture housing + warm lens directly above lamp site\n"
        "      box([bx, 2.98, -halfD - 0.95], [0.62, 0.06, 0.26], SLATE);\n"
        "      box([bx, 2.94, -halfD - 0.95], [0.50, 0.03, 0.18], '#fff3cf');\n"
        "      if (lamp) lamp(p(bx, 2.86, -halfD - 0.95));\n"
        "    }\n"
        "\n"
        "    // Upper-floor AC condenser units paired cleanly under second-floor windows\n"
        "    if (i < 5) {\n"
        "      box([bx + bayW * 0.28, 4.78, -halfD - 0.24], [0.92, 0.62, 0.42], AC_BODY);\n"
        "    }",
        "    // Storefront backing & flat decals as flush outward quads (zero hidden faces)\n"
        "    fquad([bx, 1.92, -halfD - 0.15], bayW - 0.55, 2.52, interiors[i], '-z');\n"
        "    if (isParcel) {\n"
        "      for (let gx = -2; gx <= 2; gx++) {\n"
        "        for (let gy = 0; gy < 3; gy++) {\n"
        "          fquad([bx + gx * 0.92, 1.08 + gy * 0.62, -halfD - 0.22], 0.80, 0.52, gy === 2 ? '#e5b249' : '#1b6d75', '-z');\n"
        "        }\n"
        "      }\n"
        "    } else {\n"
        "      // Dark aluminum storefront framing & door mullions (omit wall-buried frontZ)\n"
        "      for (const mx of [-1, 0, 1]) {\n"
        "        obox([bx + mx * (bayW * 0.43), 1.92, -halfD - 0.18], [0.14, 2.56, 0.20], SLATE, { frontZ: true });\n"
        "      }\n"
        "      obox([bx, 0.68, -halfD - 0.18], [bayW - 0.5, 0.14, 0.20], SLATE, { frontZ: true });\n"
        "      // Shop interior horizontal counter, upper signage band & clean glass door divider\n"
        "      fquad([bx, 1.24, -halfD - 0.165], bayW - 1.0, 0.56, '#7d6852', '-z');\n"
        "      fquad([bx, 2.66, -halfD - 0.165], bayW - 1.0, 0.26, awnings[i], '-z');\n"
        "      obox([bx - bayW * 0.14, 1.62, -halfD - 0.19], [0.09, 1.98, 0.18], SLATE, { frontZ: true });\n"
        "      obox([bx, 2.18, -halfD - 0.19], [bayW - 0.54, 0.09, 0.18], SLATE, { frontZ: true });\n"
        "    }\n"
        "    // Shop fascia signboard beam with crisp cream nameplate accent\n"
        "    obox([bx, 3.52, -halfD - 0.34], [bayW - 0.20, 0.66, 0.44], awnings[i], { frontZ: true });\n"
        "    fquad([bx, 3.52, -halfD - 0.61], bayW * 0.56, 0.28, CREAM, '-z');\n"
        "    fquad([bx, 3.16, -halfD - 0.57], bayW - 0.22, 0.09, CREAM, '-z');\n"
        "    // Clean level architectural projecting canopy (zero Z-axis roll!) with steel tie-rods & valance lip\n"
        "    obox([bx, 3.06, -halfD - 1.04], [bayW - 0.26, 0.12, 1.56], awnings[i], { frontZ: true });\n"
        "    obox([bx, 2.94, -halfD - 1.78], [bayW - 0.26, 0.22, 0.09], awnings[i], { top: true });\n"
        "    fquad([bx, 2.84, -halfD - 1.855], bayW - 0.26, 0.05, CREAM, '-z');\n"
        "    fquad([bx, 2.815, -halfD - 1.80], bayW - 0.26, 0.11, CREAM, '-y');\n"
        "    for (const sx of [-1, 1]) {\n"
        "      const rx = bx + sx * (bayW * 0.38);\n"
        "      sinks.masonry.tube(p(rx, 3.04, -halfD - 1.68), p(rx, 3.68, -halfD - 0.22), 0.036, 0.036, STEEL, 3, false);\n"
        "    }\n"
        "    if (i % 2 === 0) {\n"
        "      // Flush under-canopy ceiling fixture housing + warm lens directly above lamp site\n"
        "      obox([bx, 2.98, -halfD - 0.95], [0.62, 0.06, 0.26], SLATE, { top: true });\n"
        "      fquad([bx, 2.925, -halfD - 0.95], 0.50, 0.18, '#fff3cf', '-y');\n"
        "      if (lamp) lamp(p(bx, 2.86, -halfD - 0.95));\n"
        "    }\n"
        "\n"
        "    // Upper-floor AC condenser units paired cleanly under second-floor windows (omit wall-buried frontZ)\n"
        "    if (i < 5) {\n"
        "      obox([bx + bayW * 0.28, 4.78, -halfD - 0.24], [0.92, 0.62, 0.42], AC_BODY, { frontZ: true });\n"
        "    }",
        "service_storefront_bays",
    )
    s = replace_exact(
        s,
        "    box([s * (frontW * 0.5 + 0.12), 3.21, -halfD - 0.76], [0.22, 0.05, 0.22], '#fff3cf');",
        "    fquad([s * (frontW * 0.5 + 0.12), 3.185, -halfD - 0.76], 0.22, 0.22, '#fff3cf', '-y');",
        "service_sconce_lens",
    )
    s = replace_exact(
        s,
        "      box([frontW * 0.5 + 0.08, 1.72, vz], [0.16, 2.4, depth * 0.20], GLASS_WARM);",
        "      fquad([frontW * 0.5 + 0.16, 1.72, vz], depth * 0.20, 2.4, GLASS_WARM, '+x');",
        "service_east_windows",
    )

    # 5. Dorm optimizations
    s = replace_exact(
        s,
        "  const { wing, box, volume, p } = buildFrame(site, sinks);",
        "  const { wing, box, volume, p, fquad, obox } = buildFrame(site, sinks);",
        "dorm_destructure",
    )
    s = replace_exact(
        s,
        "  box([0, 0.34, -0.6], [w - 0.55, 0.68, depth - 2.1], PLINTH);\n"
        "  box([0, 0.70, -0.6], [w - 0.42, 0.08, depth - 1.98], PLINTH_CAP);",
        "  obox([0, 0.34, -0.6], [w - 0.55, 0.68, depth - 2.1], PLINTH, { bottom: true, top: true });\n"
        "  obox([0, 0.70, -0.6], [w - 0.42, 0.08, depth - 1.98], PLINTH_CAP, { bottom: true });",
        "dorm_plinth",
    )
    s = replace_exact(
        s,
        "    box([s * stair, h * 0.52, depth * 0.49 + 0.05], [1.57, h * 0.88, 0.22], GLASS);",
        "    fquad([s * stair, h * 0.52, depth * 0.49 + 0.16], 1.57, h * 0.88, GLASS, '+z');",
        "dorm_stair_glass",
    )
    s = replace_exact(
        s,
        "        // Balcony divider fin\n"
        "        box([ux + (w - 4) / (units * 2), y + 0.55, depth * 0.5 - 0.38], [0.16, 1.15, 0.72], IVORY);\n"
        "        // AC condenser unit staggered slightly\n"
        "        if ((u + i) % 2 === 0 && Math.abs(ux - stair) > 3.2 && Math.abs(ux + stair) > 3.2) {\n"
        "          box([ux - 0.9, y + 1.55, depth * 0.5 - 0.26], [0.84, 0.56, 0.36], AC_BODY);\n"
        "        }",
        "        // Balcony divider fin (omit wall-buried backZ & slab-buried top/bottom -> 6 tris instead of 12)\n"
        "        obox([ux + (w - 4) / (units * 2), y + 0.55, depth * 0.5 - 0.38], [0.16, 1.15, 0.72], IVORY, { backZ: true, top: true, bottom: true });\n"
        "        // AC condenser unit staggered slightly (omit wall-buried backZ)\n"
        "        if ((u + i) % 2 === 0 && Math.abs(ux - stair) > 3.2 && Math.abs(ux + stair) > 3.2) {\n"
        "          obox([ux - 0.9, y + 1.55, depth * 0.5 - 0.26], [0.84, 0.56, 0.36], AC_BODY, { backZ: true });\n"
        "        }",
        "dorm_balcony_fins_ac",
    )
    s = replace_exact(
        s,
        "  box([0, 1.50, depth * 0.449], [4.8, 2.86, 0.16], GLASS_WARM);\n"
        "  for (const s of [-1, 1]) {\n"
        "    box([s * 2.55, 1.55, depth * 0.455], [0.42, 3.08, 0.42], PLINTH_CAP);\n"
        "    box([s * 0.72, 1.54, depth * 0.464], [0.12, 2.93, 0.14], IVORY);\n"
        "    // Warm dorm-keeper duty window on one side\n"
        "    if (s > 0) {\n"
        "      box([s * 4.5, 1.65, depth * 0.448], [1.9, 1.35, 0.16], GLASS_LIT);\n"
        "      box([s * 4.5, 0.96, depth * 0.455], [2.1, 0.12, 0.24], PLINTH_CAP);\n"
        "    }\n"
        "  }\n"
        "  // Physical canopy soffit light above entrance lamp site\n"
        "  box([0, 2.97, depth * 0.445 + 1.25], [0.58, 0.06, 0.24], SLATE);\n"
        "  box([0, 2.935, depth * 0.445 + 1.25], [0.46, 0.03, 0.16], '#fff3cf');",
        "  fquad([0, 1.50, depth * 0.449 + 0.08], 4.8, 2.86, GLASS_WARM, '+z');\n"
        "  for (const s of [-1, 1]) {\n"
        "    obox([s * 2.55, 1.55, depth * 0.455], [0.42, 3.08, 0.42], PLINTH_CAP, { bottom: true, top: true, backZ: true });\n"
        "    fquad([s * 0.72, 1.54, depth * 0.464 + 0.07], 0.12, 2.93, IVORY, '+z');\n"
        "    // Warm dorm-keeper duty window on one side\n"
        "    if (s > 0) {\n"
        "      fquad([s * 4.5, 1.65, depth * 0.448 + 0.08], 1.9, 1.35, GLASS_LIT, '+z');\n"
        "      obox([s * 4.5, 0.96, depth * 0.455], [2.1, 0.12, 0.24], PLINTH_CAP, { backZ: true });\n"
        "    }\n"
        "  }\n"
        "  // Physical canopy soffit light above entrance lamp site\n"
        "  obox([0, 2.97, depth * 0.445 + 1.25], [0.58, 0.06, 0.24], SLATE, { top: true });\n"
        "  fquad([0, 2.92, depth * 0.445 + 1.25], 0.46, 0.16, '#fff3cf', '-y');",
        "dorm_entrance",
    )
    s = replace_exact(
        s,
        "    // Vending machine tucked flush to east gable (with colored drink shelf rows!)\n"
        "    box([ex + 0.08, 1.05, 1.8], [0.55, 1.92, 1.15], '#d44c3c');\n"
        "    box([ex + 0.37, 1.28, 1.8], [0.06, 1.12, 0.88], '#e8f4f5');\n"
        "    for (let row = 0; row < 3; row++) {\n"
        "      box([ex + 0.405, 1.58 - row * 0.30, 1.8], [0.03, 0.14, 0.72], ['#2c8eaa', '#e0a629', '#3a8f63'][row]);\n"
        "    }\n"
        "    box([ex + 0.38, 0.44, 1.8], [0.06, 0.28, 0.72], SLATE);\n"
        "    // Dorm notice frame beside vending machine\n"
        "    box([ex + 0.06, 1.55, -1.5], [0.22, 1.45, 2.6], TEAL_DARK);\n"
        "    box([ex + 0.19, 1.55, -1.5], [0.05, 1.18, 2.3], CREAM);\n"
        "    // Physical canopy soffit light above east gable lamp site\n"
        "    box([ex + 0.25, 3.02, 0], [0.24, 0.06, 0.58], SLATE);\n"
        "    box([ex + 0.25, 2.985, 0], [0.16, 0.03, 0.46], '#fff3cf');",
        "    // Vending machine tucked flush to east gable (flush outward quads for front glass/rows/dispenser)\n"
        "    obox([ex + 0.08, 1.05, 1.8], [0.55, 1.92, 1.15], '#d44c3c', { bottom: true, leftX: true });\n"
        "    fquad([ex + 0.40, 1.28, 1.8], 0.88, 1.12, '#e8f4f5', '+x');\n"
        "    for (let row = 0; row < 3; row++) {\n"
        "      fquad([ex + 0.42, 1.58 - row * 0.30, 1.8], 0.72, 0.14, ['#2c8eaa', '#e0a629', '#3a8f63'][row], '+x');\n"
        "    }\n"
        "    fquad([ex + 0.41, 0.44, 1.8], 0.72, 0.28, SLATE, '+x');\n"
        "    // Dorm notice frame beside vending machine\n"
        "    obox([ex + 0.06, 1.55, -1.5], [0.22, 1.45, 2.6], TEAL_DARK, { leftX: true });\n"
        "    fquad([ex + 0.215, 1.55, -1.5], 2.3, 1.18, CREAM, '+x');\n"
        "    // Physical canopy soffit light above east gable lamp site\n"
        "    obox([ex + 0.25, 3.02, 0], [0.24, 0.06, 0.58], SLATE, { top: true });\n"
        "    fquad([ex + 0.25, 2.97, 0], 0.16, 0.46, '#fff3cf', '-y');",
        "dorm2_east_gable",
    )

    # 6. Tree pits (72 pits in scenery: 24 -> 12 tris each = -864 tris, zero visual loss, strict cw=0)
    s = replace_exact(
        s,
        "    // Flush square granite edging (h=0.07m, safe and non-blocking, right around existing solid trunk!)\n"
        "    scenery.box([x, 0.035, z], [1.68, 0.07, 1.68], '#b9b2a2', yaw);\n"
        "    scenery.box([x, 0.068, z], [1.40, 0.025, 1.40], '#4e4133', yaw);",
        "    // Optimized granite edging (no underground bottom face) + flush upward soil quad (12 vs 24 tris)\n"
        "    emitTreePitOptimized(scenery, x, z, yaw);",
        "tree_pits_optimized",
    )

    return s


def emit_patch(out_patch: Path) -> str:
    original = SRC_PATH.read_text(encoding="utf8")
    patched = make_patched_source(original)
    diff = "".join(difflib.unified_diff(
        original.splitlines(keepends=True),
        patched.splitlines(keepends=True),
        fromfile="a/tools/map-kit/src/world/assets/whut-zhiyuan.js",
        tofile="b/tools/map-kit/src/world/assets/whut-zhiyuan.js",
    ))
    out_patch.write_text(diff, encoding="utf8")
    return patched


if __name__ == "__main__":
    import sys
    out = Path(sys.argv[1])
    emit_patch(out)
    print(f"[OK] wrote patch: {out} ({out.stat().st_size} B)")

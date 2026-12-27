#!/usr/bin/env python3
"""
Procedural 3D glTF 2.0 (.glb) & Crisp Pixel-Art (.png) Asset Generator
for PixelArad Engine Demo (60/70 DNF sunlit magitech pixel art aesthetic).

Generates:
  - demo/assets/textures/*.png  (hand-crafted style procedural pixel textures + parallax vista + 2D pixel VFX)
  - demo/assets/meshes/*.glb    (sculpted low-poly DirectX-LH outward-winding 3D meshes & 15-bone rigged 9-slot gear!)
"""
import json
import math
import os
import random
import struct
from pathlib import Path
from typing import List, Tuple
from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parent.parent
TEX_DIR = ROOT / "demo" / "assets" / "textures"
MESH_DIR = ROOT / "demo" / "assets" / "meshes"
TEX_DIR.mkdir(parents=True, exist_ok=True)
MESH_DIR.mkdir(parents=True, exist_ok=True)

# Exact 15-bone rest positions matching engine/src/anim/skeleton.cpp
BONE_ROOT = 0
BONE_PELVIS = 1
BONE_TORSO = 2
BONE_HEAD = 3
BONE_ARM_L = 4
BONE_FOREARM_L = 5
BONE_ARM_R = 6
BONE_FOREARM_R = 7
BONE_WEAPON_R = 8
BONE_LEG_L = 9
BONE_SHIN_L = 10
BONE_LEG_R = 11
BONE_SHIN_R = 12
BONE_CAPE_1 = 13
BONE_CAPE_2 = 14


# ==============================================================================
# 1. Pure-Python Binary glTF 2.0 (.glb) Mesh Builder (Verified DirectX LH CW!)
# ==============================================================================
class MeshBuilder:
    def __init__(self) -> None:
        self.pos: List[Tuple[float, float, float]] = []
        self.norm: List[Tuple[float, float, float]] = []
        self.uv: List[Tuple[float, float]] = []
        self.col: List[Tuple[float, float, float, float]] = []
        self.joints: List[Tuple[int, int, int, int]] = []
        self.weights: List[Tuple[float, float, float, float]] = []
        self.submeshes: List[List[int]] = [[]]
        self.cur_submesh = 0

    def begin_submesh(self) -> int:
        if len(self.submeshes[-1]) > 0:
            self.submeshes.append([])
        self.cur_submesh = len(self.submeshes) - 1
        return self.cur_submesh

    @staticmethod
    def _sub(a, b):
        return (a[0] - b[0], a[1] - b[1], a[2] - b[2])

    @staticmethod
    def _cross(a, b):
        return (a[1]*b[2] - a[2]*b[1], a[2]*b[0] - a[0]*b[2], a[0]*b[1] - a[1]*b[0])

    @staticmethod
    def _dot(a, b):
        return a[0]*b[0] + a[1]*b[1] + a[2]*b[2]

    @staticmethod
    def _norm(v):
        l = math.sqrt(v[0]*v[0] + v[1]*v[1] + v[2]*v[2])
        return (v[0]/l, v[1]/l, v[2]/l) if l > 1e-6 else (0.0, 1.0, 0.0)

    def add_tri(self, p0, p1, p2, desired_n, uv0, uv1, uv2, color=(1, 1, 1, 1), bone=0, bone2=0, w2=0.0):
        # Guarantee DirectX LH CW outward winding: dot(cross(p1-p0, p2-p0), desired_n) > 0!
        n_calc = self._cross(self._sub(p1, p0), self._sub(p2, p0))
        if self._dot(n_calc, desired_n) < 0.0:
            p1, p2 = p2, p1
            uv1, uv2 = uv2, uv1
            n_calc = self._cross(self._sub(p1, p0), self._sub(p2, p0))
        nn = self._norm(n_calc)
        if len(color) == 3:
            color = (color[0], color[1], color[2], 1.0)
        j = (bone, bone2, 0, 0)
        w = (1.0 - w2, w2, 0.0, 0.0)
        base = len(self.pos)
        for p, u in ((p0, uv0), (p1, uv1), (p2, uv2)):
            self.pos.append(p)
            self.norm.append(nn)
            self.uv.append(u)
            self.col.append(color)
            self.joints.append(j)
            self.weights.append(w)
        self.submeshes[self.cur_submesh].extend([base, base + 1, base + 2])

    def add_quad(self, p0, p1, p2, p3, desired_n, uv_rect=(0, 0, 1, 1), color=(1, 1, 1, 1), bone=0, bone2=0, w2=0.0):
        u0, v0, u1, v1 = uv_rect
        self.add_tri(p0, p1, p2, desired_n, (u0, v1), (u0, v0), (u1, v0), color, bone, bone2, w2)
        self.add_tri(p0, p2, p3, desired_n, (u0, v1), (u1, v0), (u1, v1), color, bone, bone2, w2)

    def add_tapered_box(self, cx, cy, cz, sx0, sz0, sx1, sz1, h, color=(1, 1, 1, 1),
                        top_col=None, front_uv=(0, 0, 1, 1), side_uv=(0, 0, 1, 1), top_uv=(0, 0, 1, 1),
                        bone=0, bone2=0, w2=0.0, rot_x=0.0, rot_y=0.0, rot_z=0.0):
        """Sculpted tapered prism/frustum (bottom sx0 x sz0, top sx1 x sz1, height h centered at cy)."""
        hx0, hz0 = sx0 * 0.5, sz0 * 0.5
        hx1, hz1 = sx1 * 0.5, sz1 * 0.5
        hy = h * 0.5
        raw = [
            (-hx0, -hy, -hz0), ( hx0, -hy, -hz0), ( hx0, -hy,  hz0), (-hx0, -hy,  hz0),
            (-hx1,  hy, -hz1), ( hx1,  hy, -hz1), ( hx1,  hy,  hz1), (-hx1,  hy,  hz1),
        ]
        cx_r, sx_r = math.cos(rot_x), math.sin(rot_x)
        cy_r, sy_r = math.cos(rot_y), math.sin(rot_y)
        cz_r, sz_r = math.cos(rot_z), math.sin(rot_z)

        def xf(p):
            x, y, z = p
            if rot_z != 0.0:
                x, y = x * cz_r - y * sz_r, x * sz_r + y * cz_r
            if rot_x != 0.0:
                y, z = y * cx_r - z * sx_r, y * sx_r + z * cx_r
            if rot_y != 0.0:
                x, z = x * cy_r + z * sy_r, -x * sy_r + z * cy_r
            return (x + cx, y + cy, z + cz)

        v = [xf(p) for p in raw]
        center = (cx, cy, cz)
        tc = top_col if top_col is not None else color

        def out_n(a, b, c, d):
            fc = ((a[0]+b[0]+c[0]+d[0])*0.25, (a[1]+b[1]+c[1]+d[1])*0.25, (a[2]+b[2]+c[2]+d[2])*0.25)
            return self._norm(self._sub(fc, center))

        # Front (-Z), Back (+Z), Right (+X), Left (-X), Top (+Y), Bottom (-Y)
        self.add_quad(v[0], v[4], v[5], v[1], out_n(v[0], v[4], v[5], v[1]), side_uv, color, bone, bone2, w2)
        self.add_quad(v[2], v[6], v[7], v[3], out_n(v[2], v[6], v[7], v[3]), front_uv, color, bone, bone2, w2)
        self.add_quad(v[1], v[5], v[6], v[2], out_n(v[1], v[5], v[6], v[2]), side_uv, color, bone, bone2, w2)
        self.add_quad(v[3], v[7], v[4], v[0], out_n(v[3], v[7], v[4], v[0]), side_uv, color, bone, bone2, w2)
        self.add_quad(v[4], v[7], v[6], v[5], out_n(v[4], v[7], v[6], v[5]), top_uv, tc, bone, bone2, w2)
        self.add_quad(v[3], v[0], v[1], v[2], out_n(v[3], v[0], v[1], v[2]), top_uv, color, bone, bone2, w2)

    def add_box(self, cx, cy, cz, sx, sy, sz, color=(1, 1, 1, 1), top_col=None,
                front_uv=(0, 0, 1, 1), side_uv=(0, 0, 1, 1), top_uv=(0, 0, 1, 1),
                bone=0, bone2=0, w2=0.0, rot_x=0.0, rot_y=0.0, rot_z=0.0):
        self.add_tapered_box(cx, cy, cz, sx, sz, sx, sz, sy, color, top_col, front_uv, side_uv, top_uv, bone, bone2, w2, rot_x, rot_y, rot_z)

    def add_cylinder(self, cx, cy, cz, r0, r1, h, segs=8, color=(1, 1, 1, 1), top_col=None, bone=0):
        hy = h * 0.5
        tc = top_col if top_col is not None else color
        bot_pts, top_pts = [], []
        for i in range(segs):
            a = (i / segs) * math.tau
            ca, sa = math.cos(a), math.sin(a)
            bot_pts.append((cx + ca * r0, cy - hy, cz + sa * r0))
            top_pts.append((cx + ca * r1, cy + hy, cz + sa * r1))
        for i in range(segs):
            ni = (i + 1) % segs
            u0, u1 = i / segs, (i + 1) / segs
            mid = (i + 0.5) / segs * math.tau
            out = (math.cos(mid), 0.0, math.sin(mid))
            self.add_quad(bot_pts[i], top_pts[i], top_pts[ni], bot_pts[ni], out, (u0, 0, u1, 1), color, bone)
            if r1 > 1e-4:
                self.add_tri((cx, cy + hy, cz), top_pts[i], top_pts[ni], (0, 1, 0), (0.5, 0.5), (u0, 0), (u1, 0), tc, bone)
            if r0 > 1e-4:
                self.add_tri((cx, cy - hy, cz), bot_pts[ni], bot_pts[i], (0, -1, 0), (0.5, 0.5), (u1, 1), (u0, 1), color, bone)

    def add_octahedron(self, cx, cy, cz, rx, ry, rz, color=(1, 1, 1, 1), bone=0):
        top = (cx, cy + ry, cz)
        bot = (cx, cy - ry, cz)
        ring = [(cx + rx, cy, cz), (cx, cy, cz + rz), (cx - rx, cy, cz), (cx, cy, cz - rz)]
        for i in range(4):
            a, b = ring[i], ring[(i + 1) % 4]
            fc_t = ((top[0]+a[0]+b[0])/3 - cx, (top[1]+a[1]+b[1])/3 - cy, (top[2]+a[2]+b[2])/3 - cz)
            fc_b = ((bot[0]+a[0]+b[0])/3 - cx, (bot[1]+a[1]+b[1])/3 - cy, (bot[2]+a[2]+b[2])/3 - cz)
            self.add_tri(a, top, b, fc_t, (0, 1), (0.5, 0), (1, 1), color, bone)
            self.add_tri(b, bot, a, fc_b, (1, 0), (0.5, 1), (0, 0), color, bone)

    def export_glb(self, path: Path) -> None:
        buf = bytearray()
        buffer_views = []
        accessors = []

        def add_blob(raw_bytes: bytes, target: int | None, comp_type: int, acc_type: str, count: int, calc_minmax=None):
            while len(buf) % 4 != 0:
                buf.append(0)
            offset = len(buf)
            buf.extend(raw_bytes)
            bv = {"buffer": 0, "byteOffset": offset, "byteLength": len(raw_bytes)}
            if target is not None:
                bv["target"] = target
            bv_idx = len(buffer_views)
            buffer_views.append(bv)
            acc = {"bufferView": bv_idx, "componentType": comp_type, "count": count, "type": acc_type}
            if calc_minmax:
                acc["min"], acc["max"] = calc_minmax
            acc_idx = len(accessors)
            accessors.append(acc)
            return acc_idx

        n = len(self.pos)
        pos_b = b"".join(struct.pack("<3f", *p) for p in self.pos)
        mins = [min(p[k] for p in self.pos) for k in range(3)]
        maxs = [max(p[k] for p in self.pos) for k in range(3)]
        acc_pos = add_blob(pos_b, 34962, 5126, "VEC3", n, (mins, maxs))
        acc_nrm = add_blob(b"".join(struct.pack("<3f", *v) for v in self.norm), 34962, 5126, "VEC3", n)
        acc_uv  = add_blob(b"".join(struct.pack("<2f", *v) for v in self.uv), 34962, 5126, "VEC2", n)
        acc_col = add_blob(b"".join(struct.pack("<4f", *v) for v in self.col), 34962, 5126, "VEC4", n)
        acc_jnt = add_blob(b"".join(struct.pack("<4H", *v) for v in self.joints), 34962, 5123, "VEC4", n)
        acc_wgt = add_blob(b"".join(struct.pack("<4f", *v) for v in self.weights), 34962, 5126, "VEC4", n)

        primitives = []
        for idx_list in self.submeshes:
            if not idx_list:
                continue
            acc_idx = add_blob(b"".join(struct.pack("<I", i) for i in idx_list), 34963, 5125, "SCALAR", len(idx_list))
            primitives.append({
                "attributes": {
                    "POSITION": acc_pos, "NORMAL": acc_nrm, "TEXCOORD_0": acc_uv,
                    "COLOR_0": acc_col, "JOINTS_0": acc_jnt, "WEIGHTS_0": acc_wgt
                },
                "indices": acc_idx,
                "mode": 4
            })

        while len(buf) % 4 != 0:
            buf.append(0)

        gltf = {
            "asset": {"version": "2.0", "generator": "PixelAradProceduralGen"},
            "scene": 0,
            "scenes": [{"nodes": [0]}],
            "nodes": [{"mesh": 0}],
            "meshes": [{"primitives": primitives}],
            "buffers": [{"byteLength": len(buf)}],
            "bufferViews": buffer_views,
            "accessors": accessors
        }
        json_bytes = json.dumps(gltf, separators=(",", ":")).encode("utf-8")
        while len(json_bytes) % 4 != 0:
            json_bytes += b" "

        total_len = 12 + 8 + len(json_bytes) + 8 + len(buf)
        with open(path, "wb") as f:
            f.write(struct.pack("<III", 0x46546C67, 2, total_len))
            f.write(struct.pack("<II", len(json_bytes), 0x4E4F534A))
            f.write(json_bytes)
            f.write(struct.pack("<II", len(buf), 0x004E4942))
            f.write(buf)


# ==============================================================================
# 2. High-Craft Procedural Pixel-Art Textures (60/70 DNF Sunlit Magitech Palette!)
# ==============================================================================
def gen_textures() -> None:
    rng = random.Random(20261227)

    # 1) Colossal Sunlit Sky + Fluffy Clouds + Mountains + Floating Magitech Aqueduct Vista (640x180)
    W, H = 640, 180
    sky = Image.new("RGBA", (W, H), (0, 0, 0, 255))
    px = sky.load()
    bands = [(34, 102, 224), (56, 134, 242), (92, 174, 252), (144, 208, 255), (196, 232, 255)]
    for y in range(H):
        t = y / (H - 1)
        f = t * (len(bands) - 1)
        i = min(len(bands) - 2, int(f))
        frac = f - i
        # Ordered Bayer-style pixel dither between sky bands!
        for x in range(W):
            dith = ((x & 1) * 0.5 + ((y & 1) ^ (x & 1)) * 0.25)
            c = bands[i + 1] if frac > 0.35 + dith * 0.5 else bands[i]
            px[x, y] = (*c, 255)

    draw = ImageDraw.Draw(sky)
    # Sculpted fluffy pixel clouds
    cloud_specs = [(40, 24, 95, 22), (195, 16, 125, 26), (385, 22, 115, 24), (535, 14, 95, 22)]
    for cx, cy, cw, ch in cloud_specs:
        for ox, oy, rx, ry in [(0, 4, cw*0.42, ch*0.55), (-cw*0.24, 7, cw*0.26, ch*0.42), (cw*0.26, 6, cw*0.28, ch*0.45), (cw*0.04, -3, cw*0.25, ch*0.50)]:
            draw.ellipse([cx+ox-rx, cy+oy-ry, cx+ox+rx, cy+oy+ry], fill=(214, 236, 255, 255))
            draw.ellipse([cx+ox-rx+2, cy+oy-ry, cx+ox+rx-2, cy+oy+ry-4], fill=(255, 255, 255, 255))

    # Floating Sky Islands (left horizon!)
    for ix, iy, iw, ih in [(135, 76, 38, 12), (205, 86, 24, 9)]:
        draw.polygon([(ix-iw//2, iy), (ix+iw//2, iy), (ix+iw//4, iy+ih+6), (ix, iy+ih+12), (ix-iw//4, iy+ih+6)], fill=(122, 152, 198, 255))
        draw.rectangle([ix-iw//2, iy-3, ix+iw//2, iy+1], fill=(104, 192, 108, 255))
        draw.rectangle([ix-6, iy-12, ix+6, iy-3], fill=(230, 240, 252, 255))

    # Layered Distant Blue Mountains
    for layer, (col, base_y, amp, freq, phase) in enumerate([
        ((106, 156, 218, 255), 118, 34, 0.011, 0.4),
        ((74, 130, 196, 255),  134, 26, 0.015, 2.1),
        ((66, 142, 112, 255),  152, 16, 0.020, 4.2),
    ]):
        pts = [(0, H)]
        for x in range(0, W + 4, 4):
            h = int(base_y - abs(math.sin(x * freq + phase)) * amp - math.sin(x * freq * 2.3) * (amp * 0.3))
            pts.append((x, h))
        pts.append((W, H))
        draw.polygon(pts, fill=col)

    # ICONIC COLOSSAL FLOATING WHITE MAGITECH AQUEDUCT + CENTRAL SPIRE + WATERFALLS!
    aq_y = 92
    draw.rectangle([0, aq_y, W, aq_y + 5], fill=(242, 248, 255, 255))
    draw.rectangle([0, aq_y + 5, W, aq_y + 8], fill=(176, 204, 236, 255))
    draw.rectangle([0, aq_y - 2, W, aq_y], fill=(255, 255, 255, 255))
    for x in range(0, W, 24):
        draw.rectangle([x, aq_y + 8, x + 6, 158], fill=(208, 226, 246, 255))
        draw.rectangle([x + 4, aq_y + 8, x + 6, 158], fill=(148, 178, 214, 255))
        draw.arc([x + 5, aq_y + 6, x + 24, aq_y + 24], 180, 360, fill=(236, 244, 255, 255), width=2)

    # Grand Magitech Spire & Celestial Gear Ring (right-of-center landmark!)
    sx = 468
    draw.ellipse([sx - 34, aq_y - 38, sx + 34, aq_y + 30], outline=(168, 202, 238, 255), width=3)
    draw.ellipse([sx - 28, aq_y - 32, sx + 28, aq_y + 24], outline=(244, 250, 255, 255), width=2)
    draw.polygon([(sx - 18, aq_y), (sx + 18, aq_y), (sx + 10, aq_y - 44), (sx, aq_y - 64), (sx - 10, aq_y - 44)], fill=(238, 246, 255, 255))
    draw.polygon([(sx + 2, aq_y), (sx + 18, aq_y), (sx + 10, aq_y - 44), (sx, aq_y - 64)], fill=(182, 210, 242, 255))
    draw.rectangle([sx - 3, aq_y - 30, sx + 3, aq_y - 12], fill=(72, 234, 255, 255))
    # Shimmering cyan waterfalls cascading from the aqueduct!
    for wx, ww in [(352, 10), (464, 14), (484, 7)]:
        draw.rectangle([wx, aq_y + 6, wx + ww, 166], fill=(92, 216, 255, 255))
        draw.rectangle([wx + 2, aq_y + 6, wx + ww - 3, 166], fill=(178, 244, 255, 255))
        draw.ellipse([wx - 8, 156, wx + ww + 8, 174], fill=(224, 248, 255, 255))

    # Distant verdant valley hills at bottom edge
    draw.rectangle([0, 164, W, H], fill=(72, 152, 62, 255))
    sky.save(TEX_DIR / "sky_vista.png")

    # 2) Sunlit Emerald Meadow Grass with Blades & Wildflowers (64x64 tileable)
    im = Image.new("RGBA", (64, 64), (98, 184, 68, 255))
    p = im.load()
    for y in range(64):
        for x in range(64):
            v = math.sin(x * 0.25) * math.cos(y * 0.25) + rng.uniform(-0.35, 0.35)
            if v > 0.38:   p[x, y] = (122, 206, 82, 255)
            elif v < -0.35: p[x, y] = (76, 158, 54, 255)
    # Crisp clustered pixel grass tufts
    for _ in range(42):
        gx, gy = rng.randrange(64), rng.randrange(64)
        for dx, dy, col in [(0, 0, (62, 134, 44)), (1, -1, (142, 224, 94)), (-1, -1, (82, 168, 58)), (0, -2, (152, 232, 104))]:
            p[(gx + dx) % 64, (gy + dy) % 64] = (*col, 255)
    # Tiny crisp wildflowers (white daisies & lavender blossoms)
    for _ in range(9):
        fx, fy = rng.randrange(2, 62), rng.randrange(2, 62)
        fc = (252, 252, 240, 255) if rng.random() < 0.65 else (196, 162, 248, 255)
        p[fx, fy] = (252, 218, 72, 255)
        for dx, dy in [(-1, 0), (1, 0), (0, -1), (0, 1)]:
            p[fx + dx, fy + dy] = fc
    im.save(TEX_DIR / "tex_grass.png")

    # 3) Sunlit Cobblestone Plaza Tiles with Moss & Bevels (64x64)
    im = Image.new("RGBA", (64, 64), (118, 114, 102, 255))
    d = ImageDraw.Draw(im)
    stone_pal = [(214, 208, 192), (198, 194, 178), (226, 220, 204), (186, 184, 170)]
    for row in range(4):
        y0 = row * 16
        shift = (row % 2) * 8
        for col_i in range(5):
            x0 = (col_i * 16 - shift)
            sc = rng.choice(stone_pal)
            hi = tuple(min(255, c + 20) for c in sc)
            sh = tuple(max(0, c - 26) for c in sc)
            for rx in (x0, x0 + 64):
                d.rectangle([rx + 1, y0 + 1, rx + 14, y0 + 14], fill=(*sc, 255))
                d.line([(rx + 1, y0 + 1), (rx + 14, y0 + 1)], fill=(*hi, 255))
                d.line([(rx + 1, y0 + 1), (rx + 1, y0 + 14)], fill=(*hi, 255))
                d.line([(rx + 1, y0 + 14), (rx + 14, y0 + 14)], fill=(*sh, 255))
    # Tiny moss specks in mortar seams
    p = im.load()
    for _ in range(18):
        mx, my = rng.randrange(64), rng.choice([0, 15, 16, 31, 32, 47, 48, 63])
        p[mx, my] = (92, 168, 64, 255)
        p[(mx + 1) % 64, my] = (118, 194, 78, 255)
    im.save(TEX_DIR / "tex_cobble.png")

    # 4) Layered Earthy Cliff Rock Strata + Grass Trim (64x64)
    im = Image.new("RGBA", (64, 64), (138, 96, 62, 255))
    p = im.load()
    for y in range(64):
        for x in range(64):
            if y < 9 + int(math.sin(x * 0.45) * 2.5):
                p[x, y] = (112, 198, 76, 255) if y < 6 else (72, 146, 52, 255)
            else:
                band = ((y + int(math.sin(x * 0.25) * 4)) // 12) % 3
                cols = [(164, 118, 76), (136, 94, 60), (112, 74, 48)]
                c = cols[band]
                if ((x + y * 2) % 17 == 0) or ((x * 3 - y) % 23 == 0):
                    c = (84, 54, 38)
                p[x, y] = (*c, 255)
    im.save(TEX_DIR / "tex_cliff.png")

    # 5) Ancient Sun-Bleached White Ruin Stone + Ivy Vines (64x64)
    im = Image.new("RGBA", (64, 64), (226, 222, 210, 255))
    d = ImageDraw.Draw(im)
    for r in range(4):
        y0 = r * 16
        d.line([(0, y0), (63, y0)], fill=(154, 148, 136, 255))
        d.line([(0, y0 + 1), (63, y0 + 1)], fill=(246, 244, 236, 255))
        for c in range(2):
            x0 = c * 32 + (r % 2) * 16
            d.line([(x0 % 64, y0), (x0 % 64, y0 + 15)], fill=(154, 148, 136, 255))
    # Decorative subtle golden-cyan arcane inlay stripe
    d.rectangle([0, 28, 63, 30], fill=(208, 168, 72, 255))
    for x in range(4, 64, 12):
        d.rectangle([x, 28, x + 4, 30], fill=(64, 222, 252, 255))
    # Green creeping pixel ivy along top corner
    p = im.load()
    for vx, vy in [(6,2),(7,3),(8,5),(9,7),(8,9),(10,11),(11,13),(12,15),(11,18),(50,3),(51,6),(52,9),(51,12)]:
        for dx, dy in [(0,0),(1,0),(0,1),(1,1)]:
            p[(vx+dx)%64, (vy+dy)%64] = (68, 154, 52, 255) if (dx+dy)%2 else (112, 198, 76, 255)
    im.save(TEX_DIR / "tex_ruin_stone.png")

    # 6) Sparkling Animated Stream Water (64x64)
    im = Image.new("RGBA", (64, 64), (36, 152, 232, 255))
    p = im.load()
    for y in range(64):
        for x in range(64):
            w = math.sin(x * 0.3 + y * 0.2) + math.cos(y * 0.45)
            if w > 0.85:   p[x, y] = (158, 236, 255, 255)
            elif w > 0.25: p[x, y] = (68, 186, 246, 255)
            elif w < -0.6: p[x, y] = (24, 118, 202, 255)
    d = ImageDraw.Draw(im)
    for fy in [8, 24, 40, 56]:
        fx = (fy * 3) % 48
        d.rectangle([fx, fy, fx + 12, fy + 1], fill=(232, 250, 255, 255))
    im.save(TEX_DIR / "tex_water.png")

    # 7) Warm Wood Planks + Iron Rivets (64x64)
    im = Image.new("RGBA", (64, 64), (176, 122, 68, 255))
    d = ImageDraw.Draw(im)
    for r in range(4):
        y0 = r * 16
        c = (182, 128, 72, 255) if r % 2 == 0 else (164, 112, 60, 255)
        d.rectangle([0, y0, 63, y0 + 14], fill=c)
        d.line([(0, y0 + 15), (63, y0 + 15)], fill=(92, 58, 28, 255))
        d.line([(0, y0 + 1), (63, y0 + 1)], fill=(208, 156, 98, 255))
        for rx in [4, 58]:
            d.rectangle([rx, y0 + 6, rx + 2, y0 + 8], fill=(74, 82, 98, 255))
    im.save(TEX_DIR / "tex_wood_bridge.png")

    # 8) Gleaming Steampunk Brass Gear Metal with Glowing Runes (64x64)
    im = Image.new("RGBA", (64, 64), (212, 152, 46, 255))
    d = ImageDraw.Draw(im)
    d.rectangle([2, 2, 61, 61], outline=(112, 72, 18, 255), width=2)
    d.rectangle([6, 6, 57, 57], outline=(248, 212, 108, 255), width=2)
    for x in range(10, 54, 10):
        d.rectangle([x, 10, x + 3, 13], fill=(138, 92, 24, 255))
        d.rectangle([x, 50, x + 3, 53], fill=(138, 92, 24, 255))
    d.rectangle([16, 29, 48, 34], fill=(56, 232, 255, 255))
    im.save(TEX_DIR / "tex_brass_gear.png")

    # 9) Half-Timbered Medieval Shop Wall with Sword & Potion Window (64x64)
    im = Image.new("RGBA", (64, 64), (236, 224, 198, 255))
    d = ImageDraw.Draw(im)
    timber = (106, 68, 42, 255)
    d.rectangle([0, 0, 63, 5], fill=timber)
    d.rectangle([0, 58, 63, 63], fill=timber)
    d.rectangle([0, 28, 63, 33], fill=timber)
    d.rectangle([0, 0, 5, 63], fill=timber)
    d.rectangle([58, 0, 63, 63], fill=timber)
    d.line([(6, 6), (26, 27)], fill=timber, width=3)
    d.line([(57, 6), (37, 27)], fill=timber, width=3)
    # Warm sunlit leaded window + glowing potion bottles below!
    d.rectangle([20, 9, 44, 24], fill=(142, 206, 248, 255), outline=(82, 52, 32, 255), width=2)
    d.line([(32, 9), (32, 24)], fill=(82, 52, 32, 255), width=2)
    d.rectangle([14, 38, 50, 55], fill=(64, 42, 34, 255), outline=(126, 86, 52, 255), width=2)
    for bx, bc in [(19, (238, 64, 88)), (28, (58, 226, 255)), (37, (192, 86, 248)), (44, (248, 212, 62))]:
        d.rectangle([bx, 45, bx + 4, 52], fill=(*bc, 255))
        d.rectangle([bx + 1, 43, bx + 3, 45], fill=(242, 246, 252, 255))
    im.save(TEX_DIR / "tex_shop_wall.png")

    # 10) Scalloped Terracotta Roof Shingles (64x64)
    im = Image.new("RGBA", (64, 64), (186, 64, 52, 255))
    d = ImageDraw.Draw(im)
    for r in range(8):
        y0 = r * 8
        sh = (r % 2) * 4
        for c in range(9):
            x0 = c * 8 - sh
            d.rectangle([x0, y0, x0 + 6, y0 + 6], fill=(204, 76, 62, 255))
            d.line([(x0, y0), (x0 + 6, y0)], fill=(236, 114, 92, 255))
            d.line([(x0, y0 + 7), (x0 + 7, y0 + 7)], fill=(122, 36, 32, 255))
    im.save(TEX_DIR / "tex_roof_red.png")

    # 11) Magitech Blacksmith Industrial Slate Wall (64x64)
    im = Image.new("RGBA", (64, 64), (74, 84, 102, 255))
    d = ImageDraw.Draw(im)
    for r in range(4):
        y0 = r * 16
        d.line([(0, y0), (63, y0)], fill=(42, 48, 62, 255), width=2)
        d.line([(0, y0 + 2), (63, y0 + 2)], fill=(104, 118, 142, 255))
    d.rectangle([0, 26, 63, 32], fill=(192, 138, 44, 255))
    im.save(TEX_DIR / "tex_forge_wall.png")

    # 12) Striped Purple Shop Awning (64x64)
    im = Image.new("RGBA", (64, 64), (124, 56, 192, 255))
    d = ImageDraw.Draw(im)
    for x in range(0, 64, 16):
        d.rectangle([x, 0, x + 7, 63], fill=(142, 68, 214, 255))
        d.rectangle([x + 8, 0, x + 15, 63], fill=(242, 224, 162, 255))
    d.rectangle([0, 58, 63, 63], fill=(232, 188, 64, 255))
    im.save(TEX_DIR / "tex_awning_purple.png")

    # 13) Combined Bark (left half u=0..0.5) + Stylized Leafy Foliage (right half u=0.5..1.0) Tree Atlas (64x64)
    im = Image.new("RGBA", (64, 64), (56, 144, 52, 255))
    d = ImageDraw.Draw(im)
    # Left half: Warm Gnarled Bark (x: 0..31)
    d.rectangle([0, 0, 31, 63], fill=(116, 76, 44, 255))
    for x in range(0, 32, 6):
        d.rectangle([x, 0, x + 2, 63], fill=(82, 50, 28, 255))
        d.rectangle([x + 3, 0, x + 4, 63], fill=(144, 98, 58, 255))
    # Right half: Sunlit Clustered Pixel Foliage (x: 32..63)
    d.rectangle([32, 0, 63, 63], fill=(56, 148, 52, 255))
    for _ in range(85):
        lx, ly = rng.randrange(32, 61), rng.randrange(0, 61)
        col = rng.choice([(40, 114, 42), (76, 176, 62), (118, 210, 76), (148, 228, 96)])
        d.rectangle([lx, ly, lx + 3, ly + 3], fill=(*col, 255))
    im.save(TEX_DIR / "tex_foliage.png")

    # 13b) Clean Chiseled Marble Stairs Texture (64x64, no repeated ivy dots!)
    im = Image.new("RGBA", (64, 64), (218, 212, 198, 255))
    d = ImageDraw.Draw(im)
    for r in range(4):
        y0 = r * 16
        d.line([(0, y0), (63, y0)], fill=(146, 140, 128, 255))
        d.line([(0, y0 + 1), (63, y0 + 1)], fill=(244, 240, 230, 255))
        for c in range(2):
            x0 = (c * 32 + (r % 2) * 16) % 64
            d.line([(x0, y0), (x0, y0 + 15)], fill=(156, 150, 138, 255))
    im.save(TEX_DIR / "tex_stairs.png")

    # 14) Luminous Faceted Mana Crystal (32x32)
    im = Image.new("RGBA", (32, 32), (48, 218, 252, 255))
    d = ImageDraw.Draw(im)
    d.polygon([(0, 0), (16, 0), (12, 31), (0, 31)], fill=(122, 242, 255, 255))
    d.polygon([(20, 0), (31, 0), (31, 31), (24, 31)], fill=(24, 152, 226, 255))
    d.rectangle([6, 4, 10, 14], fill=(236, 252, 255, 255))
    im.save(TEX_DIR / "tex_crystal.png")

    # 15) Expressive 60/70 DNF Anime Hero Face & Body Atlas (64x64)
    # UV [0..1, 0..1]: top-left quad (0..0.5, 0..0.5) = Anime Face; right/bottom = warm skin & cloth trims!
    im = Image.new("RGBA", (64, 64), (248, 208, 178, 255))
    d = ImageDraw.Draw(im)
    # Face patch (0..31, 0..31) — crisp anime eyes, eyebrows, nose shadow, determined smile!
    d.rectangle([0, 0, 31, 31], fill=(250, 212, 182, 255))
    d.rectangle([0, 0, 31, 5], fill=(224, 178, 146, 255))  # bangs shadow
    # Left & Right Anime Eyes
    for ex in (6, 20):
        d.rectangle([ex, 12, ex + 5, 19], fill=(252, 254, 255, 255))
        d.rectangle([ex + 1, 13, ex + 4, 19], fill=(32, 92, 198, 255))
        d.rectangle([ex + 1, 14, ex + 3, 17], fill=(18, 24, 48, 255))
        d.rectangle([ex + 1, 13, ex + 2, 14], fill=(255, 255, 255, 255)) # eye sparkle!
        d.rectangle([ex - 1, 10, ex + 6, 11], fill=(42, 48, 68, 255))    # bold eyebrow
    d.rectangle([15, 21, 16, 22], fill=(214, 162, 132, 255)) # nose
    d.rectangle([13, 25, 18, 26], fill=(176, 108, 92, 255))  # mouth
    im.save(TEX_DIR / "tex_hero_face.png")

    # 16) Monster Textures (Steampunk Goggle Goblin: top-left=face, bottom-left=green skin, right=neutral white for armor/axe!)
    im = Image.new("RGBA", (64, 64), (248, 248, 248, 255))
    d = ImageDraw.Draw(im)
    # Bottom-left patch (0..31, 32..63): crisp green goblin skin for sides/back/top of head!
    d.rectangle([0, 32, 31, 63], fill=(116, 178, 46, 255))
    d.rectangle([0, 32, 31, 39], fill=(96, 152, 38, 255))
    # Top-left patch (0..31, 0..31): expressive goggle goblin face!
    d.rectangle([0, 0, 31, 31], fill=(124, 188, 52, 255))
    d.rectangle([2, 8, 29, 16], fill=(154, 102, 34, 255)) # brass goggle frame
    d.rectangle([5, 9, 13, 15], fill=(64, 232, 255, 255)) # glowing goggle lens L
    d.rectangle([18, 9, 26, 15], fill=(64, 232, 255, 255)) # glowing goggle lens R
    d.rectangle([7, 10, 9, 12], fill=(242, 254, 255, 255))
    d.rectangle([20, 10, 22, 12], fill=(242, 254, 255, 255))
    d.rectangle([8, 22, 23, 27], fill=(42, 26, 28, 255))  # mischievous grin
    for tx in [10, 14, 18, 21]:
        d.rectangle([tx, 22, tx + 1, 24], fill=(248, 248, 236, 255))
    im.save(TEX_DIR / "tex_goblin.png")

    im = Image.new("RGBA", (64, 64), (236, 232, 222, 255))
    d = ImageDraw.Draw(im)
    d.rectangle([0, 0, 63, 7], fill=(214, 162, 52, 255))
    d.rectangle([0, 56, 63, 63], fill=(214, 162, 52, 255))
    d.rectangle([26, 18, 38, 46], fill=(48, 224, 255, 255))
    d.rectangle([29, 22, 35, 42], fill=(224, 252, 255, 255))
    im.save(TEX_DIR / "tex_sentinel.png")

    # 17) Pure 2D Stepped-Pixel VFX Sheets (Slash Crescent, Arcade Hit Starburst, Shockwave Ring!)
    # vfx_slash_arc.png (64x64)
    im = Image.new("RGBA", (64, 64), (0, 0, 0, 0))
    p = im.load()
    for y in range(64):
        for x in range(64):
            dx, dy = (x - 24.0) / 28.0, (y - 32.0) / 28.0
            r = math.sqrt(dx * dx + dy * dy)
            ang = math.atan2(dy, dx)
            # Sweeping crescent opening to the left, thick blade edge on right!
            if -2.05 < ang < 2.05:
                outer = 1.02 - abs(ang) * 0.08
                inner = 0.56 + abs(ang) * 0.21
                if inner <= r <= outer:
                    # Quantized stepped pixel bands (outer deep blue -> cyan -> white hot leading edge!)
                    t = (r - inner) / max(0.01, outer - inner)
                    if t > 0.72:   p[x, y] = (238, 252, 255, 255)
                    elif t > 0.28: p[x, y] = (72, 232, 255, 255)
                    else:          p[x, y] = (24, 128, 236, 235)
    # Trailing crisp square pixel energy sparks!
    for sx, sy, sz in [(14, 14, 3), (10, 26, 2), (16, 46, 3), (26, 10, 2), (24, 52, 2)]:
        for dy in range(sz):
            for dx in range(sz):
                p[sx + dx, sy + dy] = (146, 244, 255, 255)
    im.save(TEX_DIR / "vfx_slash_arc.png")

    # vfx_hit_star.png (48x48)
    im = Image.new("RGBA", (48, 48), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    cx, cy = 24, 24
    pts_outer, pts_inner = [], []
    for i in range(16):
        a = (i / 16.0) * math.tau
        rad = 22 if i % 2 == 0 else 7
        pts_outer.append((cx + math.cos(a) * rad, cy + math.sin(a) * rad))
        rad2 = 15 if i % 2 == 0 else 5
        pts_inner.append((cx + math.cos(a) * rad2, cy + math.sin(a) * rad2))
    d.polygon(pts_outer, fill=(255, 168, 36, 255))
    d.polygon(pts_inner, fill=(255, 252, 232, 255))
    im.save(TEX_DIR / "vfx_hit_star.png")

    # vfx_shockwave.png (64x64)
    im = Image.new("RGBA", (64, 64), (0, 0, 0, 0))
    p = im.load()
    for y in range(64):
        for x in range(64):
            r = math.sqrt((x - 31.5) ** 2 + (y - 31.5) ** 2)
            if 24.0 <= r <= 30.5:
                p[x, y] = (232, 252, 255, 255) if r > 27.5 else (64, 224, 255, 225)
            elif 16.0 <= r <= 19.0:
                p[x, y] = (255, 232, 92, 195)
    im.save(TEX_DIR / "vfx_shockwave.png")
    print(f"Generated crisp pixel-art textures in {TEX_DIR}")


# ==============================================================================
# 3. Sculpted Low-Poly 3D Character, Monster & Environment .glb Generators
# ==============================================================================
def gen_hero_modular_meshes() -> None:
    skin = (0.98, 0.83, 0.71, 1.0)
    skin_hi = (1.0, 0.88, 0.78, 1.0)

    # --- Slot 0: Hero Base Body (Submesh 0 = torso/upper arms hidable; Submesh 1 = head/hands/calves) ---
    b = MeshBuilder()
    b.begin_submesh()  # Submesh 0: torso/arms
    b.add_tapered_box(0, 1.04, 0, 0.42, 0.24, 0.46, 0.28, 0.46, (0.32, 0.36, 0.45), bone=BONE_TORSO)
    b.add_box(-0.33, 1.12, 0, 0.14, 0.28, 0.14, skin, bone=BONE_ARM_L)
    b.add_box( 0.33, 1.12, 0, 0.14, 0.28, 0.14, skin, bone=BONE_ARM_R)
    b.begin_submesh()  # Submesh 1: always visible (head with anime face UV, neck, forearms/hands)
    b.add_box(0, 1.32, 0.01, 0.14, 0.10, 0.14, skin, bone=BONE_TORSO)
    # 5-head sculpted head: front (+Z) maps to face quad (0..0.5, 0..0.5) of tex_hero_face.png!
    b.add_tapered_box(0, 1.54, 0.02, 0.30, 0.30, 0.36, 0.34, 0.34, (1, 1, 1, 1),
                      front_uv=(0.0, 0.0, 0.5, 0.5), side_uv=(0.55, 0.55, 0.95, 0.95), top_uv=(0.55, 0.55, 0.95, 0.95),
                      bone=BONE_HEAD)
    b.add_box(-0.35, 0.89, 0.02, 0.15, 0.24, 0.15, skin_hi, bone=BONE_FOREARM_L)
    b.add_box( 0.35, 0.89, 0.02, 0.15, 0.24, 0.15, skin_hi, bone=BONE_FOREARM_R)
    b.export_glb(MESH_DIR / "hero_body.glb")

    # --- Slot 1: Legs & Armored Boots (3 distinct styles) ---
    def make_legs(fname, pant_c, boot_c, trim_c, skirt_c=None):
        m = MeshBuilder()
        m.add_box(0, 0.72, 0, 0.44, 0.18, 0.26, pant_c, bone=BONE_PELVIS)
        for side, bl, bs in [(-0.14, BONE_LEG_L, BONE_SHIN_L), (0.14, BONE_LEG_R, BONE_SHIN_R)]:
            m.add_tapered_box(side, 0.53, 0, 0.19, 0.20, 0.21, 0.22, 0.34, pant_c, bone=bl)
            m.add_tapered_box(side, 0.24, 0.01, 0.22, 0.24, 0.20, 0.21, 0.30, boot_c, bone=bs)
            m.add_box(side, 0.07, 0.06, 0.23, 0.14, 0.34, boot_c, top_col=trim_c, bone=bs)
            m.add_box(side, 0.38, 0.07, 0.16, 0.11, 0.08, trim_c, bone=bs)  # knee guard!
        if skirt_c:
            m.add_tapered_box(0, 0.54, 0, 0.64, 0.44, 0.48, 0.32, 0.42, skirt_c, bone=BONE_PELVIS)
        m.export_glb(MESH_DIR / fname)

    make_legs("legs_knight.glb", (0.18, 0.23, 0.38), (0.64, 0.70, 0.80), (0.86, 0.90, 0.96))
    make_legs("legs_gunner.glb", (0.28, 0.22, 0.18), (0.52, 0.34, 0.18), (0.86, 0.66, 0.24))
    make_legs("legs_mage.glb",   (0.24, 0.16, 0.44), (0.84, 0.68, 0.26), (0.96, 0.82, 0.36), skirt_c=(0.34, 0.20, 0.62))

    # --- Slot 2: Torso / Armor / Coats (3 distinct styles) ---
    def make_torso(fname, main_c, trim_c, sleeve_c, coat_flare=False):
        m = MeshBuilder()
        m.add_tapered_box(0, 1.06, 0, 0.46, 0.28, 0.54, 0.34, 0.50, main_c, top_col=trim_c, bone=BONE_TORSO)
        m.add_box(0, 1.14, 0.17, 0.30, 0.26, 0.06, trim_c, bone=BONE_TORSO)  # chest emblem plate
        m.add_box(-0.34, 1.12, 0, 0.18, 0.28, 0.18, sleeve_c, bone=BONE_ARM_L)
        m.add_box( 0.34, 1.12, 0, 0.18, 0.28, 0.18, sleeve_c, bone=BONE_ARM_R)
        m.add_box(-0.35, 0.92, 0.02, 0.17, 0.20, 0.17, trim_c, bone=BONE_FOREARM_L)
        m.add_box( 0.35, 0.92, 0.02, 0.17, 0.20, 0.17, trim_c, bone=BONE_FOREARM_R)
        if coat_flare:
            m.add_tapered_box(0, 0.66, -0.05, 0.58, 0.34, 0.48, 0.28, 0.34, main_c, bone=BONE_PELVIS)
        m.export_glb(MESH_DIR / fname)

    make_torso("torso_knight.glb", (0.20, 0.26, 0.42), (0.76, 0.82, 0.92), (0.16, 0.20, 0.34), coat_flare=True)
    make_torso("torso_gunner.glb", (0.62, 0.38, 0.18), (0.88, 0.68, 0.26), (0.48, 0.30, 0.16), coat_flare=True)
    make_torso("torso_mage.glb",   (0.38, 0.22, 0.68), (0.94, 0.78, 0.30), (0.32, 0.18, 0.58), coat_flare=False)

    # --- Slot 3: Pauldrons (sculpted beveled hero silhouettes!) ---
    # Knight: Bold asymmetric silver-and-blue pauldron on left shoulder + trim on right
    m = MeshBuilder()
    m.add_tapered_box(-0.40, 1.32, 0.0, 0.32, 0.34, 0.24, 0.26, 0.22, (0.78, 0.84, 0.94), top_col=(0.94, 0.97, 1.0), bone=BONE_ARM_L, rot_z=0.25)
    m.add_box(-0.46, 1.38, 0.0, 0.14, 0.10, 0.30, (0.22, 0.62, 0.96), bone=BONE_ARM_L, rot_z=0.35)
    m.add_box( 0.38, 1.30, 0.0, 0.20, 0.14, 0.24, (0.64, 0.70, 0.80), bone=BONE_ARM_R, rot_z=-0.2)
    m.export_glb(MESH_DIR / "pauldrons_knight.glb")

    # Gunner: Dual brass geared steampunk pauldrons
    m = MeshBuilder()
    for sx, b_id, rz in [(-0.40, BONE_ARM_L, 0.22), (0.40, BONE_ARM_R, -0.22)]:
        m.add_tapered_box(sx, 1.31, 0, 0.28, 0.30, 0.22, 0.24, 0.20, (0.86, 0.64, 0.20), top_col=(0.98, 0.84, 0.38), bone=b_id, rot_z=rz)
        m.add_box(sx, 1.33, 0.15, 0.14, 0.14, 0.06, (0.24, 0.90, 1.0), bone=b_id)
    m.export_glb(MESH_DIR / "pauldrons_gunner.glb")

    # Mage: Ornate golden shoulder mantle + floating mini arcane crystal halo
    m = MeshBuilder()
    m.add_tapered_box(0, 1.30, 0, 0.74, 0.42, 0.56, 0.34, 0.14, (0.94, 0.78, 0.28), bone=BONE_TORSO)
    m.add_octahedron(-0.56, 1.56, -0.10, 0.10, 0.16, 0.10, (0.30, 0.92, 1.0), bone=BONE_TORSO)
    m.add_octahedron( 0.56, 1.56, -0.10, 0.10, 0.16, 0.10, (0.30, 0.92, 1.0), bone=BONE_TORSO)
    m.export_glb(MESH_DIR / "pauldrons_mage.glb")

    # --- Slot 4: Fluttering 2-Bone Scarf / Capes ---
    def make_cape(fname, c1, c2, w1, w2):
        m = MeshBuilder()
        m.add_box(0, 1.34, 0.02, 0.48, 0.11, 0.38, c1, bone=BONE_TORSO)  # neck collar wrap!
        m.add_tapered_box(0, 1.08, -0.20, w2, 0.07, w1, 0.08, 0.44, c1, bone=BONE_CAPE_1)
        m.add_tapered_box(0, 0.68, -0.26, w2 * 0.78, 0.06, w2, 0.07, 0.42, c2, bone=BONE_CAPE_2)
        m.export_glb(MESH_DIR / fname)

    make_cape("cape_scarf_red.glb",   (0.86, 0.14, 0.18), (0.94, 0.24, 0.22), 0.34, 0.28)
    make_cape("cape_coat_teal.glb",   (0.18, 0.56, 0.68), (0.26, 0.72, 0.82), 0.36, 0.30)
    make_cape("cape_mage_violet.glb", (0.48, 0.24, 0.80), (0.92, 0.76, 0.28), 0.52, 0.62)

    # --- Slot 5: Sculpted Anime Hair, Headband, Goggles & Wizard Hat ---
    # Knight: Iconic 60/70 DNF spiky silver-white hair + royal blue headband!
    m = MeshBuilder()
    white, silver = (0.97, 0.98, 1.0), (0.86, 0.90, 0.96)
    m.add_box(0, 1.66, 0.02, 0.40, 0.09, 0.40, (0.15, 0.45, 0.95), bone=BONE_HEAD)  # blue headband!
    m.add_tapered_box(0, 1.74, -0.02, 0.42, 0.42, 0.36, 0.36, 0.18, white, bone=BONE_HEAD)
    m.add_box(0, 1.56, -0.18, 0.38, 0.28, 0.14, silver, bone=BONE_HEAD)  # back hair volume
    # Sculpted anime hair spikes radiating boldly!
    spikes = [
        (-0.22, 1.82, -0.10, 0.18, 0.26, 0.18,  0.35,  0.2,  0.55),
        ( 0.22, 1.82, -0.10, 0.18, 0.26, 0.18,  0.35, -0.2, -0.55),
        ( 0.00, 1.88, -0.08, 0.20, 0.28, 0.20, -0.35,  0.0,  0.05),
        (-0.14, 1.76,  0.14, 0.14, 0.18, 0.14,  0.45,  0.0,  0.35),
        ( 0.14, 1.76,  0.14, 0.14, 0.18, 0.14,  0.45,  0.0, -0.35),
        ( 0.00, 1.68, -0.26, 0.22, 0.24, 0.20, -0.65,  0.0,  0.00),
    ]
    for sx, sy, sz, w, h, d, rx, ry, rz in spikes:
        m.add_tapered_box(sx, sy, sz, w, d, 0.04, 0.04, h, white, bone=BONE_HEAD, rot_x=rx, rot_y=ry, rot_z=rz)
    m.export_glb(MESH_DIR / "head_knight.glb")

    # Gunner: Golden blonde spiky ponytail + glowing cyan brass steampunk goggles!
    m = MeshBuilder()
    gold_h, gold_s = (0.98, 0.85, 0.42), (0.86, 0.68, 0.28)
    m.add_box(0, 1.72, 0.0, 0.42, 0.18, 0.42, gold_h, bone=BONE_HEAD)
    m.add_box(0, 1.56, -0.17, 0.38, 0.24, 0.12, gold_s, bone=BONE_HEAD)
    m.add_tapered_box(0, 1.66, -0.34, 0.22, 0.22, 0.10, 0.10, 0.38, gold_h, bone=BONE_HEAD, rot_x=-0.75)  # energetic ponytail!
    m.add_box(0, 1.66, 0.18, 0.40, 0.12, 0.08, (0.72, 0.48, 0.18), bone=BONE_HEAD)  # goggle strap
    m.add_box(-0.10, 1.66, 0.22, 0.13, 0.11, 0.06, (0.24, 0.92, 1.0), bone=BONE_HEAD)  # cyan lens L
    m.add_box( 0.10, 1.66, 0.22, 0.13, 0.11, 0.06, (0.24, 0.92, 1.0), bone=BONE_HEAD)  # cyan lens R
    m.export_glb(MESH_DIR / "head_gunner.glb")

    # Mage: Wide-brimmed royal purple pointed wizard hat + flowing violet hair!
    m = MeshBuilder()
    m.add_box(0, 1.50, -0.16, 0.44, 0.42, 0.16, (0.76, 0.42, 0.94), bone=BONE_HEAD)
    m.add_cylinder(0, 1.72, 0.0, 0.48, 0.42, 0.07, segs=8, color=(0.34, 0.18, 0.62), top_col=(0.44, 0.24, 0.76), bone=BONE_HEAD)
    m.add_cylinder(0, 1.82, 0.0, 0.26, 0.22, 0.10, segs=8, color=(0.95, 0.80, 0.28), bone=BONE_HEAD)  # gold hatband
    m.add_tapered_box(0, 2.02, -0.08, 0.36, 0.36, 0.06, 0.06, 0.42, (0.38, 0.20, 0.68), bone=BONE_HEAD, rot_x=-0.28)
    m.export_glb(MESH_DIR / "head_mage.glb")

    # --- Slot 6: Belt & Waist Sash ---
    m = MeshBuilder()
    m.add_box(0, 0.80, 0, 0.52, 0.11, 0.34, (0.82, 0.16, 0.20), bone=BONE_PELVIS)
    m.add_box(0, 0.80, 0.18, 0.14, 0.12, 0.06, (0.96, 0.80, 0.24), bone=BONE_PELVIS)
    m.add_tapered_box(-0.22, 0.58, 0.12, 0.12, 0.05, 0.15, 0.05, 0.36, (0.86, 0.18, 0.22), bone=BONE_PELVIS, rot_z=0.18)
    m.export_glb(MESH_DIR / "belt_sash.glb")

    # --- Slot 7: 3 Heroic Sculpted Weapons (mounted to BONE_WEAPON_R at (0.35, 0.78, 0.10)) ---
    wx, wy, wz = 0.35, 0.78, 0.10
    # 1) Glowing Cyan Rune Greatsword!
    m = MeshBuilder()
    m.add_box(wx, wy, wz - 0.14, 0.07, 0.07, 0.34, (0.32, 0.22, 0.16), bone=BONE_WEAPON_R)  # grip
    m.add_box(wx, wy, wz - 0.33, 0.12, 0.12, 0.10, (0.94, 0.74, 0.22), bone=BONE_WEAPON_R)  # pommel
    m.add_box(wx, wy, wz + 0.06, 0.44, 0.12, 0.12, (0.94, 0.74, 0.22), top_col=(1.0, 0.88, 0.42), bone=BONE_WEAPON_R)  # wide crossguard!
    m.add_tapered_box(wx, wy, wz + 0.72, 0.22, 0.09, 0.16, 0.07, 1.24, (0.18, 0.74, 0.98), bone=BONE_WEAPON_R, rot_x=math.pi*0.5)  # outer blade
    m.add_tapered_box(wx, wy, wz + 0.68, 0.10, 0.11, 0.06, 0.08, 1.05, (0.82, 0.98, 1.00), bone=BONE_WEAPON_R, rot_x=math.pi*0.5)  # blazing cyan rune core!
    m.add_tapered_box(wx, wy, wz + 1.46, 0.16, 0.07, 0.02, 0.02, 0.26, (0.52, 0.94, 1.00), bone=BONE_WEAPON_R, rot_x=math.pi*0.5)  # sword tip!
    m.export_glb(MESH_DIR / "wep_greatsword.glb")

    # 2) Heavy Brass Steampunk Hand Cannon!
    m = MeshBuilder()
    m.add_box(wx, wy, wz + 0.32, 0.26, 0.28, 0.72, (0.82, 0.58, 0.18), top_col=(0.96, 0.78, 0.34), bone=BONE_WEAPON_R)
    m.add_box(wx, wy + 0.02, wz + 0.82, 0.20, 0.20, 0.36, (0.28, 0.32, 0.40), bone=BONE_WEAPON_R)  # multi-barrel muzzle
    m.add_box(wx, wy + 0.04, wz + 0.42, 0.30, 0.10, 0.34, (0.24, 0.92, 1.0), bone=BONE_WEAPON_R)   # glowing mana coil
    m.add_box(wx, wy - 0.16, wz + 0.24, 0.16, 0.20, 0.24, (0.56, 0.36, 0.14), bone=BONE_WEAPON_R)  # drum mag
    m.export_glb(MESH_DIR / "wep_cannon.glb")

    # 3) Ornate Arcane Crystal Battle Staff!
    m = MeshBuilder()
    m.add_box(wx, wy, wz + 0.35, 0.09, 0.09, 1.55, (0.76, 0.58, 0.22), bone=BONE_WEAPON_R)
    m.add_box(wx, wy, wz + 1.18, 0.38, 0.38, 0.10, (0.96, 0.80, 0.28), bone=BONE_WEAPON_R)  # golden ring frame
    m.add_octahedron(wx, wy, wz + 1.24, 0.16, 0.18, 0.24, (0.26, 0.92, 1.0), bone=BONE_WEAPON_R)  # glowing crystal core!
    m.export_glb(MESH_DIR / "wep_staff.glb")

    # --- Slot 8: Hovering Brass Propeller Gun-Drone ---
    m = MeshBuilder()
    m.add_tapered_box(0, 0, 0, 0.38, 0.42, 0.34, 0.38, 0.28, (0.84, 0.62, 0.20), top_col=(0.98, 0.82, 0.38))
    m.add_box(0, 0.02, 0.22, 0.16, 0.14, 0.08, (0.24, 0.94, 1.0))  # glowing cyan eye lens
    m.add_box(0.24, -0.02, 0.12, 0.10, 0.10, 0.32, (0.34, 0.38, 0.46))  # side gun barrel
    m.add_box(0, 0.19, 0, 0.07, 0.10, 0.07, (0.48, 0.52, 0.60))
    m.add_box(0, 0.24, 0, 0.54, 0.04, 0.09, (0.88, 0.92, 0.96))  # top propeller!
    m.export_glb(MESH_DIR / "prop_gun_drone.glb")


def gen_monster_meshes() -> None:
    # 1) Steampunk Goggle Goblin with Spiked Gear-Axe (body uses UV 0.6..0.9 neutral white so leather/brass/steel stay crisp!)
    m = MeshBuilder()
    green = (0.48, 0.78, 0.20)
    leather = (0.56, 0.34, 0.18)
    brass = (0.86, 0.64, 0.20)
    neu_uv = (0.55, 0.55, 0.95, 0.95)
    # Legs & boots
    for sx in (-0.13, 0.13):
        m.add_box(sx, 0.24, 0, 0.16, 0.32, 0.18, green, front_uv=neu_uv, side_uv=neu_uv, top_uv=neu_uv)
        m.add_box(sx, 0.07, 0.04, 0.18, 0.14, 0.26, leather, front_uv=neu_uv, side_uv=neu_uv, top_uv=neu_uv)
    # Hunched armored torso + brass back-gear!
    m.add_tapered_box(0, 0.62, 0.04, 0.42, 0.28, 0.48, 0.34, 0.48, leather, front_uv=neu_uv, side_uv=neu_uv, top_uv=neu_uv, rot_x=0.18)
    m.add_box(0, 0.66, -0.18, 0.30, 0.30, 0.08, brass, front_uv=neu_uv, side_uv=neu_uv, top_uv=neu_uv)
    # Big goblin head with goggle face UV + green skin sides/top + pointy ears!
    gob_skin_uv = (0.04, 0.54, 0.46, 0.96)
    m.add_tapered_box(0, 1.04, 0.10, 0.38, 0.36, 0.42, 0.38, 0.36, (1, 1, 1, 1),
                      front_uv=(0.0, 0.0, 0.5, 0.5), side_uv=gob_skin_uv, top_uv=gob_skin_uv)
    m.add_tapered_box(-0.32, 1.04, 0.08, 0.10, 0.12, 0.03, 0.04, 0.28, green, front_uv=neu_uv, side_uv=neu_uv, top_uv=neu_uv, rot_z=1.15)
    m.add_tapered_box( 0.32, 1.04, 0.08, 0.10, 0.12, 0.03, 0.04, 0.28, green, front_uv=neu_uv, side_uv=neu_uv, top_uv=neu_uv, rot_z=-1.15)
    # Arms + Gear-Axe weapon!
    m.add_box(-0.30, 0.64, 0.12, 0.15, 0.36, 0.15, green, front_uv=neu_uv, side_uv=neu_uv, top_uv=neu_uv, rot_x=0.45)
    m.add_box( 0.32, 0.68, 0.18, 0.15, 0.36, 0.15, green, front_uv=neu_uv, side_uv=neu_uv, top_uv=neu_uv, rot_x=-0.55)
    m.add_box( 0.36, 0.88, 0.38, 0.08, 0.72, 0.08, (0.42, 0.28, 0.16), front_uv=neu_uv, side_uv=neu_uv, top_uv=neu_uv, rot_x=0.35)
    m.add_box( 0.36, 1.18, 0.50, 0.10, 0.34, 0.34, (0.78, 0.82, 0.88), front_uv=neu_uv, side_uv=neu_uv, top_uv=neu_uv)
    m.export_glb(MESH_DIR / "monster_goblin.glb")

    # 2) Floating White-and-Gold Arcane Clockwork Sentinel (inspired by style-ref-01!)
    m = MeshBuilder()
    ivory = (0.94, 0.92, 0.86)
    gold = (0.88, 0.66, 0.22)
    cyan = (0.24, 0.92, 1.0)
    # Tapered floating crystal lower spire
    m.add_octahedron(0, 0.42, 0, 0.22, 0.34, 0.22, cyan)
    # Glowing cyan floating energy ring
    for i in range(8):
        a = (i / 8.0) * math.tau
        m.add_box(math.cos(a) * 0.56, 0.66, math.sin(a) * 0.56, 0.22, 0.07, 0.10, cyan, rot_y=-a)
    # Ornate white-and-gold armored chest + cyan diamond core
    m.add_tapered_box(0, 1.24, 0, 0.36, 0.30, 0.66, 0.44, 0.72, ivory, top_col=gold)
    m.add_octahedron(0, 1.22, 0.24, 0.16, 0.24, 0.12, cyan)
    # Armored visor helmet
    m.add_tapered_box(0, 1.76, 0.02, 0.32, 0.32, 0.24, 0.28, 0.34, ivory, top_col=gold)
    m.add_box(0, 1.74, 0.18, 0.20, 0.10, 0.05, cyan)
    # Golden clockwork halo ring behind shoulders!
    for i in range(10):
        a = (i / 10.0) * math.tau
        m.add_box(math.cos(a) * 0.62, 1.62 + math.sin(a) * 0.62, -0.24, 0.14, 0.18, 0.08, gold, rot_z=a)
    # Detached floating armored pauldrons & clawed gauntlets!
    for sx in (-0.72, 0.72):
        m.add_tapered_box(sx * 0.86, 1.48, 0, 0.34, 0.36, 0.28, 0.30, 0.24, ivory, top_col=gold, rot_z=-sx * 0.3)
        m.add_box(sx * 1.05, 1.02, 0.16, 0.30, 0.38, 0.34, ivory, top_col=gold)
        m.add_box(sx * 1.05, 0.78, 0.22, 0.22, 0.16, 0.20, (0.42, 0.46, 0.56))
    m.export_glb(MESH_DIR / "monster_sentinel.glb")


def gen_environment_meshes() -> None:
    # 1) Ground Plane (1x1 unit scaled by prop.scale, UVs tiled by prop.uvScale)
    m = MeshBuilder()
    m.add_quad((-0.5, 0, -0.5), (-0.5, 0, 0.5), (0.5, 0, 0.5), (0.5, 0, -0.5), (0, 1, 0), (0, 0, 1, 1))
    m.export_glb(MESH_DIR / "terrain_plane.glb")

    # 2) Terraced Cliff Block (unit 1x1x1 centered at Y=0.5 with overhanging grass lip!)
    m = MeshBuilder()
    m.add_box(0, 0.5, 0, 1.0, 1.0, 1.0)
    m.export_glb(MESH_DIR / "terrain_cliff_block.glb")

    # 3) Sculpted 8-Step Stone Stairs with Flanking Balustrades (width 3.6m, depth 2.8m, height 1.8m)
    m = MeshBuilder()
    steps = 8
    w, d, h = 3.6, 2.8, 1.8
    for i in range(steps):
        sh = ((i + 1) / steps) * h
        sz = d / steps
        cz = -d * 0.5 + (i + 0.5) * sz
        m.add_box(0, sh * 0.5, cz, w, sh, sz + 0.02, (0.96, 0.95, 0.91), top_col=(1.0, 1.0, 0.98))
    # Flanking stepped stone walls + blue rune caps
    for sx in (-w * 0.5 - 0.22, w * 0.5 + 0.22):
        for i in range(4):
            bh = ((i + 1) / 4.0) * h + 0.48
            bz = -d * 0.5 + (i + 0.5) * (d / 4.0)
            m.add_box(sx, bh * 0.5, bz, 0.44, bh, d / 4.0 + 0.02, (0.88, 0.86, 0.80), top_col=(0.98, 0.97, 0.92))
    m.export_glb(MESH_DIR / "prop_stone_stairs.glb")

    # 4) Arched Geared Wood-and-Stone Bridge (length 4.4m along X, width 2.6m along Z, peak +0.42m!)
    m = MeshBuilder()
    segs = 7
    bx_len, bz_w = 4.4, 2.6
    for i in range(segs):
        t = (i + 0.5) / segs
        u = (t - 0.5) * 2.0
        arch_y = 0.08 + (1.0 - u * u) * 0.34
        cx = -bx_len * 0.5 + t * bx_len
        sw = bx_len / segs + 0.03
        m.add_box(cx, arch_y, 0, sw, 0.22, bz_w, (0.96, 0.88, 0.78))
        # Side stone-iron bridge railings + golden finials
        for rz in (-bz_w * 0.5 + 0.12, bz_w * 0.5 - 0.12):
            m.add_box(cx, arch_y + 0.42, rz, sw, 0.10, 0.14, (0.48, 0.52, 0.62))
            if i % 2 == 0:
                m.add_box(cx, arch_y + 0.32, rz, 0.20, 0.56, 0.20, (0.84, 0.82, 0.76))
                m.add_box(cx, arch_y + 0.66, rz, 0.24, 0.14, 0.24, (0.94, 0.76, 0.26))
    # Stone arch support ribs underneath
    m.add_box(-1.85, -0.35, 0, 0.75, 0.85, bz_w + 0.1, (0.78, 0.76, 0.72))
    m.add_box( 1.85, -0.35, 0, 0.75, 0.85, bz_w + 0.1, (0.78, 0.76, 0.72))
    m.export_glb(MESH_DIR / "prop_geared_bridge.glb")

    # 5) Monumental Ancient White-Stone Ruin Portal Arch with Golden Emblem & Blue Banner!
    m = MeshBuilder()
    # Two grand stepped pedestals & fluted columns
    for sx in (-2.0, 2.0):
        m.add_box(sx, 0.30, 0, 1.35, 0.60, 1.35, (0.90, 0.88, 0.82))
        m.add_cylinder(sx, 2.25, 0, 0.48, 0.44, 3.40, segs=8, color=(0.96, 0.95, 0.92))
        m.add_box(sx, 4.10, 0, 1.25, 0.38, 1.25, (1.0, 0.98, 0.94))
    # Grand lintel & broken ruin parapet crown
    m.add_box(0, 4.55, 0, 5.6, 0.62, 1.30, (0.96, 0.95, 0.92))
    m.add_box(-1.9, 5.15, 0, 1.4, 0.65, 1.15, (0.94, 0.93, 0.88))
    m.add_box( 1.5, 5.02, 0, 1.8, 0.42, 1.15, (0.92, 0.91, 0.86))
    # Golden arcane ring emblem inside arch + royal blue heraldic banner!
    for i in range(12):
        a = (i / 12.0) * math.tau
        m.add_box(math.cos(a) * 1.15, 2.85 + math.sin(a) * 1.15, 0.0, 0.22, 0.22, 0.16, (0.92, 0.72, 0.22), rot_z=a)
    m.add_box(2.0, 2.65, -0.70, 0.72, 2.20, 0.08, (0.16, 0.42, 0.84))  # hanging blue banner!
    m.add_box(2.0, 2.75, -0.74, 0.14, 1.10, 0.05, (0.96, 0.82, 0.28))  # gold cross emblem
    m.add_box(2.0, 2.95, -0.74, 0.44, 0.14, 0.05, (0.96, 0.82, 0.28))
    m.export_glb(MESH_DIR / "prop_ruin_portal.glb")

    # 6) True 12-Tooth Spoked 3D Brass Clockwork Gear Wheel!
    m = MeshBuilder()
    rim_r = 1.65
    segs = 12
    for i in range(segs):
        a = (i / segs) * math.tau
        # Rim segment
        m.add_box(math.cos(a) * rim_r, math.sin(a) * rim_r, 0, 0.92, 0.34, 0.28, (0.94, 0.72, 0.24), rot_z=a + math.pi*0.5)
        # Outer gear tooth
        m.add_tapered_box(math.cos(a) * (rim_r + 0.30), math.sin(a) * (rim_r + 0.30), 0, 0.36, 0.26, 0.24, 0.22, 0.36, (0.86, 0.62, 0.18), rot_z=a - math.pi*0.5)
    # 4 heavy brass spokes + glowing cyan hub!
    for i in range(4):
        a = (i / 4.0) * math.tau
        m.add_box(math.cos(a) * 0.82, math.sin(a) * 0.82, 0, 1.55, 0.22, 0.20, (0.84, 0.60, 0.18), rot_z=a)
    m.add_cylinder(0, 0, 0, 0.48, 0.48, 0.36, segs=8, color=(0.94, 0.76, 0.28))
    m.export_glb(MESH_DIR / "prop_brass_gear.glb")

    # 7) Half-Timbered Medieval Shop (split into Wall, Roof, Awning meshes for crisp dedicated pixel textures!)
    m = MeshBuilder()
    m.add_box(0, 1.75, 0, 4.4, 3.5, 3.6, (1, 1, 1, 1))
    m.add_box(-1.5, 4.85, 0.8, 0.75, 1.8, 0.75, (0.76, 0.72, 0.68))
    m.add_box(-1.7, 0.95, -2.85, 0.16, 1.9, 0.16, (0.48, 0.32, 0.18))
    m.add_box( 1.7, 0.95, -2.85, 0.16, 1.9, 0.16, (0.48, 0.32, 0.18))
    m.add_box(0.0, 0.50, -2.25, 3.2, 1.0, 0.75, (0.68, 0.46, 0.26))
    m.export_glb(MESH_DIR / "prop_shop_medieval.glb")

    m = MeshBuilder()
    m.add_tapered_box(0, 4.35, 0, 5.2, 4.3, 0.35, 4.3, 1.95, (1, 1, 1, 1))
    m.export_glb(MESH_DIR / "prop_shop_roof.glb")

    m = MeshBuilder()
    m.add_box(0.0, 1.92, -2.35, 3.8, 0.16, 1.35, (1, 1, 1, 1), rot_x=0.28)
    m.export_glb(MESH_DIR / "prop_shop_awning.glb")

    # 8) Magitech Blacksmith Forge Workshop + Dedicated Blazing Emissive Hearth Fire!
    m = MeshBuilder()
    m.add_box(0, 1.55, 0, 4.6, 3.1, 3.8, (0.88, 0.92, 0.98))
    m.add_box(0, 3.45, 0, 5.2, 0.70, 4.3, (0.30, 0.36, 0.46), rot_x=-0.16)
    m.add_cylinder(1.5, 4.5, 0.6, 0.42, 0.38, 2.2, segs=8, color=(0.36, 0.40, 0.48))
    m.add_cylinder(-1.4, 3.3, -1.6, 0.22, 0.22, 1.6, segs=8, color=(0.90, 0.66, 0.22))
    m.add_box(0.0, 3.9, -1.6, 3.0, 0.34, 0.34, (0.90, 0.66, 0.22))
    m.add_box(-1.35, 1.05, -1.92, 1.68, 1.48, 0.24, (0.20, 0.22, 0.28))
    m.add_box(-1.6, 0.35, -2.85, 0.55, 0.70, 0.45, (0.50, 0.32, 0.18))
    m.add_tapered_box(-1.6, 0.84, -2.85, 0.55, 0.38, 0.92, 0.44, 0.34, (0.38, 0.42, 0.52))
    m.export_glb(MESH_DIR / "prop_blacksmith_forge.glb")

    m = MeshBuilder()
    m.add_box(-1.35, 0.96, -2.01, 1.24, 1.08, 0.16, (1.0, 0.44, 0.08))
    m.add_box(-1.35, 0.82, -2.06, 0.78, 0.64, 0.12, (1.0, 0.92, 0.38))
    m.export_glb(MESH_DIR / "prop_forge_fire.glb")

    # 9) Lush Stylized Pixel-Art Tree (Bark UV u=0..0.48, Foliage UV u=0.52..1.0!)
    m = MeshBuilder()
    bark_uv = (0.02, 0.0, 0.48, 1.0)
    leaf_uv = (0.52, 0.0, 0.98, 1.0)
    m.add_tapered_box(0, 1.15, 0, 0.78, 0.78, 0.48, 0.48, 2.3, (1, 1, 1, 1), front_uv=bark_uv, side_uv=bark_uv, top_uv=bark_uv)
    m.add_tapered_box(-0.45, 1.9, 0, 0.24, 0.24, 0.16, 0.16, 0.85, (1, 1, 1, 1), front_uv=bark_uv, side_uv=bark_uv, top_uv=bark_uv, rot_z=0.65)
    m.add_tapered_box( 0.42, 2.0, 0.1, 0.22, 0.22, 0.14, 0.14, 0.75, (1, 1, 1, 1), front_uv=bark_uv, side_uv=bark_uv, top_uv=bark_uv, rot_z=-0.55)
    domes = [
        ( 0.00, 3.05,  0.00, 2.45, 1.55, 2.25, (0.88, 1.0, 0.86)),
        (-1.05, 2.65, -0.25, 1.75, 1.30, 1.65, (0.76, 0.92, 0.78)),
        ( 1.05, 2.75,  0.15, 1.80, 1.35, 1.70, (0.96, 1.0, 0.88)),
        ( 0.15, 3.72, -0.15, 1.75, 1.15, 1.65, (1.00, 1.0, 0.92)),
        (-0.35, 2.85,  0.75, 1.50, 1.15, 1.50, (0.82, 0.96, 0.82)),
    ]
    for dx, dy, dz, sx, sy, sz, col in domes:
        m.add_tapered_box(dx, dy, dz, sx, sz, sx * 0.65, sz * 0.65, sy, col, front_uv=leaf_uv, side_uv=leaf_uv, top_uv=leaf_uv)
    m.export_glb(MESH_DIR / "prop_tree_stylized.glb")

    # 10) Foreground Weathered White-Stone Ruin Occlusion Pillar (for Z-Buffer + Bayer X-Ray!)
    m = MeshBuilder()
    m.add_box(0, 0.24, 0, 1.18, 0.48, 1.18, (0.86, 0.84, 0.78))
    m.add_cylinder(0, 1.75, 0, 0.44, 0.42, 2.65, segs=8, color=(0.96, 0.95, 0.91))
    m.add_box(0, 3.15, 0, 1.12, 0.32, 1.12, (0.98, 0.97, 0.93))
    m.export_glb(MESH_DIR / "prop_occlusion_pillar.glb")

    # 11) Glowing Faceted Mana Crystal Cluster
    m = MeshBuilder()
    m.add_octahedron( 0.00, 0.75,  0.00, 0.34, 0.85, 0.34, (0.28, 0.92, 1.0))
    m.add_octahedron( 0.38, 0.45, -0.18, 0.22, 0.55, 0.22, (0.52, 0.96, 1.0))
    m.add_octahedron(-0.34, 0.38,  0.22, 0.20, 0.48, 0.20, (0.20, 0.82, 0.98))
    m.export_glb(MESH_DIR / "prop_crystal_cluster.glb")

    # 12) Ornate Mana Street Lamp Post
    m = MeshBuilder()
    m.add_box(0, 0.18, 0, 0.44, 0.36, 0.44, (0.34, 0.38, 0.46))
    m.add_cylinder(0, 1.25, 0, 0.10, 0.08, 1.95, segs=6, color=(0.28, 0.32, 0.40))
    m.add_box(0, 2.25, 0, 0.38, 0.10, 0.38, (0.88, 0.68, 0.24))
    m.add_octahedron(0, 2.52, 0, 0.20, 0.28, 0.20, (0.34, 0.94, 1.0))
    m.add_box(0, 2.82, 0, 0.36, 0.12, 0.36, (0.34, 0.38, 0.46))
    m.export_glb(MESH_DIR / "prop_mana_lamp.glb")

    # 13) Cascading Waterfall Strip
    m = MeshBuilder()
    m.add_quad((-0.5, 0.0, 0.0), (-0.5, 1.0, 0.0), (0.5, 1.0, 0.0), (0.5, 0.0, 0.0), (0, 0, -1), (0, 0, 1, 1), (0.9, 0.98, 1.0))
    m.export_glb(MESH_DIR / "prop_waterfall.glb")

    print(f"Generated sculpted 3D .glb meshes in {MESH_DIR}")


if __name__ == "__main__":
    gen_textures()
    gen_hero_modular_meshes()
    gen_monster_meshes()
    gen_environment_meshes()
    print("All PixelArad procedural Demo assets generated successfully!")

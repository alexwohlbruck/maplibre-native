#!/usr/bin/env python3
"""Writes the `mesh-3d` render tests' 3D Tiles fixture: a small city block over uptown Charlotte.

A root tile of plain glTF (a 400 m square and four coarse blocks, JPEG texture) refines into four quadrants, each a
Draco-compressed glTF (`gltf-transform draco`, run through npx) of finer towers; the north-east quadrant comes through an
external tileset, as Google's do. Heights are above the ellipsoid, the ground at 198 m as Charlotte's is, so the
layer's ground alignment has something to remove.

    python3 scripts/parchment/make-tiles3d-fixture.py
"""
import io
import json
import math
import os
import struct
import subprocess
import tempfile

from PIL import Image, ImageDraw

ROOT = os.path.join(os.path.dirname(__file__), "..", "..", "metrics", "integration", "tiles", "3dtiles", "charlotte")
LAT, LNG = 35.2271, -80.8431
GROUND = 198.0
A, F = 6378137.0, 1 / 298.257223563
E2 = F * (2 - F)


def ecef(lat, lng, h):
    p, l = math.radians(lat), math.radians(lng)
    n = A / math.sqrt(1 - E2 * math.sin(p) ** 2)
    return [(n + h) * math.cos(p) * math.cos(l), (n + h) * math.cos(p) * math.sin(l), (n * (1 - E2) + h) * math.sin(p)]


def enu_transform():
    p, l = math.radians(LAT), math.radians(LNG)
    east = [-math.sin(l), math.cos(l), 0]
    north = [-math.sin(p) * math.cos(l), -math.sin(p) * math.sin(l), math.cos(p)]
    up = [math.cos(p) * math.cos(l), math.cos(p) * math.sin(l), math.sin(p)]
    o = ecef(LAT, LNG, 0)
    return east + [0] + north + [0] + up + [0] + o + [1]


def texture(colour, label):
    img = Image.new("RGB", (256, 256), colour)
    d = ImageDraw.Draw(img)
    for i in range(0, 256, 32):
        d.line([(i, 0), (i, 255)], fill=(40, 40, 40), width=2)
        d.line([(0, i), (255, i)], fill=(40, 40, 40), width=2)
    d.text((12, 12), label, fill=(255, 255, 255))
    out = io.BytesIO()
    img.save(out, "JPEG", quality=85)
    return out.getvalue()


def add_quad(pos, uv, idx, a, b, c, d):
    base = len(pos)
    pos += [a, b, c, d]
    uv += [[0, 0], [1, 0], [1, 1], [0, 1]]
    idx += [base, base + 1, base + 2, base, base + 2, base + 3]


def add_box(pos, uv, idx, x0, y0, x1, y1, h):
    # glTF y-up: (east, up, -north); fronts anticlockwise seen from outside
    g, t = GROUND, GROUND + h
    v = lambda e, n, z: [e, z, -n]
    add_quad(pos, uv, idx, v(x0, y0, t), v(x1, y0, t), v(x1, y1, t), v(x0, y1, t))
    add_quad(pos, uv, idx, v(x0, y0, g), v(x1, y0, g), v(x1, y0, t), v(x0, y0, t))
    add_quad(pos, uv, idx, v(x1, y0, g), v(x1, y1, g), v(x1, y1, t), v(x1, y0, t))
    add_quad(pos, uv, idx, v(x1, y1, g), v(x0, y1, g), v(x0, y1, t), v(x1, y1, t))
    add_quad(pos, uv, idx, v(x0, y1, g), v(x0, y0, g), v(x0, y0, t), v(x0, y1, t))


def ground(pos, uv, idx, x0, y0, x1, y1):
    v = lambda e, n: [e, GROUND, -n]
    add_quad(pos, uv, idx, v(x0, y0), v(x1, y0), v(x1, y1), v(x0, y1))


def glb(pos, uv, idx, image, copyright):
    def pad(b, fill=b"\0"):
        return b + fill * ((4 - len(b) % 4) % 4)

    p = b"".join(struct.pack("<3f", *x) for x in pos)
    t = b"".join(struct.pack("<2f", *x) for x in uv)
    i = b"".join(struct.pack("<I", x) for x in idx)
    views, chunks, offset = [], [], 0
    for blob in (p, t, i, image):
        views.append({"buffer": 0, "byteOffset": offset, "byteLength": len(blob)})
        chunks.append(pad(blob))
        offset += len(pad(blob))
    lo = [min(x[k] for x in pos) for k in range(3)]
    hi = [max(x[k] for x in pos) for k in range(3)]
    gltf = {
        "asset": {"version": "2.0", "copyright": copyright},
        "scene": 0,
        "scenes": [{"nodes": [0]}],
        "nodes": [{"mesh": 0}],
        "meshes": [{"primitives": [{"attributes": {"POSITION": 0, "TEXCOORD_0": 1}, "indices": 2, "material": 0}]}],
        "materials": [{"pbrMetallicRoughness": {"baseColorTexture": {"index": 0}}, "extensions": {"KHR_materials_unlit": {}}}],
        "extensionsUsed": ["KHR_materials_unlit"],
        "textures": [{"source": 0}],
        "images": [{"bufferView": 3, "mimeType": "image/jpeg"}],
        "accessors": [
            {"bufferView": 0, "componentType": 5126, "count": len(pos), "type": "VEC3", "min": lo, "max": hi},
            {"bufferView": 1, "componentType": 5126, "count": len(uv), "type": "VEC2"},
            {"bufferView": 2, "componentType": 5125, "count": len(idx), "type": "SCALAR"},
        ],
        "bufferViews": views,
        "buffers": [{"byteLength": offset}],
    }
    js = pad(json.dumps(gltf, separators=(",", ":")).encode(), b" ")
    bin_ = b"".join(chunks)
    return (struct.pack("<3I", 0x46546C67, 2, 12 + 8 + len(js) + 8 + len(bin_)) + struct.pack("<2I", len(js), 0x4E4F534A) + js
            + struct.pack("<2I", len(bin_), 0x004E4942) + bin_)


def draco(data):
    with tempfile.TemporaryDirectory() as d:
        src, dst = os.path.join(d, "in.glb"), os.path.join(d, "out.glb")
        open(src, "wb").write(data)
        subprocess.run(["npx", "-y", "@gltf-transform/cli@4.1.1", "draco", src, dst], check=True, capture_output=True)
        return open(dst, "rb").read()


def box(cx, cy, hx, hy, hz):
    return {"box": [cx, cy, GROUND + hz, hx, 0, 0, 0, hy, 0, 0, 0, hz]}


def main():
    os.makedirs(ROOT, exist_ok=True)
    pos, uv, idx = [], [], []
    ground(pos, uv, idx, -200, -200, 200, 200)
    for e, n in [(-100, -100), (100, -100), (100, 100), (-100, 100)]:
        add_box(pos, uv, idx, e - 60, n - 60, e + 60, n + 60, 40)
    open(os.path.join(ROOT, "root.glb"), "wb").write(glb(pos, uv, idx, texture((120, 130, 110), "root"), "Fixture Survey"))

    quadrants = [(-100, -100, (170, 80, 60)), (100, -100, (60, 120, 170)), (100, 100, (80, 160, 90)), (-100, 100, (190, 170, 70))]
    children = []
    for k, (e, n, colour) in enumerate(quadrants):
        pos, uv, idx = [], [], []
        ground(pos, uv, idx, e - 100, n - 100, e + 100, n + 100)
        for i, (de, dn, h) in enumerate([(-50, -50, 60), (50, -50, 120), (50, 50, 30), (-50, 50, 90)]):
            add_box(pos, uv, idx, e + de - 30, n + dn - 30, e + de + 30, n + dn + 30, h)
        credit = "Fixture Survey; Quadrant %d Imagery" % k
        open(os.path.join(ROOT, "q%d.glb" % k), "wb").write(draco(glb(pos, uv, idx, texture(colour, "q%d" % k), credit)))
        tile = {"boundingVolume": box(e, n, 100, 100, 60), "geometricError": 0, "content": {"uri": "q%d.glb" % k}}
        if k == 2:
            external = {"asset": {"version": "1.1"}, "geometricError": 0, "root": dict(tile, refine="REPLACE")}
            json.dump(external, open(os.path.join(ROOT, "q2.json"), "w"), indent=1)
            tile = {"boundingVolume": box(e, n, 100, 100, 60), "geometricError": 4, "content": {"uri": "q2.json"}}
        children.append(tile)

    tileset = {
        "asset": {"version": "1.1"},
        "geometricError": 400,
        "root": {
            "transform": enu_transform(),
            "boundingVolume": box(0, 0, 200, 200, 60),
            "geometricError": 40,
            "refine": "REPLACE",
            "content": {"uri": "root.glb"},
            "children": children,
        },
    }
    json.dump(tileset, open(os.path.join(ROOT, "tileset.json"), "w"), indent=1)
    print("wrote", os.path.normpath(ROOT))


if __name__ == "__main__":
    main()

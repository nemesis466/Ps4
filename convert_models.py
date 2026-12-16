#!/usr/bin/env python3
"""Превращает модели из папки assets (.glb и .obj) в файл models.inc для C++.

Запуск: python3 convert_models.py assets models.inc [preview.png]
Каждая модель = набор частей (по материалам). У части: вершины (позиция, нормаль, UV)
без индексов, и либо текстура (PNG), либо один цвет.
"""
import base64
import io
import json
import math
import os
import struct
import sys

import numpy as np
from PIL import Image

MAX_TEX = 512          # большие текстуры уменьшаем, чтобы не раздувать пакет


# ---------------------------------------------------------------- матрицы

def mat_identity():
    return np.eye(4, dtype=np.float64)


def mat_from_trs(t, r, s):
    x, y, z, w = r
    R = np.array([
        [1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
        [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
        [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)],
    ])
    M = np.eye(4)
    M[:3, :3] = R * np.array(s)[None, :]
    M[:3, 3] = t
    return M


def node_matrix(node):
    if "matrix" in node:
        return np.array(node["matrix"], dtype=np.float64).reshape(4, 4).T
    return mat_from_trs(node.get("translation", [0, 0, 0]),
                        node.get("rotation", [0, 0, 0, 1]),
                        node.get("scale", [1, 1, 1]))


# ---------------------------------------------------------------- glTF

COMP = {5120: ("b", 1), 5121: ("B", 1), 5122: ("h", 2), 5123: ("H", 2), 5125: ("I", 4), 5126: ("f", 4)}
NCOMP = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}


def read_accessor(js, binc, idx):
    acc = js["accessors"][idx]
    bv = js["bufferViews"][acc["bufferView"]]
    fmt, size = COMP[acc["componentType"]]
    n = NCOMP[acc["type"]]
    count = acc["count"]
    base = bv.get("byteOffset", 0) + acc.get("byteOffset", 0)
    stride = bv.get("byteStride", size * n)
    out = np.zeros((count, n), dtype=np.float64)
    for i in range(count):
        out[i] = struct.unpack_from("<" + fmt * n, binc, base + i * stride)
    if acc.get("normalized"):
        scale = {5121: 255.0, 5123: 65535.0, 5120: 127.0, 5122: 32767.0}[acc["componentType"]]
        out /= scale
    return out


def png_bytes(img):
    img = img.convert("RGBA")
    w, h = img.size
    if max(w, h) > MAX_TEX:
        k = MAX_TEX / float(max(w, h))
        img = img.resize((max(1, int(w * k)), max(1, int(h * k))), Image.LANCZOS)
    buf = io.BytesIO()
    img.save(buf, "PNG", optimize=True)
    return buf.getvalue()


def load_glb(path):
    b = open(path, "rb").read()
    off = 12
    js = binc = None
    while off < len(b):
        clen, ctype = struct.unpack_from("<II", b, off)
        data = b[off + 8: off + 8 + clen]
        if ctype == 0x4E4F534A:
            js = json.loads(data)
        elif ctype == 0x004E4942:
            binc = data
        off += 8 + clen
    return js, binc


def image_data(js, binc, img_index):
    im = js["images"][img_index]
    if "bufferView" in im:
        bv = js["bufferViews"][im["bufferView"]]
        raw = binc[bv.get("byteOffset", 0): bv.get("byteOffset", 0) + bv["byteLength"]]
    else:
        uri = im["uri"]
        raw = base64.b64decode(uri.split(",", 1)[1])
    return Image.open(io.BytesIO(raw))


def parse_glb(path):
    js, binc = load_glb(path)
    parts = []
    nodes = js.get("nodes", [])
    scene = js["scenes"][js.get("scene", 0)]

    def visit(ni, parent):
        node = nodes[ni]
        local = node_matrix(node)
        world = parent @ local
        if "mesh" in node:
            M = world   # этот экспортёр хранит масштаб в узле меша, поэтому матрицу узла применяем всегда
            for prim in js["meshes"][node["mesh"]]["primitives"]:
                if prim.get("mode", 4) != 4:
                    continue
                pos = read_accessor(js, binc, prim["attributes"]["POSITION"])
                n = len(pos)
                if "indices" in prim:
                    idx = read_accessor(js, binc, prim["indices"])[:, 0].astype(np.int64)
                else:
                    idx = np.arange(n)
                nrm = read_accessor(js, binc, prim["attributes"]["NORMAL"]) if "NORMAL" in prim["attributes"] else None
                uv = read_accessor(js, binc, prim["attributes"]["TEXCOORD_0"]) if "TEXCOORD_0" in prim["attributes"] else np.zeros((n, 2))
                p4 = np.hstack([pos, np.ones((n, 1))]) @ M.T
                pos = p4[:, :3]
                if nrm is not None:
                    nrm = nrm @ np.linalg.inv(M[:3, :3]).T
                    ln = np.linalg.norm(nrm, axis=1, keepdims=True)
                    ln[ln == 0] = 1
                    nrm = nrm / ln
                tri = idx.reshape(-1, 3)
                P = pos[tri].reshape(-1, 3)
                U = uv[tri].reshape(-1, 2)
                if nrm is None:
                    a = P[0::3]; b = P[1::3]; c = P[2::3]
                    fn = np.cross(b - a, c - a)
                    ln = np.linalg.norm(fn, axis=1, keepdims=True)
                    ln[ln == 0] = 1
                    fn = fn / ln
                    N = np.repeat(fn, 3, axis=0)
                else:
                    N = nrm[tri].reshape(-1, 3)
                color = (200, 200, 200, 255)
                png = None
                mi = prim.get("material")
                if mi is not None:
                    pbr = js["materials"][mi].get("pbrMetallicRoughness", {})
                    bc = pbr.get("baseColorFactor", [1, 1, 1, 1])
                    color = tuple(int(round(max(0.0, min(1.0, c)) * 255)) for c in bc)
                    tex = pbr.get("baseColorTexture")
                    if tex is not None:
                        src = js["textures"][tex["index"]]["source"]
                        png = png_bytes(image_data(js, binc, src))
                parts.append({"pos": P, "nrm": N, "uv": U, "color": color, "png": png})
        for ch in node.get("children", []):
            visit(ch, world)

    for rn in scene["nodes"]:
        visit(rn, mat_identity())
    return parts


# ---------------------------------------------------------------- OBJ

def parse_mtl(path):
    mats = {}
    if not os.path.exists(path):
        return mats
    cur = None
    for line in open(path, errors="replace").read().splitlines():
        w = line.strip().split()
        if not w:
            continue
        if w[0] == "newmtl":
            cur = w[1]
            mats[cur] = (200, 200, 200, 255)
        elif w[0] == "Kd" and cur:
            mats[cur] = tuple(int(round(max(0.0, min(1.0, float(v))) * 255)) for v in w[1:4]) + (255,)
    return mats


def parse_obj(path):
    verts, uvs, nrms = [], [], []
    mats = {}
    groups = {}
    order = []
    cur = "default"
    for line in open(path, errors="replace").read().splitlines():
        w = line.strip().split()
        if not w:
            continue
        if w[0] == "mtllib":
            mats = parse_mtl(os.path.join(os.path.dirname(path), w[1]))
        elif w[0] == "v":
            verts.append([float(x) for x in w[1:4]])
        elif w[0] == "vt":
            uvs.append([float(w[1]), float(w[2])])
        elif w[0] == "vn":
            nrms.append([float(x) for x in w[1:4]])
        elif w[0] == "usemtl":
            cur = w[1]
        elif w[0] == "f":
            if cur not in groups:
                groups[cur] = []
                order.append(cur)
            idx = []
            for tok in w[1:]:
                a = tok.split("/")
                vi = int(a[0]) - 1
                ti = int(a[1]) - 1 if len(a) > 1 and a[1] else -1
                ni = int(a[2]) - 1 if len(a) > 2 and a[2] else -1
                idx.append((vi, ti, ni))
            for k in range(1, len(idx) - 1):
                groups[cur].append((idx[0], idx[k], idx[k + 1]))
    verts = np.array(verts)
    parts = []
    for name in order:
        P, U, N = [], [], []
        for tri in groups[name]:
            pts = [verts[v[0]] for v in tri]
            fn = np.cross(pts[1] - pts[0], pts[2] - pts[0])
            ln = np.linalg.norm(fn)
            fn = fn / ln if ln > 0 else np.array([0, 1, 0])
            for v in tri:
                P.append(verts[v[0]])
                U.append(uvs[v[1]] if v[1] >= 0 and uvs else [0, 0])
                N.append(nrms[v[2]] if v[2] >= 0 and nrms else fn)
        color = mats.get(name, (200, 200, 200, 255))
        parts.append({"pos": np.array(P), "nrm": np.array(N), "uv": np.array(U), "color": color, "png": None})
    return parts


# ---------------------------------------------------------------- вывод

def normalize(parts):
    allp = np.vstack([p["pos"] for p in parts])
    lo, hi = allp.min(axis=0), allp.max(axis=0)
    center = (lo + hi) / 2.0
    ext = float(max(hi - lo))
    k = 2.0 / ext if ext > 0 else 1.0
    for p in parts:
        p["pos"] = (p["pos"] - center) * k
    return (hi - lo) * k


def fmt_floats(arr):
    return ",".join(("%.5g" % v) for v in arr.reshape(-1))


def hexbytes(b):
    return ",".join(str(x) for x in b)


def main():
    src, out = sys.argv[1], sys.argv[2]
    preview = sys.argv[3] if len(sys.argv) > 3 else None
    models = []
    for fn in sorted(os.listdir(src)):
        path = os.path.join(src, fn)
        low = fn.lower()
        try:
            if low.endswith(".glb"):
                parts = parse_glb(path)
            elif low.endswith(".obj"):
                parts = parse_obj(path)
            else:
                continue
        except Exception as e:
            print("SKIP", fn, "->", repr(e))
            continue
        if not parts:
            print("SKIP", fn, "-> no triangles")
            continue
        size = normalize(parts)
        tris = sum(len(p["pos"]) // 3 for p in parts)
        print("MODEL %-28s parts=%d tris=%d size=%s" % (fn, len(parts), tris, np.round(size, 2)))
        models.append((os.path.splitext(fn)[0], parts))

    lines = ["// сгенерировано convert_models.py", ""]
    for mi, (name, parts) in enumerate(models):
        for pi, p in enumerate(parts):
            n = len(p["pos"])
            pos4 = np.hstack([p["pos"], np.ones((n, 1))])
            uv4 = np.hstack([p["uv"], np.zeros((n, 1)), np.ones((n, 1))])
            tag = "M%dP%d" % (mi, pi)
            lines.append("static const float %s_pos[] = {%s};" % (tag, fmt_floats(pos4)))
            lines.append("static const float %s_nrm[] = {%s};" % (tag, fmt_floats(p["nrm"])))
            lines.append("static const float %s_uv[] = {%s};" % (tag, fmt_floats(uv4)))
            if p["png"] is not None:
                lines.append("static const unsigned char %s_png[] = {%s};" % (tag, hexbytes(p["png"])))
        lines.append("")
    lines.append("struct ModelPart { const float* pos; const float* nrm; const float* uv; int nverts; const unsigned char* png; int pngLen; unsigned char color[4]; };")
    lines.append("struct ModelDef { const char* name; const ModelPart* parts; int nparts; };")
    for mi, (name, parts) in enumerate(models):
        lines.append("static const ModelPart MODEL%d_PARTS[] = {" % mi)
        for pi, p in enumerate(parts):
            tag = "M%dP%d" % (mi, pi)
            png = ("%s_png" % tag) if p["png"] is not None else "nullptr"
            plen = len(p["png"]) if p["png"] is not None else 0
            c = p["color"]
            lines.append("    {%s_pos, %s_nrm, %s_uv, %d, %s, %d, {%d, %d, %d, %d}}," % (tag, tag, tag, len(p["pos"]), png, plen, c[0], c[1], c[2], c[3]))
        lines.append("};")
    lines.append("static const ModelDef MODELS[] = {")
    for mi, (name, parts) in enumerate(models):
        lines.append('    {"%s", MODEL%d_PARTS, %d},' % (name, mi, len(parts)))
    if not models:
        lines.append('    {"none", nullptr, 0},')
    lines.append("};")
    lines.append("static const int MODEL_COUNT = %d;" % len(models))
    open(out, "w").write("\n".join(lines) + "\n")
    print("WROTE", out, os.path.getsize(out), "bytes,", len(models), "models")

    if preview:
        render_preview(models, preview)


# ---------------------------------------------------------------- предпросмотр (только для проверки)

def render_preview(models, path):
    S = 360
    sheet = Image.new("RGB", (S * len(models), S), (60, 60, 60))
    light1 = np.array([0.35, 0.55, 0.76]); light1 /= np.linalg.norm(light1)
    light2 = np.array([-0.6, -0.3, 0.3]); light2 /= np.linalg.norm(light2)
    for mi, (name, parts) in enumerate(models):
        img = np.full((S, S, 3), 0.235, dtype=np.float64)
        zb = np.full((S, S), 1e9)
        ang = 0.6
        ca, sa = math.cos(ang), math.sin(ang)
        Ry = np.array([[ca, 0, sa], [0, 1, 0], [-sa, 0, ca]])
        for p in parts:
            tex = None
            if p["png"] is not None:
                tex = np.array(Image.open(io.BytesIO(p["png"])).convert("RGBA")).astype(np.float64) / 255.0
            P = p["pos"] @ Ry.T
            Nn = p["nrm"] @ Ry.T
            for t in range(0, len(P), 3):
                a, b, c = P[t], P[t + 1], P[t + 2]
                pts = []
                for q in (a, b, c):
                    zc = 4.0 - q[2]
                    f = 2.2
                    pts.append((S / 2 + q[0] * f / zc * S / 2, S / 2 - q[1] * f / zc * S / 2, zc))
                xs = [q[0] for q in pts]; ys = [q[1] for q in pts]
                x0 = max(0, int(min(xs))); x1 = min(S - 1, int(max(xs)) + 1)
                y0 = max(0, int(min(ys))); y1 = min(S - 1, int(max(ys)) + 1)
                if x1 < x0 or y1 < y0:
                    continue
                den = (pts[1][1] - pts[2][1]) * (pts[0][0] - pts[2][0]) + (pts[2][0] - pts[1][0]) * (pts[0][1] - pts[2][1])
                if abs(den) < 1e-9:
                    continue
                gx, gy = np.meshgrid(np.arange(x0, x1 + 1) + 0.5, np.arange(y0, y1 + 1) + 0.5)
                w0 = ((pts[1][1] - pts[2][1]) * (gx - pts[2][0]) + (pts[2][0] - pts[1][0]) * (gy - pts[2][1])) / den
                w1 = ((pts[2][1] - pts[0][1]) * (gx - pts[2][0]) + (pts[0][0] - pts[2][0]) * (gy - pts[2][1])) / den
                w2 = 1 - w0 - w1
                m = (w0 >= 0) & (w1 >= 0) & (w2 >= 0)
                if not m.any():
                    continue
                z = w0 * pts[0][2] + w1 * pts[1][2] + w2 * pts[2][2]
                sub = zb[y0:y1 + 1, x0:x1 + 1]
                m &= z < sub
                if not m.any():
                    continue
                sub[m] = z[m]
                n = (Nn[t] + Nn[t + 1] + Nn[t + 2])
                ln = np.linalg.norm(n)
                n = n / ln if ln > 0 else n
                sh = max(0.0, float(n @ light1)) + max(0.0, float(n @ light2))
                if tex is not None:
                    u = w0 * p["uv"][t][0] + w1 * p["uv"][t + 1][0] + w2 * p["uv"][t + 2][0]
                    v = w0 * p["uv"][t][1] + w1 * p["uv"][t + 1][1] + w2 * p["uv"][t + 2][1]
                    th, tw = tex.shape[:2]
                    tx = np.clip((u % 1.0) * tw, 0, tw - 1).astype(int)
                    ty = np.clip((v % 1.0) * th, 0, th - 1).astype(int)
                    col = tex[ty, tx, :3]
                else:
                    col = np.array(p["color"][:3]) / 255.0
                    col = np.broadcast_to(col, (m.shape[0], m.shape[1], 3))
                region = img[y0:y1 + 1, x0:x1 + 1]
                region[m] = np.clip(col[m] * sh, 0, 1)
        sheet.paste(Image.fromarray((img * 255).astype(np.uint8)), (mi * S, 0))
    sheet.save(path)
    print("PREVIEW", path)


if __name__ == "__main__":
    main()

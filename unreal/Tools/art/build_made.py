"""The things no free scan covers, made here: rubble, a sandbag wall, a bow and arrows, a molotov, pill bottles,
nails, folded cloth, jerky, a suppressor and a plank. Our own work (CC0); the concrete on the rubble is cut
from Poly Haven's scanned road barrier (CC0) and the molotov's bottle from its wine bottles.

    python3.11 build_made.py <sources> ../../ArtSource [name ...]

<sources> is build_props.py's, and the output is the same: SM_<name>.glb, SM_<name>.json and _Textures/.
Frames as there: +X is the front, +Z is up, +Y is Unreal's -Y.
"""
import json
import math
import os
import random
import sys

import bpy
import bmesh
import numpy as np
from mathutils import Matrix, Vector
from PIL import Image

import build_props as props


# ------------------------------------------------------------------------------------------------ pictures

def smooth_noise(size, cells, rng):
    """tiling value noise in 0..1"""
    grid = rng.random((cells, cells))
    at = np.arange(size) / size * cells
    lo = at.astype(int)
    f = at - lo
    f = f * f * (3 - 2 * f)
    hi = (lo + 1) % cells
    top = grid[lo][:, lo] * (1 - f) + grid[lo][:, hi] * f
    low = grid[hi][:, lo] * (1 - f) + grid[hi][:, hi] * f
    return top * (1 - f[:, None]) + low * f[:, None]


def normal_from(height, strength):
    """a DirectX normal map (green down) of a tiling height picture"""
    dx = (np.roll(height, -1, 1) - np.roll(height, 1, 1)) * strength
    dy = (np.roll(height, -1, 0) - np.roll(height, 1, 0)) * strength
    n = np.dstack((-dx, -dy, np.ones_like(dx)))
    n /= np.linalg.norm(n, axis=2, keepdims=True)
    return Image.fromarray(np.clip((n + 1) * 127.5, 0, 255).astype(np.uint8), "RGB")


def woven(out, name, colour, threads, seed, stains=0.25, size=512):
    """burlap or cloth: crossing threads, uneven dye, dirt"""
    rng = np.random.default_rng(seed)
    u = np.arange(size) / size * threads * math.tau
    across = np.sin(u)[None, :] * np.ones((size, 1))
    down = np.sin(u)[:, None] * np.ones((1, size))
    over = (np.sin(u / 2)[None, :] * np.sin(u / 2)[:, None]) > 0
    height = np.where(over, np.abs(across), np.abs(down)) + (smooth_noise(size, 128, rng) - 0.5) * 0.6
    shade = 0.72 + 0.3 * height + (smooth_noise(size, 6, rng) - 0.5) * 0.35 + (smooth_noise(size, 90, rng) - 0.5) * 0.2
    picture = np.array(colour, np.float32) * shade[..., None]
    dirt = np.clip((smooth_noise(size, 5, rng) - 0.5) * 3, 0, 1)[..., None] * stains
    picture = picture * (1 - dirt) + np.array((52, 40, 28), np.float32) * dirt
    return textures(out, name, Image.fromarray(np.clip(picture, 0, 255).astype(np.uint8), "RGB"),
                    normal_from(height, 0.9), 0.94)


def grained(out, name, colour, seed, size=512, rough=0.7):
    """wood: long grain along u"""
    rng = np.random.default_rng(seed)
    warp = (smooth_noise(size, 4, rng) - 0.5) * 2.4 + (smooth_noise(size, 16, rng) - 0.5) * 0.5
    v = np.arange(size)[:, None] / size
    rings = np.abs(np.sin((v * 17 + warp) * math.pi)) ** 0.35
    fine = smooth_noise(size, 200, rng)
    shade = 0.55 + 0.45 * rings + (fine - 0.5) * 0.3 + (smooth_noise(size, 5, rng) - 0.5) * 0.3
    picture = np.array(colour, np.float32) * shade[..., None]
    return textures(out, name, Image.fromarray(np.clip(picture, 0, 255).astype(np.uint8), "RGB"),
                    normal_from(rings * 0.4 + fine * 0.3, 1.0), rough)


def concrete(sources, out, name, tint):
    """a plain patch of the scanned barrier's concrete, as it is or reddened into brick"""
    root = os.path.dirname(props.source_file(sources, "industrial-and-infrastructure/concrete_road_barrier"))
    colour = Image.open(os.path.join(root, "textures", "concrete_road_barrier_diff_1k.jpg")).convert("RGB")
    normal = Image.open(os.path.join(root, "textures", "concrete_road_barrier_nor_gl_1k.jpg")).convert("RGB")
    # the calmest quarter of the picture: the least empty and the least marked
    def busy(box):
        part = np.asarray(colour.crop(box), np.float32)
        return part.std() + 400.0 * (part.sum(2) < 40).mean()
    box = min(((x, y, x + 320, y + 320) for x in range(0, 705, 64) for y in range(0, 705, 64)), key=busy)
    patch = np.asarray(colour.crop(box).resize((512, 512), Image.LANCZOS), np.float32)
    patch = np.clip(patch / patch.mean((0, 1)) * np.array(tint, np.float32), 0, 255).astype(np.uint8)
    r, g, b = normal.crop(box).resize((512, 512), Image.LANCZOS).split()
    return textures(out, name, Image.fromarray(patch, "RGB"),
                    Image.merge("RGB", (r, g.point(lambda v: 255 - v), b)), 0.9)


def textures(out, name, colour, normal, rough):
    folder = os.path.join(out, "_Textures")
    os.makedirs(folder, exist_ok=True)
    entry = {"colour": "T_made_%s_c.jpg" % name, "normal": "T_made_%s_n.jpg" % name, "orm": "T_made_%s_orm.jpg" % name}
    colour.save(os.path.join(folder, entry["colour"]), quality=88)
    normal.save(os.path.join(folder, entry["normal"]), quality=88)
    Image.new("RGB", (64, 64), (255, int(rough * 255), 0)).save(os.path.join(folder, entry["orm"]), quality=95)
    return entry


def plain(colour, rough, metallic=0.0):
    """a material of one colour, given in sRGB"""
    linear = [round(((c / 255 + 0.055) / 1.055) ** 2.4, 4) for c in colour]
    return {"flat": linear, "roughness": rough, "metallic": metallic}


# ------------------------------------------------------------------------------------------------ shapes

class Model:
    def __init__(self):
        self.looks = {}
        self.parts = []

    def look(self, name, entry):
        if name not in self.looks:
            self.looks[name] = entry
        return list(self.looks).index(name)

    def add(self, bm, material, metres=0.4, uv=None, smooth=False, at=None, inward=False):
        """takes a bmesh; its pictures are laid on from the sides, one every `metres`, unless uv(point) says"""
        if at is not None:
            bm.transform(at)
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        if inward:  # seen from inside
            bmesh.ops.reverse_faces(bm, faces=bm.faces)
        layer = bm.loops.layers.uv.verify()
        for face in bm.faces:
            face.smooth = smooth
            n = face.normal
            axis = max(range(3), key=lambda k: abs(n[k]))
            a, b = [(1, 2), (0, 2), (0, 1)][axis]
            for loop in face.loops:
                p = loop.vert.co
                loop[layer].uv = uv(p) if uv else (p[a] / metres, p[b] / metres)
        self.parts.append((bm, material))

    def save(self, out, category, name):
        bpy.ops.wm.read_factory_settings(use_empty=True)
        names = list(self.looks)
        mesh = bpy.data.meshes.new("SM_" + name)
        whole = bmesh.new()
        layer = whole.loops.layers.uv.verify()
        used = sorted({material for _, material in self.parts})
        for bm, material in self.parts:
            source = bm.loops.layers.uv.verify()
            made = {v: whole.verts.new(v.co) for v in bm.verts}
            for face in bm.faces:
                new = whole.faces.new([made[v] for v in face.verts])
                new.material_index = used.index(material)
                new.smooth = face.smooth
                for a, b in zip(new.loops, face.loops):
                    a[layer].uv = b[source].uv
        whole.to_mesh(mesh)
        whole.free()
        manifest = {}
        for index, material in enumerate(used):
            tag = "M%d_%s" % (index, names[material])
            mesh.materials.append(bpy.data.materials.new(tag))
            manifest[tag] = self.looks[names[material]]
        thing = bpy.data.objects.new("SM_" + name, mesh)
        bpy.context.scene.collection.objects.link(thing)
        folder = os.path.join(out, category)
        os.makedirs(folder, exist_ok=True)
        path = os.path.join(folder, "SM_%s.glb" % name)
        bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", export_yup=True, export_tangents=False,
                                  export_image_format="NONE")
        with open(path[:-4] + ".json", "w") as f:
            json.dump(manifest, f, indent=1, sort_keys=True)
        print("BUILT %-14s %5d tris" % (name, sum(len(p.vertices) - 2 for p in mesh.polygons)), flush=True)


def at(x=0.0, y=0.0, z=0.0, rx=0.0, ry=0.0, rz=0.0):
    return Matrix.Translation((x, y, z)) @ Matrix.Rotation(rz, 4, "Z") @ Matrix.Rotation(ry, 4, "Y") @ Matrix.Rotation(rx, 4, "X")


def box(sx, sy, sz, bevel=0.0):
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    bm.transform(Matrix.Diagonal((sx, sy, sz, 1)))
    if bevel:
        bmesh.ops.bevel(bm, geom=bm.edges[:], offset=bevel, segments=1, affect="EDGES", profile=0.5)
    return bm


def tube(points, radii, sides=8, closed=True, squash=1.0):
    """a tapered limb along the points; squash flattens it across its second axis"""
    bm = bmesh.new()
    rings = []
    previous = None
    for i, p in enumerate(points):
        p = Vector(p)
        ahead = (Vector(points[min(i + 1, len(points) - 1)]) - Vector(points[max(i - 1, 0)])).normalized()
        side = previous - ahead * previous.dot(ahead) if previous else ahead.orthogonal()
        side.normalize()
        previous = side
        other = ahead.cross(side)
        rings.append([bm.verts.new(p + side * (radii[i] * math.cos(a)) + other * (radii[i] * squash * math.sin(a)))
                      for a in (math.tau * k / sides for k in range(sides))])
    for low, high in zip(rings, rings[1:]):
        for k in range(sides):
            bm.faces.new((low[k], low[(k + 1) % sides], high[(k + 1) % sides], high[k]))
    if closed:
        bm.faces.new(rings[0][::-1])
        bm.faces.new(rings[-1])
    return bm


def lump(rng, sx, sy, sz, points=14):
    """a broken chunk: the hull of points scattered in a box"""
    bm = bmesh.new()
    for _ in range(points):
        bm.verts.new((rng.uniform(-sx, sx) / 2, rng.uniform(-sy, sy) / 2, rng.uniform(-sz, sz) / 2))
    result = bmesh.ops.convex_hull(bm, input=bm.verts)
    bmesh.ops.delete(bm, geom=[v for v in result["geom_interior"] if isinstance(v, bmesh.types.BMVert)], context="VERTS")
    return bm


def mound(rng, deep, wide, high):
    """a low ragged heap of dust and grit, thinning to nothing at its edge"""
    from mathutils import noise
    bm = bmesh.new()
    bmesh.ops.create_icosphere(bm, subdivisions=3, radius=1.0)
    bmesh.ops.delete(bm, geom=[v for v in bm.verts if v.co.z < -0.05], context="VERTS")
    seed = Vector((rng.uniform(0, 9), rng.uniform(0, 9), 0))
    for v in bm.verts:
        ragged = 1 + 0.35 * noise.noise(v.co * 2.2 + seed) + 0.15 * noise.noise(v.co * 6 + seed)
        top = max(0.0, v.co.z) ** 1.7
        v.co = Vector((v.co.x * deep * ragged, v.co.y * wide * ragged,
                       top * high * (1 + 0.6 * noise.noise(v.co * 4 + seed)) - 0.012))
    return bm


def sack(rng, length, deep, high, cuts=5):
    """a filled bag lying along Y: round in the middle, flat below, its ends pinched"""
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=2.0)
    bmesh.ops.subdivide_edges(bm, edges=bm.edges[:], cuts=cuts, use_grid_fill=True)
    seed = Vector((rng.uniform(0, 9), rng.uniform(0, 9), rng.uniform(0, 9)))
    from mathutils import noise
    for v in bm.verts:
        x, y, z = v.co
        pinch = 1.0 - 0.72 * abs(y) ** 5
        round_x = math.copysign(abs(x) ** 0.9, x) * math.sqrt(max(0.0, 1 - 0.45 * z * z))
        round_z = math.copysign(abs(z) ** 0.9, z) * math.sqrt(max(0.0, 1 - 0.5 * x * x))
        wrinkle = noise.noise(v.co * 2.3 + seed) * 0.11 + noise.noise(v.co * 5.5 + seed) * 0.05
        v.co = Vector((round_x * deep / 2 * (1 - 0.18 * abs(y) ** 4) * (1 + wrinkle),
                       y * length / 2 * (1 - 0.06 * (x * x + z * z) / 2),
                       max(round_z, -0.82) * high / 2 * pinch * (1 + wrinkle)))
    return bm


# ------------------------------------------------------------------------------------------------ the things

def rubble(sources, out, seed):
    """fits the city's slot: 2.3 m along the wall (Y), 1.5 m out (X), low enough to step over"""
    rng = random.Random(seed)
    model = Model()
    stone = model.look("concrete", concrete(sources, out, "concrete", (136, 130, 120)))
    brick = model.look("brick", concrete(sources, out, "brick", (116, 74, 60)))

    def place(wide=1.0):
        angle, far = rng.uniform(0, math.tau), math.sqrt(rng.random()) * wide
        x, y = 0.05 + math.sin(angle) * far * 0.68, math.cos(angle) * far * 1.05
        return x, y, max(0.0, 0.13 * (1 - far * far))

    heap = model.look("dust", concrete(sources, out, "dust", (96, 88, 76)))
    model.add(mound(rng, 0.62, 1.0, 0.11), heap, 0.6, smooth=True, at=at(0.05, 0, 0.0))
    for _ in range(18):  # the big pieces, towards the middle
        x, y, z = place(0.8)
        sx, sy = rng.uniform(0.2, 0.42), rng.uniform(0.16, 0.34)
        model.add(lump(rng, sx, sy, rng.uniform(0.08, 0.14)), stone, 0.5,
                  at=at(x, y, z * 0.6 + 0.03, rng.uniform(-0.3, 0.3), rng.uniform(-0.3, 0.3), rng.uniform(0, 3.2)))
    for _ in range(30):  # bricks, whole and broken
        x, y, z = place()
        long = rng.choice((0.215, 0.215, 0.13, 0.09))
        model.add(box(long, 0.102, 0.065, 0.006), brick, 0.3,
                  at=at(x, y, z + rng.uniform(0.02, 0.07), rng.choice((0, 0, 1.57)) + rng.uniform(-0.25, 0.25),
                        rng.uniform(-0.3, 0.3), rng.uniform(0, 3.2)))
    for _ in range(60):  # crumbs
        x, y, z = place(1.08)
        size = rng.uniform(0.025, 0.075)
        model.add(lump(rng, size * 1.5, size, size * 0.8, 8), stone if rng.random() < 0.7 else brick, 0.3,
                  at=at(x, y, z * 0.5 + size * 0.25, rng.uniform(-1, 1), rng.uniform(-1, 1), rng.uniform(0, 3.2)))
    for _ in range(3):  # bent reinforcing bar
        x, y, z = place(0.5)
        a = rng.uniform(0, math.tau)
        mid = Vector((x + math.cos(a) * 0.18, y + math.sin(a) * 0.18, 0.2))
        model.add(tube([(x, y, 0.02), mid, mid + Vector((math.cos(a + 1) * 0.2, math.sin(a + 1) * 0.2, 0.02))],
                       [0.008, 0.008, 0.008], 6), model.look("rust", plain((106, 62, 40), 0.7, 0.6)))
    return model


def sandbags(sources, out):
    """fits the city's slot: two bags long (Y), one deep, four courses, its middle a little behind (-X)"""
    rng = random.Random(7)
    model = Model()
    jute = model.look("burlap", woven(out, "burlap", (158, 134, 92), 46, 3, 0.5))
    for row in range(4):
        for i in range(2):
            y = -0.19 + i * 0.38 + (0.05 if row & 1 else -0.035)
            turn = rng.uniform(-0.09, 0.09)
            model.add(sack(rng, 0.42, 0.3, 0.165), jute, 0.35, smooth=True,
                      at=at(-0.1 + rng.uniform(-0.02, 0.02), y, 0.068 + row * 0.128, rng.uniform(-0.05, 0.05), 0, turn))
    return model


def bow(sources, out):
    """held at the middle: limbs up and down, their tips drawn back to the string"""
    model = Model()
    wood = model.look("yew", grained(out, "yew", (150, 98, 52), 11, rough=0.55))
    for side in (1, -1):
        path, radii = [], []
        for i in range(13):
            t = i / 12
            z = side * (0.05 + 0.57 * t)
            x = -0.155 * t ** 1.8 + 0.05 * max(0.0, t - 0.8) / 0.2
            path.append((x, 0, z))
            radii.append(0.019 * (1 - t) + 0.007 * t)
        model.add(tube(path, radii, 8, squash=1.5), wood, 0.25, smooth=True, uv=lambda p: (p.z / 0.4, (p.x + p.y) / 0.08))
    grip = model.look("leather", woven(out, "leather", (84, 50, 30), 90, 5, 0.3, 256))
    model.add(tube([(0, 0, -0.07), (0, 0, -0.04), (0, 0, 0.04), (0, 0, 0.07)], [0.019, 0.022, 0.022, 0.019], 10),
              grip, 0.08, smooth=True)
    cord = model.look("cord", plain((214, 205, 180), 0.8))
    top = (-0.155 + 0.05, 0, 0.615)
    model.add(tube([top, (-0.135, 0, 0.0), (top[0], 0, -0.615)], [0.0016] * 3, 5), cord)
    return model


def arrow_parts(model, out, offset):
    wood = model.look("ash", grained(out, "ash", (178, 140, 92), 13, 256, 0.6))
    steel = model.look("steel", plain((150, 152, 155), 0.35, 1.0))
    feather = model.look("feather", woven(out, "feather", (180, 170, 150), 70, 17, 0.35, 256))
    where = at(*offset)
    model.add(tube([(-0.32, 0, 0), (0.33, 0, 0)], [0.0042, 0.0042], 7), wood, 0.2, smooth=True, at=where,
              uv=lambda p: (p.x / 0.3, (p.y + p.z) / 0.05))
    model.add(tube([(0.33, 0, 0), (0.342, 0, 0), (0.39, 0, 0)], [0.0045, 0.012, 0.0004], 4, squash=0.3), steel, at=where.copy())
    for k in range(3):
        bm = bmesh.new()
        corners = [(-0.305, 0.004, 0), (-0.285, 0.022, 0), (-0.235, 0.019, 0), (-0.215, 0.004, 0)]
        bm.faces.new([bm.verts.new(c) for c in corners])
        bm.faces.new([bm.verts.new((c[0], c[1], -0.0006)) for c in reversed(corners)])
        model.add(bm, feather, 0.06, at=where @ Matrix.Rotation(k * math.tau / 3, 4, "X"))


def arrow(sources, out):
    model = Model()
    for i, (y, z) in enumerate(((0, 0), (0.018, 0.004), (-0.017, 0.006), (0.004, 0.02))):
        arrow_parts(model, out, (0.012 * (i % 2), y, z))
    return model


def molotov(sources, out):
    """a wine bottle of petrol with a rag stuffed in its neck; held round the body"""
    spec = {"source": "food-and-kitchen/wine_bottles_01", "turn": props.SAME, "one": True}
    obj = props.load(sources, spec)
    props.place(obj, spec)
    lo, hi = props.box_of(obj)
    obj.data.transform(Matrix.Scale(0.3 / (hi.z - lo.z), 4))
    props.trim(obj, 1500)
    model = Model()
    # the scan's own pictures are of clear glass, which needs see-through drawing: a filled green one instead
    glass = model.look("glass", plain((46, 66, 30), 0.08, 0.2))
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    bm.loops.layers.uv.verify()
    for face in bm.faces:
        face.smooth = True
    model.parts.append((bm, glass))
    paper = model.look("label", label(out, "label_molotov", (96, 30, 30), (60, 50, 40), 5))
    lo, hi = props.box_of(obj)
    round_it = hi.x + 0.0012
    model.add(tube([(0, 0, 0.055), (0, 0, 0.125)], [round_it, round_it], 20, closed=False), paper, smooth=True,
              uv=lambda p: ((math.atan2(p.y, p.x) / math.tau) % 1.0, (p.z - 0.055) / 0.07))
    rag = model.look("rag", woven(out, "rag", (182, 166, 140), 40, 19, 0.6, 256))
    top = 0.3  # the bottle's height
    model.add(tube([(0, 0, top - 0.03), (0.002, 0, top + 0.01), (0.022, 0.006, top + 0.042), (0.05, 0.012, top + 0.03),
                    (0.064, 0.016, top - 0.02), (0.07, 0.02, top - 0.07)],
                   [0.009, 0.014, 0.022, 0.019, 0.016, 0.009], 7, squash=0.45), rag, 0.08)
    return model


def label(out, name, band, ink, seed):
    """a printed label: a coloured band and lines too small to read"""
    rng = random.Random(seed)
    picture = Image.new("RGB", (256, 256), (232, 228, 214))
    pixels = picture.load()
    for y in range(256):
        for x in range(256):
            if 40 < y < 96:
                pixels[x, y] = band
    for y in (116, 134, 152, 176, 194):
        x = 22
        while x < 226:
            long = rng.randint(8, 34)
            for i in range(x, min(x + long, 230)):
                for j in range(y, y + 7):
                    pixels[i, j] = ink
            x += long + rng.randint(5, 9)
    flat = Image.new("RGB", (256, 256), (128, 128, 255))
    return textures(out, name, picture, flat, 0.65)


def pills(sources, out, body, band, name):
    model = Model()
    plastic = model.look("body_" + name, plain(body, 0.32))
    cap = model.look("cap", plain((236, 236, 232), 0.45))
    paper = model.look("label_" + name, label(out, "label_" + name, band, (44, 44, 48), len(name)))
    model.add(tube([(0, 0, 0), (0, 0, 0.004), (0, 0, 0.078), (0, 0, 0.09), (0, 0, 0.096)],
                   [0.028, 0.031, 0.031, 0.02, 0.02], 20), plastic, smooth=True)
    model.add(tube([(0, 0, 0.096), (0, 0, 0.116), (0, 0, 0.118)], [0.024, 0.024, 0.021], 24), cap)
    wrap = tube([(0, 0, 0.012), (0, 0, 0.07)], [0.0314, 0.0314], 20, closed=False)
    model.add(wrap, paper, smooth=True, uv=lambda p: ((math.atan2(p.y, p.x) / math.tau) % 1.0, (p.z - 0.012) / 0.058))
    return model


def nails(sources, out):
    rng = random.Random(3)
    model = Model()
    steel = model.look("iron", plain((128, 126, 122), 0.42, 1.0))
    for i in range(16):
        a = rng.uniform(-0.3, 0.3)
        y, z = rng.uniform(-0.022, 0.022), 0.004 + (i // 6) * 0.007
        where = at(rng.uniform(-0.01, 0.01), y, z, 0, 0, a + (math.pi if i % 3 == 0 else 0))
        model.add(tube([(-0.045, 0, 0), (0.038, 0, 0), (0.047, 0, 0)], [0.0022, 0.0022, 0.0001], 6), steel, at=where)
        model.add(tube([(-0.047, 0, 0), (-0.044, 0, 0)], [0.0056, 0.0056], 8), steel, at=where.copy())
    band = model.look("twine", woven(out, "twine", (150, 120, 78), 60, 23, 0.3, 256))
    model.add(tube([(0, -0.03, 0.001), (0, -0.026, 0.02), (0, 0, 0.027), (0, 0.026, 0.02), (0, 0.03, 0.001)],
                   [0.0022] * 5, 6, squash=2.5), band, 0.05)
    return model


def cloth(sources, out):
    """three folded lengths, one on the other"""
    from mathutils import noise
    model = Model()
    for i, (colour, name) in enumerate((((132, 128, 112), "canvas"), ((88, 104, 122), "denim"), ((168, 152, 126), "linen"))):
        look = model.look(name, woven(out, name, colour, 64, 29 + i, 0.3, 256))
        for half in (0, 1):  # the two sides of the fold
            bm = bmesh.new()
            bmesh.ops.create_grid(bm, x_segments=8, y_segments=8, size=0.5)
            bm.transform(Matrix.Diagonal((0.2 - i * 0.012, 0.15 - i * 0.008, 1, 1)))
            top = bmesh.ops.extrude_face_region(bm, geom=bm.faces[:])
            bmesh.ops.translate(bm, verts=[v for v in top["geom"] if isinstance(v, bmesh.types.BMVert)], vec=(0, 0, 0.008))
            for v in bm.verts:
                v.co.z += noise.noise(v.co * 22 + Vector((i * 3.1, half, 0))) * 0.004
            model.add(bm, look, 0.12, at=at(0.004 * (i - 1), 0.003 * half, 0.004 + i * 0.024 + half * 0.011, 0, 0, 0.09 * (i - 1)))
        edge = [(-0.096 + i * 0.006, y, 0.0135 + i * 0.024) for y in (-0.07 + i * 0.004, 0.0, 0.07 - i * 0.004)]
        model.add(tube(edge, [0.0095] * 3, 8), look, 0.12, smooth=True)
    return model


def jerky(sources, out):
    from mathutils import noise
    rng = random.Random(9)
    model = Model()
    meat = model.look("meat", concrete(sources, out, "meat", (96, 40, 28)))
    for i in range(5):
        bm = bmesh.new()
        bmesh.ops.create_grid(bm, x_segments=10, y_segments=3, size=0.5)
        bm.transform(Matrix.Diagonal((rng.uniform(0.1, 0.14), rng.uniform(0.022, 0.034), 1, 1)))
        top = bmesh.ops.extrude_face_region(bm, geom=bm.faces[:])
        bmesh.ops.translate(bm, verts=[v for v in top["geom"] if isinstance(v, bmesh.types.BMVert)], vec=(0, 0, 0.005))
        for v in bm.verts:
            n = noise.noise(v.co * 40 + Vector((i * 1.7, 0, 0)))
            v.co.y *= 1 + 0.5 * noise.noise(Vector((v.co.x * 60, i, 0)))
            v.co.z += n * 0.008
        model.add(bm, meat, 0.1, at=at(rng.uniform(-0.01, 0.01), (i - 2) * 0.016, 0.006 + (i % 3) * 0.006,
                                        rng.uniform(-0.2, 0.2), 0, rng.uniform(-0.2, 0.2)))
    return model


def suppressor(sources, out):
    model = Model()
    black = model.look("blued", plain((44, 46, 50), 0.38, 1.0))
    ring = [(-0.09, 0.012), (-0.082, 0.012), (-0.08, 0.019), (-0.062, 0.019), (-0.058, 0.0176), (0.07, 0.0176),
            (0.072, 0.019), (0.09, 0.019), (0.09, 0.006), (0.082, 0.006)]
    model.add(tube([(x, 0, 0.019) for x, _ in ring], [r for _, r in ring], 24), black)
    return model


def plank(sources, out):
    model = Model()
    wood = model.look("pine", grained(out, "pine", (168, 126, 78), 37, rough=0.75))
    model.add(box(0.9, 0.14, 0.032, 0.004), wood, at=at(z=0.016), uv=lambda p: (p.x / 0.9, p.y / 0.5 + p.z))
    nail = model.look("iron", plain((110, 108, 104), 0.5, 1.0))
    for x in (-0.38, 0.36):
        model.add(tube([(x, 0.02, 0.03), (x, 0.02, 0.035)], [0.006, 0.006], 8), nail)
    return model


MADE = {
    "rubble_01": ("Props", lambda s, o: rubble(s, o, 1)),
    "rubble_02": ("Props", lambda s, o: rubble(s, o, 2)),
    "rubble_03": ("Props", lambda s, o: rubble(s, o, 3)),
    "sandbags": ("Props", sandbags),
    "bow": ("Items", bow),
    "arrow": ("Items", arrow),
    "molotov": ("Items", molotov),
    "painkillers": ("Items", lambda s, o: pills(s, o, (238, 238, 232), (176, 44, 40), "painkillers")),
    "antibiotics": ("Items", lambda s, o: pills(s, o, (176, 98, 28), (38, 92, 140), "antibiotics")),
    "nails": ("Items", nails),
    "cloth": ("Items", cloth),
    "jerky": ("Items", jerky),
    "suppressor": ("Items", suppressor),
    "plank": ("Items", plank),
}


def main():
    sources, out = sys.argv[1], sys.argv[2]
    for name in sys.argv[3:] or MADE:
        bpy.ops.wm.read_factory_settings(use_empty=True)
        category, make = MADE[name]
        make(sources, out).save(out, category, name)


if __name__ == "__main__":
    main()

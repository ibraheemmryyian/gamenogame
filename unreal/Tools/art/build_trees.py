"""Makes z1's trees and their bark, needle and leaf pictures. All our own work (CC0): no downloads.

    python3.11 -m pip install bpy pillow numpy
    python3.11 build_trees.py ../../ArtSource/Trees

Branches are flat cards that carry a painted spray of needles or leaves, a few hundred triangles a tree.
Mesh material names (bark, needles, leaves) are what Tools/import_art.py assigns its materials by.
"""
import math
import os
import random
import sys

import bpy
import numpy as np
from mathutils import Vector
from PIL import Image, ImageDraw, ImageFilter


# ------------------------------------------------------------------------------------------------ pictures

def bark(out):
    w, h = 512, 1024
    rng = np.random.default_rng(7)

    def tiling(cells_x, cells_y):
        grid = rng.random((cells_y, cells_x)).astype(np.float32)
        x = np.arange(w) / w * cells_x
        y = np.arange(h) / h * cells_y
        x0, y0 = x.astype(int), y.astype(int)
        fx, fy = x - x0, y - y0
        fx, fy = fx * fx * (3 - 2 * fx), fy * fy * (3 - 2 * fy)
        a = grid[y0 % cells_y][:, x0 % cells_x]
        b = grid[y0 % cells_y][:, (x0 + 1) % cells_x]
        c = grid[(y0 + 1) % cells_y][:, x0 % cells_x]
        d = grid[(y0 + 1) % cells_y][:, (x0 + 1) % cells_x]
        return (a * (1 - fx) + b * fx) * (1 - fy[:, None]) + (c * (1 - fx) + d * fx) * fy[:, None]

    warp = (tiling(8, 10) - 0.5) * 26 + (tiling(32, 40) - 0.5) * 9
    ridges = tiling(14, 7)
    shift = (np.arange(w)[None, :] + warp).astype(int) % w
    ridges = ridges[np.arange(h)[:, None], shift]
    furrow = np.clip(np.abs(ridges - 0.5) * 7, 0, 1)
    plates = np.clip(np.abs(tiling(10, 30)[np.arange(h)[:, None], shift] - 0.5) * 9, 0, 1)
    height = furrow * 0.7 + plates * 0.2 + tiling(128, 256) * 0.18
    shade = 0.35 + 0.75 * height + (tiling(5, 8) - 0.5) * 0.35 + (tiling(256, 512) - 0.5) * 0.2
    colour = shade[..., None] * np.array((104, 82, 64), np.float32)
    moss = np.clip((tiling(6, 9) - 0.55) * 4, 0, 1)[..., None]
    colour += (np.array((72, 82, 48), np.float32) * shade[..., None] - colour) * moss * 0.5
    Image.fromarray(np.clip(colour, 0, 255).astype(np.uint8)).save(os.path.join(out, "bark.jpg"), quality=88)
    dx = (np.roll(height, -1, 1) - np.roll(height, 1, 1)) * 4.0
    dy = (np.roll(height, -1, 0) - np.roll(height, 1, 0)) * 4.0
    normal = np.dstack((-dx, -dy, np.ones_like(dx)))  # DirectX: green follows the rows
    normal[..., 1] *= -1
    normal /= np.linalg.norm(normal, axis=2, keepdims=True)
    Image.fromarray((normal * 127.5 + 127.5).astype(np.uint8)).save(os.path.join(out, "bark_normal.jpg"), quality=90)


def finish(image, path, size, fill):
    """shrink the supersampled drawing and give the see-through part a leaf colour, so edges do not turn black"""
    small = image.resize(size, Image.LANCZOS)
    under = Image.new("RGB", size, fill)
    under.paste(small.convert("RGB"), mask=small.getchannel("A").point(lambda a: 255 if a > 24 else 0))
    under = under.convert("RGBA")
    under.putalpha(small.getchannel("A"))
    under.save(path, optimize=True)


def needles(out):
    """one conifer branch seen from above, its foot at the left edge, its tip at the right"""
    rng = random.Random(11)
    w, h = 2048, 1024
    image = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    draw = ImageDraw.Draw(image)
    wood = (64, 46, 32, 255)

    def twig(x0, y0, angle, length, width):
        x1, y1 = x0 + math.cos(angle) * length, y0 + math.sin(angle) * length
        steps = int(length / 4.2)
        for i in range(steps):
            t = i / steps
            x, y = x0 + (x1 - x0) * t, y0 + (y1 - y0) * t
            for side in (-1, 1):
                a = angle + side * rng.uniform(0.55, 1.15)
                n = rng.uniform(34, 66) * (1.0 - 0.45 * t)
                light = rng.uniform(0.6, 1.25) * (0.8 + 0.35 * t)
                green = (int(34 * light), int(70 * light), int(38 * light), 255)
                draw.line((x, y, x + math.cos(a) * n, y + math.sin(a) * n), fill=green, width=rng.choice((3, 4, 4, 5)))
        draw.line((x0, y0, x1, y1), fill=wood, width=width)

    mid = h / 2
    for i in range(30):
        t = (i + 0.5) / 31
        x = 30 + (w - 330) * t
        reach = (1.0 - t) * 430 + 120
        for side in (-1, 1):
            twig(x + rng.uniform(-20, 20), mid + rng.uniform(-8, 8), side * rng.uniform(0.6, 0.95),
                 reach * rng.uniform(0.75, 1.05), 6)
    twig(10, mid, 0.0, w - 110, 16)
    finish(image, os.path.join(out, "needles.png"), (1024, 512), (32, 62, 36))


def leaves(out):
    """a clump of broad leaves"""
    rng = random.Random(23)
    s = 2048
    image = Image.new("RGBA", (s, s), (0, 0, 0, 0))
    draw = ImageDraw.Draw(image)
    for _ in range(26):
        a = rng.uniform(0, math.tau)
        draw.line((s / 2, s / 2, s / 2 + math.cos(a) * rng.uniform(300, 800), s / 2 + math.sin(a) * rng.uniform(300, 800)),
                  fill=(70, 54, 34, 255), width=9)
    for i in range(520):
        r = math.sqrt(rng.random()) * 870
        a = rng.uniform(0, math.tau)
        cx, cy = s / 2 + math.cos(a) * r, s / 2 + math.sin(a) * r
        turn = a + rng.uniform(-1.2, 1.2)
        long, wide = rng.uniform(80, 135), rng.uniform(36, 62)
        along, across = (math.cos(turn), math.sin(turn)), (-math.sin(turn), math.cos(turn))
        light = rng.uniform(0.6, 1.2) * (0.72 + 0.4 * i / 520)
        green = (int(66 * light), int(104 * light), int(36 * light), 255)
        outline = []
        for k in range(16):
            u = k / 16 * math.tau
            along_by = math.cos(u) * long * 0.5
            across_by = math.sin(u) * wide * 0.5 * (1.0 - 0.45 * max(0.0, math.cos(u)) ** 3)
            outline.append((cx + along[0] * along_by + across[0] * across_by, cy + along[1] * along_by + across[1] * across_by))
        draw.polygon(outline, fill=green)
        vein = (int(96 * light), int(132 * light), int(56 * light), 255)
        draw.line((cx - along[0] * long * 0.5, cy - along[1] * long * 0.5, cx + along[0] * long * 0.45, cy + along[1] * long * 0.45),
                  fill=vein, width=4)
    finish(image.filter(ImageFilter.SMOOTH), os.path.join(out, "leaves.png"), (1024, 1024), (58, 92, 32))


# ------------------------------------------------------------------------------------------------ trees

class Shape:
    def __init__(self):
        self.verts, self.faces, self.uvs, self.normals, self.slots = [], [], [], [], []

    def vert(self, at, normal):
        self.verts.append(Vector(at))
        self.normals.append(Vector(normal).normalized())
        return len(self.verts) - 1

    def face(self, corners, uvs, slot):
        self.faces.append(corners)
        self.uvs.append(uvs)
        self.slots.append(slot)

    def tube(self, points, radii, sides, repeat=1.0):
        """a tapered limb through the points; bark repeats every 1.6 m"""
        rings, along = [], 0.0
        for i, p in enumerate(points):
            p = Vector(p)
            ahead = (Vector(points[min(i + 1, len(points) - 1)]) - Vector(points[max(i - 1, 0)])).normalized()
            side = ahead.orthogonal().normalized()
            other = ahead.cross(side)
            if i:
                along += (p - Vector(points[i - 1])).length
            ring = []
            for k in range(sides + 1):
                a = math.tau * k / sides
                out = side * math.cos(a) + other * math.sin(a)
                ring.append((self.vert(p + out * radii[i], out), (k / sides * repeat, along / 1.6)))
            rings.append(ring)
        for low, high in zip(rings, rings[1:]):
            for k in range(sides):
                quad = (low[k], low[k + 1], high[k + 1], high[k])
                self.face([q[0] for q in quad], [q[1] for q in quad], 0)

    def card(self, spine, half, sides, normal_from, slot, vee=0.0):
        """a bent strip along the spine carrying the whole picture; vee folds its edges down"""
        rows = []
        for i, p in enumerate(spine):
            u = i / (len(spine) - 1)
            row = []
            for j, v in ((-1, 0.0), (0, 0.5), (1, 1.0)):
                at = Vector(p) + sides * (j * half) + Vector((0, 0, -abs(j) * vee * half))
                normal = (at - Vector(normal_from)).normalized() + Vector((0, 0, 0.8))
                row.append((self.vert(at, normal), (u, v)))
            rows.append(row)
        for a, b in zip(rows, rows[1:]):
            for j in range(2):
                quad = (a[j], b[j], b[j + 1], a[j + 1])
                self.face([q[0] for q in quad], [q[1] for q in quad], slot)

    def save(self, path, name, materials):
        bpy.ops.wm.read_factory_settings(use_empty=True)
        mesh = bpy.data.meshes.new(name)
        mesh.from_pydata([tuple(v) for v in self.verts], [], self.faces)
        layer = mesh.uv_layers.new(name="UVMap")
        used = sorted(set(self.slots))
        for index in used:
            material = bpy.data.materials.new(materials[index])
            material.use_backface_culling = index == 0
            mesh.materials.append(material)
        for polygon, uvs, slot in zip(mesh.polygons, self.uvs, self.slots):
            polygon.material_index = used.index(slot)
            polygon.use_smooth = True
            for loop, uv in zip(polygon.loop_indices, uvs):
                layer.data[loop].uv = (uv[0], 1.0 - uv[1])
        mesh.normals_split_custom_set_from_vertices([tuple(n) for n in self.normals])
        thing = bpy.data.objects.new(name, mesh)
        bpy.context.scene.collection.objects.link(thing)
        bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", export_normals=True)
        print(name, sum(len(f) - 2 for f in self.faces), "triangles", flush=True)


def flat(angle):
    return Vector((math.cos(angle), math.sin(angle), 0))


def conifer(seed, fir):
    rng = random.Random(seed)
    shape = Shape()
    high = 16.5 if fir else 15.0
    bare = rng.uniform(1.2, 2.0) if fir else rng.uniform(3.6, 4.8)
    reach = 3.0 if fir else 3.3
    heights = [-0.3, 0.6, high * 0.35, high * 0.65, high * 0.85, high - 0.3]
    shape.tube([(0, 0, z) for z in heights], [0.34, 0.25, 0.19, 0.12, 0.07, 0.015], 8, 2.0)
    z, turn = bare, rng.uniform(0, math.tau)
    while z < high - 0.8:
        up = (z - bare) / (high - bare)
        around = 5 if up < 0.7 else 4
        turn += 2.4
        for k in range(around):
            a = turn + math.tau * k / around + rng.uniform(-0.3, 0.3)
            length = reach * (1.0 - up * 0.8) * rng.uniform(0.8, 1.12)
            foot = Vector((0, 0, z + rng.uniform(-0.25, 0.25)))
            rise = (0.12 + 0.5 * up) if fir else (0.3 * up - 0.02)
            droop = rng.uniform(0.2, 0.42) * (1.0 - up * 0.6)
            spine = [foot + flat(a) * length * t + Vector((0, 0, length * (rise * t - droop * t * t))) for t in (0.0, 0.5, 1.0)]
            side = Vector((-math.sin(a), math.cos(a), rng.uniform(-0.25, 0.25))).normalized()
            shape.card(spine, length * rng.uniform(0.30, 0.38), side, (0, 0, z - 1.0), 1, vee=0.35)
            if length > 1.2:  # a second, narrower spray hanging under the first fills the side view
                under = [p + Vector((0, 0, -0.18 - 0.25 * i)) for i, p in enumerate(spine)]
                shape.card(under, length * 0.2, Vector((0, 0, 1)), (0, 0, z - 1.0), 1)
        z += rng.uniform(0.42, 0.56) * (0.9 if fir else 1.05)
    for k in range(3):  # the leading shoot
        a = turn + math.tau * k / 3
        spine = [Vector((0, 0, high - 1.5)), Vector((0, 0, high - 0.75)) + flat(a) * 0.12, Vector((0, 0, high))]
        shape.card(spine, 0.42, flat(a), (0, 0, high - 1.5), 1)
    return shape


def broadleaf(seed):
    rng = random.Random(seed)
    shape = Shape()
    lean = Vector((rng.uniform(-0.25, 0.25), rng.uniform(-0.25, 0.25), 0))
    shape.tube([(0, 0, -0.3), (0, 0, 0.6), lean * 0.5 + Vector((0, 0, 3.4)), lean + Vector((0, 0, 6.4)), lean * 1.3 + Vector((0, 0, 8.8))],
               [0.42, 0.3, 0.22, 0.15, 0.05], 8, 2.0)
    centre = lean + Vector((0, 0, 8.2))
    tips = []
    for k in range(9):
        a = math.tau * k / 9 + rng.uniform(-0.4, 0.4)
        foot = lean * 0.7 + Vector((0, 0, rng.uniform(3.6, 7.6)))
        tip = foot + flat(a) * rng.uniform(1.9, 3.4) + Vector((0, 0, rng.uniform(1.2, 2.8)))
        shape.tube([foot, foot.lerp(tip, 0.5) + Vector((0, 0, 0.3)), tip], [0.11, 0.07, 0.02], 5)
        tips.append(tip)
    clumps = tips + [lean * 1.3 + Vector((0, 0, 10.3))]
    while len(clumps) < 84:
        way = Vector((rng.uniform(-1, 1), rng.uniform(-1, 1), rng.uniform(-1, 1)))
        if 0.3 < way.length <= 1.0:
            clumps.append(centre + Vector((way.x * 3.7, way.y * 3.7, way.z * 3.3)))
    for at in clumps:
        size = rng.uniform(0.6, 0.95)
        for _ in range(3):  # three cards through one point read as a clump from every side
            across = Vector((rng.uniform(-1, 1), rng.uniform(-1, 1), rng.uniform(-0.7, 0.7))).normalized()
            along = across.orthogonal().normalized()
            shape.card([at - along * size, at, at + along * size], size, across, centre, 2)
    return shape


def dead(seed):
    rng = random.Random(seed)
    shape = Shape()
    points = [Vector((0, 0, -0.3)), Vector((0, 0, 0.5))]
    for z in (2.8, 5.2, 7.2, 9.0):
        points.append(Vector((points[-1].x + rng.uniform(-0.25, 0.25), points[-1].y + rng.uniform(-0.25, 0.25), z)))
    shape.tube(points, [0.44, 0.3, 0.24, 0.17, 0.11, 0.03], 8, 2.0)

    def limb(foot, way, length, radius, depth):
        middle = foot + way * length * 0.5 + Vector((rng.uniform(-0.2, 0.2), rng.uniform(-0.2, 0.2), rng.uniform(-0.1, 0.25)))
        tip = foot + way * length + Vector((0, 0, length * 0.15))
        shape.tube([foot, middle, tip], [radius, radius * 0.6, radius * 0.15], 5 if depth else 4)
        if depth:
            for _ in range(2):
                new = (way + Vector((rng.uniform(-0.8, 0.8), rng.uniform(-0.8, 0.8), rng.uniform(-0.2, 0.9)))).normalized()
                limb(middle, new, length * 0.55, radius * 0.45, depth - 1)

    for k in range(7):
        a = k * 2.4 + rng.uniform(-0.5, 0.5)
        z = rng.uniform(3.0, 7.6)
        foot = points[3].lerp(points[4], max(0.0, min(1.0, (z - 5.2) / 2.0))) if z > 5.2 else points[2].lerp(points[3], (z - 2.8) / 2.4)
        limb(foot, (flat(a) + Vector((0, 0, rng.uniform(0.1, 0.8)))).normalized(), rng.uniform(1.1, 2.4), 0.11, 1)
    return shape


if __name__ == "__main__":
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    bark(out)
    needles(out)
    leaves(out)
    names = ["bark", "needles", "leaves"]
    for slot, shape in (("SM_tree_pine_01", conifer(3, False)), ("SM_tree_pine_02", conifer(9, False)),
                        ("SM_tree_fir_01", conifer(5, True)), ("SM_tree_fir_02", conifer(17, True)),
                        ("SM_tree_broadleaf_01", broadleaf(2)), ("SM_tree_broadleaf_02", broadleaf(8)),
                        ("SM_tree_dead_01", dead(4))):
        shape.save(os.path.join(out, slot + ".glb"), slot, names)

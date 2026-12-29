"""The wood you build with: a log that is not a perfect tube, a sawn end with its rings, and a stake
whittled to a point. Our own work (CC0). Each is the size of the engine shape it replaces (100 cm
across and long, about its middle), so the building code scales it the same way.

    python3.11 build_wood.py ../../ArtSource
"""
import math
import random
import sys

import bpy
import bmesh
import numpy as np
from mathutils import Vector
from PIL import Image

from build_heli import loft
from build_made import Model, smooth_noise, normal_from, textures, grained

SIDES = 18


def ring(z, radius, rng=None, rough=0.0, facets=None):
    out = []
    for k in range(SIDES):
        a = math.tau * k / SIDES
        r = radius * (1.0 + (rng.uniform(-rough, rough) if rng else 0.0))
        if facets:
            r *= facets[k]
        out.append(Vector((r * math.cos(a), r * math.sin(a), z)))
    return out


def around(model_add, rings, material, long=1.0, caps=False):
    """the side of a loft, with u running once round and v along (as the engine's cylinder has them)"""
    bm = bmesh.new()
    made = [[bm.verts.new(p) for p in r] for r in rings]
    layer = bm.loops.layers.uv.verify()
    for i, (a, b) in enumerate(zip(made, made[1:])):
        for k in range(SIDES):
            n = (k + 1) % SIDES
            face = bm.faces.new((a[k], a[n], b[n], b[k]))
            face.smooth = True
            uv = ((k / SIDES, a[k].co.z / long), ((k + 1) / SIDES, a[n].co.z / long),
                  ((k + 1) / SIDES, b[n].co.z / long), (k / SIDES, b[k].co.z / long))
            for loop, (u, v) in zip(face.loops, uv):
                loop[layer].uv = (u, v + 0.5)
    if caps:
        for verts in (list(reversed(made[0])), made[-1]):
            face = bm.faces.new(verts)
            for loop in face.loops:
                loop[layer].uv = (loop.vert.co.x + 0.5, loop.vert.co.y + 0.5)
    model_add.parts.append((bm, material))


def bark(out, size=512):
    """only seen until the photographed bark is imported: ridged brown"""
    rng = np.random.default_rng(5)
    warp = (smooth_noise(size, 8, rng) - 0.5) * 3.0
    u = np.arange(size)[None, :] / size
    ridge = np.abs(np.sin((u * 14 + warp) * math.pi)) ** 0.4
    shade = 0.45 + 0.55 * ridge + (smooth_noise(size, 120, rng) - 0.5) * 0.4
    picture = np.array((92, 66, 46), np.float32) * shade[..., None]
    return textures(out, "log_bark", Image.fromarray(np.clip(picture, 0, 255).astype(np.uint8), "RGB"),
                    normal_from(ridge * 0.8 + smooth_noise(size, 60, rng) * 0.3, 1.4), 0.92)


def rings_picture(out, size=512):
    """end grain: rings about an off-centre heart, saw marks, a split or two and the bark's edge"""
    rng = np.random.default_rng(9)
    y, x = (np.mgrid[0:size, 0:size] + 0.5) / size - 0.5
    warp = (smooth_noise(size, 6, rng) - 0.5) * 0.03
    r = np.hypot(x - 0.025, y + 0.018) + warp
    ring_at = np.abs(np.sin(r * 34 * math.pi)) ** 0.6
    shade = 0.72 + 0.28 * ring_at + (smooth_noise(size, 160, rng) - 0.5) * 0.25 - np.clip(0.09 - r, 0, 1) * 3
    shade += np.sin((x * 0.6 + y) * 260) * 0.025  # the saw's strokes
    angle = np.arctan2(y, x)
    for at, long in ((0.7, 0.34), (-2.3, 0.22), (2.6, 0.15)):
        split = (np.abs(np.angle(np.exp(1j * (angle - at)))) * r < 0.004 * (1 - r / long).clip(0)) & (r < long)
        shade = np.where(split, 0.3, shade)
    picture = np.array((196, 150, 96), np.float32) * shade[..., None]
    edge = (np.hypot(x, y) > 0.455)[..., None]
    picture = np.where(edge, np.array((78, 56, 40), np.float32) * (0.7 + smooth_noise(size, 90, rng))[..., None], picture)
    return textures(out, "end_grain", Image.fromarray(np.clip(picture, 0, 255).astype(np.uint8), "RGB"),
                    normal_from(ring_at * 0.15, 0.8), 0.75)


def log(out):
    rng = random.Random(3)
    model = Model()
    skin = model.look("bark", bark(out))
    rings = []
    for i in range(9):
        z = -0.5 + i / 8
        rings.append(ring(z, 0.485, rng, 0.0 if i in (0, 8) else 0.055))
    rings[0] = ring(-0.5, 0.49)
    rings[8] = ring(0.5, 0.49)
    around(model, rings, skin, caps=True)
    for z, a in ((-0.21, 0.9), (0.14, 3.6), (0.31, 5.2)):  # where branches were
        base = Vector((0.44 * math.cos(a), 0.44 * math.sin(a), z))
        tip = Vector((0.57 * math.cos(a), 0.57 * math.sin(a), z + 0.02))
        knot = bmesh.new()
        made = [[knot.verts.new(p + Vector((-math.sin(a) * math.cos(t) * s, math.cos(a) * math.cos(t) * s, math.sin(t) * s * 0.25)))
                 for t in (math.tau * k / 7 for k in range(7))] for p, s in ((base, 0.13), (tip, 0.07))]
        for k in range(7):
            knot.faces.new((made[0][k], made[0][(k + 1) % 7], made[1][(k + 1) % 7], made[1][k]))
        knot.faces.new(made[1])
        model.add(knot, skin, metres=0.6)
    model.save(out, "Props", "log")


def log_end(out):
    model = Model()
    grain = model.look("grain", rings_picture(out))
    around(model, [ring(-0.5, 0.5), ring(0.5, 0.5)], grain, caps=True)
    model.save(out, "Props", "log_end")


def spike(out):
    rng = random.Random(8)
    model = Model()
    wood = model.look("wood", grained(out, "stake", (176, 134, 84), 17, rough=0.75))
    facets = [rng.uniform(0.82, 1.0) for _ in range(SIDES)]
    rings = [ring(-0.5, 0.5, facets=None), ring(-0.22, 0.47, rng, 0.03), ring(0.12, 0.29, facets=facets),
             ring(0.38, 0.12, facets=facets), ring(0.5, 0.012)]
    bm = loft(rings)
    model.add(bm, wood, metres=1.0, uv=lambda p: (p.z + 0.5, math.atan2(p.y, p.x) / math.tau * 2))
    model.save(out, "Props", "spike")


if __name__ == "__main__":
    log(sys.argv[1])
    log_end(sys.argv[1])
    spike(sys.argv[1])

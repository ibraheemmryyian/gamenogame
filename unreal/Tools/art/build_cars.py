"""Abandoned cars made here (our own work, CC0): a saloon, a hatchback, a van and a pickup with real
glass, arches, wheels, lights and weathered paint, to stand among the covered ones. Writes
SM_car_<kind>_02 into unreal/ArtSource/Vehicles, at the sizes of the game's car table.

    python3.11 build_cars.py ../../ArtSource
"""
import math
import sys

import bpy
import bmesh
import numpy as np
from mathutils import Vector
from PIL import Image

from build_made import Model, at, box, tube, plain, textures, smooth_noise, normal_from

# kind -> length, half width, wheel radius, height (Vehicles/Rules/Z1CarData.cpp), paint, and the
# side view: (x, z) along the top of the body, nose at +x; `belt` is the bottom of the windows
CARS = {
    "car_sedan": dict(length=4.65, half=0.9, wheel=0.325, height=1.45, paint=(72, 92, 112), seed=2,
                      belt=[(2.32, 0.70), (2.12, 0.82), (1.05, 0.95), (-1.35, 1.0), (-2.2, 0.98), (-2.32, 0.80)],
                      roof=[(1.05, 0.95), (0.35, 1.43), (-0.75, 1.45), (-1.55, 1.0)], pillars=(0.18, -0.72)),
    "car_hatch": dict(length=4.05, half=0.87, wheel=0.31, height=1.49, paint=(128, 48, 40), seed=5,
                      belt=[(2.02, 0.70), (1.82, 0.83), (0.95, 0.96), (-1.85, 1.02), (-2.02, 0.85)],
                      roof=[(0.95, 0.96), (0.28, 1.47), (-1.35, 1.49), (-1.95, 1.03)], pillars=(0.05, -0.9)),
    "car_van": dict(length=5.1, half=0.97, wheel=0.345, height=2.02, paint=(184, 180, 168), seed=7,
                    belt=[(2.55, 0.85), (2.40, 1.05), (1.75, 1.22), (-2.45, 1.25), (-2.55, 1.1)],
                    roof=[(1.75, 1.22), (1.05, 1.96), (0.6, 2.02), (-2.42, 2.02), (-2.50, 1.26)], pillars=(0.75,), windows_to=0.75),
    "car_pickup": dict(length=5.45, half=0.98, wheel=0.385, height=1.8, paint=(98, 104, 76), seed=11,
                       belt=[(2.72, 0.90), (2.55, 1.10), (1.35, 1.18), (-2.68, 1.18), (-2.72, 1.0)],
                       roof=[(1.35, 1.18), (0.75, 1.78), (-0.35, 1.80), (-0.55, 1.19)], pillars=(0.15,), bed=-0.6),
}


def weathered(out, name, colour, seed, size=1024):
    """faded paint with dust along the bottom of each tile, rust in patches and scratches"""
    rng = np.random.default_rng(seed)
    base = np.array(colour, np.float32) * (1.0 + (smooth_noise(size, 4, rng) - 0.5) * 0.3 + (smooth_noise(size, 80, rng) - 0.5) * 0.1)[..., None]
    patches = smooth_noise(size, 6, rng) * 0.65 + smooth_noise(size, 40, rng) * 0.35
    rust = np.clip((patches - 0.69) * 6, 0, 1)
    speck = smooth_noise(size, 150, rng)
    brown = np.array((104, 58, 30), np.float32) * (0.6 + 0.8 * speck)[..., None]
    base = base * (1 - rust[..., None]) + brown * rust[..., None]
    dust = np.clip((smooth_noise(size, 5, rng) - 0.45) * 2, 0, 1)[..., None] * 0.55
    base = base * (1 - dust) + np.array((138, 122, 96), np.float32) * dust
    height = rust * (speck - 0.5) * 2.0
    return textures(out, name, Image.fromarray(np.clip(base, 0, 255).astype(np.uint8), "RGB"), normal_from(height, 0.6), 0.6)


def along(points, x):
    pts = sorted(points)
    return float(np.interp(x, [p[0] for p in pts], [p[1] for p in pts]))


def rounded(points, creases, steps=3):
    """more points on the curve through these; it keeps its corner at each crease"""
    out = []
    for s in range(len(points) - 1):
        p1, p2 = Vector(points[s]), Vector(points[s + 1])
        p0 = p1 * 2 - p2 if s in creases or s == 0 else Vector(points[s - 1])
        p3 = p2 * 2 - p1 if s + 1 in creases or s + 2 >= len(points) else Vector(points[s + 2])
        for i in range(steps):
            t = i / steps
            out.append(0.5 * (p1 * 2 + (p2 - p0) * t + (p0 * 2 - p1 * 5 + p2 * 4 - p3) * t * t + (p1 * 3 - p0 - p2 * 3 + p3) * t ** 3))
    out.append(Vector(points[-1]))
    return [(v.x, v.y) for v in out]


def car(out, kind):
    c = CARS[kind]
    half, r, length = c["half"], c["wheel"], c["length"]
    wheels = (length * 0.31, -length * 0.31)
    model = Model()
    paint = model.look("paint", weathered(out, kind + "_paint", c["paint"], c["seed"]))
    glass = model.look("glass", plain((34, 44, 48), 0.12, 0.5))
    trim = model.look("trim", plain((26, 27, 27), 0.75))
    rubber = model.look("rubber", plain((22, 22, 22), 0.92))
    steel = model.look("steel", plain((128, 128, 124), 0.45, 0.8))
    white = model.look("lamp", plain((214, 212, 200), 0.15, 0.3))
    red = model.look("tail", plain((112, 22, 18), 0.25))
    amber = model.look("amber", plain((176, 104, 20), 0.25))

    front, back = length / 2, -length / 2
    roof_x = sorted(p[0] for p in c["roof"])
    xs = {front, back, front - 0.05, back + 0.05} | {p[0] for p in c["belt"] + c["roof"]}
    xs |= {float(v) for v in np.arange(back, front, 0.085)}
    for w in wheels:
        xs |= {w + (r + 0.07) * math.cos(a) for a in np.linspace(0, math.pi, 13)}
    for p in c["pillars"]:
        xs |= {p - 0.045, p + 0.045}
    xs = sorted(v for v in xs if back <= v <= front)

    def ring(x):
        end = min(front - x, x - back)
        width = half * (1.0 - 0.10 * max(0.0, 1.0 - end / 0.55) ** 2)
        belt = along(c["belt"], x)
        roof = sum(along(c["roof"], x + d) for d in (-0.08, -0.04, 0.0, 0.04, 0.08)) / 5 if roof_x[0] <= x <= roof_x[-1] else belt
        low = 0.30 if end > 0.25 else 0.36
        for w in wheels:
            d = abs(x - w)
            if d < r + 0.07:
                low = max(low, r + math.sqrt(max((r + 0.07) ** 2 - d * d, 0.0)))
        low = min(low, belt - 0.12)
        mid = low + (belt - low) * 0.62
        side = [(0.0, min(low, 0.32)), (width * 0.62, min(low, 0.32)), (width * 0.965, low), (width, mid), (width * 0.955, belt)]
        if roof > belt + 0.05:
            top = width * 0.955 - (roof - belt) * 0.34
            side += [(top, roof - 0.055), (top - 0.09, roof), (0.0, roof + 0.025)]
        elif "bed" in c and x < c["bed"]:
            side += [(width * 0.87, belt + 0.01), (width * 0.85, belt - 0.46), (0.0, belt - 0.46)]
        else:
            side += [(width * 0.82, belt + 0.02), (width * 0.55, belt + 0.035), (0.0, belt + 0.045)]
        side = rounded(side, {1, 2, 4})
        full = side + [(-y, z) for y, z in reversed(side[1:-1])]
        return [Vector((x, y, z)) for y, z in full], roof - belt

    rings = [ring(x) for x in xs]
    skins = {key: bmesh.new() for key in (paint, glass, trim)}
    made = {key: {} for key in skins}

    def vert(key, i, k):
        if (i, k) not in made[key]:
            made[key][(i, k)] = skins[key].verts.new(rings[i][0][k])
        return made[key][(i, k)]

    n = len(rings[0][0])
    windows_back = c.get("windows_to", -99.0)
    for i in range(len(xs) - 1):
        (a, high_a), (b, high_b) = rings[i], rings[i + 1]
        mid = (xs[i] + xs[i + 1]) / 2
        cabin = max(high_a, high_b) > 0.06
        # windscreen and rear window: the stretches where the side view climbs and falls
        screen = roof_x[-2] + 0.01 < mid < roof_x[-1] - 0.05 or roof_x[0] + 0.05 < mid < roof_x[1] - 0.01
        pillar = any(abs(mid - p) < 0.045 for p in c["pillars"])
        for k in range(n):
            strip = min(k, n - 1 - k) // 3  # 0 underside .. 6 the middle of the top
            key = paint
            if strip <= 1:
                key = trim
            elif cabin and strip == 4 and min(high_a, high_b) > 0.12 and not pillar and mid > windows_back:
                key = glass                                   # side windows
            elif screen and cabin and strip == 6:
                key = glass
            face = [vert(key, i, k), vert(key, i, (k + 1) % n), vert(key, i + 1, (k + 1) % n), vert(key, i + 1, k)]
            if len({tuple(v.co) for v in face}) >= 3:
                try:
                    skins[key].faces.new(face)
                except ValueError:
                    pass
    for i, flip in ((0, False), (len(xs) - 1, True)):
        face = [vert(paint, i, k) for k in range(n)]
        skins[paint].faces.new(face if flip else list(reversed(face)))
    for key, bm in skins.items():
        # smooth where the panel curves, a crease where it turns
        bm.normal_update()
        sharp = [e for e in bm.edges if len(e.link_faces) == 2 and e.calc_face_angle(0.0) > math.radians(32)]
        bmesh.ops.split_edges(bm, edges=sharp)
        model.add(bm, key, metres=2.0, smooth=True)

    # bumpers, grille, lamps, plates
    wide = half * 0.9
    for x, s in ((front, 1), (back, -1)):
        low = along(c["belt"], x)
        model.add(box(0.16, wide * 2.04, 0.2, 0.05), trim, at=at(x - s * 0.04, 0, 0.43))
        for side in (-1, 1):
            lamp = white if s > 0 else red
            model.add(box(0.07, 0.34, 0.13, 0.025), lamp, at=at(x - s * 0.012, side * wide * 0.68, low - 0.13))
            model.add(box(0.075, 0.09, 0.10, 0.015), amber, at=at(x - s * 0.02, side * wide * 0.93, low - 0.13))
        model.add(box(0.02, 0.5, 0.12, 0.004), white, at=at(x + s * 0.045, 0, 0.44))
    model.add(box(0.05, wide * 0.8, 0.17, 0.012), trim, at=at(front - 0.008, 0, along(c["belt"], front) - 0.14))
    for i in range(4):
        model.add(box(0.02, wide * 0.76, 0.014), steel, at=at(front + 0.022, 0, along(c["belt"], front) - 0.2 + i * 0.038))

    # mirrors, handles, door seams
    screen = c["roof"][0][0]
    for side in (-1, 1):
        z = along(c["belt"], screen)
        model.add(box(0.09, 0.22, 0.13, 0.035), paint, metres=2.0, at=at(screen - 0.12, side * (half + 0.08), z + 0.08))
        model.add(tube([(screen - 0.12, side * half * 0.95, z), (screen - 0.12, side * (half + 0.03), z + 0.05)], [0.022, 0.02], sides=6), trim)
        seams = [screen - 0.05, c["pillars"][0]] + ([c["pillars"][1]] if len(c["pillars"]) > 1 else [c.get("bed", c["pillars"][0] - 1.0)])
        for x in seams:
            belt = along(c["belt"], x)
            model.add(tube([(x, side * half * 0.962, belt), (x, side * half * 1.006, 0.3 + (belt - 0.3) * 0.62),
                            (x, side * half * 0.978, 0.42)], [0.006, 0.006, 0.006], sides=4, closed=False), trim)
        for x in seams[1:]:
            model.add(box(0.14, 0.02, 0.035, 0.006), trim, at=at(x + 0.17, side * half * 0.996, along(c["belt"], x) - 0.14))

    # wheels: a rounded tyre, a dished rim, and the dark of the arch behind
    for x in wheels:
        for side in (-1, 1):
            y = side * (half - 0.13)
            flat = 0.9 if (c["seed"] + side + (x > 0)) % 3 == 0 else 1.0  # some have gone down
            rz = r * flat
            tyre = [(y - 0.12 * side, r * 0.80), (y - 0.11 * side, r * 0.96), (y - 0.05 * side, r),
                    (y + 0.07 * side, r), (y + 0.11 * side, r * 0.95), (y + 0.12 * side, r * 0.66)]
            model.add(tube([(x, p[0], rz) for p in tyre], [p[1] for p in tyre], sides=20, closed=False), rubber, smooth=True)
            model.add(tube([(x, y + 0.115 * side, rz), (x, y + 0.075 * side, rz)], [r * 0.67, r * 0.6], sides=20, closed=False), steel, smooth=True)
            model.add(tube([(x, y + 0.075 * side, rz), (x, y + 0.08 * side, rz)], [r * 0.6, 0.01], sides=20, closed=False), trim)
            for spoke in range(5):
                a = math.tau * spoke / 5 + side
                model.add(tube([(x, y + 0.095 * side, rz), (x + math.cos(a) * r * 0.62, y + 0.10 * side, rz + math.sin(a) * r * 0.62)],
                               [0.035, 0.026], sides=6), steel)
            model.add(tube([(x, y + 0.085 * side, rz), (x, y + 0.13 * side, rz)], [0.065, 0.045], sides=10), steel)
        model.add(box(r * 2.2, (half - 0.26) * 2, r * 1.8 - 0.34), trim, at=at(x, 0, (r * 1.8 + 0.34) / 2))
    model.save(out, "Vehicles", kind + "_02")


if __name__ == "__main__":
    for wanted in sys.argv[2:] or list(CARS):
        car(sys.argv[1], wanted)

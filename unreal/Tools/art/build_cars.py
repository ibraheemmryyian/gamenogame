"""Abandoned cars made here (our own work, CC0): a saloon, a hatchback, a van and a pickup with glass,
insides, arches, wheels, lights and weathered paint, to stand among the covered ones. Each kind comes
three ways: left standing (_02), crashed (_03) and burnt out (_04). Writes SM_car_<kind>_<way> into
unreal/ArtSource/Vehicles, at the sizes of the game's car table.

    python3.11 build_cars.py ../../ArtSource
"""
import math
import sys

import bpy
import bmesh
import numpy as np
from mathutils import Matrix, Vector
from PIL import Image, ImageDraw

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


# what has happened to each: rust and dust thresholds, broken windows, dents as (where along, side, up,
# reach, depth) in parts of the car, wheels gone soft (how many), and whether it burnt
WAYS = {
    "02": dict(rust=0.69, dust=0.55, mud=0.6, smashed={("side", 1, 0)}, dents=[(0.1, 1, 0.45, 0.5, 0.05)], soft=1),
    "03": dict(rust=0.64, dust=0.75, mud=1.0, smashed={("screen", 1), ("side", -1, 0), ("side", -1, 1), ("screen", 0)},
               dents=[(0.5, 1, 0.45, 0.9, 0.32), (0.45, 0, 0.75, 0.8, 0.14), (-0.2, -1, 0.5, 0.7, 0.12)], soft=2),
    "04": dict(rust=0.56, dust=0.22, mud=0.3, smashed="all", dents=[(0.3, 0, 1.0, 0.9, 0.1), (-0.2, 0, 1.0, 0.8, 0.07)], soft=0, burnt=True),
}
OTHER_PAINT = {"car_sedan": (150, 146, 136), "car_hatch": (62, 96, 72), "car_van": (70, 88, 116), "car_pickup": (138, 56, 40)}


def weathered(out, name, colour, seed, rust_from=0.69, dusty=0.55, size=1024, rough=0.6):
    """faded paint with dust along the bottom of each tile, rust in patches and scratches"""
    rng = np.random.default_rng(seed)
    base = np.array(colour, np.float32) * (1.0 + (smooth_noise(size, 4, rng) - 0.5) * 0.3 + (smooth_noise(size, 80, rng) - 0.5) * 0.1)[..., None]
    patches = smooth_noise(size, 6, rng) * 0.65 + smooth_noise(size, 40, rng) * 0.35
    rust = np.clip((patches - rust_from) * 6, 0, 1)
    speck = smooth_noise(size, 150, rng)
    brown = np.array((104, 58, 30), np.float32) * (0.6 + 0.8 * speck)[..., None]
    base = base * (1 - rust[..., None]) + brown * rust[..., None]
    dust = np.clip((smooth_noise(size, 5, rng) - 0.45) * 2, 0, 1)[..., None] * dusty
    base = base * (1 - dust) + np.array((138, 122, 96), np.float32) * dust
    height = rust * (speck - 0.5) * 2.0
    return textures(out, name, Image.fromarray(np.clip(base, 0, 255).astype(np.uint8), "RGB"), normal_from(height, 0.6), rough)


def cracked(out, name, seed, size=512):
    """dirty glass with a few stars of cracks"""
    rng = np.random.default_rng(seed)
    base = np.array((34, 44, 48), np.float32) * (0.85 + 0.3 * smooth_noise(size, 7, rng))[..., None]
    film = np.clip((smooth_noise(size, 4, rng) - 0.4) * 1.6, 0, 1)[..., None] * 0.45
    base = base * (1 - film) + np.array((112, 104, 88), np.float32) * film
    picture = Image.fromarray(np.clip(base, 0, 255).astype(np.uint8), "RGB")
    pen = ImageDraw.Draw(picture)
    for _ in range(3):
        centre = rng.random(2) * size
        for arm in range(9):
            a = math.tau * arm / 9 + rng.random() * 0.5
            at_now = centre.copy()
            for _ in range(5):
                a += rng.random() * 0.5 - 0.25
                on = at_now + np.array((math.cos(a), math.sin(a))) * size * 0.05
                pen.line([tuple(at_now), tuple(on)], fill=(150, 162, 164), width=1)
                at_now = on
    return textures(out, name, picture, normal_from(np.zeros((size, size)), 0.0), 0.14)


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


def inside(model, c, kind, looks, burnt):
    """what shows through a broken window: floor, dashboard, wheel, seats"""
    half, roof_x = c["half"], sorted(p[0] for p in c["roof"])
    seat, dark = looks
    front, back = roof_x[-1] - 0.05, max(roof_x[0] + 0.1, c.get("windows_to", -99.0), c.get("bed", -99.0))
    belt = along(c["belt"], 0.0)
    floor = 0.34
    model.add(box(front - back + 0.3, half * 1.84, 0.05), dark, at=at((front + back) / 2, 0, floor))
    model.add(box(0.34, half * 1.76, 0.24, 0.07), dark, at=at(front - 0.12, 0, belt - 0.14))
    wheel_at = (front - 0.36, half * 0.42, belt - 0.02)
    ring = [(wheel_at[0] + 0.07 * math.sin(a), wheel_at[1] + 0.17 * math.cos(a), wheel_at[2] + 0.15 * math.sin(a))
            for a in (math.tau * k / 12 for k in range(13))]
    model.add(tube(ring, [0.02] * len(ring), sides=6, closed=False), dark)
    model.add(tube([wheel_at, (front - 0.16, half * 0.42, belt - 0.12)], [0.03, 0.035], sides=6), dark)
    rows = [front - 0.95]
    if kind in ("car_sedan", "car_hatch"):
        rows.append(front - 1.75)
    for row, x in enumerate(rows):
        for y in ((-half * 0.45, half * 0.45) if row == 0 else (0.0,)):
            wide = 0.52 if row == 0 else half * 1.5
            thick = 0.05 if burnt else 0.14
            model.add(box(0.5, wide, thick, 0.04), seat, at=at(x, y, floor + 0.2))
            lean = Matrix.Rotation(math.radians(-14), 4, "Y")
            model.add(box(thick, wide, 0.62, 0.04), seat, at=at(x - 0.3, y, floor + 0.52) @ lean)
            if row == 0:
                model.add(box(thick * 0.8, 0.24, 0.16, 0.035), seat, at=at(x - 0.41, y, floor + 0.95))


def car(out, kind, way="02"):
    c = CARS[kind]
    w_ = WAYS[way]
    burnt = w_.get("burnt", False)
    rng = np.random.default_rng(c["seed"] * 31 + int(way))
    half, r, length = c["half"], c["wheel"], c["length"]
    wheels = (length * 0.31, -length * 0.31)
    model = Model()
    name = "%s_%s" % (kind, way)
    colour = OTHER_PAINT[kind] if way == "03" else c["paint"]
    if burnt:
        scorched = weathered(out, name + "_paint", (38, 33, 30), c["seed"] + 4, w_["rust"], w_["dust"], rough=0.85)
        paint = low_paint = model.look("paint", scorched)
    else:
        paint = model.look("paint", weathered(out, name + "_paint", colour, c["seed"] + int(way), w_["rust"], w_["dust"]))
        mud = tuple(int(a * (1 - 0.6 * w_["mud"]) + b * 0.6 * w_["mud"]) for a, b in zip(colour, (96, 74, 50)))
        low_paint = model.look("mud", weathered(out, name + "_mud", mud, c["seed"] + 9, 0.6, 0.9, size=512, rough=0.85))
    glass = model.look("glass", cracked(out, name + "_glass", c["seed"] + int(way))) if not burnt else None
    trim = model.look("trim", plain((26, 27, 27), 0.75))
    rubber = model.look("rubber", plain((22, 22, 22), 0.92))
    steel = model.look("steel", plain((96, 66, 46), 0.8, 0.4) if burnt else plain((128, 128, 124), 0.45, 0.8))
    white = model.look("lamp", plain((214, 212, 200), 0.15, 0.3)) if not burnt else trim
    red = model.look("tail", plain((112, 22, 18), 0.25)) if not burnt else trim
    amber = model.look("amber", plain((176, 104, 20), 0.25)) if not burnt else trim
    seat = model.look("seat", plain((84, 52, 34) if burnt else (70, 62, 52), 0.9))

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
    # dents: the body pushed in around a point, glass and all
    for along_, side, up, reach, depth in w_["dents"]:
        centre = Vector((along_ * length, side * half, up * c["height"]))
        for points, _ in rings:
            for v in points:
                f = max(0.0, 1.0 - (v - centre).length / reach) ** 1.5
                if f > 0:
                    inward = Vector((0, 0, c["height"] * 0.45)) - Vector((0, v.y, v.z))
                    if abs(along_) > 0.35:
                        inward.x = -math.copysign(1.0, along_)
                    v += inward.normalized() * depth * f * (0.6 + 0.8 * rng.random())

    def broken(window):
        return w_["smashed"] == "all" or window in w_["smashed"]

    skins = {key: bmesh.new() for key in (paint, low_paint, glass, trim) if key is not None}
    made = {key: {} for key in skins}
    liner, shards = bmesh.new(), bmesh.new()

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
            window = None
            if strip <= 1:
                key = trim
            elif strip == 2:
                key = low_paint
            elif cabin and strip == 4 and min(high_a, high_b) > 0.12 and not pillar and mid > windows_back:
                window = ("side", 1 if k < n / 2 else -1, sum(p > mid for p in c["pillars"]))
            elif screen and cabin and strip == 6:
                window = ("screen", 1 if mid > (roof_x[0] + roof_x[-1]) / 2 else 0)
            corners = [rings[i][0][k], rings[i][0][(k + 1) % n], rings[i + 1][0][(k + 1) % n], rings[i + 1][0][k]]
            if window:
                if broken(window):
                    if not burnt and rng.random() < 0.3:  # a jagged piece left in the frame
                        a, b = corners[0], corners[3]
                        tip = a.lerp(b, 0.5).lerp(corners[1].lerp(corners[2], 0.5), 0.15 + 0.35 * rng.random())
                        points = [shards.verts.new(q) for q in (a, b, tip)]
                        shards.faces.new(points)
                        shards.faces.new([shards.verts.new(q) for q in (b, a, tip)])
                    continue
                key = glass
            face = [vert(key, i, k), vert(key, i, (k + 1) % n), vert(key, i + 1, (k + 1) % n), vert(key, i + 1, k)]
            if len({tuple(v.co) for v in face}) >= 3:
                try:
                    skins[key].faces.new(face)
                except ValueError:
                    continue
                # the inside of the cabin, so a broken window does not show straight through
                if cabin and key != glass and strip >= 2 and roof_x[0] - 0.1 < mid < roof_x[-1] + 0.1:
                    middle = Vector((mid, 0, sum(q.z for q in corners) / 4))
                    middle.z = min(max(middle.z, 0.7), c["height"] - 0.35)
                    try:
                        liner.faces.new([liner.verts.new(q.lerp(Vector((q.x, middle.y, middle.z)), 0.03)) for q in corners])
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
    model.add(liner, trim, metres=1.0, inward=True)
    if shards.faces:
        model.add(shards, glass, metres=2.0)
    else:
        shards.free()
    inside(model, c, kind, (seat, trim), burnt)

    # bumpers, grille, lamps, plates
    wide = half * 0.9
    for x, s in ((front, 1), (back, -1)):
        low = along(c["belt"], x)
        model.add(box(0.16, wide * 2.04, 0.2, 0.05), trim, at=at(x - s * 0.04, 0, 0.43))
        for side in (-1, 1):
            lamp = white if s > 0 else red
            model.add(box(0.07, 0.34, 0.13, 0.025), lamp, at=at(x - s * 0.012, side * wide * 0.68, low - 0.13))
            model.add(box(0.075, 0.09, 0.10, 0.015), amber, at=at(x - s * 0.02, side * wide * 0.93, low - 0.13))
        if not burnt:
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

    # wheels: a rounded tyre, a dished rim, and the dark of the arch behind. A burnt car stands on its rims
    order = rng.permutation(4)
    for number, (x, side) in enumerate((x, side) for x in wheels for side in (-1, 1)):
        y = side * (half - 0.13)
        rz = r * (0.86 if order[number] < w_["soft"] else 1.0)
        if burnt:
            rz = r * 0.67
        else:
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
    for x in wheels:
        model.add(box(r * 2.2, (half - 0.26) * 2, r * 1.8 - 0.34), trim, at=at(x, 0, (r * 1.8 + 0.34) / 2))
    if burnt:  # down on the rims
        drop = Matrix.Translation((0, 0, -r * 0.3))
        for bm, _ in model.parts:
            for v in bm.verts:
                if not any((v.co.x - w) ** 2 + (v.co.z - r * 0.67) ** 2 < (r * 0.7) ** 2 and abs(v.co.y) > half - 0.3 for w in wheels):
                    v.co = drop @ v.co
    model.save(out, "Vehicles", name)


if __name__ == "__main__":
    for wanted in sys.argv[2:] or list(CARS):
        for way in WAYS:
            car(sys.argv[1], wanted, way)

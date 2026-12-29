"""What stands at the eight outer places (shared/places.js), made here: our own work (CC0). A crashed
aeroplane and a windsock at the airfield, an excavator and cut stone at the quarry, the motel's sign and
a drinks machine, the ironworks' chimney, pipes and scrap, a tractor, apples and hay at the orchards, a
boat and nets at Blackwater, a mast and dish at Kestrel, a water tower and bus stop at Millbrook.

    python3.11 build_places.py ../../ArtSource [name ...]

Writes SM_<name>.glb and .json into ArtSource/Props, pictures into ArtSource/_Textures. +X is the front.
"""
import math
import random
import sys

import bpy  # noqa: F401  (brings bmesh with it)
import bmesh
import numpy as np
from mathutils import Matrix, Vector

from build_made import Model, at, box, tube, plain, grained, textures, smooth_noise, normal_from, lump
from build_cars import weathered

OUT = ""
MADE = {}


def paint(model, name, colour, seed, rust=0.66, dust=0.5):
    if name not in model.looks:
        if name not in MADE:
            MADE[name] = weathered(OUT, "place_" + name, colour, seed, rust, dust, size=512, rough=0.65)
        return model.look(name, MADE[name])
    return model.look(name, model.looks[name])


def wood(model, name="wood", colour=(120, 96, 66), seed=3):
    if name not in MADE:
        MADE[name] = grained(OUT, "place_" + name, colour, seed, rough=0.85)
    return model.look(name, MADE[name])


def bar(model, material, a, b, thick, sides=6, metres=0.8):
    model.add(tube([a, b], [thick, thick], sides=sides), material, metres=metres)


def disc(model, material, centre, axis, radius, width, sides=18, metres=1.0):
    centre, axis = Vector(centre), Vector(axis).normalized()
    model.add(tube([centre - axis * width / 2, centre + axis * width / 2], [radius, radius], sides=sides), material, metres=metres, smooth=False)


def slab(model, material, corners, thick, metres=1.5):
    """a panel with four corners, given some thickness"""
    bm = bmesh.new()
    pts = [Vector(c) for c in corners]
    n = (pts[1] - pts[0]).cross(pts[3] - pts[0]).normalized() * thick / 2
    top = [bm.verts.new(p + n) for p in pts]
    low = [bm.verts.new(p - n) for p in pts]
    bm.faces.new(top)
    bm.faces.new(low[::-1])
    for i in range(4):
        bm.faces.new((top[i], low[i], low[(i + 1) % 4], top[(i + 1) % 4]))
    model.add(bm, material, metres=metres)


def wheel(model, rubber, hub, x, y, r, wide):
    z = r
    model.add(tube([(x, y - wide / 2, z), (x, y - wide * 0.38, z), (x, y + wide * 0.38, z), (x, y + wide / 2, z)],
                   [r * 0.86, r, r, r * 0.86], sides=20), rubber, smooth=True)
    disc(model, hub, (x, y, z), (0, 1, 0), r * 0.55, wide * 1.06, sides=14)
    disc(model, hub, (x, y, z), (0, 1, 0), r * 0.14, wide * 1.25, sides=8)


def wreck_plane(model, rng):
    skin = paint(model, "plane", (196, 192, 180), 41, 0.62, 0.55)
    stripe = paint(model, "stripe", (150, 44, 36), 42)
    dark = model.look("glass", plain((24, 32, 38), 0.15, 0.5))
    metal = model.look("metal", plain((74, 74, 72), 0.5, 0.8))
    # the fuselage, lying on its belly: nose at +x
    xs = [3.4, 3.15, 2.5, 1.2, -0.2, -1.8, -3.2, -4.2]
    radii = [0.18, 0.42, 0.62, 0.72, 0.68, 0.46, 0.27, 0.12]
    zs = [0.72, 0.72, 0.74, 0.80, 0.82, 0.86, 0.94, 1.02]
    model.add(tube([(x, 0, z) for x, z in zip(xs, zs)], radii, sides=16), skin, metres=2.0, smooth=True)
    model.add(tube([(3.02, 0, 0.72), (2.86, 0, 0.73)], [0.5, 0.56], sides=16, closed=False), stripe)
    for side in (-1, 1):
        for x0, x1, high in ((1.75, 1.05, 0.34), (0.9, 0.2, 0.32), (0.05, -0.55, 0.28)):
            slab(model, dark, [(x0, side * 0.69, 0.94), (x1, side * 0.70, 0.94), (x1, side * 0.60, 0.94 + high), (x0, side * 0.56, 0.94 + high)], 0.03)
    slab(model, dark, [(2.22, -0.42, 1.2), (2.22, 0.42, 1.2), (1.72, 0.36, 1.46), (1.72, -0.36, 1.46)], 0.04)
    # the high wing: one side still on, the other torn and resting on the ground
    slab(model, skin, [(1.55, 0.05, 1.55), (0.35, 0.05, 1.55), (0.5, 5.2, 1.72), (1.35, 5.2, 1.72)], 0.13)
    slab(model, stripe, [(1.36, 4.6, 1.705), (0.49, 4.6, 1.705), (0.5, 5.22, 1.725), (1.35, 5.22, 1.725)], 0.15)
    slab(model, skin, [(1.55, -0.3, 1.45), (0.35, -0.3, 1.45), (-0.4, -2.4, 0.72), (0.8, -2.4, 0.72)], 0.13)
    slab(model, skin, [(0.7, -2.7, 0.5), (-0.5, -2.7, 0.5), (-1.1, -5.0, 0.1), (-0.3, -5.0, 0.1)], 0.12)
    bar(model, metal, (0.9, 0.6, 0.6), (0.9, 2.6, 1.6), 0.05)
    # tail
    slab(model, skin, [(-3.2, 0, 1.1), (-4.25, 0, 1.08), (-4.65, 0, 2.45), (-4.1, 0, 2.45)], 0.09)
    slab(model, stripe, [(-4.0, 0, 2.1), (-4.53, 0, 2.1), (-4.65, 0, 2.46), (-4.1, 0, 2.46)], 0.11)
    for side in (-1, 1):
        slab(model, skin, [(-3.3, side * 0.12, 1.02), (-4.15, side * 0.1, 1.04), (-4.3, side * 1.8, 1.12), (-3.85, side * 1.8, 1.12)], 0.07)
    # the propeller, bent back, and a wheel that came off
    disc(model, metal, (3.5, 0, 0.72), (1, 0, 0), 0.14, 0.22, sides=12)
    for a, bend in ((1.3, 0.05), (3.4, -0.45), (5.5, -0.1)):
        slab(model, metal, [(3.5, -0.07 * math.sin(a), 0.72 + 0.07 * math.cos(a)), (3.5, 0.07 * math.sin(a), 0.72 - 0.07 * math.cos(a)),
                            (3.5 + bend, math.cos(a) * 1.0 + 0.04, 0.72 + math.sin(a) * 1.0), (3.5 + bend, math.cos(a) * 1.0 - 0.04, 0.72 + math.sin(a) * 1.0 + 0.1)], 0.025)
    rubber = model.look("rubber", plain((22, 22, 22), 0.92))
    model.add(tube([(2.3, 1.75, 0.02), (2.3, 1.75, 0.2)], [0.32, 0.32], sides=18), rubber)
    disc(model, metal, (2.3, 1.75, 0.12), (0, 0, 1), 0.16, 0.19)


def windsock(model, rng):
    steel = paint(model, "steel", (140, 140, 134), 5, 0.62, 0.4)
    orange = model.look("orange", plain((206, 92, 24), 0.8))
    white = model.look("white", plain((206, 202, 190), 0.8))
    bar(model, steel, (0, 0, 0), (0, 0, 5.2), 0.05, sides=8)
    disc(model, steel, (0, 0, 0.06), (0, 0, 1), 0.22, 0.12)
    points = [(0.05, 0, 5.1), (0.55, 0, 5.04), (1.0, 0, 4.86), (1.4, 0, 4.6), (1.72, 0, 4.28), (1.95, 0, 3.92)]
    radii = [0.24, 0.215, 0.19, 0.165, 0.14, 0.11]
    for i in range(5):
        model.add(tube(points[i:i + 2], radii[i:i + 2], sides=12, closed=False), orange if i % 2 == 0 else white, smooth=True)


def fuel_drums(model, rng):
    colours = [paint(model, "drum_red", (146, 46, 32), 11, 0.6), paint(model, "drum_blue", (44, 76, 118), 12, 0.6), paint(model, "drum_green", (74, 92, 60), 13, 0.58)]
    rim = model.look("rim", plain((60, 52, 46), 0.6, 0.6))
    for i, (x, y, lying) in enumerate(((0.35, 0.35, False), (-0.33, 0.3, False), (0.1, -0.35, False), (-0.75, -0.55, True))):
        colour = colours[i % 3]
        if lying:
            a, b = Vector((x, y - 0.44, 0.29)), Vector((x, y + 0.44, 0.29))
        else:
            a, b = Vector((x, y, 0.0)), Vector((x, y, 0.88))
        model.add(tube([a, b], [0.29, 0.29], sides=18), colour, metres=1.0)
        d = (b - a).normalized()
        for t in (0.02, 0.31, 0.57, 0.86):
            model.add(tube([a + d * t, a + d * (t + 0.022)], [0.305, 0.305], sides=18, closed=False), rim)
        disc(model, rim, b + d * 0.005, d, 0.05, 0.03, sides=8)


def excavator(model, rng):
    yellow = paint(model, "yellow", (204, 148, 24), 21, 0.64, 0.6)
    black = model.look("track", plain((34, 32, 30), 0.85, 0.3))
    steel = paint(model, "steel", (112, 108, 100), 5, 0.55, 0.55)
    glass = model.look("glass", plain((34, 46, 52), 0.12, 0.5))
    for side in (-1, 1):
        y = side * 0.95
        outline = [(-1.55, 0.45), (-1.3, 0.8), (1.3, 0.8), (1.55, 0.45), (1.3, 0.04), (-1.3, 0.04)]
        for (x0, z0), (x1, z1) in zip(outline, outline[1:] + outline[:1]):
            length = math.hypot(x1 - x0, z1 - z0)
            for k in range(int(length / 0.16) + 1):
                t = (k + 0.5) / (int(length / 0.16) + 1)
                x, z = x0 + (x1 - x0) * t, z0 + (z1 - z0) * t
                model.add(box(0.12, 0.5, 0.06), black, at=at(x, y, z, ry=-math.atan2(z1 - z0, x1 - x0)))
        for x in (-1.2, -0.4, 0.4, 1.2):
            disc(model, steel, (x, y, 0.42), (0, 1, 0), 0.31, 0.3)
        model.add(box(2.4, 0.2, 0.22), steel, at=at(0, y - side * 0.05, 0.42))
    model.add(box(1.5, 1.45, 0.3), steel, at=at(0, 0, 0.72))
    disc(model, black, (0, 0, 0.92), (0, 0, 1), 0.8, 0.14)
    model.add(box(2.5, 2.15, 0.7, 0.12), yellow, metres=2.0, at=at(-0.45, 0, 1.33))
    model.add(box(0.85, 2.25, 0.95, 0.3), yellow, metres=2.0, at=at(-1.7, 0, 1.45))   # counterweight
    for k in range(6):
        model.add(box(0.5, 0.02, 0.03), black, at=at(-1.1, -1.08, 1.12 + k * 0.08))
    # the cab, on the left of the boom: posts, roof, glass
    cx, cy = 0.45, 0.62
    for x in (cx - 0.65, cx + 0.65):
        for y in (cy - 0.42, cy + 0.42):
            bar(model, yellow, (x, y, 1.66), (x, y, 2.82), 0.045)
    model.add(box(1.44, 0.98, 0.1, 0.04), yellow, at=at(cx, cy, 2.86))
    model.add(box(1.28, 0.02, 1.02), glass, at=at(cx, cy + 0.42, 2.23))
    model.add(box(0.02, 0.8, 1.02), glass, at=at(cx - 0.65, cy, 2.23))
    model.add(box(0.3, 0.4, 0.1), black, at=at(cx - 0.3, cy, 1.95))
    model.add(box(0.08, 0.4, 0.55), black, at=at(cx - 0.45, cy, 2.22))
    bar(model, steel, (-1.3, -0.6, 1.7), (-1.3, -0.6, 2.45), 0.07, sides=8)
    # boom, stick and bucket, resting on the ground ahead
    boom = [(0.55, -0.35, 1.5), (1.7, -0.35, 3.0), (2.7, -0.35, 3.15), (3.7, -0.35, 2.4)]
    model.add(tube(boom, [0.2, 0.23, 0.21, 0.13], sides=4, squash=0.75), yellow, metres=2.0)
    model.add(tube([(3.6, -0.35, 2.55), (4.35, -0.35, 0.75)], [0.14, 0.1], sides=4), yellow, metres=2.0)
    for a, b in (((0.9, -0.1, 1.45), (1.9, -0.1, 2.75)), ((2.4, -0.35, 3.4), (3.6, -0.35, 2.85))):
        mid = Vector(a).lerp(Vector(b), 0.55)
        bar(model, steel, a, mid, 0.09, sides=8)
        bar(model, model.look("chrome", plain((170, 170, 166), 0.25, 1.0)), mid, b, 0.055, sides=8)
    profile = [(3.95, 0.75), (4.55, 0.85), (5.05, 0.45), (5.0, 0.04), (4.3, 0.04), (4.0, 0.35)]
    for (x0, z0), (x1, z1) in zip(profile[:-2] + profile[4:], profile[1:-1] + profile[5:] + profile[:1]):
        slab(model, steel, [(x0, -0.8, z0), (x1, -0.8, z1), (x1, 0.1, z1), (x0, 0.1, z0)], 0.05)
    for y in (-0.8, 0.1):
        slab(model, steel, [(3.95, y, 0.75), (4.55, y, 0.85), (5.0, y, 0.04), (4.3, y, 0.04)], 0.05)
    for k in range(5):
        model.add(tube([(4.98, -0.72 + k * 0.19, 0.06), (5.24, -0.72 + k * 0.19, 0.01)], [0.035, 0.004], sides=4), steel)


def stone_blocks(model, rng):
    rock = grained_rock(model)
    for x, y, z, sx, sy, sz, turn in ((0, -0.5, 0.35, 1.5, 0.8, 0.7, 0.03), (0.05, 0.5, 0.35, 1.45, 0.85, 0.7, -0.06),
                                      (-0.1, 0.0, 1.02, 1.3, 0.75, 0.62, 0.18), (1.25, 0.1, 0.26, 0.7, 0.6, 0.52, 0.5),
                                      (-1.2, -0.3, 0.2, 0.55, 0.7, 0.4, -0.3)):
        model.add(box(sx, sy, sz, 0.035), rock, metres=1.2, at=at(x, y, z, rz=turn))
    for _ in range(14):
        model.add(lump(rng, 0.3, 0.26, 0.2), rock, metres=1.0,
                  at=at(rng.uniform(-1.5, 1.6), rng.choice((-1, 1)) * rng.uniform(0.95, 1.3), 0.05, rz=rng.uniform(0, 6)))


def grained_rock(model):
    if "rock" not in MADE:
        r = np.random.default_rng(77)
        size = 512
        grain = smooth_noise(size, 9, r) * 0.5 + smooth_noise(size, 60, r) * 0.3 + smooth_noise(size, 220, r) * 0.2
        colour = np.array((150, 140, 124), np.float32) * (0.55 + 0.9 * grain)[..., None]
        from PIL import Image
        MADE["rock"] = textures(OUT, "place_rock", Image.fromarray(np.clip(colour, 0, 255).astype(np.uint8), "RGB"),
                                normal_from(grain, 4.0), 0.92)
    return model.look("rock", MADE["rock"])


LETTERS = {  # strokes in a 1 by 1.6 box
    "M": [[(0, 0), (0, 1.6), (0.5, 0.8), (1, 1.6), (1, 0)]],
    "O": [[(0.25, 0), (0, 0.3), (0, 1.3), (0.25, 1.6), (0.75, 1.6), (1, 1.3), (1, 0.3), (0.75, 0), (0.25, 0)]],
    "T": [[(0, 1.6), (1, 1.6)], [(0.5, 1.6), (0.5, 0)]],
    "E": [[(1, 1.6), (0, 1.6), (0, 0), (1, 0)], [(0, 0.85), (0.7, 0.85)]],
    "L": [[(0, 1.6), (0, 0), (1, 0)]],
    "B": [[(0, 0), (0, 1.6), (0.75, 1.6), (1, 1.35), (0.75, 0.85), (0, 0.85)], [(0.75, 0.85), (1, 0.45), (0.75, 0), (0, 0)]],
    "U": [[(0, 1.6), (0, 0.3), (0.25, 0), (0.75, 0), (1, 0.3), (1, 1.6)]],
    "S": [[(1, 1.4), (0.75, 1.6), (0.25, 1.6), (0, 1.35), (0.25, 0.9), (0.75, 0.75), (1, 0.35), (0.75, 0), (0.25, 0), (0, 0.2)]],
}


def lettering(model, material, word, height, centre_y, base_z, x, thick):
    scale = height / 1.6
    wide, gap = scale, scale * 0.35
    left = centre_y - (len(word) * wide + (len(word) - 1) * gap) / 2
    for i, letter in enumerate(word):
        for stroke in LETTERS[letter]:
            pts = [(x, left + i * (wide + gap) + u * scale, base_z + v * scale) for u, v in stroke]
            for a, b in zip(pts, pts[1:]):
                bar(model, material, a, b, thick, sides=6)


def motel_sign(model, rng):
    steel = paint(model, "steel", (112, 108, 100), 5, 0.55, 0.55)
    board = paint(model, "sign", (44, 78, 96), 31, 0.64, 0.45)
    pink = model.look("neon", plain((226, 80, 134), 0.3))
    white = model.look("letters", plain((222, 216, 196), 0.5))
    for y in (-0.9, 0.9):
        bar(model, steel, (0, y, 0), (0, y, 5.4), 0.09, sides=8)
    model.add(box(0.22, 3.6, 1.5, 0.05), board, metres=2.0, at=at(0, 0, 6.1))
    model.add(box(0.18, 2.4, 0.6, 0.03), board, metres=2.0, at=at(0, 0.2, 4.6))
    for face in (1, -1):
        word = "MOTEL" if face > 0 else "LETOM"  # mirrored in y on the back, so it reads from that side too
        x = face * 0.14
        if face > 0:
            lettering(model, pink, "MOTEL", 0.9, 0, 5.65, x, 0.035)
        else:
            mirrored(model, pink, "MOTEL", 0.9, 0, 5.65, x, 0.035)
        for a, b in (((x, -1.7, 5.45), (x, 1.7, 5.45)), ((x, -1.7, 6.75), (x, 1.7, 6.75)), ((x, -1.7, 5.45), (x, -1.7, 6.75)), ((x, 1.7, 5.45), (x, 1.7, 6.75))):
            bar(model, white, a, b, 0.025)
        for k in range(12):
            model.add(box(0.03, 0.08, 0.08, 0.02), white, at=at(x * 0.9, -0.85 + k * 0.19, 4.6 + (0.06 if k % 3 else -0.1)))
    slab(model, pink, [(0, -1.2, 4.6), (0, -1.7, 5.0), (0, -1.9, 4.6), (0, -1.7, 4.2)], 0.14)


def mirrored(model, material, word, height, centre_y, base_z, x, thick):
    scale = height / 1.6
    wide, gap = scale, scale * 0.35
    right = centre_y + (len(word) * wide + (len(word) - 1) * gap) / 2
    for i, letter in enumerate(word):
        for stroke in LETTERS[letter]:
            pts = [(x, right - i * (wide + gap) - u * scale, base_z + v * scale) for u, v in stroke]
            for a, b in zip(pts, pts[1:]):
                bar(model, material, a, b, thick, sides=6)


def vending_machine(model, rng):
    red = paint(model, "vend", (150, 36, 30), 33, 0.66, 0.4)
    dark = model.look("dark", plain((18, 20, 22), 0.7))
    steel = model.look("metal", plain((140, 140, 134), 0.4, 0.8))
    cans = [model.look("can%d" % i, plain(c, 0.35, 0.6)) for i, c in enumerate(((200, 40, 34), (40, 110, 160), (210, 160, 30), (60, 140, 70)))]
    model.add(box(0.12, 1.0, 1.9, 0.02), red, at=at(-0.34, 0, 0.95), metres=2.0)
    for y in (-0.46, 0.46):
        model.add(box(0.74, 0.08, 1.9, 0.02), red, at=at(0.03, y, 0.95), metres=2.0)
    model.add(box(0.74, 0.86, 0.14, 0.02), red, at=at(0.03, 0, 1.83), metres=2.0)
    model.add(box(0.74, 0.86, 0.5, 0.02), red, at=at(0.03, 0, 0.25), metres=2.0)
    model.add(box(0.02, 0.84, 1.26), dark, at=at(-0.27, 0, 1.13))
    model.add(box(0.08, 0.22, 1.26, 0.01), steel, at=at(0.37, 0.31, 1.13))
    model.add(box(0.03, 0.14, 0.2), dark, at=at(0.415, 0.31, 1.35))
    for row in range(4):
        z = 0.56 + row * 0.31
        model.add(box(0.5, 0.62, 0.015), steel, at=at(0.03, -0.11, z))
        for k in range(6):
            if rng.random() < 0.55:
                y = -0.37 + k * 0.104
                model.add(tube([(0.22, y, z + 0.008), (0.22, y, z + 0.13)], [0.033, 0.033], sides=10), cans[(row + k) % 4])
    for k in range(5):  # what is left of the front glass
        y = -0.4 + k * 0.13
        slab(model, model.look("shard", plain((120, 140, 144), 0.08, 0.6)), [(0.39, y, 0.5), (0.39, y + 0.1, 0.5), (0.39, y + 0.07, 0.56 + rng.random() * 0.25), (0.39, y + 0.04, 0.54)], 0.006)
    model.add(box(0.05, 0.6, 0.14, 0.01), dark, at=at(0.39, -0.1, 0.24))


def brickwork(model):
    if "brick" not in MADE:
        from PIL import Image
        r = np.random.default_rng(91)
        size = 512
        rows, per = 16, 6
        v = np.arange(size) * rows // size
        u = (np.arange(size)[None, :] * per / size + (v % 2)[:, None] * 0.5)
        tone = r.uniform(0.7, 1.15, (rows, per + 1))[v[:, None], u.astype(int) % (per + 1)]
        mortar = ((np.arange(size) % (size // rows)) < 4)[:, None] | ((u % 1.0) < 0.045)
        grain = smooth_noise(size, 90, r)
        colour = np.array((132, 66, 46), np.float32) * (tone * (0.8 + 0.4 * grain))[..., None]
        soot = np.clip((smooth_noise(size, 4, r) - 0.45) * 2, 0, 1)[..., None] * 0.6
        colour = colour * (1 - soot) + np.array((40, 36, 34), np.float32) * soot
        colour = np.where(mortar[..., None], np.array((128, 120, 106), np.float32) * (0.8 + 0.4 * grain)[..., None], colour)
        MADE["brick"] = textures(OUT, "place_brick", Image.fromarray(np.clip(colour, 0, 255).astype(np.uint8), "RGB"),
                                 normal_from((~mortar).astype(float) + grain * 0.3, 1.5), 0.9)
    return model.look("brick", MADE["brick"])


def chimney(model, rng):
    brick = brickwork(model)
    steel = paint(model, "steel", (112, 108, 100), 5, 0.55, 0.55)
    soot = model.look("soot", plain((20, 18, 17), 0.95))

    def round_wall(z0, z1, r0, r1, material):
        sides = 24
        bm = bmesh.new()
        rings = [[bm.verts.new((r * math.cos(math.tau * k / sides), r * math.sin(math.tau * k / sides), z)) for k in range(sides)]
                 for z, r in ((z0, r0), (z1, r1))]
        for k in range(sides):
            bm.faces.new((rings[0][k], rings[0][(k + 1) % sides], rings[1][(k + 1) % sides], rings[1][k]))
        circumference = math.tau * r0
        model.add(bm, material, uv=lambda p: ((math.atan2(p[1], p[0]) / math.tau) * round(circumference / 1.4), p[2] / 1.2))

    model.add(box(2.9, 2.9, 1.4, 0.06), brick, metres=1.2, at=at(0, 0, 0.7))
    round_wall(1.4, 14.0, 1.25, 0.82, brick)
    for z in (1.5, 6.0, 10.0, 13.7):
        r = 1.25 - (z - 1.4) / 12.6 * 0.43
        model.add(tube([(0, 0, z), (0, 0, z + 0.28)], [r + 0.08, r + 0.08], sides=24, closed=False), brick)
    disc(model, soot, (0, 0, 13.92), (0, 0, 1), 0.8, 0.04, sides=24)
    for k in range(40):
        z = 1.7 + k * 0.3
        r = 1.25 - (z - 1.4) / 12.6 * 0.43 + 0.1
        bar(model, steel, (r, -0.2, z), (r, 0.2, z), 0.016, sides=4)
    for y in (-0.2, 0.2):
        bar(model, steel, (1.36, y, 1.4), (0.93, y, 13.9), 0.022, sides=4)


def pipe_stack(model, rng):
    rust = paint(model, "pipe", (110, 84, 66), 51, 0.45, 0.4)
    dark = model.look("dark", plain((16, 14, 13), 0.95))
    wood_ = wood(model)
    for x, z in ((0, 0.0), (0, 0.0)):
        pass
    places = [(-0.76, 0.45), (0.0, 0.45), (0.76, 0.45), (-0.38, 1.1), (0.38, 1.1), (0.0, 1.75)]
    for y, z in places:
        shift = rng.uniform(-0.2, 0.2)
        a, b = Vector((-2.4 + shift, y, z)), Vector((2.4 + shift, y, z))
        model.add(tube([a, b], [0.37, 0.37], sides=18, closed=False), rust, metres=1.5, smooth=True)
        for end, way in ((a, 1), (b, -1)):
            model.add(tube([end, end + Vector((way * 0.3, 0, 0))], [0.31, 0.31], sides=18, closed=False), dark)
            model.add(tube([end, end + Vector((way * 0.002, 0, 0))], [0.37, 0.31], sides=18, closed=False), rust)
    for x in (-1.6, 1.6):
        model.add(box(0.18, 2.6, 0.09), wood_, at=at(x, 0, 0.045))
        for y in (-1.22, 1.22):
            model.add(box(0.16, 0.14, 0.34), wood_, at=at(x, y, 0.2))


def scrap_heap(model, rng):
    rusts = [paint(model, "scrap_a", (110, 84, 66), 52, 0.45, 0.4), paint(model, "scrap_b", (96, 104, 100), 53, 0.55, 0.5),
             paint(model, "scrap_c", (150, 100, 40), 54, 0.5, 0.45)]
    black = model.look("rubber", plain((22, 22, 22), 0.92))
    for k in range(90):
        a, d = rng.uniform(0, 6.28), rng.random() ** 0.7 * 1.7
        x, y = math.cos(a) * d, math.sin(a) * d
        z = max(0.05, (1.0 - d / 1.8) * 1.25 * rng.uniform(0.4, 1.0))
        material = rusts[k % 3]
        turn = at(x, y, z, rx=rng.uniform(-0.8, 0.8), ry=rng.uniform(-0.8, 0.8), rz=rng.uniform(0, 6))
        kind = k % 5
        if kind == 0:
            model.add(box(rng.uniform(0.5, 1.2), rng.uniform(0.3, 0.8), 0.03), material, at=turn)
        elif kind == 1:
            model.add(tube([turn @ Vector((-0.7, 0, 0)), turn @ Vector((0.7, 0, 0))], [0.05, 0.05], sides=8), material)
        elif kind == 2:
            model.add(box(rng.uniform(0.2, 0.5), rng.uniform(0.2, 0.4), rng.uniform(0.15, 0.3), 0.03), material, at=turn)
        elif kind == 3:
            model.add(box(rng.uniform(0.8, 1.4), 0.09, 0.09), material, at=turn)
        else:
            ring = [turn @ Vector((0.26 * math.cos(t), 0.26 * math.sin(t), 0)) for t in (math.tau * i / 14 for i in range(15))]
            model.add(tube(ring, [0.09] * 15, sides=8, closed=False), black if k % 10 == 4 else material, smooth=True)


def tractor(model, rng):
    green = paint(model, "tractor", (52, 110, 54), 61, 0.63, 0.6)
    rubber = model.look("rubber", plain((22, 22, 22), 0.92))
    hub = paint(model, "hub", (190, 158, 50), 62, 0.6, 0.55)
    black = model.look("dark", plain((26, 26, 25), 0.7, 0.4))
    for side in (-1, 1):
        wheel(model, rubber, hub, -0.75, side * 0.82, 0.78, 0.4)
        wheel(model, rubber, hub, 1.35, side * 0.66, 0.44, 0.24)
        for k in range(16):  # tread bars
            a = math.tau * k / 16
            model.add(box(0.09, 0.4, 0.05), rubber, at=at(-0.75 + 0.79 * math.cos(a), side * 0.82, 0.78 + 0.79 * math.sin(a), ry=-a + math.pi / 2 + side * 0.0))
        arc = [(-0.75 + 0.9 * math.cos(a), 0.9 * math.sin(a) + 0.78) for a in np.linspace(0.35, 2.6, 8)]
        for (x0, z0), (x1, z1) in zip(arc, arc[1:]):
            slab(model, green, [(x0, side * 0.56, z0), (x1, side * 0.56, z1), (x1, side * 1.06, z1), (x0, side * 1.06, z0)], 0.04)
    model.add(box(2.3, 0.5, 0.42, 0.06), black, at=at(0.3, 0, 0.72))
    model.add(box(1.15, 0.62, 0.55, 0.12), green, metres=1.5, at=at(1.05, 0, 1.18))
    for k in range(7):
        model.add(box(0.015, 0.5, 0.025), black, at=at(1.63, 0, 0.98 + k * 0.065))
    model.add(box(0.5, 0.8, 0.3, 0.06), green, metres=1.5, at=at(0.25, 0, 1.08))
    bar(model, black, (1.0, 0.15, 1.45), (1.0, 0.15, 2.25), 0.055, sides=8)
    wheel_at = Vector((0.0, 0, 1.5))
    bar(model, black, (0.3, 0, 1.2), wheel_at, 0.025)
    ring = [wheel_at + Vector((0.1 * math.sin(a), 0.2 * math.cos(a), 0.17 * math.sin(a))) for a in (math.tau * k / 14 for k in range(15))]
    model.add(tube(ring, [0.018] * 15, sides=6, closed=False), black)
    model.add(box(0.34, 0.4, 0.08, 0.03), black, at=at(-0.55, 0, 1.28))
    model.add(box(0.08, 0.4, 0.4, 0.03), black, at=at(-0.72, 0, 1.5, ry=-0.2))
    for y in (-0.5, 0.5):
        bar(model, black, (-0.9, y, 1.1), (-0.9, y, 2.6), 0.035)
    bar(model, black, (-0.9, -0.5, 2.6), (-0.9, 0.5, 2.6), 0.035)


def apple_crates(model, rng):
    wood_ = wood(model)
    apples = [model.look("apple_red", plain((150, 34, 30), 0.4)), model.look("apple_green", plain((128, 140, 44), 0.4))]

    def crate(x, y, z, turn, filled):
        m = at(x, y, z, rz=turn)
        for h in (0.05, 0.16, 0.27):
            for s in (-1, 1):
                model.add(box(0.66, 0.02, 0.08), wood_, at=m @ at(0, s * 0.24, h))
                model.add(box(0.02, 0.46, 0.08), wood_, at=m @ at(s * 0.32, 0, h))
        model.add(box(0.64, 0.48, 0.02), wood_, at=m @ at(0, 0, 0.02))
        for sx in (-1, 1):
            for sy in (-1, 1):
                model.add(box(0.045, 0.045, 0.33), wood_, at=m @ at(sx * 0.3, sy * 0.22, 0.165))
        if filled:
            for i in range(6):
                for j in range(4):
                    bm = bmesh.new()
                    bmesh.ops.create_icosphere(bm, subdivisions=1, radius=0.052)
                    model.add(bm, apples[(i * 7 + j * 3) % 5 == 0], smooth=True,
                              at=m @ at(-0.25 + i * 0.1 + rng.uniform(-0.01, 0.01), -0.17 + j * 0.113, 0.28 + rng.uniform(-0.02, 0.025)))

    crate(0.0, -0.3, 0.0, 0.05, False)
    crate(0.0, -0.3, 0.33, -0.08, True)
    crate(0.05, 0.3, 0.0, -0.1, True)
    crate(0.7, 0.05, 0.0, 1.4, True)


def hay_bales(model, rng):
    if "hay" not in MADE:
        from PIL import Image
        r = np.random.default_rng(63)
        size = 512
        streaks = smooth_noise(size, 130, r) * 0.6 + smooth_noise(size, 250, r) * 0.4
        lines = np.abs(np.sin((np.arange(size)[:, None] / size * 40 + (smooth_noise(size, 12, r) - 0.5) * 6) * math.pi))
        shade = 0.55 + 0.6 * streaks + 0.2 * lines
        colour = np.array((146, 122, 72), np.float32) * shade[..., None]
        damp = np.clip((smooth_noise(size, 5, r) - 0.45) * 2.2, 0, 1)[..., None] * 0.55     # weathered brown where the rain sat
        colour = colour * (1 - damp) + np.array((84, 68, 44), np.float32) * damp
        MADE["hay"] = textures(OUT, "place_hay", Image.fromarray(np.clip(colour, 0, 255).astype(np.uint8), "RGB"),
                               normal_from(streaks + lines * 0.5, 3.0), 0.95)
    hay = model.look("hay", MADE["hay"])
    twine = model.look("twine", plain((80, 68, 44), 0.9))
    for y, z, turn in ((-0.66, 0.6, 0.04), (0.66, 0.6, -0.05), (0.0, 1.62, 0.1)):
        axis = Vector((math.cos(turn), math.sin(turn), 0))
        c = Vector((rng.uniform(-0.1, 0.1), y, z))
        model.add(tube([c - axis * 0.6, c - axis * 0.52, c + axis * 0.52, c + axis * 0.6], [0.5, 0.6, 0.6, 0.5], sides=20), hay, metres=1.0, smooth=True)
        for off in (-0.25, 0.25):
            model.add(tube([c + axis * off, c + axis * (off + 0.025)], [0.607, 0.607], sides=20, closed=False), twine)


def rowboat(model, rng):
    planks = wood(model, "boat", (96, 84, 70), 8)
    blue = paint(model, "boat_paint", (64, 108, 128), 64, 0.62, 0.45)
    xs = [-1.7, -1.2, -0.4, 0.4, 1.1, 1.65, 1.95]
    half = [0.52, 0.66, 0.74, 0.72, 0.55, 0.28, 0.03]
    keel = [0.14, 0.04, 0.0, 0.0, 0.03, 0.12, 0.3]
    top = [0.55, 0.52, 0.5, 0.5, 0.54, 0.6, 0.68]
    bm_out, bm_in = bmesh.new(), bmesh.new()

    def ring(bm, i, inset):
        w, k, t = max(half[i] - inset, 0.01), keel[i] + inset, top[i]
        pts = [(-w, t), (-w * 0.92, k + (t - k) * 0.45), (-w * 0.55, k + 0.03), (0, k), (w * 0.55, k + 0.03), (w * 0.92, k + (t - k) * 0.45), (w, t)]
        return [bm.verts.new((xs[i], y, z)) for y, z in pts]

    for bm, inset in ((bm_out, 0.0), (bm_in, 0.045)):
        rings = [ring(bm, i, inset) for i in range(len(xs))]
        for a, b in zip(rings, rings[1:]):
            for k in range(6):
                bm.faces.new((a[k], a[k + 1], b[k + 1], b[k]))
        bm.faces.new(rings[0])
    model.add(bm_out, blue, metres=1.2, smooth=True)
    model.add(bm_in, planks, metres=1.2, smooth=True, inward=True)
    for side in (-1, 1):
        rail = [(xs[i], side * half[i], top[i]) for i in range(len(xs))]
        model.add(tube(rail, [0.035] * len(rail), sides=6), planks)
    for x, w in ((-1.15, 0.64), (-0.1, 0.72), (0.95, 0.56)):
        model.add(box(0.22, w * 2 - 0.06, 0.035), planks, at=at(x, 0, 0.36))
    for side in (-1, 1):
        bar(model, planks, (-1.1, side * 0.45, 0.4), (0.9, side * 0.2, 0.42), 0.022)
        model.add(box(0.42, 0.13, 0.015), planks, at=at(1.1, side * 0.18, 0.42, rz=-side * 0.12))


def net_rack(model, rng):
    pole = wood(model)
    cord = model.look("net", plain((92, 96, 78), 0.95))
    float_ = model.look("float", plain((180, 84, 30), 0.6))
    for y in (-1.4, 1.4):
        bar(model, pole, (-0.35, y, 0), (0, y, 1.85), 0.05)
        bar(model, pole, (0.35, y, 0), (0, y, 1.85), 0.05)
    bar(model, pole, (0, -1.55, 1.82), (0, 1.55, 1.82), 0.045)
    ys = [-1.25 + i * 0.14 for i in range(19)]
    drop = [1.8 - 1.25 * (0.75 + 0.25 * math.sin(i * 0.9) * math.sin(i * 0.33 + 1)) for i in range(len(ys))]
    for i, y in enumerate(ys):
        bar(model, cord, (0.05, y, 1.8), (0.12, y, drop[i]), 0.006, sides=3)
    for k in range(1, 8):
        t = k / 8
        pts = [(0.05 + 0.07 * t, y, 1.8 + (drop[i] - 1.8) * t) for i, y in enumerate(ys)]
        model.add(tube(pts, [0.006] * len(pts), sides=3, closed=False), cord)
    for i in range(1, 19, 4):
        bm = bmesh.new()
        bmesh.ops.create_icosphere(bm, subdivisions=2, radius=0.09)
        model.add(bm, float_, smooth=True, at=at(0.13, ys[i], drop[i]))


def radio_mast(model, rng):
    red = paint(model, "mast_red", (150, 46, 34), 71, 0.66, 0.3)
    white = paint(model, "mast_white", (196, 192, 182), 72, 0.64, 0.3)
    dish = model.look("dish", plain((190, 188, 178), 0.5, 0.3))
    height, sections = 18.0, 9

    def corner(k, z):
        half = 0.85 - 0.62 * z / height
        return Vector(((1, 1, -1, -1)[k] * half, (1, -1, -1, 1)[k] * half, z))

    for s in range(sections):
        z0, z1 = height * s / sections, height * (s + 1) / sections
        material = red if s % 2 == 0 else white
        for k in range(4):
            bar(model, material, corner(k, z0), corner(k, z1), 0.04, sides=4)
            bar(model, material, corner(k, z1), corner((k + 1) % 4, z1), 0.022, sides=3)
            bar(model, material, corner(k, z0), corner((k + 1) % 4, z1), 0.018, sides=3)
    bar(model, white, (0, 0, height), (0, 0, height + 2.6), 0.03)
    for z, a in ((height - 0.6, 0.3), (height - 2.6, 2.4), (height - 4.3, 4.4)):
        out = Vector((math.cos(a), math.sin(a), 0)) * 0.6
        model.add(box(0.12, 0.28, 0.9, 0.03), dish, at=at(out.x, out.y, z, rz=a))
        bar(model, white, (0, 0, z), (out.x, out.y, z), 0.02)
    model.add(box(2.0, 2.0, 0.18, 0.03), model.look("base", plain((104, 100, 92), 0.95)), at=at(0, 0, 0.09))


def satellite_dish(model, rng):
    white = paint(model, "dish_white", (188, 186, 176), 73, 0.68, 0.45)
    steel = paint(model, "steel", (112, 108, 100), 5, 0.55, 0.55)
    model.add(box(1.0, 1.0, 0.2, 0.04), steel, at=at(0, 0, 0.1))
    bar(model, steel, (0, 0, 0.2), (0, 0, 1.45), 0.13, sides=10)
    tilt = Matrix.Translation((0.15, 0, 1.75)) @ Matrix.Rotation(math.radians(48), 4, "Y")
    sides, rings = 24, 5
    for flip, depth in ((False, 0.0), (True, -0.03)):
        bm = bmesh.new()
        layers = [[bm.verts.new(tilt @ Vector((math.cos(math.tau * k / sides) * r, math.sin(math.tau * k / sides) * r, 0.32 * r * r + depth)))
                   for k in range(sides)] for r in (0.06 + 1.19 * i / rings for i in range(rings + 1))]
        for a, b in zip(layers, layers[1:]):
            for k in range(sides):
                face = (a[k], a[(k + 1) % sides], b[(k + 1) % sides], b[k])
                bm.faces.new(face[::-1] if flip else face)
        model.add(bm, white, metres=2.0, smooth=True, inward=flip)
    feed = tilt @ Vector((0, 0, 0.95))
    for a in (0.5, 2.6, 4.7):
        bar(model, steel, tilt @ Vector((math.cos(a) * 1.2, math.sin(a) * 1.2, 0.46)), feed, 0.015, sides=4)
    model.add(box(0.14, 0.14, 0.18, 0.02), steel, at=at(*feed))


def water_tower(model, rng):
    steel = paint(model, "tower_leg", (104, 96, 84), 74, 0.5, 0.45)
    tank = paint(model, "tank", (156, 164, 150), 75, 0.62, 0.45)
    legs = [(1, 1), (1, -1), (-1, -1), (-1, 1)]

    def leg(k, z):
        half = 1.9 - 0.55 * z / 8.0
        return Vector((legs[k][0] * half, legs[k][1] * half, z))

    for k in range(4):
        bar(model, steel, leg(k, 0), leg(k, 8.0), 0.1, sides=6)
        model.add(box(0.5, 0.5, 0.16), steel, at=at(leg(k, 0).x, leg(k, 0).y, 0.08))
        for z0, z1 in ((0.3, 2.8), (2.8, 5.4), (5.4, 7.9)):
            bar(model, steel, leg(k, z0), leg((k + 1) % 4, z1), 0.028, sides=4)
            bar(model, steel, leg((k + 1) % 4, z0), leg(k, z1), 0.028, sides=4)
            bar(model, steel, leg(k, z1), leg((k + 1) % 4, z1), 0.04, sides=4)
    model.add(tube([(0, 0, 7.9), (0, 0, 8.3), (0, 0, 10.9)], [1.6, 2.1, 2.1], sides=24), tank, metres=2.5)
    model.add(tube([(0, 0, 10.9), (0, 0, 12.0)], [2.25, 0.12], sides=24), steel, metres=2.0)
    for z in (8.45, 9.6, 10.75):
        model.add(tube([(0, 0, z), (0, 0, z + 0.09)], [2.13, 2.13], sides=24, closed=False), steel)
    for k in range(30):
        bar(model, steel, (2.28, -0.2, 0.4 + k * 0.33), (2.28, 0.2, 0.4 + k * 0.33), 0.016, sides=4)
    for y in (-0.2, 0.2):
        bar(model, steel, (2.28, y, 0), (2.28, y, 10.6), 0.025, sides=4)


def bus_stop(model, rng):
    frame = paint(model, "stop", (58, 86, 70), 76, 0.64, 0.4)
    glass = model.look("glass", plain((60, 78, 82), 0.12, 0.5))
    wood_ = wood(model)
    sign = paint(model, "stop_sign", (44, 70, 130), 77, 0.68, 0.3)
    for x, y in ((-0.6, -1.45), (-0.6, 1.45), (0.5, -1.45), (0.5, 1.45)):
        bar(model, frame, (x, y, 0), (x, y, 2.35), 0.035)
    model.add(box(1.45, 3.2, 0.07, 0.02), frame, at=at(-0.02, 0, 2.4, ry=-0.06))
    for y in (-0.72, 0.72):
        if y < 0:
            model.add(box(0.02, 1.36, 1.5), glass, at=at(-0.6, y, 1.35))
        else:  # one pane is out: a piece of it left in the corner
            slab(model, glass, [(-0.6, 0.05, 0.6), (-0.6, 1.4, 0.6), (-0.6, 1.4, 1.5), (-0.6, 0.8, 0.95)], 0.02)
        for z in (0.6, 2.1):
            bar(model, frame, (-0.6, y - 0.72, z), (-0.6, y + 0.72, z), 0.02)
    for x in (-0.42, -0.26, -0.1):
        model.add(box(0.12, 2.3, 0.035), wood_, at=at(x, 0, 0.48))
    for y in (-1.0, 0.0, 1.0):
        bar(model, frame, (-0.27, y, 0), (-0.27, y, 0.46), 0.03)
    bar(model, frame, (0.75, 1.75, 0), (0.75, 1.75, 2.5), 0.03)
    model.add(box(0.05, 0.55, 0.55, 0.1), sign, at=at(0.75, 1.75, 2.75))
    lettering(model, model.look("letters", plain((222, 216, 196), 0.5)), "BUS", 0.16, 1.75, 2.67, 0.785, 0.01)


THINGS = {f.__name__: f for f in (wreck_plane, windsock, fuel_drums, excavator, stone_blocks, motel_sign, vending_machine,
                                  chimney, pipe_stack, scrap_heap, tractor, apple_crates, hay_bales, rowboat, net_rack,
                                  radio_mast, satellite_dish, water_tower, bus_stop)}


def main():
    global OUT
    OUT = sys.argv[1]
    for name in sys.argv[2:] or list(THINGS):
        model = Model()
        THINGS[name](model, random.Random(name))
        model.save(OUT, "Props", name)


if __name__ == "__main__":
    main()

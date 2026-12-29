"""The drop helicopter, made here (our own work, CC0), and the supply crate with its own lid, from a
CC0 scan. Writes SM_helicopter, SM_helicopter_rotor, SM_supply_crate and SM_supply_crate_lid into
unreal/ArtSource/Props. Sizes are those of the shapes Events/Z1EventsModule.cpp draws without them.

    python3.11 build_heli.py <sources> ../../ArtSource
"""
import json
import math
import os
import sys
import tempfile

import bpy
import bmesh
import numpy as np
from mathutils import Matrix, Vector
from PIL import Image

import build_props as props
from build_made import Model, at, box, tube, plain, textures, smooth_noise, normal_from

# along the body: x, half width, belly height, roof height
STATIONS = [(4.45, 0.06, 1.42, 1.62), (4.20, 0.55, 1.02, 2.05), (3.55, 0.92, 0.76, 2.50), (2.55, 1.13, 0.65, 2.88),
            (0.60, 1.18, 0.60, 3.02), (-1.70, 1.14, 0.64, 2.98), (-2.70, 0.78, 0.98, 2.82), (-3.70, 0.36, 1.68, 2.56),
            (-6.20, 0.24, 1.96, 2.52), (-8.60, 0.14, 2.16, 2.50)]
ROUND = 28


def section(x):
    for (x0, w0, b0, t0), (x1, w1, b1, t1) in zip(STATIONS, STATIONS[1:]):
        if x1 <= x <= x0:
            f = (x0 - x) / (x0 - x1)
            return w0 + (w1 - w0) * f, b0 + (b1 - b0) * f, t0 + (t1 - t0) * f
    raise ValueError(x)


def skin(x, angle, out=0.0):
    """a point on the body (angle 0 is the right-hand side, a quarter turn is the roof), `out` metres proud of it"""
    w, low, high = section(x)
    w, h, mid = w + out, (high - low) / 2 + out, (high + low) / 2
    c, s = math.cos(angle), math.sin(angle)
    return Vector((x, w * math.copysign(abs(c) ** 0.6, c), mid + h * math.copysign(abs(s) ** 0.6, s)))


def loft(rings, cap=True):
    bm = bmesh.new()
    made = [[bm.verts.new(p) for p in ring] for ring in rings]
    for a, b in zip(made, made[1:]):
        for k in range(len(a)):
            bm.faces.new((a[k], a[(k + 1) % len(a)], b[(k + 1) % len(b)], b[k]))
    if cap:
        bm.faces.new(made[0])
        bm.faces.new(list(reversed(made[-1])))
    return bm


def patch(x0, x1, a0, a1, out=0.014, along=8, around=6):
    """a piece of the body's skin a little proud of it: a window or a door"""
    bm = bmesh.new()
    xs = sorted({x0 + (x1 - x0) * i / along for i in range(along + 1)} | {s[0] for s in STATIONS if x1 < s[0] < x0},
                reverse=True)
    grid = [[bm.verts.new(skin(x, a0 + (a1 - a0) * k / around, out)) for k in range(around + 1)] for x in xs]
    for a, b in zip(grid, grid[1:]):
        for k in range(around):
            bm.faces.new((a[k], a[k + 1], b[k + 1], b[k]))
    return bm


def frame_of(x0, x1, a0, a1, out=0.02, radius=0.022):
    edge = ([skin(x0 + (x1 - x0) * i / 8, a0, out) for i in range(9)] + [skin(x1, a0 + (a1 - a0) * i / 6, out) for i in range(1, 7)]
            + [skin(x1 + (x0 - x1) * i / 8, a1, out) for i in range(1, 9)] + [skin(x0, a1 + (a0 - a1) * i / 6, out) for i in range(1, 7)])
    return tube(edge, [radius] * len(edge), sides=5, closed=False)


def painted(out, name, colour, seed, size=1024):
    """worn paint over metal: panel lines, rivets, streaks and chips; one tile is 2 m"""
    rng = np.random.default_rng(seed)
    height = np.zeros((size, size))
    shade = 1.0 + (smooth_noise(size, 5, rng) - 0.5) * 0.22 + (smooth_noise(size, 60, rng) - 0.5) * 0.08
    for line in (size // 8, size * 5 // 8):
        height[line:line + 3, :] -= 1.0
        height[:, line + size // 5: line + size // 5 + 3] -= 1.0
        for rivet in range(8, size, 36):
            height[line + 10:line + 16, rivet:rivet + 6] += 0.7
    shade = shade + height.clip(-1, 0) * 0.3
    streaks = np.clip((smooth_noise(size, 40, rng)[:1, :].repeat(size, 0) - 0.55) * 2, 0, 1) * smooth_noise(size, 4, rng)
    shade = shade - streaks * 0.3
    picture = np.array(colour, np.float32) * shade[..., None]
    chips = np.clip((smooth_noise(size, 140, rng) - 0.82) * 9, 0, 1)[..., None]
    picture = picture * (1 - chips) + np.array((120, 112, 100), np.float32) * chips
    return textures(out, name, Image.fromarray(np.clip(picture, 0, 255).astype(np.uint8), "RGB"),
                    normal_from(height, 0.8), 0.55)


def helicopter(out):
    model = Model()
    paint = model.look("paint", painted(out, "heli_paint", (86, 92, 68), 11))
    glass = model.look("glass", plain((24, 34, 38), 0.08, 0.6))
    dark = model.look("dark", plain((38, 40, 38), 0.45, 0.7))
    mark = model.look("mark", plain((196, 190, 160), 0.7))
    red = model.look("red", plain((150, 30, 24), 0.5))

    xs = []
    for a, b in zip(STATIONS, STATIONS[1:]):
        xs += [a[0] + (b[0] - a[0]) * i / 3 for i in range(3)]
    xs.append(STATIONS[-1][0])
    model.add(loft([[skin(x, math.tau * k / ROUND) for k in range(ROUND)] for x in xs]), paint, 2.0, smooth=True)

    deg = math.radians
    # the glasshouse: two front panes each side and a chin window
    for a0, a1 in ((deg(12), deg(52)), (deg(56), deg(86)), (deg(94), deg(124)), (deg(128), deg(168))):
        model.add(patch(4.14, 2.62, a0, a1), glass, smooth=True)
        model.add(frame_of(4.14, 2.62, a0, a1), dark)
    for a0, a1 in ((deg(-48), deg(-20)), (deg(200), deg(228))):
        model.add(patch(4.05, 3.3, a0, a1), glass, smooth=True)
        model.add(frame_of(4.05, 3.3, a0, a1), dark)
    for side in (0.0, math.pi):
        def both(a, b):
            return (deg(a), deg(b)) if not side else (math.pi - deg(b), math.pi - deg(a))
        model.add(frame_of(2.35, 1.35, *both(-38, 44)), dark)    # the pilot's door
        model.add(patch(2.28, 1.45, *both(4, 40)), glass, smooth=True)
        model.add(frame_of(1.05, -1.45, *both(-40, 46)), dark)   # the sliding door
        for x0, x1 in ((0.88, -0.12), (-0.32, -1.3)):
            model.add(patch(x0, x1, *both(6, 36)), glass, smooth=True)
            model.add(frame_of(x0, x1, *both(6, 36), out=0.024, radius=0.03), dark)
        model.add(patch(-3.95, -5.2, *both(-22, 22), out=0.006), mark)   # a faded stencil block on the boom

    # engine deck, exhaust, mast
    model.add(box(2.5, 1.25, 0.55, 0.16), paint, 2.0, at=at(-0.85, 0, 3.17))
    model.add(box(1.0, 0.8, 0.3, 0.1), paint, 2.0, at=at(0.55, 0, 3.08))
    model.add(tube([(-1.95, 0, 3.22), (-2.5, 0, 3.28), (-2.8, 0, 3.34)], [0.27, 0.25, 0.3], sides=14, closed=False), dark, smooth=True)
    for y in (-0.63, 0.63):
        for i in range(5):  # intake louvres
            model.add(box(0.07, 0.03, 0.3), dark, at=at(-0.35 - i * 0.16, y, 3.17))
    model.add(tube([(0, 0, 3.4), (0, 0, 3.86)], [0.13, 0.09], sides=10), dark, smooth=True)
    for k in range(4):
        a = math.radians(45 + 90 * k)
        model.add(tube([(0.3 * math.cos(a), 0.3 * math.sin(a), 3.42), (0.06 * math.cos(a), 0.06 * math.sin(a), 3.8)], [0.03, 0.03], sides=5), dark)

    # tail: fin, stabiliser, tail rotor, bumper
    fin = [(-8.05, 2.36), (-8.62, 2.2), (-9.12, 4.12), (-8.72, 4.16)]
    model.add(loft([[Vector((x, y, z)) for x, z in fin] for y in (-0.06, 0.06)]), paint, 2.0)
    for y in (-0.72, 0.72):
        model.add(box(0.55, 1.2, 0.05, 0.015), paint, 2.0, at=at(-6.7, y, 2.28))
    model.add(tube([(-8.82, 0.02, 3.45), (-8.82, 0.3, 3.45)], [0.09, 0.07], sides=10), dark, smooth=True)
    for turn in (0.35, 0.35 + math.pi):
        model.add(box(0.19, 0.035, 1.15, 0.012), dark, at=at(-8.82, 0.25, 3.45) @ at(ry=turn) @ at(z=0.66))
        model.add(box(0.2, 0.04, 0.13), red, at=at(-8.82, 0.25, 3.45) @ at(ry=turn) @ at(z=1.19))
    model.add(tube([(-8.3, 0, 2.2), (-8.55, 0, 1.75), (-8.9, 0, 1.7)], [0.025, 0.025, 0.025], sides=6), dark)

    # skids
    for y in (-1.35, 1.35):
        model.add(tube([(2.95, y, 0.36), (2.55, y, 0.11), (2.0, y, 0.07), (-1.9, y, 0.07), (-2.3, y, 0.1)],
                       [0.055, 0.065, 0.065, 0.065, 0.05], sides=10), dark, smooth=True)
    for x in (1.35, -0.85):
        model.add(tube([(x, -1.35, 0.1), (x, -0.95, 0.55), (x, -0.5, 0.72), (x, 0.5, 0.72), (x, 0.95, 0.55), (x, 1.35, 0.1)],
                       [0.05] * 6, sides=8), dark, smooth=True)
    # aerials and the pitot
    model.add(tube([(4.4, 0.25, 1.35), (4.85, 0.25, 1.35)], [0.015, 0.01], sides=5), dark)
    model.add(tube([(-4.6, 0, 2.5), (-5.0, 0, 3.0)], [0.02, 0.008], sides=5), dark)
    model.add(box(0.16, 0.1, 0.08, 0.03), red, at=at(-2.0, 0, 3.49))
    model.save(out, "Props", "helicopter")


def rotor(out):
    model = Model()
    dark = model.look("dark", plain((34, 36, 35), 0.5, 0.6))
    tip = model.look("tip", plain((196, 160, 34), 0.6))
    model.add(tube([(0, 0, -0.09), (0, 0, 0.09)], [0.2, 0.17], sides=14), dark, smooth=True)
    for k in range(4):
        spin = at(rz=math.pi / 2 * k)
        model.add(tube([(0.15, 0, 0), (0.8, 0, 0)], [0.06, 0.05], sides=8), dark, at=spin)
        model.add(box(5.9, 0.42, 0.045, 0.012), dark, at=spin @ at(3.75, 0.05, 0) @ at(rx=0.04))
        model.add(box(0.7, 0.42, 0.047, 0.012), tip, at=spin @ at(7.05, 0.05, 0) @ at(rx=0.04))
    model.save(out, "Props", "helicopter_rotor")


def crate(sources, out):
    """the scanned long military crate, body and lid apart. The body stands on its origin; the lid's is its middle."""
    source = "containers-and-storage/wooden_military_crate"
    for name, parts, size, centred in (("supply_crate", r"^wooden_military_crate(_latch)?$", (0.86, 1.26, 0.66), False),
                                       ("supply_crate_lid", r"_lid$", (0.88, 1.28, 0.07), True)):
        with tempfile.TemporaryDirectory() as work:
            obj = props.load(sources, {"source": source, "parts": parts})
            me = obj.data
            me.transform(props.FRONT)
            lo, hi = props.box_of(obj)
            me.transform(Matrix.Diagonal((*(size[k] / (hi - lo)[k] for k in range(3)), 1.0)))
            lo, hi = props.box_of(obj)
            foot = Vector(((lo.x + hi.x) / 2, (lo.y + hi.y) / 2, (lo.z + hi.z) / 2 if centred else lo.z))
            me.transform(Matrix.Translation(-foot))
            props.trim(obj, 3000 if not centred else 600)
            looks = props.surfaces(obj, {"source": source, "tex": 1024}, out, work)
            obj.name = me.name = "SM_" + name
            path = os.path.join(out, "Props", "SM_%s.glb" % name)
            bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", export_yup=True, export_tangents=False,
                                      export_image_format="NONE")
            with open(path[:-4] + ".json", "w") as f:
                json.dump(looks, f, indent=1, sort_keys=True)
            print("BUILT %-18s %5d tris" % (name, props.triangles(obj)))


if __name__ == "__main__":
    sources, out = sys.argv[1], sys.argv[2]
    helicopter(out)
    rotor(out)
    crate(sources, out)

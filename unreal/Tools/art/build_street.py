"""The fire escape, assembled from a CC0 scan, and a street lamp made here (our own work, CC0), both
in the boxes of the shapes City/Rules draws without them. Writes SM_fire_escape, SM_fire_escape_ladder
into unreal/ArtSource/Buildings and SM_street_lamp into ArtSource/Props.

    python3.11 build_street.py <sources> ../../ArtSource
"""
import json
import math
import os
import sys
import tempfile

import bpy
import bmesh
from mathutils import Matrix, Vector

import build_props as props
from build_heli import loft, painted
from build_made import Model, at, box, tube, plain

ESCAPE = "architecture/modular_fire_escape"


def piece(root, part, fit, budget, turn=None):
    """one part of the scan, turned, then stretched to the box ((x0, x1), (y0, y1), (z0, z1))"""
    obj = props.load(root, {"source": ESCAPE, "parts": "^modular_fire_escape_%s$" % part}, fresh=False)
    me = obj.data
    me.transform(turn or props.FRONT)
    lo, hi = props.box_of(obj)
    scale = [(b - a) / max(hi[k] - lo[k], 1e-6) for k, (a, b) in enumerate(fit)]
    me.transform(Matrix.Diagonal((*scale, 1)) @ Matrix.Translation(-lo))
    me.transform(Matrix.Translation(Vector([a for a, _ in fit])))
    props.trim(obj, budget)
    return obj


def export(obj, name, out, category, looks):
    obj.name = obj.data.name = "SM_" + name
    folder = os.path.join(out, category)
    os.makedirs(folder, exist_ok=True)
    path = os.path.join(folder, "SM_%s.glb" % name)
    bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", export_yup=True, export_tangents=False,
                              export_image_format="NONE")
    with open(path[:-4] + ".json", "w") as f:
        json.dump(looks, f, indent=1, sort_keys=True)
    lo, hi = props.box_of(obj)
    print("BUILT %-20s %5d tris  x %4.0f %4.0f  y %4.0f %4.0f  z %4.0f %4.0f" % (
        name, props.triangles(obj), lo.x * 100, hi.x * 100, -hi.y * 100, -lo.y * 100, lo.z * 100, hi.z * 100))


def escape(root, out):
    """one storey: the landing at the floor, its railing, and the stair up to the next. +y is the game's S."""
    with tempfile.TemporaryDirectory() as work:
        bpy.ops.wm.read_factory_settings(use_empty=True)
        made = [piece(root, "platform_middle", ((0.02, 1.10), (-2.6, 2.6), (-0.55, 0.02)), 1300),
                piece(root, "railing_middle", ((0.04, 1.12), (-2.62, 2.62), (-0.02, 1.05)), 1000),
                piece(root, "stairs", ((0.40, 1.04), (-1.9, 1.78), (0.0, 4.05)), 3200)]
        bpy.ops.object.select_all(action="DESELECT")
        for o in made:
            o.select_set(True)
        bpy.context.view_layer.objects.active = made[0]
        bpy.ops.object.join()
        obj = bpy.context.view_layer.objects.active
        export(obj, "fire_escape", out, "Buildings", props.surfaces(obj, {"source": ESCAPE, "tex": 1024}, out, work))
    with tempfile.TemporaryDirectory() as work:
        bpy.ops.wm.read_factory_settings(use_empty=True)
        obj = props.load(root, {"source": ESCAPE, "parts": "^modular_fire_escape_ladder_bottom$"})
        me = obj.data
        me.transform(props.FRONT)
        lo, hi = props.box_of(obj)
        wide = 0.44 / (hi.y - lo.y)
        me.transform(Matrix.Translation((-(lo.x + hi.x) / 2, -(lo.y + hi.y) / 2, -lo.z)))
        me.transform(Matrix.Scale(wide, 4))
        bm = bmesh.new()  # the game's ladder hangs 1.9 m: keep the bottom of the long one
        bm.from_mesh(me)
        bmesh.ops.bisect_plane(bm, geom=bm.verts[:] + bm.edges[:] + bm.faces[:], plane_co=(0, 0, 1.9),
                               plane_no=(0, 0, 1), clear_outer=True)
        bm.to_mesh(me)
        bm.free()
        me.transform(Matrix.Translation((0, 0, -0.9)))
        export(obj, "fire_escape_ladder", out, "Buildings", props.surfaces(obj, {"source": ESCAPE, "tex": 1024}, out, work))


def lamp(out):
    """a steel column with a bent arm and a cobra head; the lens is 5.95 m up and 1.6 m out, along +x"""
    model = Model()
    steel = model.look("steel", painted(out, "lamp_steel", (58, 62, 64), 23, size=512))
    dark = model.look("dark", plain((30, 32, 32), 0.5, 0.6))
    lens = model.look("lens", plain((206, 196, 158), 0.15))
    model.add(tube([(0, 0, 0), (0, 0, 0.05)], [0.19, 0.19], sides=12), dark)
    for k in range(4):
        a = math.radians(45 + 90 * k)
        model.add(tube([(0.15 * math.cos(a), 0.15 * math.sin(a), 0.04), (0.15 * math.cos(a), 0.15 * math.sin(a), 0.11)],
                       [0.018, 0.018], sides=6), dark)
    model.add(tube([(0, 0, 0.05), (0, 0, 0.55), (0, 0, 0.62)], [0.125, 0.12, 0.092], sides=12), steel, 2.0, smooth=True)
    model.add(box(0.05, 0.1, 0.24, 0.012), dark, at=at(0.112, 0, 0.3))  # the hatch
    model.add(tube([(0, 0, 0.6), (0, 0, 3.0), (0, 0, 5.45)], [0.09, 0.075, 0.058], sides=12, closed=False), steel, 2.0, smooth=True)
    model.add(tube([(0, 0, 5.4), (0, 0, 5.52)], [0.07, 0.07], sides=12), dark)
    bend = [(0, 0, 5.45), (0.03, 0, 5.72), (0.16, 0, 5.92), (0.40, 0, 6.02), (0.80, 0, 6.07), (1.34, 0, 6.08)]
    model.add(tube(bend, [0.055, 0.05, 0.047, 0.045, 0.043, 0.042], sides=10, closed=False), steel, 2.0, smooth=True)
    model.add(tube([(0, 0, 5.2), (0.62, 0, 6.02)], [0.018, 0.016], sides=6), steel, 2.0)
    # the head: rounded sections from the arm's end to the nose
    rings = []
    for x, wide, up, down in ((1.28, 0.055, 0.05, 0.05), (1.40, 0.10, 0.07, 0.06), (1.58, 0.17, 0.085, 0.075),
                              (1.80, 0.17, 0.07, 0.085), (1.95, 0.11, 0.035, 0.07), (2.0, 0.03, 0.01, 0.03)):
        ring = []
        for k in range(16):
            a = math.tau * k / 16
            c, s = math.cos(a), math.sin(a)
            ring.append(Vector((x, wide * math.copysign(abs(c) ** 0.7, c), 6.06 + (up if s >= 0 else down) * s)))
        rings.append(ring)
    model.add(loft(rings), steel, 2.0, smooth=True)
    bowl = []
    for x, wide, deep in ((1.52, 0.04, 0.0), (1.60, 0.11, 0.05), (1.74, 0.12, 0.065), (1.86, 0.09, 0.045), (1.92, 0.03, 0.0)):
        bowl.append([Vector((x, wide * math.cos(math.tau * k / 12), 5.99 - max(0.0, -math.sin(math.tau * k / 12)) * deep))
                     for k in range(12)])
    model.add(loft(bowl), lens, smooth=True)
    model.add(box(0.07, 0.07, 0.05, 0.015), dark, at=at(1.45, 0, 6.14))  # the light sensor
    model.save(out, "Props", "street_lamp")


if __name__ == "__main__":
    sources, out = sys.argv[1], sys.argv[2]
    escape(sources, out)
    lamp(out)

"""Door leaves cut out of two CC0 facade scans, given a back face and fitted to the game's door
(hinge at y 0, the leaf towards -y, 1 cm off the floor). Writes SM_door_panel, SM_door_steel and
SM_door_inner under unreal/ArtSource.

    python3.11 build_doors.py <sources> <out>
"""
import glob
import json
import os
import sys
import tempfile

import bpy
import bmesh
from mathutils import Matrix, Vector

import build_props as bp

APARTMENTS = ("modular_urban_apartments_facade", "door_offset_small_01")
FLAT = ("modular_factory_facade", "door_centered_small_02")
VENTED = ("modular_factory_facade", "door_centered_small_01")
# name -> (folder, scan part)
DOORS = {
    "door_panel_01": ("Buildings", APARTMENTS),
    "door_steel_01": ("Buildings", FLAT),
    "door_steel_02": ("Buildings", VENTED),
    "door_inner_01": ("Furniture", APARTMENTS),
    "door_inner_02": ("Furniture", FLAT),
}
WIDE, LOW, HIGH = 0.86, 0.01, 2.14


def loose_parts(bm):
    seen = set()
    for start in bm.verts:
        if start in seen:
            continue
        seen.add(start)
        stack, part = [start], []
        while stack:
            vert = stack.pop()
            part.append(vert)
            for edge in vert.link_edges:
                other = edge.other_vert(vert)
                if other not in seen:
                    seen.add(other)
                    stack.append(other)
        yield part


def leaf_only(obj):
    """drop the frame, the lintel and the sill: what is left is the part that swings. Returns its bounds."""
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=0.0005)
    parts = list(loose_parts(bm))
    boxes = [(Vector(min(v.co[k] for v in p) for k in range(3)), Vector(max(v.co[k] for v in p) for k in range(3))) for p in parts]
    # the leaf is the narrowest of the tall, thin, door-wide things: what is wider is the stop round it
    leaf = min(((lo, hi) for lo, hi in boxes if hi.z - lo.z > 1.8 and hi.y - lo.y < 0.12 and hi.x - lo.x > 0.7),
               key=lambda b: b[1].x - b[0].x)
    gone = [v for part, (lo, hi) in zip(parts, boxes)
            if lo.x < leaf[0].x - 0.02 or hi.x > leaf[1].x + 0.02 or hi.z > leaf[1].z + 0.02 or hi.z - lo.z < 0.015 and lo.z < 0.05
            or (hi.y - lo.y > 0.15) for v in part]
    bmesh.ops.delete(bm, geom=gone, context="VERTS")
    bm.to_mesh(obj.data)
    bm.free()
    return leaf


def build(root, name, out_dir):
    category, (model, part) = DOORS[name]
    found = glob.glob(os.path.join(root, "polyhaven-models-architecture", model, "2k", "*.gltf"))
    if not found:
        raise FileNotFoundError(model)
    with tempfile.TemporaryDirectory() as work:
        bpy.ops.wm.read_factory_settings(use_empty=True)
        bpy.ops.import_scene.gltf(filepath=found[0])
        obj = bpy.data.objects[part]
        world = obj.matrix_world.copy()
        obj.parent = None
        obj.data.transform(world)
        obj.matrix_world = Matrix()
        for other in list(bpy.data.objects):
            if other != obj:
                bpy.data.objects.remove(other)
        leaf_only(obj)
        me = obj.data
        me.transform(bp.FRONT)  # front to +X; the handle side goes to Blender +Y, Unreal's -y
        bm = bmesh.new()
        bm.from_mesh(me)
        bm.normal_update()
        front = max((f for f in bm.faces if f.normal.x > 0.9), key=lambda f: f.calc_area()).calc_center_median().x
        lo, hi = bp.box_of(obj)
        bm.transform(Matrix.Diagonal((1.0, WIDE / (hi.y - lo.y), (HIGH - LOW) / (hi.z - lo.z), 1.0))
                     @ Matrix.Translation((0, -lo.y, -lo.z)))
        # the scan is one-sided: keep 3.5 cm of depth and add the same again, turned to look the other way
        for vert in bm.verts:
            vert.co.x = max(vert.co.x - front + 0.035, 0.0)
        # close the slab's sides: every open edge is drawn back to the middle
        rim = bmesh.ops.extrude_edge_only(bm, edges=[e for e in bm.edges if e.is_boundary])["geom"]
        for vert in (g for g in rim if isinstance(g, bmesh.types.BMVert)):
            vert.co.x = 0.0
        copy = bmesh.ops.duplicate(bm, geom=bm.verts[:] + bm.edges[:] + bm.faces[:])["geom"]
        bmesh.ops.scale(bm, vec=(-1, 1, 1), verts=[g for g in copy if isinstance(g, bmesh.types.BMVert)])
        bmesh.ops.reverse_faces(bm, faces=[g for g in copy if isinstance(g, bmesh.types.BMFace)])
        bm.to_mesh(me)
        bm.free()
        me.transform(Matrix.Translation((0, 0, LOW)))
        bpy.context.view_layer.objects.active = obj
        obj.select_set(True)
        bpy.ops.object.material_slot_remove_unused()
        looks = bp.surfaces(obj, {"source": "architecture/" + model, "tex": 2048}, out_dir, work)
        obj.name = me.name = "SM_" + name
        folder = os.path.join(out_dir, category)
        os.makedirs(folder, exist_ok=True)
        path = os.path.join(folder, "SM_%s.glb" % name)
        bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", export_yup=True, export_tangents=False,
                                  export_image_format="NONE")
        with open(path[:-4] + ".json", "w") as out:
            json.dump(looks, out, indent=1, sort_keys=True)
        lo, hi = bp.box_of(obj)
        print("BUILT %-14s %5d tris  x %4.0f %4.0f  y %4.0f %4.0f  z %4.0f %4.0f  %s" % (
            name, bp.triangles(obj), lo.x * 100, hi.x * 100, -hi.y * 100, -lo.y * 100, lo.z * 100, hi.z * 100,
            " ".join(sorted(looks))))


if __name__ == "__main__":
    for wanted in DOORS:
        build(sys.argv[1], wanted, sys.argv[2])

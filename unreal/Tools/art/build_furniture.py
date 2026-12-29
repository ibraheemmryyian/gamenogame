"""Room furniture from CC0 scans, each fitted into the box of the shape the game draws itself, so it
stands where the server blocks it. Writes unreal/ArtSource/Furniture/SM_<slot>_NN.glb and .json.

    python3.11 build_furniture.py <sources> <out> [slot ...]

<sources> as for build_props.py. furniture_sizes.json holds the boxes (cm, Unreal axes: x out of the
wall, y sideways, z up), one per variant of a slot; they are the bounds of city::Piece for each.
"""
import json
import os
import sys
import tempfile

import bpy
from mathutils import Matrix, Vector

import build_props as bp

HERE = os.path.dirname(os.path.abspath(__file__))


def p(source, **kw):
    kw.setdefault("turn", bp.FRONT)
    return kw | {"source": source}


def f(name, **kw):
    return p("furniture/" + name, **kw)


# The side of a scan that faces the glTF viewer becomes the front. `side` turns it a quarter further,
# for things that stand along the wall by their length. A list is a stack, bottom first: each part has
# its share of the height.
ACROSS = bp.turn(bp.X, bp.Z)
SPECS = {
    "chair": [f("painted_wooden_chair_02"), f("SchoolChair_01"), f("plastic_monobloc_chair_01", lie=True)],
    "table_wood": [f("wooden_table_02"), f("painted_wooden_table")],
    "table_round": [f("round_wooden_table_01"), f("round_wooden_table_02")],
    "table_coffee": [f("modern_coffee_table_01", side=True, height=0.45), f("CoffeeTable_01", height=0.45)],
    "sofa": [f("Sofa_01", tris=4000), f("sofa_03", tris=4000), f("sofa_02", tris=4000)],
    "armchair": [f("ArmChair_01"), f("modern_arm_chair_01"), f("mid_century_lounge_chair")],
    "nightstand": [f("painted_wooden_nightstand"), f("ClassicNightstand_01")],
    "cabinet_wood": [f("vintage_cabinet_01"), f("painted_wooden_cabinet_02")],
    "cabinet_drawer": [f("drawer_cabinet"), f("vintage_wooden_drawer_01"), f("GothicCommode_01")],
    "shelf_wood": [f("wooden_bookshelf_worn"), f("Shelf_01"), f("wooden_display_shelves_01", side=True)],
    "shelf_metal": [f("steel_frame_shelves_01"), f("steel_frame_shelves_02"), f("worn_metal_rack"), f("steel_frame_shelves_03")],
    "desk_office": [f("metal_office_desk", height=0.78), f("SchoolDesk_01", height=0.78)],
    "cart": [f("tool_cart")],
    "bed_frame": [f("old_bed_frame", side=True, tris=20000), f("vintage_day_bed")],
    "wheelchair": [p("apparel-and-personal-items/wheelchair_01", tris=4000)],
    "stove": [p("electronics-and-appliances/electric_stove")],
    "television": [[f("modern_wooden_cabinet", share=0.45), p("electronics-and-appliances/television_02", share=0.55)],
                   [f("side_table_01", share=0.45), p("electronics-and-appliances/Television_01", share=0.55)]],
    "register": [[f("painted_wooden_cabinet", share=0.69), p("electronics-and-appliances/CashRegister_01", share=0.31)]],
    "crate_wood": [p("containers-and-storage/wooden_crate_01"), p("containers-and-storage/wooden_crate_02")],
    "box_cardboard": [p("containers-and-storage/cardboard_box_01")],
    "barrel": [p("containers-and-storage/Barrel_01"), p("containers-and-storage/Barrel_02"), p("containers-and-storage/barrel_03")],
    "crate_plastic": [p("containers-and-storage/plastic_crate_02", tex=512)],
    "crate_military": [p("containers-and-storage/old_military_crate"), p("containers-and-storage/wooden_military_crate")],
    "medical_box": [p("apparel-and-personal-items/medical_box", parts=r"^(?!.*lid_open)", tex=512, tris=900)],
    "plant_pot": [[p("decor-and-art/planter_pot_clay", share=0.32, tex=512, tris=600),
                   p("nature/fern_02", parts=r"_b", share=0.68, tex=512, tris=1600)]],
    "picture": [p("decor-and-art/fancy_picture_frame_01", tex=512, tris=900), p("decor-and-art/fancy_picture_frame_02", tex=512, tris=900)],
    "ceiling_lamp": [p("lighting/modern_ceiling_lamp_01", tex=512, tris=900), p("lighting/industrial_wall_lamp", lay=True, tex=512, tris=900),
                     p("lighting/caged_hanging_light", tex=512, tris=9000)],
}


def shape(root, spec):
    """one scan, turned, with its foot-centre at the origin"""
    obj = bp.load(root, spec, fresh=False)
    me = obj.data
    me.transform(spec["turn"])
    if spec.get("side"):
        me.transform(Matrix.Rotation(1.5707963, 4, "Z"))
    if spec.get("lay"):  # a wall fitting turned up against the ceiling
        me.transform(Matrix.Rotation(1.5707963, 4, "Y"))
    if spec.get("lie"):  # knocked over onto its back
        me.transform(Matrix.Rotation(-1.5707963, 4, "Y"))
    lo, hi = bp.box_of(obj)
    me.transform(Matrix.Translation((-(lo.x + hi.x) / 2, -(lo.y + hi.y) / 2, -lo.z)))
    return obj


def stretch(size, want):
    """a scale that meets the height and comes near the footprint without bending the shape much"""
    high = want[2] / size[2]
    wide = [min(max(want[k] / size[k], high * 0.75), high * 1.3) for k in (0, 1)]
    # it may not stick out of what the server blocks: squeeze that side, down to 0.6 of the height's scale
    wide = [max(min(wide[k], want[k] * 1.08 / size[k]), high * 0.6) for k in (0, 1)]
    over = max(wide[0] * size[0] / want[0], wide[1] * size[1] / want[1], 1.0)
    if over > 1.08:  # still out: smaller all round
        return Vector((wide[0], wide[1], high)) * (1.08 / over)
    return Vector((wide[0], wide[1], high))


def build(root, slot, number, spec, target, out_dir):
    name = "%s_%02d" % (slot, number + 1)
    x0, x1, y0, y1, z0, z1 = (v / 100.0 for v in target)
    # Blender's +Y is Unreal's -Y
    want = Vector((x1 - x0, y1 - y0, z1 - z0))
    stack = spec if isinstance(spec, list) else [spec]
    hung = slot in ("picture", "ceiling_lamp")
    with tempfile.TemporaryDirectory() as work:
        bpy.ops.wm.read_factory_settings(use_empty=True)
        looks, built, floor, before = {}, [], 0.0, 0
        for index, part in enumerate(stack):
            obj = shape(root, part)
            lo, hi = bp.box_of(obj)
            size = hi - lo
            if hung and slot == "picture":
                scale = Vector((1, 1, 1)) * min(want.y / size.y, want.z / size.z)
            elif hung:  # as wide as its box; a long chain may be drawn up to fit the drop
                wide = min(want.x / size.x, want.y / size.y)
                drop = min(wide, want.z / size.z)
                wide = min(wide, drop * 1.6)
                scale = Vector((wide, wide, drop))
            elif len(stack) == 1:
                tall = part.get("height", want.z)
                scale = stretch(size, Vector((want.x, want.y, tall)))
            else:
                scale = stretch(size, Vector((want.x, want.y, want.z * part["share"])))
                if index:  # what stands on top keeps its own shape and stays on what carries it
                    scale = Vector((1, 1, 1)) * min(want.z * part["share"] / size.z, want.x / size.x, want.y / size.y)
            obj.data.transform(Matrix.Diagonal((*scale, 1)))
            obj.data.transform(Matrix.Translation((0, 0, floor)))
            floor = bp.box_of(obj)[1].z
            before += bp.triangles(obj)
            bp.trim(obj, part.get("tris", 2500))
            look = bp.surfaces(obj, {"source": part["source"], "tex": part.get("tex", 1024)}, out_dir, work)
            for slot_of, material in enumerate(obj.material_slots):  # names must differ between parts
                if material.material:
                    old = material.material.name
                    material.material.name = "P%d_%s" % (index, old)
                    looks[material.material.name] = look[old]
            if built:
                bpy.ops.object.select_all(action="DESELECT")
                built[0].select_set(True)
                obj.select_set(True)
                bpy.context.view_layer.objects.active = obj
                bpy.ops.object.join()
                obj = bpy.context.view_layer.objects.active
            built = [obj]
        obj = built[0]
        me = obj.data
        lo, hi = bp.box_of(obj)
        if slot == "picture":
            at = Vector((x0 - lo.x, -(lo.y + hi.y) / 2, (z0 + z1) / 2 - (lo.z + hi.z) / 2))
        elif slot == "ceiling_lamp":
            at = Vector((-(lo.x + hi.x) / 2, -(lo.y + hi.y) / 2, z1 - hi.z))
        else:  # its back to the wall side of the box, in the middle of its width, on the floor
            x = x0 - lo.x if hi.x - lo.x <= want.x else (x0 + x1) / 2 - (lo.x + hi.x) / 2
            at = Vector((x, -(y0 + y1) / 2 - (lo.y + hi.y) / 2, z0 - lo.z))
        me.transform(Matrix.Translation(at))
        obj.name = me.name = "SM_" + name
        folder = os.path.join(out_dir, "Furniture")
        os.makedirs(folder, exist_ok=True)
        path = os.path.join(folder, "SM_%s.glb" % name)
        bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", export_yup=True, export_tangents=False,
                                  export_image_format="NONE")
        with open(path[:-4] + ".json", "w") as out:
            json.dump(looks, out, indent=1, sort_keys=True)
        lo, hi = bp.box_of(obj)
        print("BUILT %-18s %6d -> %5d tris  x %4.0f %4.0f  y %4.0f %4.0f  z %4.0f %4.0f  box %s  %d KB" % (
            name, before, bp.triangles(obj), lo.x * 100, hi.x * 100, -hi.y * 100, -lo.y * 100, lo.z * 100, hi.z * 100,
            " ".join(str(v) for v in target), os.path.getsize(path) // 1024))


if __name__ == "__main__":
    sources, out = sys.argv[1], sys.argv[2]
    with open(os.path.join(HERE, "furniture_sizes.json")) as given:
        sizes = json.load(given)
    failed = []
    for slot in sys.argv[3:] or list(SPECS):
        for number, spec in enumerate(SPECS[slot]):
            boxes = sizes["SM_" + slot]
            try:
                build(sources, slot, number, spec, boxes[number % len(boxes)], out)
            except Exception as error:  # report every one, do not stop at the first
                failed.append("%s_%02d" % (slot, number + 1))
                print("FAILED %s_%02d: %s" % (slot, number + 1, error))
    if failed:
        sys.exit("failed: " + " ".join(failed))

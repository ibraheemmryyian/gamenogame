"""Turns CC0 scanned models into the game's art slots: oriented, sized, trimmed to a triangle
budget, written to unreal/ArtSource/<Category>/SM_<name>.glb; textures go to ArtSource/_Textures
(shared, DirectX normals) and SM_<name>.json says which material uses which.

    python3.11 build_props.py <sources> <out> [name ...]

<sources> holds the clones: polyhaven-models-*/ (github.com/zuujis-cc0) and mc/
(github.com/vvanghelue/mini-cry, only its two CC0 guns). Needs Blender as a module (bpy) and
Pillow. See unreal/CREDITS-assets.md for who made what.

Frames: in Blender here +X is the front (Unreal +X), +Z is up, and Blender +Y is Unreal -Y.
"""
import glob
import json
import math
import os
import re
import sys
import tempfile

import bpy
import bmesh
from mathutils import Matrix, Vector
from PIL import Image

X, Y, Z = Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1))


def turn(x_from, z_from):
    """the rotation that sends the source direction x_from to +X and z_from to +Z"""
    a, c = Vector(x_from).normalized(), Vector(z_from).normalized()
    b = c.cross(a)
    return Matrix((a, b, c)).to_4x4()


SAME = turn(X, Z)
FRONT = turn(-Y, Z)  # models that face the viewer of a glTF file
# long tools stand on their handle in the source: handle forward, the working edge down
TOOL = turn(Z, Y)
TOOL_BACK = turn(Z, -Y)
UPRIGHT = turn(X, Z)


def item(source, **kw):
    kw.setdefault("tris", 6000)
    kw.setdefault("tex", 1024)
    return kw | {"source": source, "category": "Items"}


def prop(source, category="Props", **kw):
    kw.setdefault("tris", 4000)
    kw.setdefault("tex", 1024)
    return kw | {"source": source, "category": category}


def small(source, **kw):
    kw.setdefault("tris", 1500)
    kw.setdefault("tex", 512)
    kw.setdefault("origin", "foot")
    return item(source, **kw)


# name -> how to make it. `parts` keeps the objects whose names match; `origin` is "foot"
# (bottom centre), "centre", "keep", ("handle", metres from the butt) or a point given as
# fractions of the box.
SPECS = {
    # ---------------------------------------------------------------- held things
    "pistol": item("weapons/service_pistol", parts=r"(pistol_a|hammer_a)$", turn=SAME, origin=("grip", 0.22, 0.34)),
    "rifle": item("weapons/bolt_action_rifle_7_62", parts=r"^(?!.*(bolt_b|bullet))", turn=SAME, origin=("grip", 0.285, 0.34), tris=12000),
    "shotgun": item("mc:shotgun", turn=turn(Y, Z), origin="keep", tris=8000),
    "carbine": item("mc:smg", turn=turn(Y, Z), origin="keep", length=0.66, back=0.075, tris=9000),
    "knife": item("weapons/fish_knife", turn=TOOL, origin=("handle", 0.05), tris=2800),
    "machete": item("weapons/machete", turn=TOOL, origin=("handle", 0.07), tris=3100),
    "bat": item("leisure/baseball_bat", turn=TOOL, origin=("handle", 0.09), length=0.86, tris=2700),
    "crowbar": item("tools-and-equipment/crowbar_01", turn=TOOL_BACK, origin=("handle", 0.12), length=0.72, tris=2400),
    "axe": item("tools-and-equipment/wooden_axe", turn=TOOL, origin=("handle", 0.10), length=0.72, tris=3400),
    "sledge": item("tools-and-equipment/sledgehammer_01", turn=TOOL, origin=("handle", 0.12), length=0.90, tris=2600),
    "hammer": item("tools-and-equipment/wooden_hammer_01", turn=TOOL, origin=("handle", 0.07), length=0.33, tris=3000),
    "flashlight": item("lighting/small_plastic_torch", turn=turn(-Y, Z), origin=("grip", 0.4, 0.5), tris=3000, tex=512),
    "grenade": item("weapons/stick_grenade", turn=TOOL, origin=("handle", 0.10), tris=3000),
    "noisemaker": small("electronics-and-appliances/alarm_clock_01", turn=FRONT, origin="centre", tris=3000),
    # ---------------------------------------------------------------- things carried and found
    "medkit": small("apparel-and-personal-items/medical_box", parts=r"^(?!.*lid_open)", turn=FRONT, length=0.22, tris=2500),
    "bandage": small("apparel-and-personal-items/medical_tape", turn=SAME, length=0.09, tris=600),
    "beans": small("food-and-kitchen/russian_food_cans_01", parts=r"can_cond", turn=SAME, tris=700),
    "soda": small("food-and-kitchen/russian_food_cans_01", parts=r"can_fish", turn=SAME, tris=700),
    "tin": small("containers-and-storage/can_rusted", turn=SAME, length=0.11, tris=900, parts=r".", one=True),
    "apple": small("food-and-kitchen/food_apple_01", turn=SAME, tris=1600),
    "potato": small("food-and-kitchen/sweet_potato", turn=turn(Z, Y), tris=600),
    "water": small("food-and-kitchen/plastic_thermos", turn=SAME, length=0.22, tris=1500, one=True),
    "ammo": small("containers-and-storage/ammo_box", turn=FRONT, tris=1800),
    "fuel": small("containers-and-storage/metal_jerrycan", turn=FRONT, tris=2500),
    "repair_kit": small("tools-and-equipment/metal_toolbox", turn=FRONT, tris=2000),
    "electronics": small("electronics-and-appliances/circuit_board", turn=SAME, tris=800, one=True),
    "schematic": small("office-and-stationery/office_notepads", turn=SAME, tris=600, one=True),
    "scrap": small("vehicles-and-transport/rusted_wheel_rim_01", turn=turn(X, Y), tris=1500, length=0.36),
    # ---------------------------------------------------------------- the street (City's slots)
    "road_barrier": prop("industrial-and-infrastructure/concrete_road_barrier", turn=turn(Y, Z), origin="foot", size=(None, 2.3, 1.0), tris=2500),
    "hydrant": prop("industrial-and-infrastructure/fire_hydrant", parts=r"aged", turn=FRONT, origin="foot", tris=3000),
    "trash_can": prop("containers-and-storage/metal_trash_can", parts=r"rust", turn=FRONT, origin="foot", tris=2500),
    "trashbag": prop("containers-and-storage/trashbag", turn=FRONT, origin="foot", tris=1800),
    "manhole": prop("industrial-and-infrastructure/water_manhole_cover", turn=SAME, origin="foot", size=(0.84, 0.84, None), tris=2200, tex=512),
    "street_cabinet": prop("industrial-and-infrastructure/utility_box_02", turn=FRONT, origin="foot", tris=1500),
    "bag_heap_01": prop("containers-and-storage/compost_bags", turn=turn(X, Z), origin="foot", tris=4000),
    "street_junk_01": prop("vehicles-and-transport/old_tyre", turn=turn(Z, Y), origin="foot", tris=1200, tex=512),
    "street_junk_02": prop("containers-and-storage/cardboard_box_01", turn=FRONT, origin="foot", tris=900, tex=512),
    "street_junk_03": prop("containers-and-storage/Barrel_01", turn=FRONT, origin="foot", tris=1600),
    "street_junk_04": prop("containers-and-storage/wooden_crate_02", turn=FRONT, origin="foot", tris=1600),
    "street_junk_05": prop("containers-and-storage/metal_jerrycan", turn=FRONT, origin="foot", tris=1200, tex=512),
    "meter_box": prop("industrial-and-infrastructure/utility_box_01", "Buildings", turn=FRONT, origin="wall", lift=1.0, size=(None, None, 0.62), tris=900, tex=512),
    "window_ac": prop("industrial-and-infrastructure/exterior_aircon_unit", "Buildings", parts=r"rusted", turn=FRONT, origin="wall", lift=-0.24, size=(None, 0.66, None), tris=2500),
    # ---------------------------------------------------------------- cars, under their tarpaulins (lengths from the game's car table)
    "car_sedan": prop("vehicles-and-transport/covered_car", "Vehicles", turn=turn(-Y, Z), origin="foot", size=(4.65, 1.84, 1.45), tris=13000),
    "car_hatch": prop("vehicles-and-transport/covered_car", "Vehicles", turn=turn(Y, Z), origin="foot", size=(4.05, 1.80, 1.49), tris=13000),
    "car_van": prop("vehicles-and-transport/covered_car", "Vehicles", turn=turn(-Y, Z), origin="foot", size=(5.1, 2.0, 2.02), tris=13000),
    "car_pickup": prop("vehicles-and-transport/covered_car", "Vehicles", turn=turn(Y, Z), origin="foot", size=(5.45, 1.98, 1.8), tris=13000),
    # ---------------------------------------------------------------- rocks and growth
    "rock_01": prop("nature-3/namaqualand_boulder_02", "Rocks", turn=SAME, origin="foot", size=(1.6, None, None), tris=1800),
    "rock_02": prop("nature/boulder_01", "Rocks", turn=turn(Y, Z), origin="foot", size=(1.6, None, None), tris=1800),
    "rock_03": prop("nature-5/rock_07", "Rocks", turn=turn(Y, Z), origin="foot", size=(1.5, None, None), tris=1500),
    "pebble_01": prop("nature-5/stone_01", "Foliage", turn=SAME, origin="foot", tris=450, tex=256),
    "pebble_02": prop("nature-5/rock_09", "Foliage", turn=SAME, origin="foot", tris=450, tex=256),
    "grass_01": prop("nature-2/grass_medium_02", "Foliage", parts=r"_(a|b|c)", stack=0.07, turn=SAME, origin="foot", size=(None, None, 0.3), tris=1100, tex=512),
    "grass_02": prop("nature-2/grass_medium_02", "Foliage", parts=r"_(b|c|d)", stack=0.08, turn=SAME, origin="foot", size=(None, None, 0.4), tris=1400, tex=512),
    "grass_03": prop("nature-2/grass_medium_02", "Foliage", parts=r"_(c|d|e)", stack=0.08, turn=SAME, origin="foot", size=(None, None, 0.48), tris=1400, tex=512),
    "fern_01": prop("nature/fern_02", "Foliage", parts=r"_b", turn=SAME, origin="foot", tris=1600, tex=512),
    "fern_02": prop("nature/fern_02", "Foliage", parts=r"_c", turn=SAME, origin="foot", tris=1600, tex=512),
    "bush_01": prop("nature-5/shrub_02", "Foliage", parts=r"_(a|b|c|d)", stack=0.22, turn=SAME, origin="foot", size=(None, None, 1.25), tris=4500, tex=1024),
    "bush_02": prop("nature-5/shrub_02", "Foliage", parts=r"_(b|c|d)", stack=0.16, turn=SAME, origin="foot", size=(None, None, 0.9), tris=3500, tex=1024),
    "deadfall_01": prop("nature/dead_tree_trunk", "Foliage", turn=SAME, origin="foot", size=(2.2, None, None), tris=1500),
    "deadfall_02": prop("nature-5/tree_stump_01", "Foliage", turn=SAME, origin="foot", size=(1.1, None, None), tris=1500),
}


def source_file(root, source):
    if source.startswith("mc:"):
        return os.path.join(root, "mc/public/models/fp", source[3:] + ".glb")
    repo, name = source.split("/")
    found = glob.glob(os.path.join(root, "polyhaven-models-" + repo, name, "1k", "*.gltf"))
    if not found:
        raise FileNotFoundError(source)
    return found[0]


def box_of(obj):
    co = [v.co for v in obj.data.vertices]
    return (Vector((min(c[k] for c in co) for k in range(3))), Vector((max(c[k] for c in co) for k in range(3))))


def load(root, spec, fresh=True):
    if fresh:
        bpy.ops.wm.read_factory_settings(use_empty=True)
    there = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=source_file(root, spec["source"]))
    meshes = [o for o in bpy.data.objects if o.type == "MESH" and o not in there]
    keep = [o for o in meshes if re.search(spec.get("parts", "."), o.name)]
    if spec.get("one") and keep:  # several copies side by side: take the most detailed one
        keep = [max(keep, key=lambda o: len(o.data.vertices))]
    if not keep:
        raise ValueError("no part matches; there are " + ", ".join(o.name for o in meshes))
    for o in keep:
        world = o.matrix_world.copy()
        o.parent = None
        o.data = o.data.copy()
        if o.data.shape_keys:
            o.shape_key_clear()
        o.data.transform(world)
        o.matrix_world = Matrix()
    if spec.get("stack"):  # thin plants: the clumps of a set, on one spot and turned, make a full one
        for i, o in enumerate(sorted(keep, key=lambda o: o.name)):
            lo, hi = box_of(o)
            o.data.transform(Matrix.Translation((-(lo.x + hi.x) / 2, -(lo.y + hi.y) / 2, -lo.z)))
            o.data.transform(Matrix.Rotation(i * 2 * math.pi / len(keep) + 0.4, 4, "Z"))
            o.data.transform(Matrix.Translation((math.cos(i * 2.4) * spec["stack"], math.sin(i * 2.4) * spec["stack"], 0)))
    for o in list(bpy.data.objects):
        if o not in keep and o not in there:
            bpy.data.objects.remove(o)
    bpy.ops.object.select_all(action="DESELECT")
    for o in keep:
        o.select_set(True)
    bpy.context.view_layer.objects.active = keep[0]
    if len(keep) > 1:
        bpy.ops.object.join()
    return bpy.context.view_layer.objects.active


def place(obj, spec):
    me = obj.data
    me.transform(spec.get("turn", SAME))
    lo, hi = box_of(obj)
    size = hi - lo
    if "length" in spec:
        me.transform(Matrix.Scale(spec["length"] / max(size), 4))
    elif "size" in spec:
        # the given sides are met exactly; the others follow the first given one
        want = spec["size"]
        given = [w / size[k] for k, w in enumerate(want) if w]
        scale = [want[k] / size[k] if want[k] else given[0] for k in range(3)]
        me.transform(Matrix.Diagonal((*scale, 1)))
    lo, hi = box_of(obj)
    mid = (lo + hi) * 0.5
    origin = spec.get("origin", "foot")
    if origin == "foot":
        at = Vector((mid.x, mid.y, lo.z))
    elif origin == "centre":
        at = mid
    elif origin == "keep":
        at = Vector()
    elif origin == "wall":  # hangs on a wall behind it
        at = Vector((lo.x, mid.y, lo.z - spec.get("lift", 0.0)))
    elif origin[0] == "handle":
        x = lo.x + origin[1]
        near = [v.co for v in me.vertices if abs(v.co.x - x) < 0.02]
        if near:
            at = Vector((x, sum(c.y for c in near) / len(near), sum(c.z for c in near) / len(near)))
        else:
            at = Vector((x, mid.y, mid.z))
    else:  # ("grip", fraction along, fraction up)
        at = Vector((lo.x + (hi.x - lo.x) * origin[1], mid.y, lo.z + (hi.z - lo.z) * origin[2]))
    me.transform(Matrix.Translation(-at))
    if "back" in spec:  # cut off what reaches further back than this: a stock in the player's face
        cut = bmesh.new()
        cut.from_mesh(me)
        bmesh.ops.bisect_plane(cut, geom=cut.verts[:] + cut.edges[:] + cut.faces[:], plane_co=(-spec["back"], 0, 0),
                               plane_no=(1, 0, 0), clear_inner=True)
        edges = [e for e in cut.edges if e.is_boundary and all(abs(v.co.x + spec["back"]) < 1e-5 for v in e.verts)]
        bmesh.ops.holes_fill(cut, edges=edges)
        cut.to_mesh(me)
        cut.free()


def triangles(obj):
    obj.data.calc_loop_triangles()
    return len(obj.data.loop_triangles)


def trim(obj, budget):
    if triangles(obj) <= budget * 1.1:
        return
    # scans come split along every texture seam, which stops the collapse: weld first
    weld = bmesh.new()
    weld.from_mesh(obj.data)
    bmesh.ops.remove_doubles(weld, verts=weld.verts, dist=0.0005)
    weld.to_mesh(obj.data)
    weld.free()
    for _ in range(3):
        now = triangles(obj)
        if now <= budget * 1.1:
            break
        bpy.context.view_layer.objects.active = obj
        cut = obj.modifiers.new("cut", "DECIMATE")
        cut.ratio = budget / now
        cut.use_collapse_triangulate = True
        bpy.ops.object.modifier_apply(modifier=cut.name)


def feeding(socket):
    """the image that ends up in this input, however many nodes lie between"""
    todo = [socket]
    while todo:
        for link in todo.pop().links:
            node = link.from_node
            if node.type == "TEX_IMAGE" and node.image:
                return node.image
            todo.extend(node.inputs)
    return None


def picture_of(image, work):
    path = bpy.path.abspath(image.filepath) if image.filepath else ""
    if not os.path.exists(path):  # packed inside a .glb
        path = os.path.join(work, "packed.png")
        image.file_format = "PNG"
        image.filepath_raw = path
        image.save()
    with Image.open(path) as opened:
        opened.load()
        return opened


def save_texture(picture, size, path, kind):
    if max(picture.size) > size:
        picture = picture.resize((size, size), Image.LANCZOS)
    if kind == "n":  # glTF normal maps point green up, Unreal's point it down
        r, g, b = picture.convert("RGB").split()
        picture = Image.merge("RGB", (r, g.point(lambda v: 255 - v), b))
    os.makedirs(os.path.dirname(path), exist_ok=True)
    if path.endswith(".png"):
        picture.convert("RGBA").save(path, optimize=True)
    else:
        picture.convert("RGB").save(path, quality=88)


# scans that stood out beside everything else, as too clean or too dark: name of the scan ->
# (brightness, the colour of its dust, how much dust on average, how much dirt darkens it)
TONES = {
    "covered_car": (2.3, (128, 118, 98), 0.34, 0.25),          # a black cover reads as a hole in the street
    "electric_stove": (0.92, (132, 112, 80), 0.3, 0.45),        # showroom white
    "modular_factory_facade": (0.95, (112, 100, 80), 0.24, 0.4),
}


def toned(stem, tag, picture):
    """a colour picture brought into line with the rest; the see-through parts (glass) are left alone"""
    tone = TONES.get(stem)
    if not tone or "glass" in tag:
        return picture
    import numpy as np
    bright, dust, amount, dirt = tone
    rgb = np.asarray(picture.convert("RGB"), np.float32)
    rng = np.random.default_rng(sum(map(ord, stem + tag)))

    def blotches(cells):
        small = Image.fromarray((rng.random((cells, cells)) * 255).astype(np.uint8), "L")
        return np.asarray(small.resize(picture.size, Image.BICUBIC), np.float32) / 255

    cover = np.clip((blotches(7) * 0.6 + blotches(29) * 0.4 - 0.5) * 2.4 + 1.0, 0, 2)[..., None] * amount
    grime = 1.0 - dirt * np.clip((blotches(13) * 0.65 + blotches(90) * 0.35 - 0.42) * 2.2, 0, 1)[..., None]
    out = np.clip(rgb * bright, 0, 255) * (1 - cover) + np.array(dust, np.float32) * cover
    result = Image.fromarray(np.clip(out * grime, 0, 255).astype(np.uint8), "RGB")
    if "A" in picture.mode:
        result.putalpha(picture.getchannel("A"))
    return result


def surfaces(obj, spec, out_dir, work):
    """writes each material's textures to _Textures/ (shared between models of one source) and
    says which belongs where; the import script makes the Unreal materials from this"""
    stem = re.sub(r"[^A-Za-z0-9]+", "_", spec["source"].split("/")[-1].replace("mc:", ""))
    found = {}
    for index, slot in enumerate(obj.material_slots):
        material = slot.material
        if not material:
            continue
        tag = re.sub(r"[^A-Za-z0-9]+", "_", material.name)
        shader = next((n for n in material.node_tree.nodes if n.type == "BSDF_PRINCIPLED"), None)
        entry = {}
        if shader:
            inputs = shader.inputs
            colour = feeding(inputs["Base Color"])
            alpha = feeding(inputs["Alpha"])
            normal = feeding(inputs["Normal"])
            packed = feeding(inputs["Roughness"]) or feeding(inputs["Metallic"])
            for kind, image in (("c", colour), ("n", normal), ("orm", packed)):
                if image is None:
                    continue
                picture = picture_of(image, work)
                see_through = False
                if kind == "c" and alpha is not None:
                    cut = picture_of(alpha, work)
                    mask = cut.getchannel("A") if "A" in cut.mode else cut.convert("L")
                    see_through = mask.getextrema()[0] < 128
                    if see_through:
                        picture = picture.convert("RGB")
                        picture.putalpha(mask.resize(picture.size))
                if kind == "c":
                    picture = toned(stem, tag, picture)
                name = "T_%s_%s_%s_%d.%s" % (stem, tag, kind, spec["tex"], "png" if see_through else "jpg")
                save_texture(picture, spec["tex"], os.path.join(out_dir, "_Textures", name), kind)
                entry[{"c": "colour", "n": "normal", "orm": "orm"}[kind]] = name
                if see_through:
                    entry["masked"] = True
            if "colour" not in entry:
                entry["flat"] = [round(v, 4) for v in inputs["Base Color"].default_value[:3]]
            if "orm" not in entry:
                entry["roughness"] = round(inputs["Roughness"].default_value, 3)
                entry["metallic"] = round(inputs["Metallic"].default_value, 3)
        material.name = "M%d_%s" % (index, tag)
        found[material.name] = entry
    return found


def build(root, name, out_dir):
    spec = SPECS[name]
    with tempfile.TemporaryDirectory() as work:
        obj = load(root, spec)
        place(obj, spec)
        before = triangles(obj)
        trim(obj, spec["tris"])
        looks = surfaces(obj, spec, out_dir, work)
        obj.name = obj.data.name = "SM_" + name
        folder = os.path.join(out_dir, spec["category"])
        os.makedirs(folder, exist_ok=True)
        path = os.path.join(folder, "SM_%s.glb" % name)
        bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", export_yup=True, export_tangents=False,
                                  export_image_format="NONE")
        with open(path[:-4] + ".json", "w") as f:
            json.dump(looks, f, indent=1, sort_keys=True)
        lo, hi = box_of(obj)
        print("BUILT %-16s %6d -> %5d tris  size %s  from %s  %d KB" % (
            name, before, triangles(obj), " ".join("%.2f" % v for v in hi - lo),
            " ".join("%.2f" % v for v in lo), os.path.getsize(path) // 1024))


if __name__ == "__main__":
    sources, out = sys.argv[1], sys.argv[2]
    failed = []
    for wanted in sys.argv[3:] or list(SPECS):
        try:
            build(sources, wanted, out)
        except Exception as error:  # report every one, do not stop at the first
            failed.append(wanted)
            print("FAILED %s: %s" % (wanted, error))
    if failed:
        sys.exit("failed: " + " ".join(failed))

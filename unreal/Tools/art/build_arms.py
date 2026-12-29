"""The player's own arms and hands, posed around each held item and saved as SM_arms_<item>.

    python3.11 build_arms.py <sources> <out> [--preview dir] [name ...]

<sources> is build_props.py's: it needs mc/public/models/fp/arms_military.glb (the arms of
Rocketbox's Military_Male_03, MIT, insignia painted out). <out> is unreal/ArtSource, after
build_props.py has put the items there.

The work is done in the player's own view: the camera at the origin looking down -Z with Y up,
as the game's pose rules (Source/Z1/Player/Rules/Z1ViewPose.cpp) write it. The arms are posed
around the item where the hip pose holds it, then moved into the item's frame, so that in play
they ride with the item. --preview renders what the player would see.
"""
import math
import os
import sys
import tempfile

import bpy
import bmesh
from mathutils import Matrix, Quaternion, Vector

import build_props as props

# Z1ViewPose.cpp's hip poses: where the grip is (metres right, up, back) and how it is turned
HIP = {
    "long": ((0.16, -0.19, -0.32), (0.0, 0.04, 0.0)),
    "short": ((0.15, -0.17, -0.33), (0.02, 0.05, 0.0)),
    "melee": ((0.20, -0.27, -0.36), (1.05, 0.25, -0.3)),
    "stab": ((0.17, -0.24, -0.33), (0.25, 0.2, -0.2)),
    "hold": ((0.14, -0.20, -0.30), (0.15, 0.25, 0.0)),
    "fist": ((0.15, -0.20, -0.30), (0.3, 0.0, 0.0)),
}
FIST_LEFT = (-0.15, -0.21, -0.29)

# the item's Blender frame (+X forward, +Z up, -Y right) into the view's local frame
ITEM_TO_VIEW = Matrix(((0, -1, 0, 0), (0, 0, 1, 0), (-1, 0, 0, 0), (0, 0, 0, 1)))


def held_at(kind):
    place, (rx, ry, rz) = HIP[kind]
    turn = Matrix.Rotation(ry, 4, "Y") @ Matrix.Rotation(rx, 4, "X") @ Matrix.Rotation(rz, 4, "Z")
    return Matrix.Translation(place) @ turn


def hand(at, along, palm, curl=1.0, trigger=False, arm=True):
    """where a hand grips, in the item's frame: `at` the middle of what it holds, `along` the
    held bar from little finger to thumb, `palm` the way the palm presses"""
    return {"at": Vector(at), "along": Vector(along).normalized(), "palm": Vector(palm).normalized(),
            "curl": curl, "trigger": trigger}


UP, FWD, LEFT, RIGHT = (0, 0, 1), (1, 0, 0), (0, 1, 0), (0, -1, 0)


def gun(fore, fore_up=0.0):
    return ("long", hand((-0.015, 0.0, -0.01), (0.35, 0, 1), LEFT, 0.9, True),
            hand((fore, 0.0, fore_up), FWD, (0, -0.35, 1), 0.75))


def swung(two, radius=0.0):
    right = hand((0.02, 0, radius), FWD, LEFT)
    return ("melee", right, hand((-0.065, 0, radius), FWD, RIGHT) if two else None)


def cupped(at, curl=0.55):
    return ("hold", hand(at, RIGHT, UP, curl), None)


# item model -> (pose kind, right hand, left hand)
HOLDS = {
    "pistol": ("short", hand((0.0, 0.0, -0.005), (0.3, 0, 1), LEFT, 0.95, True),
               hand((0.012, 0.012, -0.022), (0.3, 0, 1), RIGHT, 0.9)),
    "rifle": gun(0.24, -0.005),
    "shotgun": gun(0.27, -0.005),
    "carbine": gun(0.22, -0.02),
    "knife": ("stab", hand((0.0, 0, 0), FWD, LEFT), None),
    "machete": ("melee", hand((0.0, 0, 0), FWD, LEFT), None),
    "bat": swung(True),
    "axe": swung(True),
    "sledge": swung(True),
    "crowbar": swung(False),
    "hammer": swung(False),
    "flashlight": ("melee", hand((0.0, 0, 0), FWD, LEFT), None),
    "grenade": ("hold", hand((0.0, 0, 0), FWD, LEFT), None),
    "noisemaker": cupped((0.0, 0, -0.085)),
    "medkit": cupped((0.0, 0, 0.0), 0.35),
    "bandage": cupped((0.0, 0, 0.0)),
    "beans": cupped((0.0, 0, 0.0)),
    "soda": cupped((0.0, 0, 0.0)),
    "tin": cupped((0.0, 0, 0.0)),
    "apple": cupped((0.0, 0, 0.005), 0.7),
    "potato": cupped((0.0, 0, 0.005), 0.7),
    "water": ("hold", hand((0.0, 0, 0.11), UP, LEFT, 0.85), None),
    # the bow arm and the drawing hand
    "bow": ("long", hand((0.0, 0, 0), UP, LEFT), hand((-0.14, 0.0, 0.0), UP, (0.35, -1, 0), 1.0)),
    "arrow": ("hold", hand((0.0, 0, 0), FWD, LEFT), None),
    "molotov": ("hold", hand((0.0, 0, 0.07), UP, LEFT, 0.85), None),
    "painkillers": cupped((0.0, 0, 0.05)),
    "antibiotics": cupped((0.0, 0, 0.05)),
    "nails": cupped((0.0, 0, 0.012)),
    "cloth": cupped((0.0, 0, 0.035), 0.35),
    "jerky": cupped((0.0, 0, 0.012)),
    "suppressor": ("hold", hand((0.0, 0, 0.019), FWD, LEFT), None),
    "plank": ("melee", hand((-0.25, 0, 0.016), FWD, LEFT), None),
    "fists": ("fist", hand((0.0, 0, 0), (0.0, 0.35, 1), (1, 0.4, 0), 1.25), None),
}

SHOULDER = {"R": Vector((0.21, -0.40, 0.02)), "L": Vector((-0.13, -0.37, -0.14))}
ELBOW_TO = {"R": Vector((0.8, -1.0, 0.2)), "L": Vector((-1.0, -0.8, 0.2))}
PALM_AHEAD, PALM_DEEP = 0.078, 0.028  # from the wrist to the middle of what the hand holds


class Arm:
    """one side of the rig, posed by setting each bone's matrix"""

    def __init__(self, sources, side):
        before = set(bpy.data.objects)
        bpy.ops.import_scene.gltf(filepath=os.path.join(sources, "mc/public/models/fp/arms_military.glb"))
        new = [o for o in bpy.data.objects if o not in before]
        self.rig = next(o for o in new if o.type == "ARMATURE")
        self.mesh = next(o for o in new if o.type == "MESH" and o.parent == self.rig)
        for o in new:
            if o not in (self.rig, self.mesh):
                bpy.data.objects.remove(o)
        self.side = side
        other = "L" if side == "R" else "R"
        drop = {g.index for g in self.mesh.vertex_groups if g.name.endswith("." + other)}
        cut = bmesh.new()
        cut.from_mesh(self.mesh.data)
        weights = cut.verts.layers.deform.active
        gone = [v for v in cut.verts if sum(w for g, w in v[weights].items() if g in drop) > 0.5]
        bmesh.ops.delete(cut, geom=gone, context="VERTS")
        cut.to_mesh(self.mesh.data)
        cut.free()

    def rest(self, bone):
        return self.rig.data.bones[bone + "." + self.side].head_local.copy()

    def set(self, bone, rotation, head):
        """turns the bone by `rotation` from its rest and puts its head at `head`"""
        data = self.rig.data.bones[bone + "." + self.side]
        matrix = (rotation @ data.matrix_local.to_quaternion()).to_matrix().to_4x4()
        matrix.translation = head
        self.rig.pose.bones[bone + "." + self.side].matrix = matrix
        bpy.context.view_layer.update()

    def pose(self, grip, shoulder, elbow_to):
        """grip: at / along / palm in view space"""
        along = grip["along"]
        palm = (grip["palm"] - along * grip["palm"].dot(along)).normalized()
        # fingers run across the held bar; which way depends on the hand
        fingers = along.cross(palm) if self.side == "R" else palm.cross(along)
        fingers = -fingers if self.side == "R" else -fingers
        wrist = grip["at"] - fingers * PALM_AHEAD - palm * PALM_DEEP

        upper = (self.rest("LowerArm") - self.rest("UpperArm")).length
        lower = (self.rest("Wrist") - self.rest("LowerArm")).length
        reach = wrist - shoulder
        length = min(reach.length, (upper + lower) * 0.999)
        aim = reach.normalized()
        shoulder = wrist - aim * length  # too far: the shoulder comes forward, it is off the picture
        near = (upper * upper - lower * lower + length * length) / (2 * length)
        out = elbow_to - aim * elbow_to.dot(aim)
        elbow = shoulder + aim * near + out.normalized() * math.sqrt(max(0.0, upper * upper - near * near))

        def swing(bone_from, bone_to, target_from, target_to):
            now = (self.rest(bone_to) - self.rest(bone_from)).normalized()
            return now.rotation_difference((target_to - target_from).normalized())

        rest_fingers = (self.rest("Middle1") - self.rest("Wrist")).normalized()
        rest_along = self.rest("Index1") - self.rest("Pinky1")
        rest_along = (rest_along - rest_fingers * rest_along.dot(rest_fingers)).normalized()
        rest_palm = rest_fingers.cross(rest_along) if self.side == "L" else rest_along.cross(rest_fingers)
        source = Matrix((rest_fingers, rest_along, rest_fingers.cross(rest_along))).transposed()
        flat_fingers = (fingers - along * fingers.dot(along)).normalized()
        target = Matrix((flat_fingers, along, flat_fingers.cross(along))).transposed()
        hand_turn = (target @ source.transposed()).to_quaternion()
        del rest_palm

        self.set("UpperArm", swing("UpperArm", "LowerArm", shoulder, elbow), shoulder)
        forearm = swing("LowerArm", "Wrist", elbow, wrist)
        # half the wrist's twist goes into the forearm, so that the skin there does not pinch
        axis = (wrist - elbow).normalized()
        left_over = hand_turn @ forearm.inverted()
        twist = 2 * math.atan2(Vector((left_over.x, left_over.y, left_over.z)).dot(axis), left_over.w)
        twist = (twist + math.pi) % (2 * math.pi) - math.pi
        forearm = Quaternion(axis, twist * 0.5) @ forearm
        self.set("LowerArm", forearm, elbow)
        self.set("Wrist", hand_turn, wrist)

        for finger in ("Index", "Middle", "Ring", "Pinky", "Thumb"):
            thumb = finger == "Thumb"
            angles = (15, 30, 30) if thumb else (55, 75, 55)
            if grip["trigger"] and finger == "Index":
                angles = (12, 30, 25)
            turned = hand_turn
            head = wrist + hand_turn @ (self.rest(finger + "1") - self.rest("Wrist"))
            for joint in (1, 2, 3):
                bone = finger + str(joint)
                if joint < 3:
                    step = self.rest(finger + str(joint + 1)) - self.rest(bone)
                else:
                    step = self.rest(bone) - self.rest(finger + str(joint - 1))
                now = (turned @ step).normalized()
                # bend towards the palm (the thumb also across it)
                towards = palm if not thumb else (palm * 0.6 - along * 0.4 + flat_fingers * 0.5).normalized()
                axis = now.cross(towards)
                if axis.length > 1e-4:
                    turned = Quaternion(axis.normalized(), math.radians(angles[joint - 1] * grip["curl"])) @ turned
                self.set(bone, turned, head)
                head = head + turned @ step

    def bake(self):
        bpy.context.view_layer.objects.active = self.mesh
        bpy.ops.object.select_all(action="DESELECT")
        self.mesh.select_set(True)
        for modifier in list(self.mesh.modifiers):
            if modifier.type == "ARMATURE":
                bpy.ops.object.modifier_apply(modifier=modifier.name)
        world = self.mesh.matrix_world.copy()
        self.mesh.parent = None
        self.mesh.data.transform(world)
        self.mesh.matrix_world = Matrix()
        bpy.data.objects.remove(self.rig)
        return self.mesh


def posed(sources, name):
    kind, right, left = HOLDS[name]
    at = held_at(kind) @ ITEM_TO_VIEW
    hands = [("R", right, None)]
    if left:
        hands.append(("L", left, None))
    if name == "fists":  # the left fist hangs on its own, mirrored
        hands.append(("L", right, Vector(FIST_LEFT)))
    meshes = []
    for side, grip, fixed in hands:
        arm = Arm(sources, side)
        along, palm = grip["along"], grip["palm"]
        if fixed is not None:
            along, palm = Vector((along.x, -along.y, along.z)), Vector((palm.x, -palm.y, palm.z))
        turn = at.to_3x3()
        where = dict(grip, at=fixed if fixed is not None else at @ grip["at"], along=turn @ along, palm=turn @ palm)
        arm.pose(where, SHOULDER[side], ELBOW_TO[side])
        meshes.append(arm.bake())
    for m in meshes[1:]:  # both arms wear the one material
        m.data.materials[0] = meshes[0].data.materials[0]
    bpy.ops.object.select_all(action="DESELECT")
    for m in meshes:
        m.select_set(True)
    bpy.context.view_layer.objects.active = meshes[0]
    if len(meshes) > 1:
        bpy.ops.object.join()
    mesh = bpy.context.view_layer.objects.active
    # the hands are a few hundred triangles: one round of smoothing, they fill a lot of the picture
    smooth = mesh.modifiers.new("smooth", "SUBSURF")
    smooth.levels = smooth.render_levels = 1
    bpy.ops.object.modifier_apply(modifier=smooth.name)
    return mesh, at


def paint(obj, looks, textures):
    """colour pictures back onto the materials, for the preview"""
    for slot in obj.material_slots:
        part = looks.get(slot.material.name.split(".")[0], {})
        if "colour" not in part:
            continue
        shader = next(n for n in slot.material.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
        node = slot.material.node_tree.nodes.new("ShaderNodeTexImage")
        node.image = bpy.data.images.load(os.path.join(textures, part["colour"]), check_existing=True)
        slot.material.node_tree.links.new(node.outputs["Color"], shader.inputs["Base Color"])
        shader.inputs["Roughness"].default_value = 0.65
        shader.inputs["Metallic"].default_value = 0.0


def preview(mesh, at, out_dir, out, name):
    """the player's eye: camera at the origin, the game's 70 degrees up and down, 16:9"""
    scene = bpy.context.scene
    item = os.path.join(out, "Items", "SM_%s.glb" % name)
    if os.path.exists(item):
        with open(item[:-4] + ".json") as f:
            looks = props.json.load(f)
        before = set(bpy.data.objects)
        bpy.ops.import_scene.gltf(filepath=item)
        for o in set(bpy.data.objects) - before:
            if o.type == "MESH":
                o.data.transform(o.matrix_world)
                o.matrix_world = Matrix()
                o.data.transform(at)
                paint(o, looks, os.path.join(out, "_Textures"))
    camera = bpy.data.cameras.new("eye")
    camera.sensor_fit = "VERTICAL"
    camera.angle_y = math.radians(70)
    camera.clip_start = 0.2  # Unreal's 10 cm, with the hands drawn at half size
    eye = bpy.data.objects.new("eye", camera)
    scene.collection.objects.link(eye)
    scene.camera = eye
    sun = bpy.data.lights.new("sun", "SUN")
    sun.energy = 3
    lamp = bpy.data.objects.new("sun", sun)
    lamp.rotation_euler = (math.radians(-35), math.radians(25), 0)
    scene.collection.objects.link(lamp)
    world = bpy.data.worlds.new("sky")
    scene.world = world
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs[0].default_value = (0.35, 0.4, 0.48, 1)
    scene.render.engine = "CYCLES"
    scene.cycles.samples = 12
    scene.render.resolution_x, scene.render.resolution_y = 640, 360
    scene.render.filepath = os.path.join(out_dir, name + ".png")
    bpy.ops.render.render(write_still=True)


def build(sources, out, name, preview_dir):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    mesh, at = posed(sources, name)
    with tempfile.TemporaryDirectory() as work:
        looks = props.surfaces(mesh, {"source": "arms", "tex": 1024}, out, work)
        if preview_dir:
            paint(mesh, looks, os.path.join(out, "_Textures"))
            preview(mesh, at, preview_dir, out, name)
            for o in list(bpy.data.objects):
                if o != mesh:
                    bpy.data.objects.remove(o)
        mesh.data.transform(at.inverted())
        mesh.name = mesh.data.name = "SM_arms_" + name
        path = os.path.join(out, "Items", "SM_arms_%s.glb" % name)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        bpy.ops.object.select_all(action="DESELECT")
        mesh.select_set(True)
        bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", export_yup=True, use_selection=True,
                                  export_image_format="NONE", export_skins=False)
        with open(path[:-4] + ".json", "w") as f:
            props.json.dump(looks, f, indent=1, sort_keys=True)
    print("BUILT arms_%-12s %5d tris  %d KB" % (name, props.triangles(mesh), os.path.getsize(path) // 1024))


if __name__ == "__main__":
    args = sys.argv[1:]
    folder = None
    if "--preview" in args:
        i = args.index("--preview")
        folder = args[i + 1]
        del args[i:i + 2]
        os.makedirs(folder, exist_ok=True)
    for wanted in args[2:] or list(HOLDS):
        build(args[0], args[1], wanted, folder)

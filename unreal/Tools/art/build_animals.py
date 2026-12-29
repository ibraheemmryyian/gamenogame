"""The game's animals as skinned, animated meshes with painted fur: our own work (CC0). The bodies are
sculpted from the same measurements as the shapes the game makes in code (Wildlife/Rules/
Z1WildModels.cpp), so they are the size the server and the game expect. Writes
unreal/ArtSource/Animals/SK_<word>.glb with clips A_<word>_idle, walk, run, graze, attack, rest, die.

    python3.11 build_animals.py ../../ArtSource [word ...]
"""
import math
import os
import random
import sys
import tempfile

import bpy
import bmesh
import numpy as np
from mathutils import Matrix, Quaternion, Vector
from PIL import Image

from build_characters import noise, fbm, smooth, position_map

FPS = 15
WORK = ""


def plan(chest, middle, rump, withers, flat, neck_low, neck_high, skull, nose, shoulder, knee, hip, hock,
         fore_top, fore_knee, hind_top, hind_hock, cannon, foot, hoofed, ear, ear_wide, ear_out,
         tail, tail_root, tail_full, tail_drop, cell, walk, run):
    return dict(locals())


# cm. Trunk and head points are (x forward, radius, height); leg joints are (x, half spread, height).
DEER = plan((25, 17.5, 80), (-4, 15.2, 81), (-35, 16, 85), (14, 9, 88), 1.25, (36, 12, 88), (60, 7.2, 119), (66, 7.3, 124), (88, 3.3, 115),
            (29, 9, 78), (30, 9, 42), (-34, 9, 84), (-45, 9, 43), 8.2, 2.5, 12.5, 2.8, 1.7, 2.4, True, 17, 6.5, 0.9, 15, 3.2, 4.4, 1.1, 2.3, 95, 330)
BOAR = plan((24, 23.5, 54), (-5, 21, 51), (-34, 18.5, 50), (16, 15, 68), 1.28, (38, 18.5, 54), (55, 14, 49), (62, 12, 47), (93, 5.2, 34),
            (27, 11, 48), (28, 11, 24), (-34, 10, 48), (-42, 10, 25), 9.5, 3.7, 13, 3.9, 2.9, 3.5, True, 12, 8, 0.55, 20, 1.4, 1.2, 1.3, 2.4, 60, 190)
RABBIT = plan((8, 5.6, 10.5), (0, 6.8, 11.5), (-8, 7.6, 11), (3, 4, 14), 1.08, (11, 4.8, 13.5), (15, 3.9, 18), (17, 4.3, 19.5), (22, 2.5, 18),
              (8.5, 3.6, 9), (9.5, 3.6, 5), (-7, 4.4, 10), (-13, 4.6, 3.2), 2.7, 1.3, 5.6, 1.6, 1.1, 1.5, False, 11.5, 3.2, 0.25, 5, 2.6, 2.7, -0.4, 0.95, 26, 120)
FOX = plan((18, 9, 29), (-1, 7.6, 30), (-19, 7.8, 30), (10, 5.5, 32), 1.2, (24, 7, 33), (31, 5.4, 40), (35, 6, 42), (49, 1.8, 38.5),
           (19, 5, 28), (20, 5, 14), (-19, 5, 29), (-26, 5, 12.5), 4.4, 1.7, 6, 1.8, 1.5, 2, False, 9.5, 5.5, 0.35, 40, 3, 6.4, 0.55, 1.25, 52, 190)
DOG = plan((21, 13.6, 46), (-1, 11, 48), (-23, 11.4, 48.5), (12, 8, 52.5), 1.22, (29, 10, 53), (40, 7.8, 65), (45, 8.3, 68), (63, 3.7, 63),
           (23, 7.5, 44), (24, 7.5, 23), (-23, 7.5, 46), (-32, 7.5, 19), 6.6, 2.7, 8.6, 2.7, 2.1, 3.1, False, 10.5, 6, 0.4, 36, 3.2, 3.6, 0.7, 1.7, 72, 230)
RAT = plan((5, 2.6, 4.5), (0, 3.2, 4.8), (-5, 3.3, 4.6), (0, 2.4, 6), 1.1, (8, 2.4, 5), (10, 2.1, 5.2), (11.4, 2.1, 5.3), (15.6, 0.8, 4.3),
           (5.2, 1.9, 3.6), (5.8, 1.9, 1.7), (-4.6, 2.1, 3.8), (-7, 2.2, 1.3), 1.3, 0.55, 2.1, 0.6, 0.45, 0.6, False, 2.1, 1.9, 0.7, 19, 0.55, 0.45, 1.3, 0.5, 8, 26)


def coat(back, flank, belly, limb, dark, mark):
    return dict(back=back, flank=flank, belly=belly, limb=limb, dark=dark, mark=mark)


# linear colours, as in the code-made animals
ANIMALS = {
    "stag": (DEER, coat((0.135, 0.070, 0.034), (0.225, 0.122, 0.058), (0.44, 0.36, 0.26), (0.150, 0.086, 0.047), (0.018, 0.015, 0.013), (0.66, 0.61, 0.52)), 8000),
    "doe": (DEER, coat((0.105, 0.072, 0.046), (0.165, 0.118, 0.078), (0.36, 0.32, 0.26), (0.118, 0.084, 0.056), (0.018, 0.015, 0.013), (0.62, 0.58, 0.5)), 7500),
    "boar": (BOAR, coat((0.030, 0.023, 0.018), (0.058, 0.043, 0.032), (0.075, 0.058, 0.045), (0.024, 0.019, 0.016), (0.045, 0.030, 0.027), (0.105, 0.080, 0.058)), 5500),
    "rabbit": (RABBIT, coat((0.150, 0.110, 0.072), (0.205, 0.160, 0.110), (0.52, 0.48, 0.42), (0.19, 0.145, 0.095), (0.030, 0.022, 0.018), (0.74, 0.71, 0.66)), 3000),
    "fox": (FOX, coat((0.250, 0.082, 0.024), (0.360, 0.130, 0.036), (0.60, 0.56, 0.50), (0.022, 0.017, 0.015), (0.014, 0.012, 0.011), (0.68, 0.65, 0.60)), 4500),
    "dog": (DOG, coat((0.050, 0.034, 0.022), (0.185, 0.128, 0.075), (0.33, 0.265, 0.185), (0.21, 0.150, 0.092), (0.012, 0.010, 0.010), (0.30, 0.235, 0.16)), 5500),
    "rat": (RAT, coat((0.058, 0.047, 0.037), (0.085, 0.070, 0.056), (0.20, 0.175, 0.15), (0.26, 0.165, 0.14), (0.012, 0.010, 0.010), (0.27, 0.17, 0.145)), 1600),
}


def at(x, side, z):
    """cm in the game's animal frame (x forward) to Blender metres, the animal facing -Y"""
    return Vector((side / 100.0, -x / 100.0, z / 100.0))


class Body:
    """the masses the body is moulded from, each belonging to a bone, and the bones"""

    def __init__(self, p):
        self.p = p
        self.masses = []  # (bone, a, b, radius a, radius b, width factor)
        self.bones = []   # (name, parent, head, tail)

    def mass(self, bone, a, b, ra, rb, wide=1.0):
        self.masses.append((bone, a, b, ra / 100.0, rb / 100.0, wide))

    def bone(self, name, parent, head, tail):
        self.bones.append((name, parent, head, tail))


def anatomy(p):
    body = Body(p)
    V = lambda point, side=0.0: at(point[0], side, point[2])
    flat = 1.0 / p["flat"]
    chest, middle, rump, withers = p["chest"], p["middle"], p["rump"], p["withers"]
    neck_low, neck_high, skull, nose = p["neck_low"], p["neck_high"], p["skull"], p["nose"]
    hip_top = at(rump[0], 0, rump[2])

    body.bone("root", None, Vector((0, 0, 0)), Vector((0, 0, 0.12)))
    body.bone("hips", "root", hip_top, V(middle))
    body.bone("spine", "hips", V(middle), V(chest))
    body.bone("chest", "spine", V(chest), V(neck_low))
    body.bone("neck", "chest", V(neck_low), V(neck_high))
    body.bone("head", "neck", V(neck_high), V(nose))

    body.mass("spine", V(chest), V(middle), chest[1], middle[1], flat)
    body.mass("chest", V(chest), at(chest[0] + chest[1] * 0.45, 0, chest[2] + 1), chest[1], chest[1] * 0.72, flat)
    body.mass("hips", V(middle), V(rump), middle[1], rump[1], flat)
    body.mass("chest", V(withers), at(withers[0] - 6 * withers[1] / 9, 0, withers[2] - 1), withers[1], withers[1] * 0.8, flat)
    body.mass("neck", V(neck_low), V(neck_high), neck_low[1] * 1.14, neck_high[1] * 1.18, 0.74)
    body.mass("neck", at(chest[0] + chest[1] * 0.4, 0, chest[2]), V(neck_low), chest[1] * 0.7, neck_low[1] * 1.12, 0.7)
    body.mass("neck", at(chest[0] + chest[1] * 0.55, 0, chest[2] - chest[1] * 0.2), V(neck_low).lerp(V(neck_high), 0.6),
              chest[1] * 0.42, neck_high[1] * 0.85, 0.66)                                                              # throat
    body.mass("head", V(neck_high), V(skull), neck_high[1], skull[1], 0.82)
    body.mass("chest", at(chest[0] + chest[1] * 0.25, 0, chest[2] - chest[1] * 0.3), at(middle[0] + 4 * middle[1] / 15, 0, middle[2] - middle[1] * 0.18),
              chest[1] * 0.72, middle[1] * 0.82, flat)                                             # the deep brisket, tucking up to the belly
    muzzle = at(skull[0] + (nose[0] - skull[0]) * 0.55, 0, skull[2] + (nose[2] - skull[2]) * 0.55 - 1.0 * skull[1] / 7)
    body.mass("head", V(skull), muzzle, skull[1], (skull[1] + nose[1]) * 0.44, 0.78)
    body.mass("head", muzzle, V(nose), (skull[1] + nose[1]) * 0.44, nose[1], 0.85)
    body.mass("head", at(skull[0], 0, skull[2] - skull[1] * 0.5), at(nose[0] - nose[1], 0, nose[2] - nose[1] * 0.7),
              skull[1] * 0.55, nose[1] * 0.55, 0.72)  # the jaw

    drop = p["tail_drop"]
    root = (rump[0] - rump[1] * 0.85, rump[2] + rump[1] * 0.45)
    ends = [at(root[0], 0, root[1]),
            at(root[0] - math.cos(drop) * p["tail"] * 0.5, 0, root[1] - math.sin(drop) * p["tail"] * 0.5),
            at(root[0] - math.cos(drop) * p["tail"], 0, max(root[1] - math.sin(drop) * p["tail"], p["tail_full"] * 0.6))]
    body.bone("tail", "hips", ends[0], ends[1])
    body.bone("tail2", "tail", ends[1], ends[2])
    body.mass("tail", ends[0], ends[1], p["tail_root"], p["tail_full"])
    body.mass("tail2", ends[1], ends[2], p["tail_full"], p["tail_full"] * 0.3)

    shoulder, knee, hip, hock = p["shoulder"], p["knee"], p["hip"], p["hock"]
    foot = p["foot"]
    for mark, sign in (("L", 1), ("R", -1)):
        y = shoulder[1] * sign
        top, elbow = at(shoulder[0], y, shoulder[2]), at(knee[0], y, knee[2])
        ankle = at(knee[0] + 0.3 * foot, y, foot * 2.2)
        toe = at(knee[0] + 1.6 * foot, y, foot * 0.75)
        body.bone("fore_up." + mark, "chest", top, elbow)
        body.bone("fore_low." + mark, "fore_up." + mark, elbow, ankle)
        body.bone("fore_foot." + mark, "fore_low." + mark, ankle, toe)
        body.mass("chest", at(shoulder[0], y * 0.55, chest[2] + chest[1] * 0.1), top, p["fore_top"] * 1.25, p["fore_top"], 0.75)
        body.mass("fore_up." + mark, top, elbow, p["fore_top"], p["fore_knee"] * 1.15, 0.85)
        body.mass("fore_low." + mark, elbow, ankle, p["fore_knee"] * 1.08, p["cannon"] * 1.12)
        body.mass("fore_foot." + mark, ankle, toe, p["cannon"] * 1.1, foot)
        body.mass("fore_up." + mark, top, top.lerp(elbow, 0.6), p["fore_top"] * 1.1, p["fore_knee"] * 1.3, 0.8)      # forearm muscle
        body.mass("fore_low." + mark, elbow, elbow.lerp(ankle, 0.06), p["fore_knee"] * 1.18, p["fore_knee"])           # knee
        body.mass("fore_low." + mark, ankle.lerp(elbow, 0.06), ankle, p["cannon"] * 1.15, p["cannon"] * 1.5)          # fetlock

        y = hip[1] * sign
        top = at(hip[0], y, hip[2])
        stifle = at((hip[0] + hock[0]) / 2 + p["hind_top"] * 1.0, y, hock[2] + (hip[2] - hock[2]) * 0.52)
        heel = at(hock[0], y, hock[2])
        ankle = at(hock[0] + hock[2] * 0.12, y, foot * 2.2)
        toe = at(hock[0] + hock[2] * 0.12 + 1.6 * foot, y, foot * 0.75)
        body.bone("hind_up." + mark, "hips", top, stifle)
        body.bone("hind_mid." + mark, "hind_up." + mark, stifle, heel)
        body.bone("hind_low." + mark, "hind_mid." + mark, heel, ankle)
        body.bone("hind_foot." + mark, "hind_low." + mark, ankle, toe)
        body.mass("hips", at(rump[0], y * 0.45, rump[2]), top, rump[1] * 0.72, p["hind_top"], 0.8)
        body.mass("hind_up." + mark, top, stifle, p["hind_top"], p["hind_hock"] * 1.9, 0.75)
        body.mass("hind_mid." + mark, stifle, heel, p["hind_hock"] * 1.8, p["hind_hock"], 0.8)
        body.mass("hind_low." + mark, heel, ankle, p["hind_hock"] * 1.08, p["cannon"] * 1.12)
        body.mass("hind_foot." + mark, ankle, toe, p["cannon"] * 1.1, foot)
        body.mass("hind_up." + mark, at(rump[0] - rump[1] * 0.15, y * 0.8, rump[2] - rump[1] * 0.25), top.lerp(stifle, 0.75),
                  p["hind_top"] * 0.85, p["hind_hock"] * 2.1, 0.7)                                                     # thigh
        body.mass("hind_low." + mark, heel + Vector((0, p["cannon"] * 0.009, 0.0)), heel.lerp(ankle, 0.18),
                  p["cannon"] * 1.55, p["cannon"])                                                                     # the point of the hock
        body.mass("hind_low." + mark, ankle.lerp(heel, 0.06), ankle, p["cannon"] * 1.1, p["cannon"] * 1.4)
        if p["ear"] > p["tail"] * 2:  # a rabbit: a big round haunch and long hind feet flat on the ground
            body.mass("hips", at(rump[0] * 0.8, y * 0.55, rump[2] - 1), at(hip[0], y * 0.8, hip[2] - 2.5), rump[1] * 0.82, p["hind_top"] * 0.8, 0.8)
            body.mass("hind_foot." + mark, at(hock[0], y, p["cannon"]), toe, p["cannon"] * 1.2, foot)
    return body


def blob(bm_into, a, b, ra, rb, wide, sides=16):
    """a tapered capsule from a to b, narrower side to side by `wide`, as one closed piece"""
    axis = b - a
    long = axis.length
    d = axis / long if long > 1e-6 else Vector((0, -1, 0))
    across = Vector((1, 0, 0)) - d * d.x
    across.normalize()
    up = d.cross(across)
    profile = []
    for i in range(5):
        t = math.pi / 2 * (1 - i / 4)
        profile.append((-ra * math.sin(t), ra * math.cos(t)))
    for i in range(5):
        t = math.pi / 2 * i / 4
        profile.append((long + rb * math.sin(t), rb * math.cos(t)))
    rings = []
    for offset, radius in profile:
        radius = max(radius, 1e-4)
        rings.append([bm_into.verts.new(a + d * offset + across * (math.cos(t) * radius * wide) + up * (math.sin(t) * radius))
                      for t in (math.tau * k / sides for k in range(sides))])
    for one, two in zip(rings, rings[1:]):
        for k in range(sides):
            bm_into.faces.new((one[k], one[(k + 1) % sides], two[(k + 1) % sides], two[k]))
    bm_into.faces.new(rings[0][::-1])
    bm_into.faces.new(rings[-1])


def make_object(name, bm):
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    mesh = bpy.data.meshes.new(name)
    bm.to_mesh(mesh)
    bm.free()
    thing = bpy.data.objects.new(name, mesh)
    bpy.context.scene.collection.objects.link(thing)
    return thing


def apply(thing, kind, **settings):
    bpy.context.view_layer.objects.active = thing
    change = thing.modifiers.new(kind.lower(), kind)
    for key, value in settings.items():
        setattr(change, key, value)
    bpy.ops.object.modifier_apply(modifier=change.name)


def moulded(body, budget):
    p = body.p
    bm = bmesh.new()
    for _, a, b, ra, rb, wide in body.masses:
        blob(bm, a, b, ra, rb, wide)
    thing = make_object("hide", bm)
    voxel = max(min(p["cannon"] * 0.6, p["cell"] * 0.55), 0.22) / 100.0
    apply(thing, "REMESH", mode="VOXEL", voxel_size=voxel)
    apply(thing, "SMOOTH", factor=0.55, iterations=5)
    thing.data.calc_loop_triangles()
    now = len(thing.data.loop_triangles)
    if now > budget:
        apply(thing, "DECIMATE", ratio=budget / now, use_collapse_triangulate=True)
    for face in thing.data.polygons:
        face.use_smooth = True
    return thing


def weights_of(body, points):
    """how much each bone carries each point: the nearer its mass, the more"""
    names = [b[0] for b in body.bones]
    score = np.zeros((len(points), len(names)))
    soft = max(body.p["chest"][1] * 0.11, 0.35) / 100.0
    distances = []
    for bone, a, b, ra, rb, wide in body.masses:
        a, b = np.array(a), np.array(b)
        along = b - a
        t = np.clip((points - a) @ along / max(along @ along, 1e-12), 0, 1)
        off = points - (a + t[:, None] * along)
        off[:, 0] /= wide
        distances.append((bone, np.linalg.norm(off, axis=1) - (ra + (rb - ra) * t)))
    nearest = np.min([d for _, d in distances], axis=0)
    for bone, d in distances:
        column = names.index(bone)
        score[:, column] = np.maximum(score[:, column], np.exp(-(d - nearest) / soft))
    score[score < 0.02] = 0
    order = np.argsort(score, axis=1)
    for row, drop in zip(score, order[:, :-4]):
        row[drop] = 0
    return names, score / score.sum(1, keepdims=True)


def srgb(colour):
    c = np.clip(colour, 0, 1)
    return np.where(c <= 0.0031308, c * 12.92, 1.055 * np.power(c, 1 / 2.4) - 0.055)


def paint_fur(word, p, look, pos, normal, size, stem):
    """the coat, worked out for the point of the body each texel shows (cm, x forward)"""
    x = -pos[..., 1].ravel() * 100
    side = pos[..., 0].ravel() * 100
    z = pos[..., 2].ravel() * 100
    nx, nz = -normal[..., 1].ravel(), normal[..., 2].ravel()
    points = np.stack((x, side, z), 1).astype(np.float32)
    seed = sum(map(ord, word))
    scale = 60.0 / max(p["chest"][2], 4)
    mix = lambda a, b, t: a + (np.array(b) - a) * np.clip(t, 0, 1)[:, None]
    flank = np.tile(np.array(look["flank"], np.float32), (len(x), 1))
    out = mix(flank, look["back"], smooth(0.25, 0.95, nz))
    half = p["middle"][1] / p["flat"]
    out = mix(out, look["belly"], smooth(-0.25, -0.75, nz) * smooth(1.0, 0.4, np.abs(side) / half))
    legs = smooth(p["knee"][2] * 1.5, p["knee"][2] * 0.95, z)
    out = mix(out, look["limb"], legs)
    skull, nose, neck_high = p["skull"], p["nose"], p["neck_high"]
    head = smooth(neck_high[0] - skull[1], neck_high[0] + 1, x) * smooth(skull[2] - skull[1] * 3, skull[2] - skull[1] * 1.8, z)
    along = (x - skull[0]) / max(0.1, nose[0] - skull[0])
    throat = smooth(-0.1, -0.8, nz) * smooth(p["neck_low"][0] - 4, p["neck_low"][0] + 4, x) * smooth(p["knee"][2] * 1.6, p["knee"][2] * 1.9, z)
    out = mix(out, look["belly"], throat * 0.85)
    back = np.array(look["back"])
    out = mix(out, back * 0.55, 0.8 * smooth(0.8, 0.99, nz) * smooth(half * 0.45, half * 0.1, np.abs(side)) * (1 - head))  # dorsal line
    out = mix(out, back * 0.6, 0.75 * head * smooth(0.35, 0.95, nz) * smooth(0.85, 0.6, along))                             # forehead
    r = skull[1]
    eye = (skull[0] + (nose[0] - skull[0]) * 0.26, r * 0.70, skull[2] + (nose[2] - skull[2]) * 0.26 + r * 0.30)
    near = np.sqrt((x - eye[0]) ** 2 + (np.abs(side) - eye[1]) ** 2 + (z - eye[2]) ** 2) / r
    out = mix(out, look["belly"], 0.38 * smooth(0.52, 0.38, near) * smooth(0.18, 0.26, near))                               # ring round the eye
    if word in ("stag", "doe"):
        out = mix(out, look["mark"], smooth(-46, -52, x) * smooth(72, 80, z))                 # the white behind
        out = mix(out, look["mark"], 0.8 * head * smooth(0.68, 0.8, along) * smooth(1.0, 0.9, along))
    if word == "boar":
        out = mix(out, look["back"], smooth(66, 76, z) * (1 - head))
        out = mix(out, look["dark"], head * smooth(0.8, 1.0, along))
    if word == "rabbit":
        out = mix(out, look["mark"], smooth(-12.5, -15, x))
    if word == "fox":
        out = mix(out, look["mark"], head * smooth(0.1, 0.4, along) * smooth(0.25, -0.25, nz))
        out = mix(out, look["mark"], smooth(20, 30, x) * smooth(-0.1, -0.6, nz))             # the white bib
        out = mix(out, look["mark"], smooth(p["rump"][0] - p["tail"] * 0.85, p["rump"][0] - p["tail"], x))
        out = mix(out, look["limb"], legs)
    if word == "dog":
        out = mix(out, look["back"], 0.85 * smooth(50, 58, z) * smooth(26, 16, np.abs(x)))    # a saddle
        out = mix(out, look["back"], head * smooth(0.25, 0.7, along) * 0.85)
    if word == "rat":
        out = mix(out, look["mark"], smooth(p["rump"][0] - p["rump"][1] * 1.6, p["rump"][0] - p["rump"][1] * 2.2, x))  # bare tail
    out = mix(out, look["dark"], head * smooth(0.93, 1.02, along + (-0.06 if word == "rabbit" else 0.0)))   # the nose
    feet = smooth(p["foot"] * (2.0 if p["hoofed"] else 1.1), p["foot"] * (1.5 if p["hoofed"] else 0.7), z)
    out = mix(out, look["dark"], feet * (x > p["rump"][0] - p["rump"][1] * 1.3))              # hooves and paws, not tails

    # hair: short strokes lying back along the body, clumps, and the odd pale guard hair
    lie = points * np.array((0.13, 1.0, 1.0), np.float32)
    strand = noise(lie, 2.6 * scale, seed)
    fine = noise(lie, 6.5 * scale, seed + 3)
    clump = fbm(points, 0.14 * scale, seed + 7)
    shade = 0.62 + 0.5 * strand + 0.3 * fine + 0.45 * (clump - 0.5)
    shade *= 0.74 + 0.26 * smooth(-0.9, 0.3, nz)                                       # what faces the ground sits in its own shade
    shade *= 1.0 - 0.18 * smooth(0.55, 0.9, fbm(points, 0.3 * scale, seed + 11)) * (1 - head)   # patchy, shed coat
    out = out * shade[:, None] + 0.025 * smooth(0.78, 0.95, fine)[:, None] * out.mean(1, keepdims=True)
    colour = (srgb(out).reshape(size, size, 3) * 255).astype(np.uint8)
    Image.fromarray(colour, "RGB").save(stem + ".jpg", quality=90)
    height = (strand * 0.7 + fine * 0.3).reshape(size, size)
    dx = (np.roll(height, -1, 1) - np.roll(height, 1, 1)) * 0.9
    dy = (np.roll(height, -1, 0) - np.roll(height, 1, 0)) * 0.9
    n = np.dstack((-dx, dy, np.ones_like(dx)))  # glTF: green up
    n /= np.linalg.norm(n, axis=2, keepdims=True)
    Image.fromarray(((n + 1) * 127.5).astype(np.uint8), "RGB").save(stem + "_n.jpg", quality=90)


def material(name, rough=0.9, picture=None, bumps=None, gloss=None):
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    nodes, links = mat.node_tree.nodes, mat.node_tree.links
    shader = nodes["Principled BSDF"]
    shader.inputs["Roughness"].default_value = rough
    shader.inputs["Metallic"].default_value = 0.0
    if gloss:  # glTF keeps roughness in green
        node = nodes.new("ShaderNodeTexImage")
        node.image = bpy.data.images.load(gloss)
        node.image.colorspace_settings.name = "Non-Color"
        split = nodes.new("ShaderNodeSeparateColor")
        links.new(node.outputs["Color"], split.inputs["Color"])
        links.new(split.outputs["Green"], shader.inputs["Roughness"])
    if picture:
        node = nodes.new("ShaderNodeTexImage")
        node.image = bpy.data.images.load(picture)
        links.new(node.outputs["Color"], shader.inputs["Base Color"])
    if bumps:
        node = nodes.new("ShaderNodeTexImage")
        node.image = bpy.data.images.load(bumps)
        node.image.colorspace_settings.name = "Non-Color"
        turn = nodes.new("ShaderNodeNormalMap")
        links.new(node.outputs["Color"], turn.inputs["Color"])
        links.new(turn.outputs["Normal"], shader.inputs["Normal"])
    return mat


def plain(word, part, colour, rough=0.9):
    """a part of one colour, given its own small picture so the importer treats it like the hide"""
    stem = os.path.join(WORK, "T_%s_%s" % (word, part))
    rgb = tuple(int(v) for v in srgb(np.array(colour)) * 255)
    Image.new("RGB", (8, 8), rgb).save(stem + ".png")
    if rough < 0.5:
        Image.new("RGB", (8, 8), (255, int(rough * 255), 0)).save(stem + "_r.png")
    return material("M_%s_%s" % (word, part), rough=rough, picture=stem + ".png",
                    gloss=stem + "_r.png" if rough < 0.5 else None)


def cone(name, base, tip, wide, thick, mat, inside):
    """an ear: a leaf-shaped cup"""
    bm = bmesh.new()
    axis = tip - base
    d = axis.normalized()
    across = d.cross(Vector((0, -1, 0)))
    across.normalize()
    front = across.cross(d)
    if front.y > 0:
        front = -front
    rings = []
    for t, w in ((0.0, 0.45), (0.3, 1.0), (0.6, 0.85), (0.85, 0.5), (1.0, 0.04)):
        ring = []
        for k in range(10):
            a = math.tau * k / 10
            c, s = math.cos(a), math.sin(a)
            ring.append(bm.verts.new(base + axis * t + across * (c * wide / 2 * w)
                                     + front * (s * thick * w - (abs(c) - 0.6) * wide * 0.18 * w)))
        rings.append(ring)
    for one, two in zip(rings, rings[1:]):
        for k in range(10):
            bm.faces.new((one[k], one[(k + 1) % 10], two[(k + 1) % 10], two[k]))
    bm.faces.new(rings[0][::-1])
    bm.faces.new(rings[-1])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.normal_update()
    for face in bm.faces:
        along = (face.calc_center_median() - base).dot(axis) / axis.length_squared
        if face.normal.dot(front) > 0.55 and 0.12 < along < 0.86:
            face.material_index = 1
    thing = make_object(name, bm)
    thing.data.materials.append(mat)
    thing.data.materials.append(inside)
    return thing


def stick(name, points, radii, mat, sides=8):
    bm = bmesh.new()
    rings = []
    side = None
    for i, p in enumerate(points):
        ahead = (points[min(i + 1, len(points) - 1)] - points[max(i - 1, 0)]).normalized()
        side = side - ahead * side.dot(ahead) if side else ahead.orthogonal()
        side.normalize()
        other = ahead.cross(side)
        rings.append([bm.verts.new(p + side * (radii[i] * math.cos(a)) + other * (radii[i] * math.sin(a)))
                      for a in (math.tau * k / sides for k in range(sides))])
    for one, two in zip(rings, rings[1:]):
        for k in range(sides):
            bm.faces.new((one[k], one[(k + 1) % sides], two[(k + 1) % sides], two[k]))
    bm.faces.new(rings[0][::-1])
    bm.faces.new(rings[-1])
    thing = make_object(name, bm)
    thing.data.materials.append(mat)
    return thing


def extras(word, p, look):
    """eyes, ears, and what some carry on their heads; all ride on the head bone"""
    made = []
    skull, nose = p["skull"], p["nose"]
    r = skull[1]
    ear_mat = plain(word, "ear", tuple(c * 0.85 for c in look["back"]))
    inner_mat = plain(word, "inner", tuple(0.55 * b + 0.45 * pink for b, pink in zip(look["back"], (0.42, 0.24, 0.20))))
    eye_mat = plain(word, "eye", (0.006, 0.004, 0.003), 0.08)
    big = {"rabbit": 0.24, "rat": 0.2, "boar": 0.1}.get(word, 0.16)
    for sign in (1, -1):
        eye = at(skull[0] + (nose[0] - skull[0]) * 0.26, sign * r * 0.70, skull[2] + (nose[2] - skull[2]) * 0.26 + r * 0.30)
        bm = bmesh.new()
        bmesh.ops.create_icosphere(bm, subdivisions=2, radius=r * big / 100.0)
        bm.transform(Matrix.Translation(eye))
        ball = make_object("eye", bm)
        ball.data.materials.append(eye_mat)
        made.append(ball)
        base = at(skull[0] - r * 0.35, sign * r * 0.5, skull[2] + r * 0.6)
        out = p["ear_out"]
        lean = -0.9 if word == "rabbit" else -0.35
        way = Vector((sign * out * 0.75, -lean * 0.6, 1.0 - out * 0.35)).normalized()
        made.append(cone("ear", base, base + way * (p["ear"] / 100.0), p["ear_wide"] / 100.0, p["ear_wide"] * (0.34 if word == "rabbit" else 0.22) / 100.0, ear_mat, inner_mat))
    if word == "stag":
        horn = plain(word, "antler", (0.16, 0.11, 0.065), 0.65)
        for sign in (1, -1):
            beam = [at(skull[0] - 1, sign * 4, skull[2] + 6), at(skull[0] - 7, sign * 10, skull[2] + 19),
                    at(skull[0] - 10, sign * 19, skull[2] + 30), at(skull[0] - 6, sign * 25, skull[2] + 41),
                    at(skull[0] + 1, sign * 24, skull[2] + 50)]
            made.append(stick("antler", beam, [0.027, 0.022, 0.018, 0.013, 0.005], horn))
            made.append(stick("burr", [beam[0], beam[0].lerp(beam[1], 0.12)], [0.034, 0.029], horn))
            for start, end, thick in ((0, (skull[0] + 13, sign * 9, skull[2] + 16), 0.014),
                                      (1, (skull[0] + 8, sign * 11, skull[2] + 26), 0.014),
                                      (2, (skull[0] - 1, sign * 20, skull[2] + 45), 0.012),
                                      (3, (skull[0] - 13, sign * 31, skull[2] + 50), 0.010)):
                made.append(stick("tine", [beam[start], beam[start].lerp(at(*end), 0.55) + Vector((0, 0, 0.015)), at(*end)],
                                  [thick, thick * 0.75, 0.003], horn, 8))
    if word == "boar":
        tusk = plain(word, "tusk", (0.55, 0.50, 0.38), 0.35)
        for sign in (1, -1):
            root = at(nose[0] - 9, sign * 4.6, nose[2] - 1)
            made.append(stick("tusk", [root, at(nose[0] - 6, sign * 7.0, nose[2] - 1), at(nose[0] - 6.5, sign * 7.6, nose[2] + 4)],
                              [0.010, 0.008, 0.002], tusk, 6))
    return made


def rig(body):
    data = bpy.data.armatures.new("Armature")
    arm = bpy.data.objects.new("Armature", data)
    bpy.context.scene.collection.objects.link(arm)
    bpy.context.view_layer.objects.active = arm
    bpy.ops.object.mode_set(mode="EDIT")
    for name, parent, head, tail in body.bones:
        bone = data.edit_bones.new(name)
        bone.head, bone.tail = head, tail if (tail - head).length > 0.004 else head + Vector((0, 0, 0.01))
        if parent:
            bone.parent = data.edit_bones[parent]
    bpy.ops.object.mode_set(mode="OBJECT")
    return arm


# ------------------------------------------------------------------------------------------------ clips
# every turn is about the side-to-side axis (Blender x): positive tips the nose down and swings a leg back

def ease(t):
    return t * t * (3 - 2 * t)


def leg_length(p, fore):
    return (p["shoulder"][2] if fore else p["hip"][2]) / 100.0


def gait(p, t, stride, duty, offsets, reach, fold, bob, pitch):
    """one stride. `offsets` in the order fore L, fore R, hind L, hind R"""
    turns, move = {}, Vector()
    for (fore, mark), offset in zip(((True, "L"), (True, "R"), (False, "L"), (False, "R")), offsets):
        phase = (t + offset) % 1.0
        swing = math.asin(min(reach, duty * stride / 100.0 / 2 / leg_length(p, fore)))
        if phase < duty:  # on the ground, pushing back
            angle, lift = -swing + 2 * swing * phase / duty, 0.0
        else:
            s = (phase - duty) / (1 - duty)
            angle, lift = swing - 2 * swing * ease(s), math.sin(math.pi * s)
        if fore:
            turns["fore_up." + mark] = angle - 0.2 * lift * fold
            turns["fore_low." + mark] = 1.3 * lift * fold
            turns["fore_foot." + mark] = 0.7 * lift * fold - (angle * 0.5 if phase < duty else 0)
        else:
            turns["hind_up." + mark] = angle - 0.45 * lift * fold
            turns["hind_mid." + mark] = 0.9 * lift * fold
            turns["hind_low." + mark] = -0.75 * lift * fold
            turns["hind_foot." + mark] = 0.6 * lift * fold - (angle * 0.5 if phase < duty else 0)
    move.z = bob * math.cos(math.tau * 2 * t)
    turns["spine"] = pitch * math.sin(math.tau * t)
    turns["hips"] = -pitch * 0.6 * math.sin(math.tau * t)
    turns["neck"] = -turns["spine"] + 0.05 * math.sin(math.tau * 2 * t)
    turns["tail"] = 0.1 * math.sin(math.tau * t)
    return turns, move, 0.0


def graze_angle(p):
    """neck and head turns that bring the nose down to the grass, the face hanging rather than curled under"""
    low, high, nose = p["neck_low"], p["neck_high"], p["nose"]

    def nose_height(a, total):
        dx, dz = high[0] - low[0], high[2] - low[2]
        z = low[2] - math.sin(a) * dx + math.cos(a) * dz
        dx, dz = nose[0] - high[0], nose[2] - high[2]
        return z - math.sin(total) * dx + math.cos(total) * dz

    best, total = 0.0, 0.0
    while best < 2.0 and nose_height(best, total) > nose[1] + 3:
        best += 0.02
        total = min(0.9, best * 1.3)
    return best, total - best


def clips(p):
    size = p["chest"][2] / 100.0
    bob = size * 0.02
    out = {}

    def idle(t):
        wave = math.sin(math.tau * t)
        return {"neck": 0.27 + 0.06 * wave, "head": -0.17 + 0.07 * math.sin(math.tau * 2 * t + 1), "tail": 0.16 * math.sin(math.tau * 3 * t),
                "chest": 0.008 * math.sin(math.tau * 2 * t),
                "hind_up.R": 0.09, "hind_mid.R": -0.05, "hind_low.R": -0.04, "hind_up.L": -0.07, "hind_foot.L": 0.07,
                "fore_up.L": -0.08, "fore_foot.L": 0.08, "fore_up.R": 0.03, "fore_foot.R": -0.03}, Vector((0, 0, bob * 0.15 * wave - bob * 0.12)), 0.0

    out["idle"] = (3.0, True, idle)
    out["walk"] = (1.1, True, lambda t: gait(p, t, p["walk"], 0.66, (0.25, 0.75, 0.0, 0.5), 0.55, 0.55, bob * 0.5, 0.012))
    out["run"] = (0.6, True, lambda t: gait(p, t, p["run"], 0.34, (0.55, 0.45, 0.08, 0.0), 0.75, 1.0, bob * 2.2, 0.12))
    down, hang = graze_angle(p)

    def graze(t):
        chew = math.sin(math.tau * 6 * t)
        return {"neck": down + 0.05 * math.sin(math.tau * t), "head": hang + 0.05 * chew,
                "tail": 0.2 * math.sin(math.tau * 2 * t), "fore_up.L": -0.1}, Vector(), 0.0

    out["graze"] = (4.0, True, graze)

    def attack(t):
        go = math.sin(math.pi * min(1.0, t * 1.25))
        turns = {"neck": -0.25 + 0.75 * go, "head": -0.35 * go, "spine": 0.1 * go,
                 "fore_up.L": -0.5 * go, "fore_up.R": -0.3 * go, "fore_low.L": 0.3 * go,
                 "hind_up.L": 0.3 * go, "hind_up.R": 0.35 * go, "tail": -0.3 * go}
        return turns, Vector((0, -size * 0.3 * go, -size * 0.04 * go)), 0.0

    out["attack"] = (0.8, False, attack)

    def lie(t):
        breathe = math.sin(math.tau * t)
        turns = {"neck": -0.08 + 0.02 * breathe, "head": 0.1, "chest": 0.01 * breathe, "tail": 0.3}
        for mark in "LR":
            turns.update({"fore_up." + mark: -1.0, "fore_low." + mark: 2.45, "fore_foot." + mark: 0.2,
                          "hind_up." + mark: -0.75, "hind_mid." + mark: 1.7, "hind_low." + mark: -1.75, "hind_foot." + mark: 0.3})
        belly = (p["middle"][2] - p["middle"][1]) / 100.0
        return turns, Vector((0, 0, -belly * 0.93)), 0.0

    out["rest"] = (4.0, True, lie)

    def die(t):
        fall = ease(min(1.0, t * 1.15))
        turns = {"neck": 0.45 * fall, "head": 0.25 * fall, "tail": 0.5 * fall}
        for mark, spread in (("L", 1.0), ("R", 0.6)):
            turns.update({"fore_up." + mark: -0.35 * fall * spread, "fore_low." + mark: 0.25 * fall,
                          "hind_up." + mark: 0.3 * fall * spread, "hind_mid." + mark: 0.2 * fall})
        return turns, Vector(), fall

    out["die"] = (1.4, False, die)   # not "death": the game would take that for eating
    return out


def write(arm, word, p, name, seconds, loops, pose):
    action = bpy.data.actions.new("A_%s_%s" % (word, name))
    arm.animation_data_create()
    arm.animation_data.action = action
    count = max(2, int(round(seconds * FPS)) + 1)
    rest = {b.name: b.matrix_local.to_quaternion() for b in arm.data.bones}
    height, half = p["middle"][2] / 100.0, p["chest"][1] / p["flat"] / 100.0
    for i in range(count):
        turns, move, fall = pose(i / (count - 1))
        for bone in arm.pose.bones:
            bone.rotation_mode = "QUATERNION"
            world = Quaternion((1, 0, 0), turns.get(bone.name, 0.0))
            shift = None
            if bone.name == "root":
                if fall:  # over onto its left side, ending up lying on the ground where it stood
                    world = Quaternion((0, 1, 0), fall * math.pi / 2 * 0.97)
                    move = Vector((-height * fall, 0, half * 0.9 * fall))
                shift = rest["root"].inverted() @ move
            bone.rotation_quaternion = rest[bone.name].inverted() @ world @ rest[bone.name]
            bone.keyframe_insert("rotation_quaternion", frame=i + 1)
            if shift is not None:
                bone.location = shift
                bone.keyframe_insert("location", frame=i + 1)
    track = arm.animation_data.nla_tracks.new()
    track.name = action.name
    track.strips.new(action.name, 1, action)
    arm.animation_data.action = None
    for bone in arm.pose.bones:
        bone.rotation_quaternion = Quaternion()
        bone.location = Vector()


def build(word, out_dir, work):
    global WORK
    WORK = work
    p, look, budget = ANIMALS[word]
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.scene.render.fps = FPS
    body = anatomy(p)
    hide = moulded(body, budget)
    bpy.ops.object.select_all(action="DESELECT")
    hide.select_set(True)
    bpy.context.view_layer.objects.active = hide
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=math.radians(66), island_margin=0.004)
    bpy.ops.object.mode_set(mode="OBJECT")

    me = hide.data
    me.calc_loop_triangles()
    co = np.array([v.co for v in me.vertices], np.float32)
    normals = np.array([v.normal for v in me.vertices], np.float32)
    uv = me.uv_layers.active.data
    tris_uv = np.array([[uv[i].uv[:] for i in t.loops] for t in me.loop_triangles])
    index = np.array([t.vertices for t in me.loop_triangles])
    size = 512 if word == "rat" else 1024
    pos, _ = position_map(tris_uv, co[index], size)
    normal, _ = position_map(tris_uv, normals[index], size)
    stem = os.path.join(work, "T_%s_fur" % word)
    paint_fur(word, p, look, pos, normal, size, stem)
    me.materials.clear()
    me.materials.append(material("M_%s_fur" % word, rough=0.88, picture=stem + ".jpg", bumps=stem + "_n.jpg"))

    arm = rig(body)
    names, weights = weights_of(body, co.astype(np.float64))
    groups = {name: hide.vertex_groups.new(name=name) for name in names}
    for v, row in enumerate(weights):
        for b in np.nonzero(row)[0]:
            groups[names[b]].add([v], float(row[b]), "REPLACE")
    others = extras(word, p, look)
    for thing in others:
        thing.vertex_groups.new(name="head").add(list(range(len(thing.data.vertices))), 1.0, "REPLACE")
        thing.data.uv_layers.new(name=me.uv_layers.active.name)
    bpy.ops.object.select_all(action="DESELECT")
    for thing in others + [hide]:
        thing.select_set(True)
    bpy.context.view_layer.objects.active = hide
    bpy.ops.object.join()
    hide.name = hide.data.name = "SK_" + word
    hide.parent = arm
    hide.modifiers.new("arm", "ARMATURE").object = arm

    for name, (seconds, loops, pose) in clips(p).items():
        write(arm, word, p, name, seconds, loops, pose)
    folder = os.path.join(out_dir, "Animals")
    os.makedirs(folder, exist_ok=True)
    target = os.path.join(folder, "SK_%s.glb" % word)
    bpy.ops.export_scene.gltf(filepath=target, export_format="GLB", export_animation_mode="NLA_TRACKS",
                              export_image_format="AUTO", export_morph=False)
    hide.data.calc_loop_triangles()
    print("BUILT %-7s %5d tris %5d KB" % (word, len(hide.data.loop_triangles), os.path.getsize(target) // 1024), flush=True)


if __name__ == "__main__":
    out = sys.argv[1]
    with tempfile.TemporaryDirectory() as work:
        for wanted in sys.argv[2:] or list(ANIMALS):
            build(wanted, out, work)

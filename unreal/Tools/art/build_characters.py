"""Builds z1's survivors and zombies as .glb files from Microsoft Rocketbox avatars (MIT licence).

Run outside Unreal, only when the roster or the look changes (the results are committed):
    python3.11 -m pip install bpy pillow numpy
    git clone https://github.com/microsoft/Microsoft-Rocketbox <dir>
    python3.11 build_characters.py <dir> ../../ArtSource/Characters [slot ...]

Each file holds one skinned mesh, its textures (zombie skin, blood and dirt are painted here) and its
animations, played in place: the server moves the body.
"""
import glob
import math
import os
import random
import re
import sys
import tempfile
import zlib

import bpy
import numpy as np
from mathutils import Matrix, Quaternion, Vector
from PIL import Image

PEOPLE = "Assets/Avatars/"
ROSTER = {
    "survivor_01": "Adults/Male_Adult_05",
    "survivor_02": "Professions/Construction_Male_01",
    "survivor_03": "Adults/Female_Adult_07",
    "survivor_04": "Adults/Male_Adult_07",
    "survivor_05": "Adults/Male_Adult_09",
    "zombie_01": "Adults/Male_Adult_01",
    "zombie_02": "Adults/Female_Adult_02",
    "zombie_03": "Professions/Police_Male_01",
    "zombie_04": "Professions/Medical_Female_01",
    "zombie_05": "Adults/Male_Adult_08",
    "zombie_06": "Professions/Military_Male_01",
    "zombie_07": "Adults/Female_Adult_05",
    "zombie_08": "Professions/Medical_Male_01",
    "zombie_09": "Adults/Male_Adult_03",
    "zombie_10": "Professions/Construction_Female_01",
    "zombie_11": "Adults/Male_Adult_02",
    "zombie_12": "Adults/Female_Adult_04",
    "zombie_13": "Professions/Business_Male_02",
    "zombie_14": "Professions/Business_Female_01",
    "zombie_15": "Professions/Fire_Male_01",
    "zombie_16": "Adults/Male_Adult_12",
    "zombie_17": "Adults/Female_Adult_10",
    "zombie_18": "Professions/Chef_Female_01",
    "zombie_19": "Professions/Delivery_Male_01",
    "zombie_20": "Professions/Security_Male_01",
    "zombie_21": "Professions/Sports_Male_01",
    "zombie_22": "Professions/Gardener_Male_01",
    "survivor_06": "Professions/Pilot_Female_01",
    "survivor_07": "Professions/Wood_Male_01",
    "survivor_08": "Adults/Female_Adult_12",
}
# bodies that are not the average one: how much thicker than the avatar (the head stays as it is)
HEAVY = {"Pelvis": 1.24, "Spine": 1.30, "Spine1": 1.24, "Spine2": 1.12, "Neck": 1.14, "L Thigh": 1.17, "R Thigh": 1.17,
         "L Calf": 1.08, "R Calf": 1.08, "L UpperArm": 1.20, "R UpperArm": 1.20, "L Forearm": 1.08, "R Forearm": 1.08}
THIN = {"Pelvis": 0.92, "Spine": 0.86, "Spine1": 0.88, "Spine2": 0.92, "Neck": 0.92, "L Thigh": 0.87, "R Thigh": 0.87,
        "L Calf": 0.90, "R Calf": 0.90, "L UpperArm": 0.83, "R UpperArm": 0.83, "L Forearm": 0.86, "R Forearm": 0.86}
BUILDS = {"zombie_02": THIN, "zombie_05": HEAVY, "zombie_13": HEAVY, "zombie_16": HEAVY, "zombie_17": THIN,
          "zombie_19": HEAVY, "zombie_22": THIN, "survivor_07": HEAVY}
FPS = 15
FWD, UP, SIDE = Vector((0, -1, 0)), Vector((0, 0, 1)), Vector((1, 0, 0))  # +X is the body's left
FACE_BONES = ("Eye", "Mouth", "Lip", "Tongue", "Cheek", "Brow", "Caninus", "Masseter", "Nose", "Nub")


# ------------------------------------------------------------------------------------------------ noise and paint

def _lattice(ix, iy, iz, seed):
    h = (ix * 374761393 + iy * 668265263 + iz * 1274126177 + seed * 2246822519) & 0xFFFFFFFF
    h = ((h ^ (h >> 13)) * 1103515245) & 0xFFFFFFFF
    return ((h ^ (h >> 16)) & 0xFFFF) / 65535.0


def noise(p, freq, seed):
    q = p * freq
    i = np.floor(q).astype(np.int64)
    f = q - i
    f = (f * f * (3 - 2 * f)).astype(np.float32)
    out = np.zeros(len(p), np.float32)
    for dx in (0, 1):
        for dy in (0, 1):
            for dz in (0, 1):
                w = ((f[:, 0] if dx else 1 - f[:, 0]) * (f[:, 1] if dy else 1 - f[:, 1]) * (f[:, 2] if dz else 1 - f[:, 2]))
                out += w * _lattice(i[:, 0] + dx, i[:, 1] + dy, i[:, 2] + dz, seed).astype(np.float32)
    return out


def fbm(p, freq, seed, octaves=3):
    total, amp, norm = 0, 1.0, 0
    for o in range(octaves):
        total = total + amp * noise(p, freq * (2.03 ** o), seed + o * 17)
        norm += amp
        amp *= 0.55
    return total / norm


def smooth(lo, hi, x):
    t = np.clip((x - lo) / (hi - lo), 0, 1)
    return t * t * (3 - 2 * t)


def blend(colour, where, to, amount=1.0):
    a = (where * amount)[:, None]
    colour += (np.array(to, np.float32) - colour) * a


def position_map(tris_uv, tris_pos, size):
    """the rest-pose point (metres) that each texel of one material shows"""
    pos = np.zeros((size, size, 3), np.float32)
    have = np.zeros((size, size), bool)
    px = tris_uv[:, :, 0] % 1.0 * size
    py = (1.0 - tris_uv[:, :, 1] % 1.0) * size
    for t in range(len(tris_uv)):
        x, y = px[t], py[t]
        x0, x1 = max(int(x.min()) - 1, 0), min(int(x.max()) + 2, size)
        y0, y1 = max(int(y.min()) - 1, 0), min(int(y.max()) + 2, size)
        den = (y[1] - y[2]) * (x[0] - x[2]) + (x[2] - x[1]) * (y[0] - y[2])
        if abs(den) < 1e-9 or x1 <= x0 or y1 <= y0:
            continue
        gx, gy = np.meshgrid(np.arange(x0, x1) + 0.5, np.arange(y0, y1) + 0.5)
        a = ((y[1] - y[2]) * (gx - x[2]) + (x[2] - x[1]) * (gy - y[2])) / den
        b = ((y[2] - y[0]) * (gx - x[2]) + (x[0] - x[2]) * (gy - y[2])) / den
        c = 1 - a - b
        inside = (a >= -0.02) & (b >= -0.02) & (c >= -0.02)
        value = a[..., None] * tris_pos[t, 0] + b[..., None] * tris_pos[t, 1] + c[..., None] * tris_pos[t, 2]
        pos[y0:y1, x0:x1][inside] = value[inside]
        have[y0:y1, x0:x1][inside] = True
    # bleed outwards so that seams and mipmaps do not show the unpainted colour
    for _ in range(6):
        for axis, step in ((0, 1), (0, -1), (1, 1), (1, -1)):
            near = np.roll(have, step, axis) & ~have
            pos[near] = np.roll(pos, step, axis)[near]
            have |= near
    return pos, have


class Look:
    """what one character's paint needs to know"""

    def __init__(self, slot, bones, skin_chroma):
        self.zombie = slot.startswith("zombie")
        self.seed = zlib.crc32(slot.encode()) % 100000
        self.rng = random.Random(self.seed)
        self.bones = bones
        self.skin = skin_chroma
        r = self.rng
        self.splats = [(r.uniform(-0.17, 0.17), r.uniform(0.95, 1.45), r.choice((-1, -1, 1)), r.uniform(0.035, 0.11))
                       for _ in range(r.randint(3, 6))]
        self.wounds = [r.choice(("L Forearm", "R Forearm", "Neck", "Head", "L UpperArm", "R Hand", "L Calf")) for _ in range(3)]


def chroma(rgb):
    r, g, b = rgb[..., 0], rgb[..., 1], rgb[..., 2]
    return np.stack((-0.169 * r - 0.331 * g + 0.5 * b, 0.5 * r - 0.419 * g - 0.081 * b), -1)


def paint(image, pos, have, look, material, eyes=None):
    rgb = np.asarray(image, np.float32)
    colour = rgb[have].copy()
    p = pos[have]
    lum = colour @ np.array((0.3, 0.59, 0.11), np.float32)
    x, y, z = p[:, 0], p[:, 1], p[:, 2]
    head = material.endswith("head")
    body = material.endswith("body")
    skin = np.zeros(len(p), np.float32)
    if head or body:
        skin = 1.0 - smooth(9.0, 20.0, np.linalg.norm(chroma(colour) - look.skin, axis=1))
        skin *= smooth(25, 55, lum)
        if body:  # clothes the colour of skin stay clothes: only arms, neck and shins can be bare
            bare = ((np.abs(x) > 0.27) & (z > 0.8)) | (z > 1.43) | (z < 0.5)
            skin *= bare
    cloth = 1.0 - skin
    s = look.seed
    ground = fbm(p, 5.0, s + 1)
    fine = fbm(p, 38.0, s + 2)
    wet = np.zeros(len(p), np.float32)    # fresh blood and open flesh: shiny
    relief = np.zeros(len(p), np.float32)  # torn flesh stands in or out of the skin, mm

    if not look.zombie:
        # lived in: a little grime low down and on the knees and cuffs
        grime = smooth(0.5, 0.75, ground + 0.25 * (1 - smooth(0.0, 0.7, z)) - 0.08) * (0.6 + 0.4 * fine)
        blend(colour, grime * cloth, (82, 68, 50), 0.55)
        blend(colour, grime * skin, (90, 66, 50), 0.22)
        colour += (lum[:, None] - colour) * (0.08 * cloth)[:, None]
    else:
        # dead skin: drained, grey green, mottled, veined
        dead = lum[:, None] + (colour - lum[:, None]) * 0.28
        dead *= np.array((0.86, 0.93, 0.80), np.float32)
        blend(dead, smooth(0.5, 0.7, fbm(p, 17.0, s + 3)), (84, 70, 86), 0.55)
        blend(dead, smooth(0.55, 0.75, fbm(p, 9.0, s + 4)), (96, 104, 70), 0.45)
        vein = 1.0 - np.abs(fbm(p, 22.0, s + 5, 2) * 2 - 1)
        blend(dead, smooth(0.93, 0.99, vein) * smooth(0.45, 0.6, ground), (52, 58, 74), 0.6)
        colour += (dead - colour) * skin[:, None]
        # filthy clothes
        worn = lum[:, None] + (colour - lum[:, None]) * 0.62
        worn *= (0.78 + 0.16 * fine)[:, None]
        colour += (worn - colour) * cloth[:, None]
        blend(colour, smooth(0.48, 0.72, ground + 0.22 * (1 - smooth(0.0, 0.9, z))) * cloth, (58, 46, 32), 0.62)
        blend(colour, smooth(0.66, 0.74, fbm(p, 3.2, s + 6)) * cloth, (32, 22, 18), 0.7)

        jitter = (fbm(p, 30.0, s + 7) - 0.5) * 2.0
        blood = np.zeros(len(p), np.float32)
        if head or body:
            for eye in ("REye", "LEye"):
                d = np.linalg.norm(p - look.bones[eye] - np.array((0, -0.012, -0.004), np.float32), axis=1)
                blend(colour, (1 - smooth(0.012, 0.045, d)) * skin, (58, 26, 30), 0.8)
            mouth = look.bones["MUpperLip"] + np.array((0, 0, -0.012), np.float32)
            d = np.linalg.norm((p - mouth) / np.array((0.048, 0.06, 0.036), np.float32), axis=1)
            blood = np.maximum(blood, 1 - smooth(0.8, 1.25, d + jitter * 0.55))
            drip = noise(np.stack((x * 90, y * 90, z * 9), 1), 1.0, s + 8)
            chin = (np.abs(x) < 0.075) & (z < mouth[2]) & (z > 1.30) & (y < -0.02)
            blood = np.maximum(blood, chin * smooth(0.56, 0.7, drip + (z - 1.45) * 0.6))
            for hand in ("L Hand", "R Hand"):
                d = np.linalg.norm(p - look.bones[hand] - np.array((0, -0.03, -0.05), np.float32), axis=1)
                blood = np.maximum(blood, 1 - smooth(0.07, 0.17, d + jitter * 0.06))
        for cx, cz, front, size in look.splats:
            d = np.sqrt((x - cx) ** 2 + (z - cz) ** 2) + jitter * size * 0.75 + (noise(p, 75.0, s + 9) - 0.5) * size
            blood = np.maximum(blood, (1 - smooth(size * 0.55, size, d)) * (y * front > -0.02))
            run = noise(np.stack((x * 70, y * 70, z * 6), 1), 1.0, s + 10)
            blood = np.maximum(blood, (np.abs(x - cx) < size * 0.7) * (z < cz) * (z > cz - 0.3) * (y * front > 0) *
                               smooth(0.66, 0.78, run + (z - cz) * 0.5))
        if head or body:
            ragged = (fbm(p, 95.0, s + 12) - 0.5) * 2.0
            for i, bone in enumerate(look.wounds):
                centre = look.bones[bone] + np.array((0.02 * (i - 1), -0.04, 0.02), np.float32)
                d = np.linalg.norm((p - centre) / np.array((1.0, 1.0, 0.7 + 0.25 * i), np.float32), axis=1) \
                    + jitter * 0.014 + ragged * 0.008
                bruise = (1 - smooth(0.035, 0.085, d + jitter * 0.01)) * skin
                blend(colour, bruise, (86, 52, 78), 0.55)
                rim = (1 - smooth(0.030, 0.044, d)) * skin
                blend(colour, rim, (150, 58, 52), 0.92)
                torn = (1 - smooth(0.018, 0.030, d)) * skin
                meat = noise(np.stack((x * 320, y * 320, z * 110), 1), 1.0, s + 13)  # stringy
                flesh = np.array((112, 16, 14), np.float32) * meat[:, None] + np.array((34, 2, 3), np.float32) * (1 - meat[:, None])
                colour += (flesh - colour) * (torn * 0.96)[:, None]
                wet = np.maximum(wet, torn)
                relief += rim * 1.6 - torn * (4.5 + 3.0 * meat)
        if head:
            # scratches: three thin lines raked across one cheek
            side = 1 if look.seed % 2 else -1
            nose = look.bones["MNose"]
            u = (x - side * 0.04) * 0.8 + (z - nose[2]) * 0.6 * side
            v = -(x - side * 0.04) * 0.6 * side + (z - nose[2]) * 0.8
            broken = smooth(0.30, 0.62, noise(p, 190.0, s + 15))  # a nail catches and skips
            for line, long in ((-0.012, 0.030), (0.001, 0.040), (0.013, 0.024)):
                d = np.abs(u - line - 0.003 * np.sin(v * 70 + line * 400) + jitter * 0.0022)
                raked = (1 - smooth(0.0006, 0.0022, d)) * (1 - smooth(long * 0.5, long, np.abs(v))) \
                    * (y < nose[1] + 0.06) * skin * (0.35 + 0.65 * broken)
                sore = (1 - smooth(0.002, 0.008, d)) * (1 - smooth(long * 0.6, long * 1.2, np.abs(v))) * skin
                blend(colour, sore * (y < nose[1] + 0.06), (120, 70, 74), 0.45)
                blend(colour, raked, (62, 8, 8), 0.92)
                wet = np.maximum(wet, raked * 0.6)
                relief -= raked * 0.9
        if eyes is not None:  # clouded eyes
            ball = eyes[have].astype(np.float32)
            milky = np.array((176, 180, 158), np.float32) * (0.75 + 0.25 * noise(p, 260.0, s + 16))[:, None]
            colour += (milky - colour) * (ball * 0.68)[:, None]
            wet = np.maximum(wet, ball)
        # smeared, not painted on: thin in places, with skin and cloth showing through
        thin = fbm(p, 55.0, s + 17)
        blood = blood * (0.45 + 0.55 * smooth(0.36, 0.56, thin + 0.3 * blood - 0.15))
        dried = noise(p, 26.0, s + 11)[:, None]
        tone = np.array((92, 9, 6), np.float32) * (1 - dried) + np.array((44, 12, 8), np.float32) * dried
        colour += (tone - colour) * (blood * 0.92)[:, None]
        wet = np.maximum(wet, blood * smooth(0.35, 0.65, noise(p, 14.0, s + 14)))  # some still wet, some dried

    out = rgb.copy()
    out[have] = np.clip(colour, 0, 255)
    size = rgb.shape[0]
    wet_map = np.zeros((size, size), np.float32)
    wet_map[have] = wet
    relief_map = np.zeros((size, size), np.float32)
    relief_map[have] = relief
    return Image.fromarray(out.astype(np.uint8), "RGB"), wet_map, relief_map


def roughness(specular, wet, size):
    """the avatar's shine map turned into roughness, glossier where blood is wet; packed as glTF wants it"""
    if specular:
        shine = np.asarray(Image.open(specular).convert("L").resize((size, size), Image.LANCZOS), np.float32) / 255.0
    else:
        shine = np.full((size, size), 0.2, np.float32)
    rough = np.clip(0.86 - 0.55 * shine, 0.38, 0.86)
    if wet is not None:
        w = np.asarray(Image.fromarray((np.clip(wet, 0, 1) * 255).astype(np.uint8)).resize((size, size), Image.LANCZOS),
                       np.float32) / 255.0
        rough += (0.2 - rough) * w
    packed = np.zeros((size, size, 3), np.uint8)
    packed[..., 0] = 255
    packed[..., 1] = (rough * 255).astype(np.uint8)
    return Image.fromarray(packed, "RGB")


def embossed(normal, relief):
    """presses the wounds into the normal map (green up, as the source has it)"""
    size = normal.size[0]
    if relief is None or not relief.any():
        return normal
    if relief.shape[0] != size:
        relief = np.asarray(Image.fromarray(relief).resize((size, size), Image.BILINEAR), np.float32)
    # soften the steps a little, so the edges do not sparkle
    for axis in (0, 1):
        relief = (np.roll(relief, 1, axis) + relief * 2 + np.roll(relief, -1, axis)) / 4.0
    n = np.asarray(normal, np.float32) / 127.5 - 1.0
    steep = 0.22 * size / 1024.0
    n[..., 0] -= (np.roll(relief, -1, 1) - np.roll(relief, 1, 1)) * steep
    n[..., 1] += (np.roll(relief, -1, 0) - np.roll(relief, 1, 0)) * steep
    n /= np.maximum(np.linalg.norm(n, axis=2, keepdims=True), 1e-6)
    return Image.fromarray(np.clip((n + 1.0) * 127.5, 0, 255).astype(np.uint8), "RGB")


# ------------------------------------------------------------------------------------------------ animations

def fresh_import(path):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=path)
    return next(o for o in bpy.data.objects if o.type == "ARMATURE")


CLIPS = {}
STANDING = {}  # pelvis height of the source body when standing, per gender


def source_clip(rox, gender, name):
    """world rotations of every bone and the pelvis path, sampled at FPS; load an idle clip first"""
    key = gender + "_" + name
    if key not in CLIPS:
        found = glob.glob(os.path.join(rox, "Assets/Animations/*/%s.max.fbx" % key))
        arm = fresh_import(found[0])
        scene = bpy.context.scene
        action = arm.animation_data.action
        start, end = (int(v) for v in action.frame_range)
        step = max(1, round(scene.render.fps / FPS))
        frames = []
        for f in range(start, end + 1, step):
            scene.frame_set(f)
            bpy.context.view_layer.update()
            rot = {pb.name: (arm.matrix_world @ pb.matrix).to_quaternion() for pb in arm.pose.bones}
            frames.append((rot, (arm.matrix_world @ arm.pose.bones["Bip01 Pelvis"].matrix).translation.copy()))
        CLIPS[key] = frames
        if name.startswith("idle"):
            STANDING[gender] = frames[0][1].z
    # one height for every clip: an animation file's own "rest" pose is its first
    # frame, so scaling by it would stretch a crouch or a sit back up to standing
    return CLIPS[key], STANDING[gender]


class Rig:
    def __init__(self, arm):
        self.arm = arm
        self.order = []
        todo = [b for b in arm.data.bones if not b.parent]
        while todo:
            b = todo.pop(0)
            self.order.append(b.name)
            todo.extend(b.children)
        data = arm.data.bones
        self.parent = {n: data[n].parent.name if data[n].parent else None for n in self.order}
        self.rest = {n: data[n].matrix_local.to_quaternion() for n in self.order}
        self.head = {n: data[n].head_local.copy() for n in self.order}
        self.below = {n: [n] for n in self.order}
        for n in reversed(self.order):
            if self.parent[n]:
                self.below[self.parent[n]] += self.below[n]

    def standing(self):
        return {n: self.rest[n].copy() for n in self.order}, self.head["Bip01 Pelvis"].copy()

    def follow(self, clip, stride=True):
        """a source clip as poses of this body, its drift taken out: [(rotations, pelvis)]"""
        frames, source_height = clip
        home = self.head["Bip01 Pelvis"]
        scale = home.z / source_height
        first, last = frames[0][1], frames[-1][1]
        mean = sum((p for _, p in frames), Vector()) / len(frames)
        out = []
        for i, (rot, pelvis) in enumerate(frames):
            t = i / max(1, len(frames) - 1)
            drift = first.lerp(last, t) - (first + last) * 0.5 if stride else Vector()
            at = Vector((home.x + (pelvis.x - mean.x - drift.x) * scale,
                         home.y + (pelvis.y - mean.y - drift.y) * scale, pelvis.z * scale))
            pose = {}
            for n in self.order:
                if n in rot and not any(k in n for k in FACE_BONES):
                    pose[n] = rot[n].copy()
                else:
                    up = self.parent[n]
                    pose[n] = (pose[up] @ self.rest[up].inverted() @ self.rest[n]) if up else self.rest[n].copy()
            out.append((pose, at))
        return out

    def points(self, pose, pelvis):
        at = {}
        for n in self.order:
            up = self.parent[n]
            if not up:
                at[n] = pelvis
            else:
                at[n] = at[up] + pose[up] @ (self.rest[up].inverted() @ (self.head[n] - self.head[up]))
        return at

    def turn(self, pose, bone, axis, degrees):
        q = Quaternion(axis, math.radians(degrees))
        for n in self.below["Bip01 " + bone]:
            pose[n] = q @ pose[n]

    def aim(self, pose, pelvis, bone, child, direction, weight=1.0):
        at = self.points(pose, pelvis)
        now = (at["Bip01 " + child] - at["Bip01 " + bone]).normalized()
        q = Quaternion().slerp(now.rotation_difference(Vector(direction).normalized()), weight)
        for n in self.below["Bip01 " + bone]:
            pose[n] = q @ pose[n]

    def arm_to(self, pose, pelvis, side, upper, fore, weight=1.0):
        s = 1 if side == "L" else -1
        self.aim(pose, pelvis, side + " UpperArm", side + " Forearm", (upper[0] * s, upper[1], upper[2]), weight)
        self.aim(pose, pelvis, side + " Forearm", side + " Hand", (fore[0] * s, fore[1], fore[2]), weight)

    def write(self, name, frames):
        arm = self.arm
        action = bpy.data.actions.new(name)
        arm.animation_data_create()
        arm.animation_data.action = action
        moving = [n for n in self.order if not any(k in n for k in FACE_BONES if k != "Lip")]
        before = {}
        for i, (pose, pelvis) in enumerate(frames):
            for n in moving:
                up = self.parent[n]
                base = pose[up] @ self.rest[up].inverted() @ self.rest[n] if up else self.rest[n]
                q = base.inverted() @ pose[n]
                if n in before:
                    q.make_compatible(before[n])
                before[n] = q
                pb = arm.pose.bones[n]
                pb.rotation_quaternion = q
                pb.keyframe_insert("rotation_quaternion", frame=i + 1)
                if not up:
                    pb.location = self.rest[n].inverted() @ (pelvis - self.head[n])
                    pb.keyframe_insert("location", frame=i + 1)
        track = arm.animation_data.nla_tracks.new()
        track.name = name
        track.strips.new(name, 1, action)
        arm.animation_data.action = None
        for pb in arm.pose.bones:
            pb.rotation_quaternion = Quaternion()
            pb.location = Vector()


def looped(frames, seconds):
    """the first `seconds` of a long clip, its end eased back into its start"""
    n = min(len(frames), int(seconds * FPS))
    out = frames[:n]
    fade = min(int(FPS), n // 3)
    first_rot, first_at = out[0]
    for k in range(fade):
        i = n - fade + k
        t = (k + 1) / fade
        rot, at = out[i]
        out[i] = ({b: q.slerp(first_rot[b], t) for b, q in rot.items()}, at.lerp(first_at, t))
    return out


def key(t, *points):
    """piecewise smooth value: points are (time, value) pairs"""
    if t <= points[0][0]:
        return points[0][1]
    for (t0, v0), (t1, v1) in zip(points, points[1:]):
        if t <= t1:
            u = (t - t0) / (t1 - t0)
            return v0 + (v1 - v0) * u * u * (3 - 2 * u)
    return points[-1][1]


def copy(frame):
    return {b: q.copy() for b, q in frame[0].items()}, frame[1].copy()


def over(rig, seconds, base, edit):
    """a made clip: edit(rig, pose, pelvis, t in 0..1) returns the pelvis to use"""
    n = max(2, int(seconds * FPS))
    out = []
    for i in range(n):
        pose, at = copy(base[i % len(base)])
        t = i / (n - 1)
        at = edit(rig, pose, at, t) or at
        out.append((pose, at))
    return out


def fall(rig, base, forward):
    """buckle at the knees, then go down on the face or the back"""
    def edit(rig, pose, at, t):
        tip = key(t, (0, 0), (0.25, 8), (0.8, 88), (1, 86)) * (1 if forward else -1)
        knees = key(t, (0, 0), (0.3, 55), (0.75, 12), (1, 4))
        for side in "LR":
            rig.turn(pose, side + " Thigh", SIDE, -knees * 0.6)
            rig.turn(pose, side + " Calf", SIDE, knees)
        # tipping about the side axis: +X turns the head towards -Y, the front
        q = Quaternion(SIDE, math.radians(tip))
        for n in rig.order:
            pose[n] = q @ pose[n]
        low = key(t, (0, at.z), (0.3, at.z - 0.22), (0.8, 0.17), (0.88, 0.2), (1, 0.16))
        out = (-1 if forward else 1) * key(t, (0, 0), (0.3, 0.05), (1, 0.55))
        if t > 0.5:
            w = key(t, (0.5, 0), (0.95, 1))
            rig.arm_to(pose, at, "L", (0.8, -0.3 if forward else 0.1, 0.1), (0.3, -0.9 if forward else 0.2, 0), w)
            rig.arm_to(pose, at, "R", (0.6, 0.2, -0.3), (0.3, -0.2, -0.9 if not forward else 0.0), w * 0.7)
        return Vector((at.x, at.y + out, low))
    return over(rig, 1.4, base, edit)


def zombie_clips(rig, rox, gender):
    def hunch(pose, at, lean=14, roll=11, sway=0.0):
        rig.turn(pose, "Spine1", SIDE, lean)
        rig.turn(pose, "Spine2", FWD, sway)
        rig.turn(pose, "Neck", SIDE, 6)
        rig.turn(pose, "Head", FWD, roll)
        rig.turn(pose, "Head", SIDE, -8)
        rig.turn(pose, "MJaw", SIDE, 14)

    idle = looped(rig.follow(source_clip(rox, gender, "idle_breathe_01"), stride=False), 5.0)
    for i, (pose, at) in enumerate(idle):
        t = i / len(idle)
        hunch(pose, at, 16 + 3 * math.sin(2 * math.pi * t), 13, 4 * math.sin(2 * math.pi * t))
        rig.arm_to(pose, at, "L", (0.22, -0.12, -1), (0.08, -0.35, -1), 0.8)
        rig.arm_to(pose, at, "R", (0.25, 0.0, -1), (0.1, -0.2, -1), 0.8)

    def shamble(clip, lean, reach_left, reach_right):
        frames = rig.follow(source_clip(rox, gender, clip))
        for i, (pose, at) in enumerate(frames):
            t = i / max(1, len(frames) - 1)
            bob = math.sin(2 * math.pi * t)
            hunch(pose, at, lean, 12, 5 * bob)
            rig.arm_to(pose, at, "L", (0.18, -0.85, -0.35 + 0.08 * bob), (0.02, -1, -0.12), reach_left)
            rig.arm_to(pose, at, "R", (0.2, -0.8, -0.45 - 0.08 * bob), (0.0, -0.95, -0.3), reach_right)
        return frames

    walk = shamble("walk_bruised", 14, 0.85, 0.15)
    limp = shamble("walk_drunk" if gender == "m" else "walk_injured", 19, 0.12, 0.55)
    run = shamble("run_neutral_01", 22, 0.8, 0.7)
    stand = [idle[0]]

    def claw(rig, pose, at, t):
        lunge = key(t, (0, 0), (0.3, -10), (0.55, 30), (1, 0))
        rig.turn(pose, "Spine", SIDE, lunge)
        up = key(t, (0, 0), (0.3, 1), (0.55, -0.6), (1, 0))
        reach = key(t, (0, 0.2), (0.25, 1), (0.75, 1), (1, 0.2))
        rig.arm_to(pose, at, "L", (0.35, -0.8, up), (-0.1, -1, up * 0.6), reach)
        rig.arm_to(pose, at, "R", (0.35, -0.8, up * 0.8), (-0.1, -1, up * 0.4), reach)
        rig.turn(pose, "MJaw", SIDE, key(t, (0, 0), (0.4, 18), (1, 0)))
        return at + Vector((0, key(t, (0, 0), (0.55, -0.16), (1, 0)), 0))

    def swipe(rig, pose, at, t):
        twist = key(t, (0, 0), (0.3, -28), (0.55, 32), (1, 0))
        rig.turn(pose, "Spine1", UP, twist)
        rig.turn(pose, "Spine", SIDE, key(t, (0, 0), (0.55, 16), (1, 0)))
        reach = key(t, (0, 0.1), (0.25, 1), (0.75, 1), (1, 0.1))
        rig.arm_to(pose, at, "R", (key(t, (0, 0.6), (0.3, 1), (0.6, -0.5), (1, 0.2)), -0.75, 0.25),
                   (-0.4, -1, -0.1), reach)
        rig.arm_to(pose, at, "L", (0.2, -0.7, -0.5), (0, -1, -0.2), reach * 0.6)

    def lunge(rig, pose, at, t):
        rig.turn(pose, "Spine", SIDE, key(t, (0, 0), (0.6, 36), (1, 10)))
        reach = key(t, (0, 0.3), (0.45, 1), (1, 0.6))
        rig.arm_to(pose, at, "L", (0.25, -1, 0.15), (-0.05, -1, 0.05), reach)
        rig.arm_to(pose, at, "R", (0.25, -1, 0.05), (-0.05, -1, -0.05), reach)
        rig.turn(pose, "MJaw", SIDE, 20 * key(t, (0, 0), (0.5, 1), (1, 0.4)))
        return at + Vector((0, key(t, (0, 0), (0.6, -0.35), (1, -0.2)), key(t, (0, 0), (0.6, -0.08), (1, -0.04))))

    def stagger(rig, pose, at, t):
        back = key(t, (0, 0), (0.22, -26), (0.6, 6), (1, 0))
        rig.turn(pose, "Spine", SIDE, back)
        rig.turn(pose, "Head", SIDE, back * 0.7)
        rig.turn(pose, "Spine1", UP, key(t, (0, 0), (0.25, 17), (1, 0)))
        rig.arm_to(pose, at, "L", (0.9, 0.2, -0.3), (0.6, -0.2, -0.6), key(t, (0, 0), (0.25, 0.9), (1, 0)))
        rig.arm_to(pose, at, "R", (0.8, 0.4, -0.4), (0.5, 0.1, -0.8), key(t, (0, 0), (0.25, 0.7), (1, 0)))
        return at + Vector((0, key(t, (0, 0), (0.3, 0.17), (1, 0)), 0))

    def crawl(rig, pose, at, t):
        q = Quaternion(SIDE, math.radians(82))
        for n in rig.order:
            pose[n] = q @ pose[n]
        at = Vector((at.x + 0.03 * math.sin(2 * math.pi * t), at.y + 0.5, 0.2))
        rig.turn(pose, "Spine1", SIDE, -16)
        rig.turn(pose, "Neck", SIDE, -30)
        rig.turn(pose, "Head", SIDE, -32)
        rig.turn(pose, "Spine2", UP, 9 * math.sin(2 * math.pi * t))
        for side, phase in (("L", 0.0), ("R", 0.5)):
            u = (t + phase) % 1.0
            ahead = key(u, (0, 1), (0.6, 0), (1, 1))  # pull back along the ground, then throw forward
            lift = key(u, (0, 0), (0.6, 0), (0.8, 0.35), (1, 0))
            rig.arm_to(pose, at, side, (0.75, -0.2 - 0.75 * ahead, -0.15 + lift), (-0.1, -0.5 - 0.5 * ahead, -0.2 + lift))
            rig.turn(pose, side + " Thigh", UP, (7 if side == "L" else -7) * math.sin(2 * math.pi * u))
        rig.turn(pose, "MJaw", SIDE, 16)
        return at

    die = fall(rig, stand, True)
    die2 = fall(rig, stand, False)
    return {"idle": idle, "walk": walk, "limp": limp, "run": run,
            "attack": over(rig, 1.0, stand, claw), "attack2": over(rig, 0.9, stand, swipe),
            "lunge": over(rig, 0.6, stand, lunge), "stagger": over(rig, 0.8, stand, stagger),
            "crawl": over(rig, 1.6, stand, crawl), "die": die, "die2": die2,
            "getup": [copy(f) for f in reversed(die2)]}


def survivor_clips(rig, rox, gender):
    idle = looped(rig.follow(source_clip(rox, gender, "idle_neutral_01"), stride=False), 6.0)
    walk = rig.follow(source_clip(rox, gender, "walk_neutral_01"))
    run = rig.follow(source_clip(rox, gender, "run_neutral_01"))
    crouch = looped(rig.follow(source_clip(rox, gender, "crouch_idle"), stride=False), 5.0)
    work = looped(rig.follow(source_clip(rox, gender, "work_mid"), stride=False), 5.0)
    sit = looped(rig.follow(source_clip(rox, gender, "sit_chair_breathe_01"), stride=False), 5.0)

    def aim(rig, pose, at, t):
        rig.turn(pose, "Spine1", UP, -18)
        rig.turn(pose, "Neck", UP, 14)
        rig.arm_to(pose, at, "R", (0.35, -0.55, -0.55), (-0.35, -1, 0.15))
        rig.arm_to(pose, at, "L", (-0.05, -0.85, -0.3), (-0.55, -0.75, 0.1))

    def melee(rig, pose, at, t):
        twist = key(t, (0, 0), (0.35, -30), (0.6, 30), (1, 0))
        rig.turn(pose, "Spine1", UP, twist)
        rig.turn(pose, "Spine", SIDE, key(t, (0, 0), (0.35, -6), (0.6, 22), (1, 0)))
        w = key(t, (0, 0.2), (0.25, 1), (0.8, 1), (1, 0.2))
        high = key(t, (0, -0.5), (0.35, 0.9), (0.6, -0.5), (1, -0.6))
        rig.arm_to(pose, at, "R", (0.4, -0.5, high), (-0.2, -0.7, high), w)
        rig.arm_to(pose, at, "L", (0.0, -0.7, high * 0.6), (-0.6, -0.6, high * 0.6), w * 0.8)

    die = fall(rig, [idle[0]], False)
    return {"idle": idle, "walk": walk, "run": run, "crouch": crouch, "work": work, "sit": sit,
            "aim": over(rig, 0.3, [idle[0]], aim), "melee": over(rig, 0.8, [idle[0]], melee),
            "die": die, "dead": [die[-1], copy(die[-1])]}


# ------------------------------------------------------------------------------------------------ one character

def reshape(arm, mesh, factors):
    """pushes the skin out from (or draws it in to) the bones it rides on; the skeleton stays, so the clips do"""
    bones = {b.name: (np.array(b.head_local, np.float64), np.array(b.tail_local, np.float64)) for b in arm.data.bones}
    children = {b.name: [c for c in b.children] for b in arm.data.bones}
    for name, kids in children.items():  # a bone ends where its chain goes on, not at Blender's guessed tail
        kids = [c for c in kids if np.linalg.norm(np.array(c.head_local) - bones[name][0]) > 0.02]
        if kids:
            bones[name] = (bones[name][0], np.array(max(kids, key=lambda c: len(c.children_recursive)).head_local, np.float64))
    names = [g.name for g in mesh.vertex_groups]
    for vertex in mesh.data.vertices:
        point = np.array(vertex.co, np.float64)
        push = np.zeros(3)
        total = 0.0
        for weight in vertex.groups:
            name = names[weight.group]
            total += weight.weight
            factor = factors.get(name.replace("Bip01 ", ""))
            if factor is None or name not in bones:
                continue
            a, b = bones[name]
            along = b - a
            t = np.clip(np.dot(point - a, along) / max(np.dot(along, along), 1e-9), 0.0, 1.0)
            push += weight.weight * (factor - 1.0) * (point - (a + along * t))
        if total > 0:
            vertex.co = Vector(point + push / total)


def build(rox, slot, out_dir, work_dir):
    source = os.path.join(rox, PEOPLE, ROSTER[slot])
    name = os.path.basename(source)
    gender = "f" if "Female" in name else "m"
    # load the clips first: each one needs an empty scene of its own
    wanted = ["idle_breathe_01", "walk_bruised", "walk_drunk" if gender == "m" else "walk_injured", "run_neutral_01"] \
        if slot.startswith("zombie") else ["idle_neutral_01", "walk_neutral_01", "run_neutral_01", "crouch_idle",
                                           "work_mid", "sit_chair_breathe_01"]
    for clip in wanted:
        source_clip(rox, gender, clip)

    arm = fresh_import(os.path.join(source, "Export", name + ".fbx"))
    meshes = [o for o in bpy.data.objects if o.type == "MESH"]
    for o in list(bpy.data.objects):
        if o.type == "EMPTY":
            bpy.data.objects.remove(o)
    arm.animation_data_clear()
    for a in list(bpy.data.actions):
        bpy.data.actions.remove(a)
    bpy.ops.object.select_all(action="SELECT")
    bpy.context.view_layer.objects.active = arm
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    mesh = max(meshes, key=lambda m: len(m.data.vertices))

    bones = {b.name.replace("Bip01 ", ""): np.array(b.head_local, np.float32) for b in arm.data.bones}
    textures = {os.path.basename(f).lower(): f for f in glob.glob(os.path.join(source, "Textures", "*.tga"))}

    def texture(material, kind):
        # some avatars name a material f110_A_head and its pictures f110_head_color_a
        for name in (material.lower(), re.sub(r"_[a-z]_", "_", material.lower())):
            for file, full in sorted(textures.items()):
                if file.startswith(name + "_" + kind):
                    return full
        return None

    me = mesh.data
    me.calc_loop_triangles()
    # the eyeballs are the parts that turn with the eye bones alone
    eye_groups = {g.index for g in mesh.vertex_groups if g.name in ("Bip01 REye", "Bip01 LEye")}
    eyeball = [any(w.group in eye_groups and w.weight > 0.9 for w in v.groups) for v in me.vertices]
    uv = me.uv_layers.active.data
    co = np.array([v.co for v in me.vertices], np.float32)
    groups = {}
    for tri in me.loop_triangles:
        g = groups.setdefault(tri.material_index, ([], []))
        g[0].append([uv[i].uv[:] for i in tri.loops])
        g[1].append([co[i] for i in tri.vertices])

    materials = [m.name.split(".")[0] for m in me.materials]
    # the colour of this person's skin, read off the face
    head_index = next(i for i, m in enumerate(materials) if m.endswith("head"))
    face = Image.open(texture(materials[head_index], "color")).convert("RGB").resize((1024, 1024), Image.LANCZOS)
    pos, have = position_map(np.array(groups[head_index][0]), np.array(groups[head_index][1]), 1024)
    cheeks = have & (np.abs(np.abs(pos[..., 0]) - 0.04) < 0.02) & (pos[..., 1] < bones["MNose"][1] + 0.05) \
        & (np.abs(pos[..., 2] - bones["MNose"][2]) < 0.025)
    skin = np.median(chroma(np.asarray(face, np.float32)[cheeks]), axis=0)
    look = Look(slot, bones, skin)

    for index, label in enumerate(materials):
        if index not in groups:
            continue
        see_through = label.endswith("opacity")
        colour_file = texture(label, "color")
        # faces are what is seen up close, so they keep all the avatar's detail
        size = 1024 if label.endswith(("opacity", "knife", "pistol", "tools", "equipment", "helmet")) else 2048
        wet = relief = None
        material = bpy.data.materials.new("M_%s_%s" % (slot, label.split("_", 1)[1]))
        material.use_nodes = True
        nodes, links = material.node_tree.nodes, material.node_tree.links
        shader = next(n for n in nodes if n.type == "BSDF_PRINCIPLED")
        shader.inputs["Roughness"].default_value = 0.78
        shader.inputs["Metallic"].default_value = 0.0

        def image_node(path, data=False):
            node = nodes.new("ShaderNodeTexImage")
            node.image = bpy.data.images.load(path)
            if data:
                node.image.colorspace_settings.name = "Non-Color"
            return node

        stem = os.path.join(work_dir, "T_%s_%s" % (slot, label.split("_", 1)[1]))
        if see_through:
            Image.open(colour_file).convert("RGBA").resize((size, size), Image.LANCZOS).save(stem + ".png", optimize=True)
            node = image_node(stem + ".png")
            links.new(node.outputs["Color"], shader.inputs["Base Color"])
            cut = nodes.new("ShaderNodeMath")
            cut.operation = "ROUND"
            links.new(node.outputs["Alpha"], cut.inputs[0])
            links.new(cut.outputs[0], shader.inputs["Alpha"])
            material.use_backface_culling = False
        else:
            image = Image.open(colour_file).convert("RGB").resize((size, size), Image.LANCZOS)
            pos, have = position_map(np.array(groups[index][0]), np.array(groups[index][1]), size)
            balls = [[uv[i].uv[:] for i in t.loops] for t in me.loop_triangles
                     if t.material_index == index and all(eyeball[i] for i in t.vertices)]
            eyes = None
            if balls:
                marks = np.array(balls)
                eyes = position_map(marks, np.zeros((len(marks), 3, 3), np.float32), size)[1]
            painted, wet, relief = paint(image, pos, have, look, label, eyes)
            painted.save(stem + ".jpg", quality=86)
            links.new(image_node(stem + ".jpg").outputs["Color"], shader.inputs["Base Color"])
            material.use_backface_culling = True
        if not see_through:
            roughness(texture(label, "specular"), wet, 512).save(stem + "_r.jpg", quality=88)
            split = nodes.new("ShaderNodeSeparateColor")
            links.new(image_node(stem + "_r.jpg", data=True).outputs["Color"], split.inputs["Color"])
            links.new(split.outputs["Green"], shader.inputs["Roughness"])
        normal = texture(label, "normal")
        if normal:
            detail = 2048 if label.endswith("head") else 1024
            embossed(Image.open(normal).convert("RGB").resize((detail, detail), Image.LANCZOS), relief).save(
                stem + "_n.jpg", quality=88)
            bump = nodes.new("ShaderNodeNormalMap")
            links.new(image_node(stem + "_n.jpg", data=True).outputs["Color"], bump.inputs["Color"])
            links.new(bump.outputs["Normal"], shader.inputs["Normal"])
        me.materials[index] = material

    if slot in BUILDS:
        reshape(arm, mesh, BUILDS[slot])
    rig = Rig(arm)
    clips = (zombie_clips if look.zombie else survivor_clips)(rig, rox, gender)
    bpy.context.scene.render.fps = FPS
    for clip, frames in clips.items():
        rig.write("A_%s_%s" % (slot, clip), frames)
    arm.name = "Armature"
    mesh.name = mesh.data.name = "SK_" + slot
    for o in meshes:
        if o is not mesh:
            bpy.data.objects.remove(o)
    os.makedirs(out_dir, exist_ok=True)
    target = os.path.join(out_dir, "SK_%s.glb" % slot)
    bpy.ops.export_scene.gltf(filepath=target, export_format="GLB", export_animation_mode="NLA_TRACKS",
                              export_image_format="AUTO", export_morph=False)
    print("built", target, os.path.getsize(target) // 1024, "KB", flush=True)
    return clips


if __name__ == "__main__":
    rox, out = sys.argv[1], sys.argv[2]
    with tempfile.TemporaryDirectory() as work:
        for slot in sys.argv[3:] or list(ROSTER):
            build(rox, slot, out, work)

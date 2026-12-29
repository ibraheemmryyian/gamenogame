"""Makes z1's trees out of scanned ones (Poly Haven, CC0), a few thousand triangles each instead of millions.

    python3.11 -m pip install bpy pillow numpy
    python3.11 build_scan_trees.py SOURCES ../../ArtSource/Trees [name...]

SOURCES holds polyhaven-models-nature*/<asset>/1k/<asset>_1k.gltf (the mirrors named in CREDITS-assets.md).

The trunk and thick limbs are the scan's own, simplified. The crown is cut into clumps; a few clumps are
photographed (flat on, without light) into one see-through picture, and every clump is put back as two
crossed cards carrying one of those pictures, where the clump was and as big as it was.
Writes SM_tree_<kind>_<nn>.glb and .json (material slot -> kind and pictures), which Tools/import_art.py reads.
"""
import glob
import json
import math
import os
import shutil
import sys

import bpy
import bmesh
import numpy as np
from mathutils import Vector
from PIL import Image

# name -> (asset, object in the file or None, clumps, how much narrower to make the crown, foliage materials)
SPECS = {
    "tree_pine_01": ("pine_tree_01", "_a_", 210, 1.0, ("twig",)),
    "tree_pine_02": ("pine_tree_01", "_b_", 180, 1.0, ("twig",)),
    "tree_fir_01": ("fir_tree_01", "_a_", 180, 1.0, ("twig",)),
    "tree_fir_02": ("fir_tree_01", "_b_", 150, 1.0, ("twig",)),
    "tree_broadleaf_01": ("jacaranda_tree", None, 320, 0.72, ("leaves",)),
    "tree_broadleaf_02": ("island_tree_01", None, 140, 0.66, ("leaves",)),
    "tree_broadleaf_03": ("tree_small_02", None, 150, 0.8, ("leaves",)),
    "tree_dead_01": ("fir_tree_01", "_c_", 0, 1.0, ("twig",)),
    "tree_dead_02": ("island_tree_02", None, 0, 0.66, ("leaves",)),
}
# crowns too dense to photograph whole: the share of each clump's depth that the picture takes
THICK = {"jacaranda_tree": 0.28}
# height of each kind in the game, m (Z1DressingModule's TreeHeight)
HEIGHT = {"pine": 15.0, "fir": 16.5, "broadleaf": 12.0, "dead": 9.0}
WOOD_TRIANGLES = 2200
TILE = 512


def source_file(sources, asset):
    found = glob.glob(os.path.join(sources, "polyhaven-models-nature*", asset, "1k", asset + "_1k.gltf"))
    if not found:
        raise SystemExit("missing source " + asset)
    return found[0]


def read_gltf(path, part):
    """the tree's arrays straight from the file: Blender's importer takes far too long over millions of triangles.
    Returns points (Z up), triangles, picture coordinates per corner, material per triangle, material names and pictures"""
    folder = os.path.dirname(path)
    with open(path, encoding="utf-8") as f:
        doc = json.load(f)
    buffers = [np.memmap(os.path.join(folder, b["uri"]), np.uint8, "r") for b in doc["buffers"]]
    kinds = {5121: np.uint8, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}
    widths = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}

    def read(index):
        acc = doc["accessors"][index]
        view = doc["bufferViews"][acc["bufferView"]]
        kind, width, count = kinds[acc["componentType"]], widths[acc["type"]], acc["count"]
        start = view.get("byteOffset", 0) + acc.get("byteOffset", 0)
        each = kind().itemsize * width
        stride = view.get("byteStride", each)
        raw = buffers[view["buffer"]][start:start + stride * (count - 1) + each]
        if stride != each:
            raw = np.lib.stride_tricks.as_strided(raw, (count, each), (stride, 1))
        return np.frombuffer(np.ascontiguousarray(raw).tobytes(), kind).reshape(count, width)

    nodes = [n for n in doc["nodes"] if "mesh" in n and (part is None or part in n.get("name", ""))]
    if len(nodes) != 1:
        raise SystemExit("%s: expected one tree, found %s" % (path, [n.get("name") for n in nodes]))
    node = nodes[0]
    if "rotation" in node or "matrix" in node:
        raise SystemExit(path + ": a turned node is not handled")
    size = np.array(node.get("scale", (1, 1, 1)), np.float32)
    points, triangles, uvs, materials = [], [], [], []
    base = 0
    for primitive in doc["meshes"][node["mesh"]]["primitives"]:
        p = read(primitive["attributes"]["POSITION"]).astype(np.float32) * size
        tri = read(primitive["indices"]).astype(np.int64).reshape(-1, 3)
        if "TEXCOORD_0" in primitive["attributes"]:
            uv = read(primitive["attributes"]["TEXCOORD_0"]).astype(np.float32)[tri]
        else:
            uv = np.zeros((len(tri), 3, 2), np.float32)
        uv[..., 1] = 1.0 - uv[..., 1]
        points.append(np.stack((p[:, 0], -p[:, 2], p[:, 1]), 1))
        triangles.append(tri + base)
        uvs.append(uv)
        materials.append(np.full(len(tri), primitive["material"], np.int32))
        base += len(p)
    names, pictures = [], {}
    for material in doc["materials"]:
        def of(entry):
            if not entry:
                return None
            image = doc["textures"][entry["index"]]["source"]
            return os.path.join(folder, doc["images"][image]["uri"])
        names.append(material["name"])
        pictures[material["name"]] = (of(material.get("pbrMetallicRoughness", {}).get("baseColorTexture")),
                                      of(material.get("normalTexture")))
    return (np.concatenate(points), np.concatenate(triangles), np.concatenate(uvs), np.concatenate(materials),
            names, pictures)


class Scan:
    """one scanned tree as arrays: welded points, triangles, their picture coordinates and materials"""

    def __init__(self, path, part):
        points, corners, self.uv, self.material, self.names, self.pictures = read_gltf(path, part)
        # the file splits points along picture seams; join them again so that limbs hang together
        rounded = np.round(points * 2000.0).astype(np.int64) + (1 << 20)
        key = (rounded[:, 0] << 42) | (rounded[:, 1] << 21) | rounded[:, 2]
        _, first, again = np.unique(key, return_index=True, return_inverse=True)
        self.points = points[first]
        self.tri = again.reshape(-1)[corners]
        ground = self.points[:, 2].min()
        foot = self.points[self.points[:, 2] < ground + 0.3]
        self.points = self.points - np.array([np.median(foot[:, 0]), np.median(foot[:, 1]), ground], np.float32)


def islands(tri, count):
    """which connected piece each point belongs to (joins the pieces' roots, so long limbs take few rounds)"""
    label = np.arange(count)
    edges = np.concatenate((tri[:, :2], tri[:, 1:]))
    while True:
        a, b = label[edges[:, 0]], label[edges[:, 1]]
        apart = a != b
        if not apart.any():
            return label
        edges, a, b = edges[apart], a[apart], b[apart]
        np.minimum.at(label, np.maximum(a, b), np.minimum(a, b))
        while True:
            up = label[label]
            if np.array_equal(up, label):
                break
            label = up


def mesh_from(name, points, tri, uv):
    used, again = np.unique(tri, return_inverse=True)
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(points[used].tolist(), [], again.reshape(-1, 3).tolist())
    layer = mesh.uv_layers.new(name="UVMap")
    layer.data.foreach_set("uv", uv.astype(np.float32).ravel())
    mesh.update()
    mesh.validate()  # a scan has a few doubled and flat triangles, which can hang the simplifier
    return mesh


def simplified(name, points, tri, uv, budget):
    """the same surface with about `budget` triangles, as (points, triangles, picture coordinates, normals)"""
    mesh = mesh_from(name, points, tri, uv)
    thing = bpy.data.objects.new(name, mesh)
    bpy.context.scene.collection.objects.link(thing)
    bpy.context.view_layer.objects.active = thing
    if len(tri) > budget:
        modifier = thing.modifiers.new("d", "DECIMATE")
        modifier.ratio = budget / len(tri)
        bpy.ops.object.modifier_apply(modifier="d")
    mesh = thing.data
    mesh.calc_loop_triangles()
    out_points = [v.co.copy() for v in mesh.vertices]
    out_normals = [v.normal.copy() for v in mesh.vertices]
    layer = mesh.uv_layers.active.data
    out_tri = [list(t.vertices) for t in mesh.loop_triangles]
    out_uv = [[layer[i].uv.copy() for i in t.loops] for t in mesh.loop_triangles]
    bpy.data.objects.remove(thing)
    if len(out_tri) > budget * 1.6:
        return clustered(np.array([tuple(p) for p in out_points], np.float32), np.array(out_tri), np.array(out_uv), budget)
    return out_points, out_tri, out_uv, out_normals


def clustered(points, tri, uv, budget):
    """for limbs the simplifier gives up on: points in one small box become one, ever larger boxes"""
    cell = 0.02
    while True:
        cell *= 1.25
        _, again = np.unique(np.floor(points / cell).astype(np.int64), axis=0, return_inverse=True)
        again = again.reshape(-1)
        corners = again[tri]
        whole = (corners[:, 0] != corners[:, 1]) & (corners[:, 1] != corners[:, 2]) & (corners[:, 0] != corners[:, 2])
        _, first = np.unique(np.sort(corners[whole], axis=1), axis=0, return_index=True)
        if len(first) <= budget * 1.3:
            break
    kept = np.nonzero(whole)[0][first]
    corners = corners[kept]
    count = again.max() + 1
    merged = np.zeros((count, 3), np.float64)
    np.add.at(merged, again, points)
    merged /= np.maximum(np.bincount(again, minlength=count), 1)[:, None]
    used, renumbered = np.unique(corners, return_inverse=True)
    merged, corners = merged[used].astype(np.float32), renumbered.reshape(-1, 3)
    faces = np.cross(merged[corners[:, 1]] - merged[corners[:, 0]], merged[corners[:, 2]] - merged[corners[:, 0]])
    normals = np.zeros_like(merged)
    for k in range(3):
        np.add.at(normals, corners[:, k], faces)
    normals /= np.maximum(np.linalg.norm(normals, axis=1, keepdims=True), 1e-9)
    return merged, corners.tolist(), uv[kept], normals


def wood_parts(scan, foliage, budget_all):
    """material name -> the thick wood carrying it, simplified"""
    height = scan.points[:, 2].max()
    wood = ~np.array([any(f in scan.names[m] for f in foliage) for m in range(len(scan.names))])[scan.material]
    tri = scan.tri[wood]
    label = islands(tri, len(scan.points))
    of_tri = label[tri[:, 0]]
    ids, again = np.unique(of_tri, return_inverse=True)
    low = np.full((len(ids), 3), 1e9, np.float32)
    high = np.full((len(ids), 3), -1e9, np.float32)
    for k in range(3):
        np.minimum.at(low, again, scan.points[tri[:, k]])
        np.maximum.at(high, again, scan.points[tri[:, k]])
    size = np.linalg.norm(high - low, axis=1)[again]
    # twigs are in the crown's pictures already: keep only limbs long enough to be seen on their own
    least = height * 0.07
    while (size >= least).sum() > 400000:
        least *= 1.25
    # and not too many of them: every piece costs a few triangles however small it is made
    longest = np.sort(np.linalg.norm(high - low, axis=1))[::-1]
    if len(longest) > 60:
        least = max(least, longest[60])
    keep = size >= least
    result = {}
    materials = scan.material[wood]
    uvs = scan.uv[wood]
    total = keep.sum()
    for index in np.unique(materials[keep]):
        # the pines' dead twigs under the crown are too fine to simplify: they turn into black flaps
        if "dead_branches" in scan.names[index] and budget_all == WOOD_TRIANGLES:
            continue
        mine = keep & (materials == index)
        budget = max(80, int(budget_all * mine.sum() / total))
        if "trunk" in scan.names[index] or scan.names[index] in ("island_tree_01", "island_tree_02"):
            budget = max(budget, 900)
        result[scan.names[index]] = simplified(scan.names[index], scan.points, tri[mine], uvs[mine], budget)
    return result


def clumps(centres, count, seed=1):
    """k-means over the foliage triangles' centres; returns each triangle's clump"""
    rng = np.random.default_rng(seed)
    sample = centres[rng.choice(len(centres), min(len(centres), 40000), replace=False)]
    middles = sample[rng.choice(len(sample), count, replace=False)].copy()

    def nearest(points):
        out = np.empty(len(points), np.int32)
        for start in range(0, len(points), 100000):
            part = points[start:start + 100000]
            d = (part * part).sum(1)[:, None] - 2 * part @ middles.T + (middles * middles).sum(1)[None, :]
            out[start:start + 100000] = d.argmin(1)
        return out

    for _ in range(14):
        near = nearest(sample)
        for k in range(count):
            if (near == k).any():
                middles[k] = sample[near == k].mean(0)
    return nearest(centres)


def frame_of(points, outward):
    """the clump's own axes: u along its longest spread (pointing away from the trunk), v across, w its face"""
    middle = points.mean(0)
    values, vectors = np.linalg.eigh(np.cov((points - middle).T))
    u, v, w = vectors[:, 2], vectors[:, 1], vectors[:, 0]
    if np.dot(u, outward) < 0:
        u = -u
    if w[2] < 0:
        w = -w
    v = np.cross(w, u)
    local = (points - middle) @ np.stack([u, v, w], axis=1)
    low = np.percentile(local, 1.5, axis=0)
    high = np.percentile(local, 98.5, axis=0)
    centre = middle + np.stack([u, v, w], axis=1) @ ((low + high) / 2)
    half = np.maximum((high - low) / 2, 0.02)
    return centre, (u, v, w), half


def photograph(scan, triangles, frame, path, colour_of):
    """the clump seen flat on along its face axis, its colours as they are, see-through elsewhere"""
    centre, (u, v, w), half = frame
    axes = np.stack([u, v, w], axis=1)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    made = []
    for index in np.unique(scan.material[triangles]):
        mine = triangles[scan.material[triangles] == index]
        tri = scan.tri[mine]
        local = (scan.points - centre) @ axes / np.array([half[0], half[1], half[0]], np.float32)
        mesh = mesh_from("c%d" % index, local.astype(np.float32), tri, scan.uv[mine])
        material = bpy.data.materials.new("m%d" % index)
        material.use_nodes = True
        nodes = material.node_tree.nodes
        nodes.clear()
        picture = nodes.new("ShaderNodeTexImage")
        picture.image = colour_of(scan.names[index])
        # lower down in the clump is darker, so that the card keeps some depth
        where = nodes.new("ShaderNodeNewGeometry")
        split = nodes.new("ShaderNodeSeparateXYZ")
        shade = nodes.new("ShaderNodeMapRange")
        shade.inputs["From Min"].default_value = -0.5
        shade.inputs["From Max"].default_value = 0.5
        shade.inputs["To Min"].default_value = 0.55
        shade.inputs["To Max"].default_value = 1.1
        times = nodes.new("ShaderNodeVectorMath")
        times.operation = "SCALE"
        glow = nodes.new("ShaderNodeEmission")
        out = nodes.new("ShaderNodeOutputMaterial")
        links = material.node_tree.links
        links.new(where.outputs["Position"], split.inputs[0])
        links.new(split.outputs["Z"], shade.inputs["Value"])
        links.new(picture.outputs["Color"], times.inputs[0])
        links.new(shade.outputs["Result"], times.inputs["Scale"])
        links.new(times.outputs[0], glow.inputs["Color"])
        links.new(glow.outputs[0], out.inputs["Surface"])
        mesh.materials.append(material)
        thing = bpy.data.objects.new(mesh.name, mesh)
        scene.collection.objects.link(thing)
        made.append(thing)
    camera = bpy.data.cameras.new("c")
    camera.type = "ORTHO"
    camera.ortho_scale = 2.04
    camera.clip_end = 100.0
    eye = bpy.data.objects.new("c", camera)
    eye.location = (0, 0, 40)
    scene.collection.objects.link(eye)
    scene.camera = eye
    scene.render.engine = "CYCLES"
    scene.cycles.samples = 12
    scene.render.film_transparent = True
    scene.render.resolution_x = scene.render.resolution_y = TILE
    scene.view_settings.view_transform = "Standard"
    scene.render.image_settings.color_mode = "RGBA"
    scene.render.filepath = path
    bpy.ops.render.render(write_still=True)


class Shape:
    def __init__(self):
        self.verts, self.faces, self.uvs, self.normals, self.slots, self.names = [], [], [], [], [], []

    def slot(self, name):
        if name not in self.names:
            self.names.append(name)
        return self.names.index(name)

    def add(self, points, normals, faces, uvs, slot):
        base = len(self.verts)
        self.verts += [Vector(p) for p in points]
        self.normals += [Vector(n).normalized() for n in normals]
        for face, uv in zip(faces, uvs):
            self.faces.append([base + i for i in face])
            self.uvs.append(uv)
            self.slots.append(slot)

    def card(self, centre, along, across, half_long, half_wide, droop, crown, slot, cell):
        """a slightly bent quad strip; cell = (u0, v0, u1, v1) in the picture, v up"""
        normal = np.cross(along, across)
        normal /= max(np.linalg.norm(normal), 1e-6)
        points, normals, uvs = [], [], []
        for i in range(3):
            s = i - 1.0
            for j in range(2):
                t = j * 2.0 - 1.0
                at = centre + along * (s * half_long) + across * (t * half_wide) - normal * (droop * s * s)
                points.append(at)
                out = at - crown
                out /= max(np.linalg.norm(out), 1e-6)
                normals.append(out + np.array((0.0, 0.0, 0.9)))
                uvs.append((cell[0] + (cell[2] - cell[0]) * i / 2.0, cell[1] + (cell[3] - cell[1]) * j))
        faces = [(0, 2, 3, 1), (2, 4, 5, 3)]
        self.add(points, normals, faces, [[uvs[i] for i in f] for f in faces], slot)

    def save(self, path, name):
        bpy.ops.wm.read_factory_settings(use_empty=True)
        mesh = bpy.data.meshes.new(name)
        mesh.from_pydata([tuple(v) for v in self.verts], [], self.faces)
        layer = mesh.uv_layers.new(name="UVMap")
        for slot in self.names:
            material = bpy.data.materials.new(slot)
            material.use_backface_culling = False
            mesh.materials.append(material)
        for polygon, uvs, slot in zip(mesh.polygons, self.uvs, self.slots):
            polygon.material_index = slot
            polygon.use_smooth = True
            for loop, uv in zip(polygon.loop_indices, uvs):
                layer.data[loop].uv = tuple(uv)
        mesh.normals_split_custom_set_from_vertices([tuple(n) for n in self.normals])
        thing = bpy.data.objects.new(name, mesh)
        bpy.context.scene.collection.objects.link(thing)
        bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", export_normals=True, export_materials="EXPORT")
        return sum(len(f) - 2 for f in self.faces)


def pictures(folder, stem, colour, normal):
    """the bark's pictures, shrunk; the normal map turned to Unreal's way (green down)"""
    out = {}
    name = "T_%s_c.jpg" % stem
    Image.open(colour).convert("RGB").resize((1024, 1024), Image.LANCZOS).save(os.path.join(folder, name), quality=88)
    out["colour"] = name
    if normal:
        r, g, b = Image.open(normal).convert("RGB").resize((1024, 1024), Image.LANCZOS).split()
        name = "T_%s_n.jpg" % stem
        Image.merge("RGB", (r, g.point(lambda v: 255 - v), b)).save(os.path.join(folder, name), quality=90)
        out["normal"] = name
    return out


def atlas(tiles, path):
    """four photographs in one picture, the see-through part painted the leaves' own colour"""
    sheet = Image.new("RGBA", (TILE * 2, TILE * 2), (0, 0, 0, 0))
    for i, tile in enumerate(tiles):
        sheet.paste(Image.open(tile).convert("RGBA"), ((i % 2) * TILE, (i // 2) * TILE))
    values = np.array(sheet)
    solid = values[..., 3] > 128
    mean = values[..., :3][solid].mean(0).astype(np.uint8)
    values[..., :3][values[..., 3] <= 24] = mean
    Image.fromarray(values).save(path, optimize=True)


def build(name, sources, out, work):
    asset, part, count, narrow, foliage = SPECS[name]
    kind = name.split("_")[1]
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scan = Scan(source_file(sources, asset), part)
    height = float(scan.points[:, 2].max())
    scale = HEIGHT[kind] / height
    squeeze = np.array((scale * narrow, scale * narrow, scale), np.float32)
    print(name, "read", len(scan.tri), "triangles", flush=True)
    shape = Shape()
    manifest = {}
    sink = 0.25

    def place(p):
        q = np.asarray(p, np.float32) * squeeze
        q[..., 2] -= sink * np.clip(1.0 - q[..., 2], 0.0, 1.0)  # the foot reaches a little under the ground
        return q

    for material, (points, tri, uv, normals) in wood_parts(scan, foliage, WOOD_TRIANGLES if count else 4200).items():
        slot = "bark_" + material
        colour, normal = scan.pictures[material]
        manifest[slot] = dict(pictures(out, material, colour, normal), kind="bark")
        # a little stouter than the scan: thin limbs break up into specks a short way off
        stout = 0.05 if "trunk" in material or material in ("island_tree_01", "island_tree_02") else 0.015
        outward = np.array([tuple(n) for n in normals], np.float32)
        shape.add(place(np.array([tuple(p) for p in points], np.float32)) + outward * stout,
                  [np.array(n) / squeeze for n in normals], tri, uv, shape.slot(slot))

    print(name, "wood done", flush=True)
    if count:
        leafy = np.array([any(f in n for f in foliage) for n in scan.names])[scan.material]
        triangles = np.nonzero(leafy)[0]
        centres = scan.points[scan.tri[triangles]].mean(1)
        of = clumps(centres, count)
        middle = centres.mean(0)
        frames = {}
        for k in range(count):
            mine = triangles[of == k]
            if len(mine) < 200:
                continue
            points = scan.points[np.unique(scan.tri[mine])]
            outward = points.mean(0) - np.array((0.0, 0.0, points[:, 2].mean()), np.float32)
            frames[k] = frame_of(points, outward) + (mine,)
        # photograph four clumps of about the usual size, so that no card is stretched far
        usual = np.median([f[2][0] for f in frames.values()])
        chosen = sorted(frames, key=lambda k: (abs(frames[k][2][0] - usual) / usual, -len(frames[k][3])))[:4]
        def colour_of(material):
            return bpy.data.images.load(scan.pictures[material][0], check_existing=True)

        tiles = []
        for i, k in enumerate(chosen):
            tile = os.path.join(work, "%s_%d.png" % (name, i))
            mine = frames[k][3]
            if asset in THICK:  # so dense that flat on it is one green blot: photograph a slice through it
                centre, (_, _, face), half = frames[k][:3]
                depth = (scan.points[scan.tri[mine]].mean(1) - centre) @ face
                mine = mine[np.abs(depth) < half[2] * THICK[asset]]
            photograph(scan, mine, frames[k][:3], tile, colour_of)
            tiles.append(tile)
        leaves = "T_%s_leaves.png" % name
        atlas(tiles, os.path.join(out, leaves))
        manifest["leaf"] = {"kind": "leaf", "colour": leaves}
        slot = shape.slot("leaf")
        crown = place(middle)
        rng = np.random.default_rng(5)
        for k, (centre, (u, v, w), half, _) in frames.items():
            a, b, c = rng.integers(4), rng.integers(4), None

            def cell(i):
                x, y = i % 2, i // 2
                return (x * 0.5 + 0.004, 0.5 - y * 0.5 + 0.004, x * 0.5 + 0.496, 1.0 - y * 0.5 - 0.004)

            at = place(centre)
            long_way, across, face = u * squeeze, v * squeeze, w * squeeze
            fill = 1.3 if kind in ("pine", "fir") else 1.1  # needle sprays read thin when small
            half_long = float(half[0] * np.linalg.norm(long_way)) * fill
            half_wide = float(half[1] * np.linalg.norm(across)) * fill
            thick = float(half[2] * np.linalg.norm(face))
            long_way = long_way / np.linalg.norm(long_way)
            across = across / np.linalg.norm(across)
            face = face / np.linalg.norm(face)
            shape.card(at, long_way, across, half_long, half_wide, half_long * 0.12, crown, slot, cell(a))
            # a second card through the first, so the clump does not vanish seen edge on
            turned = across * 0.45 + face * 0.89
            turned /= np.linalg.norm(turned)
            shape.card(at, long_way, turned, half_long * 0.9, max(thick * 1.4, half_wide * 0.6),
                       half_long * 0.08, crown, slot, cell(b))

    triangles = shape.save(os.path.join(out, "SM_%s.glb" % name), "SM_" + name)
    with open(os.path.join(out, "SM_%s.json" % name), "w", encoding="utf-8") as f:
        json.dump(manifest, f, indent=1, sort_keys=True)
    print(name, triangles, "triangles, from", len(scan.tri), flush=True)


def main():
    sources, out = sys.argv[1], sys.argv[2]
    os.makedirs(out, exist_ok=True)
    work = os.path.join(os.environ.get("TMPDIR", "/tmp"), "z1_trees")
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(work)
    for name in sys.argv[3:] or SPECS:
        build(name, sources, out, work)


if __name__ == "__main__":
    main()

"""Puts z1's art into the project. Needs no clicks.

From a command line (the editor opens, runs this and closes):

    UnrealEditor.exe "<repo>\\unreal\\Z1.uproject" -ExecutePythonScript="<repo>\\unreal\\Tools\\import_art.py" -unattended -stdout

or in an open editor with Play stopped: Tools > Execute Python Script.

It ends with a list of what was imported and what failed, also written to unreal/Saved/z1-art-import.txt.
Lines start with IMPORTED, UPDATED, ALREADY, WARNING or FAILED; the last line, "Z1 ART IMPORT: ...", counts them.
Running it again is safe: only what is missing, or has changed in git since the last run, is done again.
Pictures are held to sizes a built-in graphics chip can share; add -z1fulltextures to the command line for full size.

Each asset stands on its own: one that fails is taken out of its slot, so the game draws its stand-in, and the rest
go on. If the editor dies on one, the next run leaves that one out (unreal/Saved/z1-art-skip.txt) and does the rest.

 1. Zombies, survivors and trees from unreal/ArtSource go to Content/Z1/Art, with materials of our own.
 2. Surface photo textures are downloaded from ambientCG.com (CC0) into Content/Z1/Art/_Textures as
    T_<asset>_2K_JPG_{Color,NormalDX,Roughness,AmbientOcclusion}, and the ground and wall slots get materials,
    shaded by Plugins/Z1Graphics/Content/Python/z1_surface.py (plain_surface below if that is missing). Graphics'
    other materials (init_unreal.build) are made in the same run.
 3. Loose .fbx or .glb files in unreal/ArtDrop/<Category>/<SlotName>.glb are imported under that slot.
"""
import contextlib
import glob
import hashlib
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import time
import traceback
import urllib.request
import zipfile
import zlib

import unreal

# the graphics plugin's shared shader values; the editor has this folder on its path, the line is in case it does not
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Plugins", "Z1Graphics", "Content", "Python"))
import z1_look

UNREAL_DIR = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
SOURCE = os.path.join(UNREAL_DIR, "ArtSource")
DROP = os.path.join(UNREAL_DIR, "ArtDrop")
DOWNLOADS = os.path.join(SOURCE, "Downloads")
REPORT = os.path.join(UNREAL_DIR, "Saved", "z1-art-import.txt")
RUNNING = os.path.join(UNREAL_DIR, "Saved", "z1-art-running.txt")  # what is being worked on, for after a crash
SKIP = os.path.join(UNREAL_DIR, "Saved", "z1-art-skip.txt")        # what the editor has died on before
ART = "/Game/Z1/Art"
MATERIAL_VERSION = "2"
DRESS_VERSION = "1"  # move on when the way bodies or models are given their materials changes
FULL_TEXTURES = "-z1fulltextures" in str(unreal.SystemLibrary.get_command_line()).lower()

lib = unreal.MaterialEditingLibrary
# the editor's own subsystem, not EditorAssetLibrary: that one needs a plugin this project does not list
assets = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)

# material slot the game loads -> (ambientCG material, centimetres one copy covers). Graphics' Rules/Z1Surface.cpp
# repeats this table and a test compares the two.
GROUND = {
    "M_ground_grass": ("Ground037", 400),
    "M_ground_dirt": ("Ground048", 400),
    "M_ground_asphalt": ("Asphalt025C", 400),
    "M_ground_pavement": ("PavingStones092", 300),
    "M_ground_rock": ("Rocks012", 400),
}
BUILDINGS = {
    "M_wall_cabin": ("Planks023C", 250), "M_wall_barn": ("Planks023C", 300), "M_wall_hardware": ("Planks023C", 300),
    "M_wall_apartment": ("Bricks059", 250), "M_wall_police": ("Bricks059", 250), "M_wall_store": ("Bricks059", 250),
    "M_wall_house": ("Plaster001", 300), "M_wall_hospital": ("PaintedPlaster001", 300), "M_wall_gas": ("PaintedPlaster001", 300),
    "M_wall_office": ("Concrete034", 320), "M_wall_tower": ("Concrete049", 320), "M_wall_highrise": ("Concrete049", 320),
    "M_wall_warehouse": ("CorrugatedSteel005", 250), "M_wall_barracks": ("CorrugatedSteel005", 250),
    "M_floor": ("WoodFloor040", 250), "M_door": ("Wood023", 150),
}
# if a download fails, another of the same kind is used, saved under the first one's name so materials find it
FALLBACKS = {
    "Ground037": ("Grass003", "Grass007"), "Ground048": ("Ground047", "Ground003"), "Asphalt025C": ("Asphalt025B",),
    "PavingStones092": ("PavingStones138", "PavingStones128"), "Concrete034": ("Concrete049",),
    "Concrete049": ("Concrete034",), "Plaster001": ("PaintedPlaster001",), "PaintedPlaster001": ("Plaster001",),
    "CorrugatedSteel005": ("CorrugatedSteel007A",), "Planks023C": ("WoodFloor040",), "WoodFloor040": ("Planks023C",),
    "Wood023": ("Planks023C",),
}

# world-space texture coordinates on whichever of the three planes a face looks along
PLANAR_UV = """
float3 an = abs(N);
float2 uv = an.z > 0.7 ? P.xy : (an.x > an.y ? float2(P.y, -P.z) : float2(P.x, -P.z));
return uv / Tile;
"""
PLANAR_NORMAL = """
float3 an = abs(N);
float3 t = an.z > 0.7 ? float3(1, 0, 0) : (an.x > an.y ? float3(0, 1, 0) : float3(1, 0, 0));
float3 b = an.z > 0.7 ? float3(0, 1, 0) : float3(0, 0, -1);
return normalize(N + t * M.x + b * M.y);
"""

report = []
started = time.time()
skipped = set()
working = []


def note(status, name, text=""):
    line = "%-8s %s%s" % (status, name, (": " + text) if text else "")
    report.append(line)
    try:  # written as it goes, so that a crash does not lose the list
        with open(REPORT, "a", encoding="utf-8") as f:
            f.write(line + "\n")
    except OSError:
        pass
    (unreal.log_warning if status in ("FAILED", "WARNING") else unreal.log)("z1 art: " + line)


# ------------------------------------------------------------------------------------------------ crashes

def read_lines(path):
    try:
        with open(path, encoding="utf-8") as f:
            return [line.strip() for line in f if line.strip()]
    except OSError:
        return []


def write_lines(path, lines):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8") as f:
        f.write("".join(line + "\n" for line in lines))


def recover():
    """what the editor died on last time is left out from now on, so one bad file cannot stop the rest every time"""
    died_on = read_lines(RUNNING)
    skipped.clear()
    skipped.update(read_lines(SKIP))
    if died_on:
        skipped.add(died_on[-1])  # the innermost step
        write_lines(SKIP, sorted(skipped))
        write_lines(RUNNING, [])


@contextlib.contextmanager
def working_on(key):
    """an ordinary error clears the mark on the way out; only a dead editor leaves it behind"""
    working.append(key)
    write_lines(RUNNING, working)
    try:
        yield
    finally:
        working.pop()
        write_lines(RUNNING, working)


def left_out(key, name=None):
    if key not in skipped:
        return False
    note("FAILED", name or key, "the editor died on this before, so it is left out; delete unreal/Saved/z1-art-skip.txt "
                                "to try it again")
    return True


def drop(target):
    """takes an asset of ours out of its slot, so that the game draws its stand-in and not something broken"""
    try:
        if assets.does_asset_exist(target) and tag(assets.load_asset(target)):
            assets.delete_asset(target)
    except Exception:
        unreal.log_warning(traceback.format_exc())


# ------------------------------------------------------------------------------------------------ helpers

def tools():
    return unreal.AssetToolsHelpers.get_asset_tools()


def has_assets(folder):
    return assets.does_directory_exist(folder) and len(assets.list_assets(folder, recursive=True)) > 0


def found(folder, kind):
    if not has_assets(folder):
        return []
    loaded = [assets.load_asset(p) for p in assets.list_assets(folder, recursive=True)]
    return [a for a in loaded if isinstance(a, kind)]


def digest(path):
    with open(path, "rb") as f:
        return hashlib.md5(f.read()).hexdigest()


def tag(asset, key="Z1Source"):
    return str(assets.get_metadata_tag(asset, key) or "")


def set_tag(asset, value, key="Z1Source"):
    assets.set_metadata_tag(asset, key, value)
    assets.save_loaded_asset(asset, only_if_is_dirty=False)


def import_file(path, folder, name=None, replace=False):
    stem, extension = os.path.splitext(os.path.basename(path))
    if name and name != stem:
        # Interchange names what it imports after the file and ignores destination_name, so give the file the name
        named = os.path.join(DOWNLOADS, "_named", name + extension)
        os.makedirs(os.path.dirname(named), exist_ok=True)
        shutil.copyfile(path, named)
        path = named
    task = unreal.AssetImportTask()
    task.set_editor_property("async_", False)
    task.set_editor_property("filename", path)
    task.set_editor_property("destination_path", folder)
    if name:
        task.set_editor_property("destination_name", name)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", replace)
    task.set_editor_property("save", True)
    tools().import_asset_tasks([task])
    if assets.does_directory_exist(folder):
        assets.save_directory(folder, only_if_is_dirty=True, recursive=True)


class Graph:
    def __init__(self, material):
        self.material, self.row = material, 0

    def node(self, kind, x=-500):
        self.row += 160
        return lib.create_material_expression(self.material, kind, x, self.row)

    def join(self, source, target, pin, output=""):
        if not lib.connect_material_expressions(source, output, target, pin):
            raise RuntimeError("could not connect " + pin)

    def constant(self, value):
        n = self.node(unreal.MaterialExpressionConstant, -1200)
        n.set_editor_property("r", float(value))
        return n

    def sample(self, tex, sampler, uv=None, parameter=None):
        kind = unreal.MaterialExpressionTextureSampleParameter2D if parameter else unreal.MaterialExpressionTextureSample
        n = self.node(kind)
        if parameter:
            n.set_editor_property("parameter_name", parameter)
        n.set_editor_property("texture", tex)
        n.set_editor_property("sampler_type", sampler)
        if uv:
            self.join(uv, n, "UVs")
        return n

    def code(self, text, width, inputs):
        n = self.node(unreal.MaterialExpressionCustom, -800)
        text = z1_look.share(text)
        pins = []
        for pin_name, _, _ in inputs:
            pin = unreal.CustomInput()
            pin.set_editor_property("input_name", pin_name)
            pins.append(pin)
        n.set_editor_property("code", text)
        n.set_editor_property("output_type", getattr(unreal.CustomMaterialOutputType, "CMOT_FLOAT%d" % width))
        n.set_editor_property("inputs", pins)
        for pin_name, source, output in inputs:
            self.join(source, n, pin_name, output)
        return n

    def out(self, source, prop, output=""):
        if not lib.connect_material_property(source, output, getattr(unreal.MaterialProperty, prop)):
            raise RuntimeError("could not connect " + prop)


def make_material(folder, name, build, usage, version=MATERIAL_VERSION):
    """creates the material, or rebuilds it in place when this script's version of it has moved on"""
    version = "%s-look%s" % (version, z1_look.VERSION)
    path = "%s/%s" % (folder, name)
    old = assets.does_asset_exist(path)
    if old:
        material = assets.load_asset(path)
        if tag(material, "Z1Version") == version:
            return material
        if not tag(material, "Z1Version"):  # ours carry a version: this one was put there by hand
            note("ALREADY", name, "something of your own is in this slot; kept")
            return material
        lib.delete_all_material_expressions(material)
    else:
        material = tools().create_asset(name, folder, unreal.Material, unreal.MaterialFactoryNew())
    try:
        build(Graph(material), material)
        for flag in usage:
            if hasattr(lib, "set_base_material_usage"):  # 5.8's name for it
                lib.set_base_material_usage(material, getattr(unreal.MaterialUsage, flag), True)
            else:
                lib.set_material_usage(material, getattr(unreal.MaterialUsage, flag))
        errors = list(lib.recompile_material(material) or [])
        if errors:
            raise RuntimeError("the shader does not compile: " + str(errors[0])[:200])
    except Exception:
        assets.delete_asset(path)  # half a material draws as a checkerboard; without one the game uses its own
        raise
    set_tag(material, version, "Z1Version")
    note("UPDATED" if old else "IMPORTED", name)
    return material


# ------------------------------------------------------------------------------------------------ textures

def texture(path, folder, name, kind, source):
    """imports a picture as <folder>/<name>; kind: colour, normal or data"""
    target = "%s/%s" % (folder, name)
    exists = assets.does_asset_exist(target)
    if not exists or tag(assets.load_asset(target)) != source:
        import_file(path, folder, name, replace=exists)
        made = assets.load_asset(target)
        if not made:
            raise RuntimeError("could not import " + os.path.basename(path))
        if kind == "normal":
            made.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
            made.set_editor_property("srgb", False)
        elif kind == "data":
            made.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
            made.set_editor_property("srgb", False)
        set_tag(made, source)
    return assets.load_asset(target)


def cap(tex, limit):
    """holds a picture's largest size in the game; 0 is no limit. The source stays, so it can be raised again"""
    limit = 0 if FULL_TEXTURES else limit
    if tex.get_editor_property("max_texture_size") != limit:
        tex.set_editor_property("max_texture_size", limit)
        assets.save_loaded_asset(tex, only_if_is_dirty=False)


def plain_occlusion():
    """a white picture stands in as occlusion for the sets that have none, so shaders can always sample one"""
    target = ART + "/_Textures/T_white_AO"
    if assets.does_asset_exist(target):
        return assets.load_asset(target)

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)
    path = os.path.join(DOWNLOADS, "white.png")
    os.makedirs(DOWNLOADS, exist_ok=True)
    rows = (b"\x00" + b"\xff" * 8 * 3) * 8
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", 8, 8, 8, 2, 0, 0, 0))
                + chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))
    return texture(path, ART + "/_Textures", "T_white_AO", "data", "white")


def download(asset):
    """the unpacked folder of one ambientCG material, downloaded once"""
    folder = os.path.join(DOWNLOADS, asset)
    if glob.glob(os.path.join(folder, "*_Color.jpg")):
        return folder
    os.makedirs(folder, exist_ok=True)
    archive = folder + ".zip"
    url = "https://ambientcg.com/get?file=%s_2K-JPG.zip" % asset
    try:
        request = urllib.request.Request(url, headers={"User-Agent": "z1-asset-import"})
        with urllib.request.urlopen(request, timeout=90) as reply, open(archive, "wb") as out:
            shutil.copyfileobj(reply, out)
    except Exception:
        # the editor's Python may have no certificates of its own; Windows' curl uses the system's
        subprocess.run(["curl", "-L", "-f", "-sS", "-A", "z1-asset-import", "-o", archive, url], check=True, timeout=300)
    with zipfile.ZipFile(archive) as packed:
        for entry in packed.namelist():
            if entry.lower().endswith(".jpg") and os.path.basename(entry) == entry:
                packed.extract(entry, folder)
    os.remove(archive)
    return folder


def surface_textures(wanted):
    """{'color', 'normal', 'roughness', 'ao'} for one surface set, importing what is missing"""
    folder = ART + "/_Textures"
    paths = {key: "%s/T_%s_2K_JPG_%s" % (folder, wanted, map_name)
             for key, map_name in (("color", "Color"), ("normal", "NormalDX"), ("roughness", "Roughness"),
                                   ("ao", "AmbientOcclusion"))}
    if all(assets.does_asset_exist(paths[key]) for key in ("color", "normal", "roughness")):
        note("ALREADY", "surface " + wanted)
        for key in ("roughness", "ao"):
            if assets.does_asset_exist(paths[key]):
                cap(assets.load_asset(paths[key]), 1024)
        return {key: assets.load_asset(p) if assets.does_asset_exist(p) else plain_occlusion() for key, p in paths.items()}
    errors = []
    for asset in (wanted,) + FALLBACKS.get(wanted, ()):
        try:
            files = download(asset)

            def one(map_name, kind):
                matches = glob.glob(os.path.join(files, "*_%s.jpg" % map_name))
                if not matches:
                    return None
                return texture(matches[0], folder, "T_%s_2K_JPG_%s" % (wanted, map_name), kind, asset)

            if not all(glob.glob(os.path.join(files, "*_%s.jpg" % m)) for m in ("Color", "NormalDX", "Roughness")):
                raise RuntimeError("the download lacks a colour, normal or roughness map")
            out = {"color": one("Color", "colour"), "normal": one("NormalDX", "normal"),
                   "roughness": one("Roughness", "data"), "ao": one("AmbientOcclusion", "data")}
            stand_in = "" if asset == wanted else " (%s stands in)" % asset
            text = stand_in.strip()
            for key in ("roughness", "ao"):  # nobody sees these sharpen past 1024, and they are a sixth of the memory
                if out[key]:
                    cap(out[key], 1024)
            if not out["ao"]:
                out["ao"] = plain_occlusion()
                text = (text + " no occlusion map in this set").strip()
            note("IMPORTED", "surface " + wanted, text)
            return out
        except Exception as error:
            unreal.log_warning(traceback.format_exc())
            errors.append("%s %s" % (asset, error))
    note("FAILED", "surface " + wanted, "; ".join(errors))
    return None


def plain_surface(g, material, textures, tile_cm):
    position = g.node(unreal.MaterialExpressionWorldPosition, -1200)
    face = g.node(unreal.MaterialExpressionVertexNormalWS, -1200)
    uv = g.code(PLANAR_UV, 2, [("P", position, ""), ("N", face, ""), ("Tile", g.constant(tile_cm), "")])
    masks = unreal.MaterialSamplerType.SAMPLERTYPE_MASKS
    g.out(g.sample(textures["color"], unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, uv), "MP_BASE_COLOR", "RGB")
    g.out(g.sample(textures["roughness"], masks, uv), "MP_ROUGHNESS", "R")
    g.out(g.sample(textures["ao"], masks, uv), "MP_AMBIENT_OCCLUSION", "R")
    material.set_editor_property("tangent_space_normal", False)
    bumps = g.sample(textures["normal"], unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL, uv)
    g.out(g.code(PLANAR_NORMAL, 3, [("N", face, ""), ("M", bumps, "RGB")]), "MP_NORMAL")


def surfaces():
    try:
        import z1_surface  # the graphics folder's shader, when it has one
        shade, version = z1_surface.build, MATERIAL_VERSION + "-" + str(z1_surface.VERSION)
    except ImportError:
        shade, version = plain_surface, MATERIAL_VERSION
    textures = {}
    for category, table in (("Ground", GROUND), ("Buildings", BUILDINGS)):
        for slot, (asset, tile) in table.items():
            if left_out("surface:" + slot, slot):
                continue
            try:
                with working_on("surface:" + slot):
                    if asset not in textures:
                        textures[asset] = surface_textures(asset)
                    if not textures[asset]:
                        note("FAILED", slot, "no %s textures" % asset)
                        continue
                    make_material("%s/%s" % (ART, category), slot,
                                  lambda g, m, t=textures[asset], size=tile: shade(g, m, t, size),
                                  ("MATUSAGE_INSTANCED_STATIC_MESHES",), version)
            except Exception as error:
                unreal.log_warning(traceback.format_exc())
                note("FAILED", slot, str(error))


def graphics_materials():
    """graphics' own materials (sky, water, trees), made now so that no second editor start is needed"""
    if "-game" in unreal.SystemLibrary.get_command_line().lower().split():
        return  # making materials under -game has crashed the editor
    import init_unreal
    init_unreal.build()
    missing = [name for name, *_ in init_unreal.MATERIALS if not init_unreal.on_disk(name)]
    if missing:
        note("WARNING", "graphics materials", "not made: %s (see 'z1 graphics' in the log)" % ", ".join(missing))
    else:
        note("ALREADY", "graphics materials", "all %d are there" % len(init_unreal.MATERIALS))


# ------------------------------------------------------------------------------------------------ characters

def glb_info(path):
    """the JSON part of a .glb file"""
    with open(path, "rb") as f:
        head = f.read(20)
        return json.loads(f.read(struct.unpack("<I", head[12:16])[0]))


def body_materials():
    """our own masters, so that the flags for skinned meshes are saved with them (-game cannot add them)"""
    folder = ART + "/_Masters"
    white = unreal.load_asset("/Engine/EngineResources/WhiteSquareTexture")
    flat = unreal.load_asset("/Engine/EngineMaterials/DefaultNormal")
    colour, normal_map = unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL

    dull = solid_picture("T_blank_rough", (255, 191, 0), "data")

    # skin, cloth and blood come from the graphics folder's shader file; without it bodies look as they did
    try:
        import z1_surface
        flesh, extra = z1_surface.flesh, "-flesh%s" % z1_surface.FLESH
    except (ImportError, AttributeError):
        flesh, extra = None, ""

    def body_of(skin):
        def build(g, material):
            picture = g.sample(white, colour, parameter="Color")
            g.out(g.sample(flat, normal_map, parameter="Normal"), "MP_NORMAL", "RGB")
            rough = g.sample(dull, unreal.MaterialSamplerType.SAMPLERTYPE_MASKS, parameter="Roughness")
            if flesh:
                flesh(g, material, picture, rough, skin)
            else:
                g.out(picture, "MP_BASE_COLOR", "RGB")
                g.out(rough, "MP_ROUGHNESS", "G")
        return build

    def cutout(g, material):
        material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
        material.set_editor_property("two_sided", True)
        cards = g.sample(white, colour, parameter="Color")
        g.out(cards, "MP_BASE_COLOR", "RGB")
        g.out(cards, "MP_OPACITY_MASK", "A")
        g.out(g.constant(0.75), "MP_ROUGHNESS")

    usage = ("MATUSAGE_SKELETAL_MESH",)
    return (make_material(folder, "M_z1_body", body_of(False), usage, MATERIAL_VERSION + "-rough" + extra),
            make_material(folder, "M_z1_cutout", cutout, usage),
            make_material(folder, "M_z1_skin", body_of(True), usage, MATERIAL_VERSION + extra))


def dress(stem, folder, mesh, masters):
    """gives each part of a body an instance of our master holding the pictures from its file"""
    pictures = {}
    for tex in found(folder, unreal.Texture2D):
        match = re.search(r"t_%s_([a-z_]+?)(_n|_r)?(?![a-z_])" % stem, tex.get_name().lower())
        if match:  # part of the body, and which map: colour "", normal "_n", roughness "_r"
            pictures[(match.group(1), match.group(2) or "")] = tex
    smaller(stem, pictures)
    entries = []
    for entry in mesh.get_editor_property("materials"):
        entries.append(entry)
        current = entry.get_editor_property("material_interface")
        label = "%s %s" % (entry.get_editor_property("material_slot_name"), current.get_name() if current else "")
        label = label.lower()
        part = next((p for p, which in pictures if not which and re.search(r"%s_%s(?![a-z])" % (stem, p), label)), None)
        if not part:
            note("WARNING", "SK_" + stem, "no picture found for the material '%s'; it keeps the imported one" % label)
            continue
        name = "MI_%s_%s" % (stem, part)
        path = "%s/%s" % (folder, name)
        if assets.does_asset_exist(path):
            instance = assets.load_asset(path)
        else:
            instance = tools().create_asset(name, folder, unreal.MaterialInstanceConstant,
                                            unreal.MaterialInstanceConstantFactoryNew())
        person = stem.startswith("survivor") or "zombie" in stem
        master = masters[1] if part == "opacity" else (masters[2] if part == "head" and person else masters[0])
        lib.set_material_instance_parent(instance, master)
        lib.set_material_instance_texture_parameter_value(instance, "Color", pictures[(part, "")])
        # the dead are bloody and filthy, the living only travel-worn, animals neither
        if part != "opacity":
            lib.set_material_instance_scalar_parameter_value(instance, "Gore", 1.0 if "zombie" in stem else 0.0)
            lib.set_material_instance_scalar_parameter_value(instance, "Grime", (1.0 if "zombie" in stem else 0.45) if person else 0.0)
        normal = pictures.get((part, "_n"))
        if normal and part != "opacity":
            if normal.get_editor_property("compression_settings") != unreal.TextureCompressionSettings.TC_NORMALMAP:
                normal.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
                normal.set_editor_property("srgb", False)
                assets.save_loaded_asset(normal, only_if_is_dirty=False)
            lib.set_material_instance_texture_parameter_value(instance, "Normal", normal)
        rough = pictures.get((part, "_r"))
        if rough and part != "opacity":
            if rough.get_editor_property("compression_settings") != unreal.TextureCompressionSettings.TC_MASKS:
                rough.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
                rough.set_editor_property("srgb", False)
                assets.save_loaded_asset(rough, only_if_is_dirty=False)
            lib.set_material_instance_texture_parameter_value(instance, "Roughness", rough)
        lib.update_material_instance(instance)
        assets.save_loaded_asset(instance, only_if_is_dirty=False)
        entry.set_editor_property("material_interface", instance)
    mesh.set_editor_property("materials", entries)
    assets.save_loaded_asset(mesh, only_if_is_dirty=False)


def smaller(stem, pictures):
    """thirty people's pictures share the memory of a built-in graphics chip: faces keep theirs, the rest is 1024"""
    for (part, which), tex in pictures.items():
        try:
            cap(tex, 2048 if "head" in part and not which else 1024)
        except Exception as error:
            note("WARNING", "SK_" + stem, "a picture keeps its full size (%s)" % error)
            return


def measure(slot, mesh):
    """height, read off the imported mesh; if people face the wrong way, the console variable z1.ArtYaw turns them"""
    try:
        height = mesh.get_bounds().box_extent.z * 2.0
        if not 140.0 <= height <= 230.0:
            note("WARNING", slot, "is %.0f cm tall, expected 170 to 200" % height)
    except Exception as error:
        note("WARNING", slot, "height not checked (%s)" % error)


def body_levels(slot, mesh):
    """lower levels of detail for bodies further off: dozens of zombies can be on screen, on a small GPU"""
    if "lods:" + slot in skipped:
        note("WARNING", slot, "no lower levels of detail: making them took the editor down before")
        return
    try:
        editor = unreal.get_editor_subsystem(unreal.SkeletalMeshEditorSubsystem)
        if editor.get_lod_count(mesh) < 3:
            with working_on("lods:" + slot):
                if not editor.regenerate_lod(mesh, 3):
                    note("WARNING", slot, "no lower levels of detail")
                assets.save_loaded_asset(mesh, only_if_is_dirty=False)
    except Exception as error:
        note("WARNING", slot, "no lower levels of detail (%s)" % error)


def characters():
    files = sorted(glob.glob(os.path.join(SOURCE, "Characters", "SK_*.glb"))) + \
        sorted(glob.glob(os.path.join(SOURCE, "Animals", "SK_*.glb")))
    if not files:
        note("FAILED", "characters", "nothing in ArtSource/Characters; pull the branch")
        return
    try:
        masters = body_materials()
    except Exception as error:
        unreal.log_warning(traceback.format_exc())
        note("WARNING", "characters", "no material of our own, so they keep the imported ones (%s)" % error)
        masters = None
    for path in files:
        slot = os.path.splitext(os.path.basename(path))[0]
        group = "Zombies" if "zombie" in slot else "Characters"
        if os.path.basename(os.path.dirname(path)) == "Animals":
            group = "Animals"  # where the wildlife plugin looks for real ones
        folder = "%s/%s/%s" % (ART, group, slot)
        if left_out(slot):
            drop_body(folder)
            continue
        try:
            with working_on(slot):
                body(path, slot, folder, masters)
        except Exception as error:
            unreal.log_warning(traceback.format_exc())
            drop_body(folder)
            note("FAILED", slot, str(error))


def drop_body(folder):
    """a body without its animations is worse than the stand-in"""
    try:
        meshes = found(folder, unreal.SkeletalMesh)
        if meshes and tag(meshes[0]):
            assets.delete_directory(folder)
    except Exception:
        unreal.log_warning(traceback.format_exc())


def body(path, slot, folder, masters):
    source, wanted = digest(path), len(glb_info(path)["animations"])
    meshes, clips = found(folder, unreal.SkeletalMesh), found(folder, unreal.AnimSequence)
    if meshes and not tag(meshes[0]):
        note("ALREADY", slot, "something of your own is in this slot; kept")
        return
    status = "ALREADY"
    if not (meshes and len(clips) >= wanted and tag(meshes[0]) == source):
        again = has_assets(folder)
        if meshes:  # ours and out of date: a changed skeleton does not re-import over the old one, so start clean
            drop_body(folder)
        import_file(path, folder, replace=has_assets(folder))
        meshes, clips = found(folder, unreal.SkeletalMesh), found(folder, unreal.AnimSequence)
        if meshes:
            set_tag(meshes[0], "unfinished")  # ours, whatever happens next
        if not meshes or len(clips) < wanted:
            raise RuntimeError("%d skeletal meshes and %d of %d animations after import"
                               % (len(meshes), len(clips), wanted))
        set_tag(meshes[0], source)
        status = "UPDATED" if again else "IMPORTED"
    # the game finds a clip by its name, and without "idle" it draws the stand-in
    idle = re.compile(r"a_%s_idle(?![a-z0-9])" % slot[3:], re.IGNORECASE)
    if not any(idle.search(c.get_name()) for c in clips):
        raise RuntimeError("no animation is named A_%s_idle; got %s" % (slot[3:], ", ".join(c.get_name() for c in clips)))
    # dressing loads and saves every picture and material, so it is left alone when nothing it reads has moved
    dressed = masters and "|".join([source, DRESS_VERSION, str(FULL_TEXTURES)] + [tag(m, "Z1Version") for m in masters])
    if masters and (status != "ALREADY" or tag(meshes[0], "Z1Dressed") != dressed):
        try:
            dress(slot[3:], folder, meshes[0], masters)
            set_tag(meshes[0], dressed, "Z1Dressed")
        except Exception as error:
            unreal.log_warning(traceback.format_exc())
            note("WARNING", slot, "kept the imported materials (%s)" % error)
    if "/Animals/" not in folder:
        measure(slot, meshes[0])
    body_levels(slot, meshes[0])
    note(status, slot, "%d animations" % len(clips))


# downtown's walls: the same photos, coloured, dirtied and rained on building by building (Source/Z1/City)
CITY = {"M_city_brick": ("Bricks059", 250), "M_city_concrete": ("Concrete034", 320), "M_city_stucco": ("Plaster001", 300),
        "M_city_ribbed": ("CorrugatedSteel005", 250)}


def weather():
    """the graphics plugin's rain and wind values; None until the editor has made them"""
    for version in range(30, 0, -1):
        path = "/Z1Graphics/Materials/V%d/MPC_Z1_Weather" % version
        if assets.does_asset_exist(path):
            return assets.load_asset(path)
    return None


def city_walls():
    import z1_city  # Plugins/Z1Graphics/Content/Python

    sky = weather()
    kinds = unreal.MaterialSamplerType
    for slot, (name, size) in CITY.items():
        if left_out("city:" + slot, slot):
            continue
        working.append("city:" + slot)
        write_lines(RUNNING, working)
        try:
            textures = surface_textures(name)
            if not textures:
                note("FAILED", slot, "no %s textures" % name)
                continue

            def build(g, material, textures=textures, tile=size):
                position = g.node(unreal.MaterialExpressionWorldPosition, -1200)
                face = g.node(unreal.MaterialExpressionVertexNormalWS, -1200)
                eye = g.node(unreal.MaterialExpressionCameraPositionWS, -1200)
                if sky:
                    wet = g.node(unreal.MaterialExpressionCollectionParameter, -1200)
                    wet.set_editor_property("collection", sky)
                    wet.set_editor_property("parameter_name", "Wetness")
                else:
                    wet = g.constant(0.0)
                sets = []
                for index in (1, 2, 3):
                    n = g.node(unreal.MaterialExpressionTextureCoordinate, -1200)
                    n.set_editor_property("coordinate_index", index)
                    sets.append(n)
                uv = g.code(z1_city.PHOTO_UV, 2, [("P", position, ""), ("N", face, ""), ("Tile", g.constant(tile), "")])
                photo = g.sample(textures["color"], kinds.SAMPLERTYPE_COLOR, uv)
                # its smallest mip is the photo's average colour
                mean = g.sample(textures["color"], kinds.SAMPLERTYPE_COLOR, uv)
                mean.set_editor_property("mip_value_mode", unreal.TextureMipValueMode.TMVM_MIP_LEVEL)
                mean.set_editor_property("const_mip_value", 11)
                rough = g.sample(textures["roughness"], kinds.SAMPLERTYPE_MASKS, uv)
                hollow = g.sample(textures["ao"], kinds.SAMPLERTYPE_MASKS, uv)
                bumps = g.sample(textures["normal"], kinds.SAMPLERTYPE_NORMAL, uv)
                g.out(g.code(z1_city.PHOTO_COLOUR, 3, [
                    ("P", position, ""), ("N", face, ""), ("Eye", eye, ""), ("What", sets[0], ""), ("T2", sets[1], ""),
                    ("T3", sets[2], ""), ("Photo", photo, "RGB"), ("Mean", mean, "RGB"), ("Wet", wet, "")]), "MP_BASE_COLOR")
                g.out(g.code("return lerp(Rough, Rough * Z1_WET_GLOSS, Wet);", 1, [("Rough", rough, "R"), ("Wet", wet, "")]), "MP_ROUGHNESS")
                g.out(hollow, "MP_AMBIENT_OCCLUSION", "R")
                material.set_editor_property("tangent_space_normal", False)
                g.out(g.code(z1_city.PHOTO_NORMAL, 3, [("N", face, ""), ("M", bumps, "RGB")]), "MP_NORMAL")

            make_material(ART + "/Buildings", slot, build, ("MATUSAGE_INSTANCED_STATIC_MESHES",),
                          "%s-city%d%s" % (MATERIAL_VERSION, z1_city.REVISION, "" if sky else "-dry"))
        except Exception as error:
            unreal.log_warning(traceback.format_exc())
            note("FAILED", slot, str(error))
        finally:
            working.pop()
            write_lines(RUNNING, working)


# ------------------------------------------------------------------------------------------------ meshes

def slot_mesh(path, category, slot):
    """imports one file and copies its mesh to Content/Z1/Art/<category>/<slot>; returns (mesh, status)"""
    target = "%s/%s/%s" % (ART, category, slot)
    source = digest(path)
    exists = assets.does_asset_exist(target)
    if exists and tag(assets.load_asset(target)) == source:
        return assets.load_asset(target), "ALREADY"
    if exists and not tag(assets.load_asset(target)):  # ours carry a tag: this one was put there by hand
        note("ALREADY", slot, "something of your own is in this slot; kept")
        return None, "ALREADY"
    staging = "%s/_Import/%s_%s" % (ART, slot, source[:8])
    if not has_assets(staging):
        import_file(path, staging)
    kind = unreal.SkeletalMesh if slot.startswith("SK_") else unreal.StaticMesh
    meshes = found(staging, kind)
    if len(meshes) != 1:
        note("FAILED", slot, "the file gave %d meshes, expected one (see %s)" % (len(meshes), staging))
        return None, "FAILED"
    if exists:
        assets.delete_asset(target)  # the file changed since it was imported; nothing is playing
    assets.duplicate_asset(meshes[0].get_path_name(), target)
    mesh = assets.load_asset(target)
    if not mesh:
        note("FAILED", slot, "could not copy it into place")
        return None, "FAILED"
    set_tag(mesh, source)
    return mesh, "UPDATED" if exists else "IMPORTED"


def tree_materials(folder, files):
    """{slot: {material name in the file: material}} from each tree's .json; trees from one scan share theirs"""
    shared = ART + "/_Trees"
    colour, normal_map = unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL

    def picture(file, kind):
        path = os.path.join(folder, file)
        return texture(path, shared, os.path.splitext(file)[0], kind, digest(path))

    # wind comes from the graphics folder's shader file; without it the trees stand still
    try:
        import z1_surface
        sway, moving = z1_surface.sway, "%s-sway%s-detail%s" % (MATERIAL_VERSION, z1_surface.SWAY, z1_surface.DETAIL)
        detail, fade_out = z1_surface.detail, z1_surface.fade_out
    except ImportError:
        sway, moving = (lambda g, material: None), MATERIAL_VERSION

        def fade_out(g, material, sample):
            g.out(sample, "MP_OPACITY_MASK", "A")

        def detail(g, sample, leaf):
            g.out(g.constant(0.85 if leaf else 0.9), "MP_ROUGHNESS")

    def bark(colours, bumps):
        def build(g, material):
            sway(g, material)
            sample = g.sample(colours, colour)
            g.out(sample, "MP_BASE_COLOR", "RGB")
            if bumps:
                g.out(g.sample(bumps, normal_map), "MP_NORMAL", "RGB")
            detail(g, sample, False)
        return build

    def leaf(cards):
        def build(g, material):
            material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
            material.set_editor_property("two_sided", True)
            material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
            sway(g, material)
            sample = g.sample(cards, colour)
            g.out(sample, "MP_BASE_COLOR", "RGB")
            g.out(sample, "MP_SUBSURFACE_COLOR", "RGB")
            fade_out(g, material, sample)
            detail(g, sample, True)
        return build

    usage = ("MATUSAGE_INSTANCED_STATIC_MESHES",)
    made, looks = {}, {}
    for path in files:
        slot = os.path.splitext(os.path.basename(path))[0]
        try:
            with open(path[:-4] + ".json", encoding="utf-8") as f:
                parts = json.load(f)
            looks[slot] = {}
            for label, part in parts.items():
                stem = os.path.splitext(part["colour"])[0]
                if stem not in made:
                    pictured = picture(part["colour"], "colour")
                    if part["kind"] == "leaf":
                        if not pictured.get_editor_property("do_scale_mips_for_alpha_coverage"):
                            # without this the leaves thin away to nothing in the distance
                            pictured.set_editor_property("do_scale_mips_for_alpha_coverage", True)
                            pictured.set_editor_property("alpha_coverage_thresholds", unreal.Vector4(0.0, 0.0, 0.0, 0.33))
                            assets.save_loaded_asset(pictured, only_if_is_dirty=False)
                        build = leaf(pictured)
                    else:
                        build = bark(pictured, picture(part["normal"], "normal") if "normal" in part else None)
                    made[stem] = make_material(shared, "M_z1" + stem[1:], build, usage, moving)
                looks[slot][label.lower()] = made[stem]
        except Exception as error:
            unreal.log_warning(traceback.format_exc())
            note("FAILED", slot, "materials: %s" % error)
    return looks


FEWER = ((1.0, 1.0), (0.55, 0.3), (0.25, 0.1))  # (share of the triangles, screen size it takes over at)
TREES_FEWER = ((1.0, 1.0), (0.5, 0.35), (0.22, 0.14), (0.1, 0.05))  # thousands of them stand in view at once


def levels_of_detail(mesh, levels=FEWER):
    """fewer triangles for trees further off, which matters on a small GPU"""
    if mesh.get_num_lods() >= len(levels):
        return
    options = unreal.StaticMeshReductionOptions()
    steps = []
    for percent, screen in levels:
        step = unreal.StaticMeshReductionSettings()
        step.set_editor_property("percent_triangles", percent)
        step.set_editor_property("screen_size", screen)
        steps.append(step)
    options.set_editor_property("reduction_settings", steps)
    options.set_editor_property("auto_compute_lod_screen_size", False)
    unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem).set_lods(mesh, options)


def without_nanite(mesh, slot):
    """the importer turns Nanite on, which costs a small graphics chip more than it saves, above all on leaves"""
    try:
        editor = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
        settings = editor.get_nanite_settings(mesh)
        if settings.get_editor_property("enabled"):
            settings.set_editor_property("enabled", False)
            editor.set_nanite_settings(mesh, settings, True)
    except Exception as error:
        note("WARNING", slot, "could not turn Nanite off (%s)" % error)


def lighten(mesh, slot, levels=FEWER):
    """what keeps a still mesh cheap to draw"""
    without_nanite(mesh, slot)
    if "lods:" + slot in skipped:
        note("WARNING", slot, "no lower levels of detail: making them took the editor down before")
        return
    try:
        with working_on("lods:" + slot):
            levels_of_detail(mesh, levels)
    except Exception as error:
        note("WARNING", slot, "no lower levels of detail (%s)" % error)


def part_names(path):
    """the material names in a .glb, in the order of the mesh's material slots"""
    return [m.get("name", "") for m in glb_info(path).get("materials", [])]


def trees():
    folder = os.path.join(SOURCE, "Trees")
    files = sorted(glob.glob(os.path.join(folder, "SM_tree_*.glb")))
    if not files:
        note("FAILED", "trees", "nothing in ArtSource/Trees; pull the branch")
        return
    looks = tree_materials(folder, files)
    for path in files:
        slot = os.path.splitext(os.path.basename(path))[0]
        target = "%s/Trees/%s" % (ART, slot)
        if left_out(slot):
            drop(target)
            continue
        try:
            with working_on(slot):
                mesh, status = slot_mesh(path, "Trees", slot)
                if not mesh:
                    continue
                dressed = "|".join([digest(path), digest(path[:-4] + ".json"), DRESS_VERSION])
                if status == "ALREADY" and slot in looks and tag(mesh, "Z1Dressed") == dressed:
                    note(status, slot)
                    continue
                names = part_names(path)
                for index, entry in enumerate(mesh.get_editor_property("static_materials")):
                    label = str(entry.get_editor_property("material_slot_name")).lower()
                    material = looks.get(slot, {}).get(label)
                    if not material and index < len(names):
                        material = looks.get(slot, {}).get(names[index].lower())
                    if not material:
                        raise RuntimeError("no material for the part '%s'" % label)
                    mesh.set_material(index, material)
                lighten(mesh, slot, TREES_FEWER)
                set_tag(mesh, dressed, "Z1Dressed")
                note(status, slot)
        except Exception as error:
            unreal.log_warning(traceback.format_exc())
            drop(target)
            note("FAILED", slot, str(error))


# ------------------------------------------------------------------------------------------------ scanned models

# ArtSource/<folder>/SM_<name>.glb becomes Content/Z1/Art/<folder>/SM_<name>, the slot the game loads
MODELS = ("Items", "Props", "Buildings", "Vehicles", "Rocks", "Foliage", "Furniture")


def solid_picture(name, rgb, kind):
    """a flat picture, for a material part that has no photo of its own"""
    def chunk(tag_, data):
        return struct.pack(">I", len(data)) + tag_ + data + struct.pack(">I", zlib.crc32(tag_ + data) & 0xFFFFFFFF)
    path = os.path.join(DOWNLOADS, name + ".png")
    os.makedirs(DOWNLOADS, exist_ok=True)
    rows = (b"\x00" + bytes(rgb) * 8) * 8
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", 8, 8, 8, 2, 0, 0, 0))
                + chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))
    return texture(path, ART + "/_Textures/Models", name, kind, "%02x%02x%02x" % tuple(rgb))


def model_materials():
    """one master for solid things and one for leaves and other see-through parts"""
    folder = ART + "/_Masters"
    blank = {"Colour": solid_picture("T_blank_colour", (128, 128, 128), "colour"),
             "Normal": solid_picture("T_blank_normal", (128, 128, 255), "normal"),
             "ORM": solid_picture("T_blank_orm", (255, 204, 0), "data")}
    kinds = unreal.MaterialSamplerType

    def build(cutout):
        def graph(g, material):
            colour = g.sample(blank["Colour"], kinds.SAMPLERTYPE_COLOR, parameter="Colour")
            tint = g.node(unreal.MaterialExpressionVectorParameter, -900)
            tint.set_editor_property("parameter_name", "Tint")
            tint.set_editor_property("default_value", unreal.LinearColor(1.0, 1.0, 1.0, 1.0))
            mixed = g.code("return min(C * T, Z1_ALBEDO_MAX);", 3, [("C", colour, "RGB"), ("T", tint, "")])
            g.out(mixed, "MP_BASE_COLOR")
            g.out(g.sample(blank["Normal"], kinds.SAMPLERTYPE_NORMAL, parameter="Normal"), "MP_NORMAL", "RGB")
            orm = g.sample(blank["ORM"], kinds.SAMPLERTYPE_MASKS, parameter="ORM")
            g.out(orm, "MP_AMBIENT_OCCLUSION", "R")
            g.out(orm, "MP_ROUGHNESS", "G")
            g.out(orm, "MP_METALLIC", "B")
            if cutout:
                material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
                material.set_editor_property("two_sided", True)
                material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
                g.out(colour, "MP_OPACITY_MASK", "A")
                g.out(mixed, "MP_SUBSURFACE_COLOR")
        return graph

    usage = ("MATUSAGE_INSTANCED_STATIC_MESHES",)
    return (make_material(folder, "M_z1_prop", build(False), usage),
            make_material(folder, "M_z1_leafy", build(True), usage))


def model_texture(name, kind, cutout=False, sharp=False):
    path = os.path.join(SOURCE, "_Textures", name)
    made = texture(path, ART + "/_Textures/Models", os.path.splitext(name)[0], kind, digest(path))
    cap(made, 1024 if kind == "colour" or sharp else 512)  # bumps and shine on small things do not show past 512
    if cutout and not made.get_editor_property("do_scale_mips_for_alpha_coverage"):
        # without this the leaves thin away to nothing in the distance
        made.set_editor_property("do_scale_mips_for_alpha_coverage", True)
        made.set_editor_property("alpha_coverage_thresholds", unreal.Vector4(0.0, 0.0, 0.0, 0.33))
        assets.save_loaded_asset(made, only_if_is_dirty=False)
    return made


def surface_instance(name, part, masters, sharp=False):
    """the material of one part of a model, from its entry in the model's .json"""
    folder = ART + "/_Materials"
    path = "%s/%s" % (folder, name)
    if assets.does_asset_exist(path):
        instance = assets.load_asset(path)
    else:
        instance = tools().create_asset(name, folder, unreal.MaterialInstanceConstant,
                                        unreal.MaterialInstanceConstantFactoryNew())
    cutout = bool(part.get("masked"))
    lib.set_material_instance_parent(instance, masters[1] if cutout else masters[0])
    if "colour" in part:
        lib.set_material_instance_texture_parameter_value(instance, "Colour", model_texture(part["colour"], "colour", cutout))
    else:
        flat = part.get("flat", (0.5, 0.5, 0.5))
        lib.set_material_instance_vector_parameter_value(instance, "Tint", unreal.LinearColor(
            flat[0] * 4.6, flat[1] * 4.6, flat[2] * 4.6, 1.0))  # over the mid grey of the blank picture
    if "normal" in part:
        lib.set_material_instance_texture_parameter_value(instance, "Normal", model_texture(part["normal"], "normal", sharp=sharp))
    if "orm" in part:
        lib.set_material_instance_texture_parameter_value(instance, "ORM", model_texture(part["orm"], "data", sharp=sharp))
    else:
        orm = (255, int(part.get("roughness", 0.8) * 255), int(part.get("metallic", 0.0) * 255))
        lib.set_material_instance_texture_parameter_value(
            instance, "ORM", solid_picture("T_orm_%02x%02x%02x" % orm, orm, "data"))
    lib.update_material_instance(instance)
    assets.save_loaded_asset(instance, only_if_is_dirty=False)
    return instance


def model_signature(path, parts, masters):
    """everything a still model's materials are made from"""
    pictures = sorted({part[key] for part in parts.values() for key in ("colour", "normal", "orm") if key in part})
    return "|".join([digest(path), digest(path[:-4] + ".json"), DRESS_VERSION, str(FULL_TEXTURES)]
                    + [digest(os.path.join(SOURCE, "_Textures", p)) for p in pictures]
                    + [tag(m, "Z1Version") for m in masters])


def models():
    files = [f for category in MODELS for f in sorted(glob.glob(os.path.join(SOURCE, category, "SM_*.glb")))]
    if not files:
        note("FAILED", "models", "nothing in ArtSource/Items and friends; pull the branch")
        return
    masters = model_materials()
    for path in files:
        slot = os.path.splitext(os.path.basename(path))[0]
        category = os.path.basename(os.path.dirname(path))
        target = "%s/%s/%s" % (ART, category, slot)
        if left_out(slot):
            drop(target)
            continue
        try:
            with working_on(slot):
                mesh, status = slot_mesh(path, category, slot)
                if not mesh:
                    continue
                with open(path[:-4] + ".json", encoding="utf-8") as f:
                    parts = json.load(f)
                dressed = model_signature(path, parts, masters)
                if status == "ALREADY" and tag(mesh, "Z1Dressed") == dressed:
                    note(status, slot)
                    continue
                names = part_names(path)
                for index, entry in enumerate(mesh.get_editor_property("static_materials")):
                    label = str(entry.get_editor_property("material_slot_name"))
                    match = next((n for n in parts if n.lower() == label.lower()), None)
                    if match is None and index < len(names) and names[index] in parts:
                        match = names[index]
                    if match is None and len(parts) == 1:
                        match = next(iter(parts))
                    if match is None:
                        raise RuntimeError("no entry for the material '%s'" % label)
                    # models cut from one scan share their pictures, and so their materials
                    part = parts[match]
                    key = os.path.splitext(part.get("colour", "%s_%s" % (slot, match)))[0]
                    mesh.set_material(index, surface_instance("MI_" + key[2:] if key.startswith("T_") else "MI_" + key,
                                                              part, masters, sharp=category == "Items"))
                lighten(mesh, slot)
                set_tag(mesh, dressed, "Z1Dressed")
                note(status, slot)
        except Exception as error:
            unreal.log_warning(traceback.format_exc())
            drop(target)
            note("FAILED", slot, str(error))


def drops():
    for path in sorted(glob.glob(os.path.join(DROP, "*", "*.*"))):
        slot, ext = os.path.splitext(os.path.basename(path))
        if ext.lower() in (".fbx", ".glb", ".gltf") and not left_out(slot):
            try:
                with working_on(slot):
                    mesh, status = slot_mesh(path, os.path.basename(os.path.dirname(path)), slot)
                    if mesh:
                        note(status, slot)
            except Exception as error:
                unreal.log_warning(traceback.format_exc())
                note("FAILED", slot, str(error))


# ------------------------------------------------------------------------------------------------ run

def finish():
    counts = {}
    for line in report:
        counts[line.split()[0]] = counts.get(line.split()[0], 0) + 1
    summary = "Z1 ART IMPORT: " + ", ".join("%d %s" % (counts.get(k, 0), k.lower())
                                             for k in ("IMPORTED", "UPDATED", "ALREADY", "WARNING", "FAILED"))
    took = "TIME     %.0f minutes%s" % ((time.time() - started) / 60.0, ", full-size pictures" if FULL_TEXTURES else "")
    text = "\n".join(report + [took, summary]) + "\n"
    os.makedirs(os.path.dirname(REPORT), exist_ok=True)
    with open(REPORT, "w", encoding="utf-8") as f:
        f.write(text)
    unreal.log("\n" + text)
    print(text)


def main():
    global started
    started = time.time()
    try:
        os.makedirs(os.path.dirname(REPORT), exist_ok=True)
        open(REPORT, "w").close()
        levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
        if levels and levels.is_in_play_in_editor():
            note("FAILED", "start", "stop Play first, then run this again")
            return
        recover()
        registry = unreal.AssetRegistryHelpers.get_asset_registry()
        registry.scan_paths_synchronous(["/Game/Z1", "/Z1Graphics"], True)
        try:
            registry.wait_for_completion()  # started from the command line, the editor may still be reading the project
        except Exception as error:
            note("WARNING", "start", "could not wait for the asset registry (%s)" % error)
        for step in (characters, trees, models, graphics_materials, surfaces, city_walls, drops):
            try:
                step()
            except Exception:
                unreal.log_warning(traceback.format_exc())
                note("FAILED", step.__name__, traceback.format_exc().strip().splitlines()[-1])
        unreal.EditorLoadingAndSavingUtils.save_dirty_packages(False, True)
    finally:
        finish()


main()

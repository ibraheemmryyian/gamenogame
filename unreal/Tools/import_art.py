"""Puts z1's art into the project. Run it by hand: Tools > Execute Python Script, with Play stopped.

 1. Characters and trees from unreal/ArtSource (in git) go to Content/Z1/Art.
 2. Ground and wall photo textures are downloaded from ambientCG.com (CC0) and made into materials.
 3. Loose .fbx or .glb files you put in unreal/ArtDrop/<Category>/<SlotName>.glb are imported under that slot.

It only adds. Anything already imported is left alone and nothing is deleted or replaced; to redo one,
delete it in the Content Browser yourself and run the script again. The list at the end says what failed.
"""
import glob
import os
import shutil
import traceback
import urllib.request
import zipfile

import unreal

UNREAL_DIR = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
SOURCE = os.path.join(UNREAL_DIR, "ArtSource")
DROP = os.path.join(UNREAL_DIR, "ArtDrop")
DOWNLOADS = os.path.join(SOURCE, "Downloads")
ART = "/Game/Z1/Art"

lib = unreal.MaterialEditingLibrary
assets = unreal.EditorAssetLibrary

# slot -> (ambientCG asset, centimetres one copy of the texture covers)
GROUND = {
    "M_ground_grass": ("Ground037", 400),
    "M_ground_dirt": ("Ground048", 400),
    "M_ground_asphalt": ("Asphalt025C", 400),
    "M_ground_pavement": ("PavingStones092", 300),
    "M_ground_rock": ("Rocks012", 400),
}
BUILDINGS = {
    "M_wall_cabin": ("Planks023C", 250), "M_wall_barn": ("Planks023C", 300),
    "M_wall_hardware": ("Planks023C", 300),
    "M_wall_apartment": ("Bricks059", 250), "M_wall_police": ("Bricks059", 250), "M_wall_store": ("Bricks059", 250),
    "M_wall_house": ("Plaster001", 300), "M_wall_hospital": ("PaintedPlaster001", 300),
    "M_wall_gas": ("PaintedPlaster001", 300),
    "M_wall_office": ("Concrete034", 320), "M_wall_tower": ("Concrete049", 320),
    "M_wall_highrise": ("Concrete049", 320),
    "M_wall_warehouse": ("CorrugatedSteel005", 250), "M_wall_barracks": ("CorrugatedSteel005", 250),
    "M_floor": ("WoodFloor040", 250), "M_door": ("Wood023", 150),
}

PLANAR_UV = """
float3 an = abs(N);
float2 uv = an.z > 0.7 ? P.xy : (an.x > an.y ? float2(P.y, -P.z) : float2(P.x, -P.z));
return uv / Tile;
"""
# a normal map laid on the same three planes, as a world-space normal
PLANAR_NORMAL = """
float3 an = abs(N);
float3 t = an.z > 0.7 ? float3(1, 0, 0) : (an.x > an.y ? float3(0, 1, 0) : float3(1, 0, 0));
float3 b = an.z > 0.7 ? float3(0, 1, 0) : float3(0, 0, -1);
return normalize(N + t * M.x + b * M.y);
"""

done, skipped, failed = [], [], []


def tools():
    return unreal.AssetToolsHelpers.get_asset_tools()


def has_assets(folder):
    return assets.does_directory_exist(folder) and len(assets.list_assets(folder, recursive=True)) > 0


def import_file(path, folder, name=None):
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", path)
    task.set_editor_property("destination_path", folder)
    if name:
        task.set_editor_property("destination_name", name)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", False)
    task.set_editor_property("save", True)
    tools().import_asset_tasks([task])
    assets.save_directory(folder, only_if_is_dirty=True, recursive=True)


def found(folder, kind):
    loaded = [assets.load_asset(p) for p in assets.list_assets(folder, recursive=True)]
    return [a for a in loaded if isinstance(a, kind)]


# ------------------------------------------------------------------------------------------------ characters

def characters():
    for path in sorted(glob.glob(os.path.join(SOURCE, "Characters", "SK_*.glb"))):
        slot = os.path.splitext(os.path.basename(path))[0]
        folder = "%s/%s/%s" % (ART, "Zombies" if "zombie" in slot else "Characters", slot)
        if has_assets(folder):
            skipped.append(slot)
            continue
        import_file(path, folder)
        meshes, clips = found(folder, unreal.SkeletalMesh), found(folder, unreal.AnimSequence)
        if meshes and clips:
            done.append("%s (%d animations)" % (slot, len(clips)))
        else:
            failed.append("%s: imported %d skeletal meshes and %d animations" % (slot, len(meshes), len(clips)))


# ------------------------------------------------------------------------------------------------ materials

def texture(path, kind):
    """kind: colour, normal or data"""
    name = "T_" + os.path.splitext(os.path.basename(path))[0].replace("-", "_").replace(".", "_")
    target = "%s/_Textures/%s" % (ART, name)
    if not assets.does_asset_exist(target):
        import_file(path, ART + "/_Textures", name)
        made = assets.load_asset(target)
        if kind == "normal":
            made.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
            made.set_editor_property("srgb", False)
        elif kind == "data":
            made.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
            made.set_editor_property("srgb", False)
        assets.save_asset(target, only_if_is_dirty=False)
    return assets.load_asset(target)


class Graph:
    def __init__(self, material):
        self.material, self.row = material, 0

    def node(self, kind, x=-500):
        self.row += 150
        return lib.create_material_expression(self.material, kind, x, self.row)

    def join(self, source, target, pin, output=""):
        if not lib.connect_material_expressions(source, output, target, pin):
            raise RuntimeError("could not connect " + pin)

    def sample(self, tex, sampler, uv=None):
        n = self.node(unreal.MaterialExpressionTextureSample)
        n.set_editor_property("texture", tex)
        n.set_editor_property("sampler_type", sampler)
        if uv:
            self.join(uv, n, "UVs")
        return n

    def code(self, text, width, inputs):
        n = self.node(unreal.MaterialExpressionCustom, -800)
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


def make_material(folder, name, build):
    path = "%s/%s" % (folder, name)
    if assets.does_asset_exist(path):
        skipped.append(name)
        return assets.load_asset(path)
    material = tools().create_asset(name, folder, unreal.Material, unreal.MaterialFactoryNew())
    build(Graph(material), material)
    lib.set_material_usage(material, unreal.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES)
    lib.set_material_usage(material, unreal.MaterialUsage.MATUSAGE_NANITE)
    lib.recompile_material(material)
    assets.save_asset(path, only_if_is_dirty=False)
    done.append(name)
    return material


def fetch(asset):
    """the unpacked folder of one ambientCG material, downloaded once"""
    folder = os.path.join(DOWNLOADS, asset)
    if not glob.glob(os.path.join(folder, "*_Color.jpg")):
        os.makedirs(folder, exist_ok=True)
        archive = folder + ".zip"
        request = urllib.request.Request("https://ambientcg.com/get?file=%s_2K-JPG.zip" % asset,
                                         headers={"User-Agent": "z1-asset-import"})
        with urllib.request.urlopen(request, timeout=120) as reply, open(archive, "wb") as out:
            shutil.copyfileobj(reply, out)
        with zipfile.ZipFile(archive) as packed:
            for entry in packed.namelist():
                if entry.lower().endswith(".jpg") and os.path.basename(entry) == entry:
                    packed.extract(entry, folder)
        os.remove(archive)
    return folder


def surface(category, slot, asset, tile):
    target = "%s/%s" % (ART, category)
    if assets.does_asset_exist(target + "/" + slot):
        skipped.append(slot)
        return
    folder = fetch(asset)

    def one(suffix, kind):
        files = glob.glob(os.path.join(folder, "*_%s.jpg" % suffix))
        return texture(files[0], kind) if files else None

    colour, normal, rough = one("Color", "colour"), one("NormalDX", "normal"), one("Roughness", "data")
    if not colour:
        raise RuntimeError("no colour texture in " + asset)

    def build(g, material):
        position = g.node(unreal.MaterialExpressionWorldPosition, -1200)
        face = g.node(unreal.MaterialExpressionVertexNormalWS, -1200)
        size = g.node(unreal.MaterialExpressionConstant, -1200)
        size.set_editor_property("r", float(tile))
        uv = g.code(PLANAR_UV, 2, [("P", position, ""), ("N", face, ""), ("Tile", size, "")])
        g.out(g.sample(colour, unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, uv), "MP_BASE_COLOR", "RGB")
        if rough:
            g.out(g.sample(rough, unreal.MaterialSamplerType.SAMPLERTYPE_MASKS, uv), "MP_ROUGHNESS", "R")
        if normal:
            material.set_editor_property("tangent_space_normal", False)
            sample = g.sample(normal, unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL, uv)
            g.out(g.code(PLANAR_NORMAL, 3, [("N", face, ""), ("M", sample, "RGB")]), "MP_NORMAL")

    make_material(target, slot, build)


def surfaces():
    for category, table in (("Ground", GROUND), ("Buildings", BUILDINGS)):
        for slot, (asset, tile) in table.items():
            try:
                surface(category, slot, asset, tile)
            except Exception as error:
                unreal.log_warning(traceback.format_exc())
                failed.append("%s (%s): %s" % (slot, asset, error))


# downtown's walls: the same photos, coloured and dirtied building by building (Source/Z1/City)
CITY = {
    "M_city_brick": ("Bricks059", 250), "M_city_concrete": ("Concrete034", 320),
    "M_city_stucco": ("PaintedPlaster001", 300), "M_city_ribbed": ("CorrugatedSteel005", 250),
}


def city_walls():
    import z1_city  # Plugins/Z1Graphics/Content/Python

    for slot, (asset, tile) in CITY.items():
        if assets.does_asset_exist("%s/Buildings/%s" % (ART, slot)):
            skipped.append(slot)
            continue
        try:
            folder = fetch(asset)

            def one(suffix, kind):
                files = glob.glob(os.path.join(folder, "*_%s.jpg" % suffix))
                return texture(files[0], kind) if files else None

            colour, normal, rough = one("Color", "colour"), one("NormalDX", "normal"), one("Roughness", "data")

            def build(g, material):
                position = g.node(unreal.MaterialExpressionWorldPosition, -1200)
                face = g.node(unreal.MaterialExpressionVertexNormalWS, -1200)
                eye = g.node(unreal.MaterialExpressionCameraPositionWS, -1200)
                size = g.node(unreal.MaterialExpressionConstant, -1200)
                size.set_editor_property("r", float(tile))
                sets = []
                for index in (1, 2, 3):
                    n = g.node(unreal.MaterialExpressionTextureCoordinate, -1200)
                    n.set_editor_property("coordinate_index", index)
                    sets.append(n)
                uv = g.code(z1_city.PHOTO_UV, 2, [("P", position, ""), ("N", face, ""), ("Tile", size, "")])
                photo = g.sample(colour, unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, uv)
                # its smallest mip is the photo's average colour
                mean = g.sample(colour, unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, uv)
                mean.set_editor_property("mip_value_mode", unreal.TextureMipValueMode.TMVM_MIP_LEVEL)
                mean.set_editor_property("const_mip_value", 11)
                g.out(g.code(z1_city.PHOTO_COLOUR, 3, [
                    ("P", position, ""), ("N", face, ""), ("Eye", eye, ""), ("What", sets[0], ""), ("T2", sets[1], ""),
                    ("T3", sets[2], ""), ("Photo", photo, "RGB"), ("Mean", mean, "RGB")]), "MP_BASE_COLOR")
                if rough:
                    g.out(g.sample(rough, unreal.MaterialSamplerType.SAMPLERTYPE_MASKS, uv), "MP_ROUGHNESS", "R")
                if normal:
                    material.set_editor_property("tangent_space_normal", False)
                    sample = g.sample(normal, unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL, uv)
                    g.out(g.code(z1_city.PHOTO_NORMAL, 3, [("N", face, ""), ("M", sample, "RGB")]), "MP_NORMAL")

            make_material(ART + "/Buildings", slot, build)
        except Exception as error:
            unreal.log_warning(traceback.format_exc())
            failed.append("%s (%s): %s" % (slot, asset, error))


# ------------------------------------------------------------------------------------------------ meshes

def slot_mesh(path, category, slot):
    """imports one file and copies its mesh to Content/Z1/Art/<category>/<slot>"""
    target = "%s/%s/%s" % (ART, category, slot)
    if assets.does_asset_exist(target):
        skipped.append(slot)
        return None
    staging = "%s/_Import/%s" % (ART, slot)
    if not has_assets(staging):
        import_file(path, staging)
    skeletal = slot.startswith("SK_")
    meshes = found(staging, unreal.SkeletalMesh if skeletal else unreal.StaticMesh)
    if len(meshes) != 1:
        failed.append("%s: the file holds %d meshes, expected one (see %s)" % (slot, len(meshes), staging))
        return None
    assets.duplicate_asset(meshes[0].get_path_name(), target)
    assets.save_asset(target, only_if_is_dirty=False)
    done.append(slot)
    return assets.load_asset(target)


def trees():
    folder = os.path.join(SOURCE, "Trees")
    if not glob.glob(os.path.join(folder, "SM_tree_*.glb")):
        return

    def bark(g, material):
        g.out(g.sample(texture(os.path.join(folder, "bark.jpg"), "colour"),
                       unreal.MaterialSamplerType.SAMPLERTYPE_COLOR), "MP_BASE_COLOR", "RGB")
        g.out(g.sample(texture(os.path.join(folder, "bark_normal.jpg"), "normal"),
                       unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL), "MP_NORMAL", "RGB")

    def leaf(name):
        def build(g, material):
            cards = texture(os.path.join(folder, name + ".png"), "colour")
            # without this the leaves thin away to nothing in the distance
            cards.set_editor_property("do_scale_mips_for_alpha_coverage", True)
            cards.set_editor_property("alpha_coverage_thresholds", unreal.Vector4(0.0, 0.0, 0.0, 0.33))
            assets.save_loaded_asset(cards)
            material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
            material.set_editor_property("two_sided", True)
            material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
            sample = g.sample(cards, unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
            g.out(sample, "MP_BASE_COLOR", "RGB")
            g.out(sample, "MP_SUBSURFACE_COLOR", "RGB")
            g.out(sample, "MP_OPACITY_MASK", "A")
            rough = g.node(unreal.MaterialExpressionConstant)
            rough.set_editor_property("r", 0.85)
            g.out(rough, "MP_ROUGHNESS")
        return build

    shared = ART + "/_Trees"
    nanite = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    looks = {"bark": make_material(shared, "M_z1_bark", bark)}
    for name in ("needles", "leaves"):
        looks[name] = make_material(shared, "M_z1_" + name, leaf(name))
    for path in sorted(glob.glob(os.path.join(folder, "SM_tree_*.glb"))):
        mesh = slot_mesh(path, "Trees", os.path.splitext(os.path.basename(path))[0])
        if not mesh:
            continue
        slots = mesh.get_editor_property("static_materials")
        for index, entry in enumerate(slots):
            label = str(entry.get_editor_property("material_slot_name")).lower()
            for key, material in looks.items():
                if key in label:
                    mesh.set_material(index, material)
        # Nanite draws each tree with as much detail as its size on screen needs
        try:
            settings = mesh.get_editor_property("nanite_settings")
            settings.set_editor_property("enabled", True)
            try:
                settings.set_editor_property("shape_preservation", unreal.NaniteShapePreservation.PRESERVE_AREA)
            except Exception:
                settings.set_editor_property("preserve_area", True)
            nanite.set_nanite_settings(mesh, settings, apply_changes=True)
        except Exception:
            unreal.log_warning("z1 art: no Nanite on this tree\n" + traceback.format_exc())
        assets.save_asset(mesh.get_path_name(), only_if_is_dirty=False)


def drops():
    for path in sorted(glob.glob(os.path.join(DROP, "*", "*.*"))):
        slot, ext = os.path.splitext(os.path.basename(path))
        if ext.lower() in (".fbx", ".glb", ".gltf"):
            slot_mesh(path, os.path.basename(os.path.dirname(path)), slot)


def main():
    if unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).is_in_play_in_editor():
        unreal.log_error("z1 art: stop Play first, then run this again")
        return
    for step in (characters, trees, surfaces, city_walls, drops):
        try:
            step()
        except Exception:
            failed.append("%s: %s" % (step.__name__, traceback.format_exc()))
    unreal.log("z1 art: added %d, already there %d, failed %d" % (len(done), len(skipped), len(failed)))
    for line in done:
        unreal.log("z1 art: added " + line)
    for line in failed:
        unreal.log_error("z1 art: " + line)


main()

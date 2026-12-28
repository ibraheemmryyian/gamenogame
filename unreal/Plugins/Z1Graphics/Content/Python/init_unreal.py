"""Builds z1's materials in /Z1Graphics/Materials/V<VERSION> when the editor starts. Nothing to click.

They are generated, not stored in git. To rebuild them after a change here, raise VERSION: a new folder is made and
the old one is left alone. Nothing is ever deleted, and the EditorAssetLibrary is not used: it crashed the editor.
If a material ever takes the editor down, the next start skips that one (see Saved/z1_material_skip.txt).
"""
import os
import traceback

import unreal

VERSION = "3"
FOLDER = "/Z1Graphics/Materials/V" + VERSION

lib = unreal.MaterialEditingLibrary

# ---------------------------------------------------------------------------------------------------- shader code

NOISE = """
struct FZ
{
    float H2(float2 p) { float3 q = frac(float3(p.xyx) * 0.1031); q += dot(q, q.yzx + 33.33); return frac((q.x + q.y) * q.z); }
    float H3(float3 p) { float3 q = frac(p * 0.1031); q += dot(q, q.zyx + 31.32); return frac((q.x + q.y) * q.z); }
    float N2(float2 p)
    {
        float2 i = floor(p), f = frac(p);
        f = f * f * (3.0 - 2.0 * f);
        return lerp(lerp(H2(i), H2(i + float2(1, 0)), f.x), lerp(H2(i + float2(0, 1)), H2(i + float2(1, 1)), f.x), f.y);
    }
    float N3(float3 p)
    {
        float3 i = floor(p), f = frac(p);
        f = f * f * (3.0 - 2.0 * f);
        float a = lerp(lerp(H3(i), H3(i + float3(1, 0, 0)), f.x), lerp(H3(i + float3(0, 1, 0)), H3(i + float3(1, 1, 0)), f.x), f.y);
        float b = lerp(lerp(H3(i + float3(0, 0, 1)), H3(i + float3(1, 0, 1)), f.x), lerp(H3(i + float3(0, 1, 1)), H3(i + float3(1, 1, 1)), f.x), f.y);
        return lerp(a, b, f.z);
    }
    float F2(float2 p)
    {
        float v = 0.0, a = 0.5;
        for (int k = 0; k < 4; k++) { v += a * N2(p); p = p * 2.03 + 17.1; a *= 0.5; }
        return v / 0.9375;
    }
};
FZ z;
"""

# Written the same way as the wall shader below, which Unreal is known to compile: no arrays, no loops.
GROUND_SHARED = """
struct FG
{
    float H2(float2 p) { float3 q = frac(float3(p.xyx) * 0.1031); q += dot(q, q.yzx + 33.33); return frac((q.x + q.y) * q.z); }
    float N2(float2 p)
    {
        float2 i = floor(p), f = frac(p);
        f = f * f * (3.0 - 2.0 * f);
        return lerp(lerp(H2(i), H2(i + float2(1, 0)), f.x), lerp(H2(i + float2(0, 1)), H2(i + float2(1, 1)), f.x), f.y);
    }
    float F2(float2 p) { return (0.5 * N2(p) + 0.25 * N2(p * 2.03 + 17.1) + 0.125 * N2(p * 4.12 + 51.7)) / 0.875; }
    float Relief(float2 p) { return F2(p / 0.45) * 0.05 + N2(p * 17.0) * 0.008; }
};
FG g;
float2 m = P.xy * 0.01;
"""

GROUND_COLOUR = GROUND_SHARED + """
float big = g.F2(m / 9.0);
float mid = g.F2(m / 1.7);
float grain = g.N2(m * 14.0);
float3 c = lerp(Tint, dot(Tint, float3(0.3, 0.6, 0.1)).xxx, 0.18);
c = lerp(c, c * float3(1.9, 1.35, 0.8), saturate((big - 0.45) * 3.0) * Variation);
float bare = saturate((g.F2(m / 3.1 + 57.0) - 0.6) * 6.0) * saturate(Variation * 2.0 - 0.8);
c = lerp(c, float3(0.075, 0.055, 0.035), bare);
c *= 1.0 + (mid - 0.5) * 1.1 * Variation + (grain - 0.5) * 0.45;
c *= 0.88 + 0.24 * g.N2(m * 41.0);
if (Pattern > 4.5)
{
    float2 slab = abs(frac(m / 1.5) - 0.5);
    c *= 1.0 - 0.45 * step(0.488, max(slab.x, slab.y));
    c *= 0.85 + 0.3 * g.H2(floor(m / 1.5));
}
float puddle = saturate((g.F2(m / 4.3 + 31.0) - 0.56) * 9.0) * saturate(Wet * 1.5 - 0.5) * step(0.97, N.z);
c *= lerp(1.0, 0.55, Wet);
float gloss = lerp(Rough, Rough * 0.5, Wet);
return float4(max(c, 0.0), lerp(gloss, 0.04, puddle));
"""

GROUND_NORMAL = GROUND_SHARED + """
float fade = saturate(1.0 - length(P - Eye) / 5000.0) * saturate((RoughIn - 0.06) * 12.0);
float e = 0.02;
float du = (g.Relief(m + float2(e, 0)) - g.Relief(m - float2(e, 0))) / (2.0 * e);
float dv = (g.Relief(m + float2(0, e)) - g.Relief(m - float2(0, e))) / (2.0 * e);
return normalize(N - float3(du, dv, 0.0) * Bump * fade);
"""

# boards, bricks, panels and ribs, drawn on whichever way the face looks
WALL_SHARED = """
struct FW
{
    float H2(float2 p) { float3 q = frac(float3(p.xyx) * 0.1031); q += dot(q, q.yzx + 33.33); return frac((q.x + q.y) * q.z); }
    float N2(float2 p)
    {
        float2 i = floor(p), f = frac(p);
        f = f * f * (3.0 - 2.0 * f);
        return lerp(lerp(H2(i), H2(i + float2(1, 0)), f.x), lerp(H2(i + float2(0, 1)), H2(i + float2(1, 1)), f.x), f.y);
    }
    // x: height of the relief in metres, y: shade, z: 1 in a joint
    float3 Look(float2 uv, float kind)
    {
        float grit = N2(uv * 40.0);
        if (kind > 3.5 && kind < 4.5)
        {
            float rib = 0.5 + 0.5 * sin(uv.x * 31.4159);
            float grain = N2(float2(uv.x * 25.0, uv.y * 3.0));
            return float3(rib * 0.012 + grain * 0.01, 0.75 + 0.25 * rib + 0.3 * (grain - 0.5), 0.0);
        }
        if (kind > 0.5 && kind < 1.5)
        {
            float row = floor(uv.y / 0.18);
            float along = uv.x / 2.4 + H2(float2(row, 3.0));
            float shade = 0.8 + 0.4 * H2(float2(row, floor(along))) + 0.3 * (N2(float2(uv.x * 3.0, uv.y * 70.0)) - 0.5);
            float joint = max(step(frac(uv.y / 0.18), 0.07), step(frac(along), 0.006));
            return float3((1.0 - joint) * 0.012 + grit * 0.002, shade, joint);
        }
        if (kind > 1.5 && kind < 2.5)
        {
            float row = floor(uv.y / 0.075);
            float2 b = float2(uv.x / 0.22 + 0.5 * fmod(abs(row), 2.0), uv.y / 0.075);
            float joint = max(step(frac(b.x), 0.05), step(frac(b.y), 0.13));
            float shade = 0.75 + 0.5 * H2(floor(b)) + 0.3 * (grit - 0.5);
            return float3((1.0 - joint) * 0.008 + grit * 0.002, shade, joint);
        }
        if (kind > 2.5 && kind < 3.5)
        {
            float2 b = uv / float2(1.2, 1.6);
            float joint = max(step(frac(b.x), 0.008), step(frac(b.y), 0.006));
            return float3((1.0 - joint) * 0.006 + grit * 0.0015, 0.92 + 0.16 * H2(floor(b)) + 0.2 * (grit - 0.5), joint);
        }
        float soft = N2(uv * 6.0);
        return float3(soft * 0.012 + grit * 0.003, 0.85 + 0.3 * soft + 0.2 * (grit - 0.5), 0.0);
    }
};
FW w;
float3 an = abs(N);
float2 uv = an.z > 0.7 ? P.xy : (an.x > an.y ? P.yz : P.xz);
uv *= 0.01;
"""

WALL_COLOUR = WALL_SHARED + """
float3 look = w.Look(uv, Pattern);
float3 c = Tint * look.y;
if (look.z > 0.5)
{
    float l = dot(Tint, float3(0.3, 0.6, 0.1));
    c = (Pattern > 1.5 && Pattern < 2.5) ? float3(1.15, 1.1, 1.0) * (l * 1.5 + 0.05) : Tint * 0.35;
}
// weather stains running down
float streak = w.N2(float2(uv.x * 1.7, uv.y * 0.22)) * 0.65 + w.N2(uv * 0.45) * 0.35;
c *= 1.0 - Variation * smoothstep(0.45, 0.85, streak);
c *= lerp(1.0, 0.65, Wet);
return float4(max(c, 0.0), lerp(Rough, Rough * 0.45, Wet));
"""

WALL_NORMAL = WALL_SHARED + """
float3 t = an.z > 0.7 ? float3(1, 0, 0) : (an.x > an.y ? float3(0, 1, 0) : float3(1, 0, 0));
float3 b = an.z > 0.7 ? float3(0, 1, 0) : float3(0, 0, 1);
float fade = saturate(1.0 - length(P - Eye) / 3500.0);
float e = 0.006;
float du = (w.Look(uv + float2(e, 0), Pattern).x - w.Look(uv - float2(e, 0), Pattern).x) / (2.0 * e);
float dv = (w.Look(uv + float2(0, e), Pattern).x - w.Look(uv - float2(0, e), Pattern).x) / (2.0 * e);
return normalize(N - (t * du + b * dv) * Bump * 0.6 * fade);
"""

CANOPY_COLOUR = NOISE + """
float clump = z.N3(P / 55.0);
float detail = z.N3(P / 13.0);
return Tint * (0.45 + 0.9 * clump + 0.5 * (detail - 0.5));
"""

CANOPY_MASK = NOISE + """
float n = z.N3(P / 24.0) * 0.6 + z.N3(P / 9.0) * 0.4;
// fuller in the distance, where small holes would only sparkle
float cut = lerp(0.47, 0.22, saturate((length(P - Eye) - 2500.0) / 9000.0));
return n > cut ? 1.0 : 0.0;
"""

CANOPY_WIND = """
float up = saturate(L.z / 100.0 + 0.5);
float phase = dot(P.xy, float2(0.0031, 0.0023));
float push = (2.0 + 22.0 * Wind) * up;
return float3(sin(T * 1.3 + phase) * push, cos(T * 1.05 + phase * 1.7) * push * 0.7, 0.0);
"""

GRASS_COLOUR = NOISE + """
float patchy = z.F2(P.xy * 0.01 / 6.0);
float3 dry = Tint * float3(1.9, 1.45, 0.8);
float3 c = lerp(Tint, dry, saturate((patchy - 0.45) * 3.0));
return c * lerp(0.45, 1.55, UV.y) * VC.r * lerp(1.0, 0.7, Wet);
"""

GRASS_WIND = """
float phase = dot(P.xy, float2(0.012, 0.009));
float gust = sin(T * 0.7 + dot(P.xy, float2(0.0011, 0.0007))) * 0.5 + 0.5;
float push = UV.y * UV.y * (1.5 + 13.0 * Wind * (0.4 + gust));
return float3(sin(T * 2.3 + phase) * push, cos(T * 1.9 + phase) * push * 0.6, 0.0);
"""

WATER_NORMAL = """
float2 m = P.xy * 0.01;
float2 g = float2(0, 0);
float2 dirs[4] = { float2(1.0, 0.2), float2(-0.5, 0.87), float2(0.3, -0.95), float2(-0.9, -0.43) };
float len[4] = { 7.0, 3.7, 1.9, 0.9 };
for (int k = 0; k < 4; k++)
{
    float f = 6.28318 / len[k];
    g += dirs[k] * cos(dot(dirs[k], m) * f + T * (1.0 + 0.45 * k)) * (0.02 + 0.03 * Wind);
}
return normalize(float3(-g, 1.0));
"""

LEAF_COLOUR = NOISE + """
float patchy = z.F2(P.xy * 0.01 / 9.0);
float3 c = lerp(Tint, Tint * float3(1.45, 1.2, 0.75), saturate((patchy - 0.5) * 2.5));
c *= 0.85 + 0.3 * z.N3(P / 45.0);
return c * (0.55 + UV.y) * VC.r * lerp(1.0, 0.75, Wet);
"""

# The photo material: one master for every ground and wall texture set. UVs are laid on whichever way a face looks.
PHOTO_UV = """
float3 an = abs(N);
float2 uv = an.z > 0.7 ? P.xy : (an.x > an.y ? float2(P.y, -P.z) : float2(P.x, -P.z));
return uv / max(Tile, 1.0);
"""
PHOTO_UV_FAR = """
return UV * 0.317 + float2(0.37, 0.61);
"""
# big soft patches borrow the texture at another size, so the repeat does not show; rain darkens and glosses
PHOTO_SHARED = """
struct FP
{
    float H2(float2 p) { float3 q = frac(float3(p.xyx) * 0.1031); q += dot(q, q.yzx + 33.33); return frac((q.x + q.y) * q.z); }
    float N2(float2 p)
    {
        float2 i = floor(p), f = frac(p);
        f = f * f * (3.0 - 2.0 * f);
        return lerp(lerp(H2(i), H2(i + float2(1, 0)), f.x), lerp(H2(i + float2(0, 1)), H2(i + float2(1, 1)), f.x), f.y);
    }
};
FP o;
float2 m = (P.xy + P.zz * 0.7) * 0.01;
float blot = o.N2(m / 3.1);
float wide = o.N2(m / 11.0 + 19.0);
float puddle = saturate((o.N2(m / 4.3 + 31.0) - 0.55) * 8.0) * saturate(Wet * 1.5 - 0.5) * step(0.97, N.z) * Puddles;
"""
PHOTO_COLOUR = PHOTO_SHARED + """
float3 c = lerp(Near, Far, 0.6 * saturate((blot - 0.45) * 3.0)) * Tint;
c *= 0.82 + 0.36 * wide;
c *= lerp(1.0, AO, 0.35 * AOStrength);
return c * lerp(1.0, 0.6, Wet);
"""
PHOTO_ROUGH = PHOTO_SHARED + """
return lerp(lerp(Rough, Rough * 0.4, Wet), 0.04, puddle);
"""
PHOTO_NORMAL = PHOTO_SHARED + """
float3 an = abs(N);
float3 t = an.z > 0.7 ? float3(1, 0, 0) : (an.x > an.y ? float3(0, 1, 0) : float3(1, 0, 0));
float3 b = an.z > 0.7 ? float3(0, 1, 0) : float3(0, 0, -1);
float fade = saturate(1.2 - length(P - Eye) / 6000.0) * (1.0 - puddle);
return normalize(N + (t * M.x + b * M.y) * fade);
"""

# the texture sets import_art.py brings in; any one of them can stand in as the master's default
PHOTO_SETS = ["Bricks059", "Plaster001", "Concrete034", "Planks023C", "Ground037", "Ground048", "Asphalt025C",
              "PavingStones092", "Rocks012", "PaintedPlaster001", "Concrete049", "CorrugatedSteel005",
              "WoodFloor040", "Wood023"]


def photo_set():
    """the textures of one imported set, or None before import_art.py has run"""
    folder = full_path(unreal.Paths.project_content_dir()) + "/Z1/Art/_Textures"
    for name in PHOTO_SETS:
        names = ["T_%s_2K_JPG_%s" % (name, m) for m in ("Color", "NormalDX", "Roughness")]
        if all(os.path.isfile(folder + "/" + n + ".uasset") for n in names):
            return [unreal.load_asset("/Game/Z1/Art/_Textures/" + n) for n in names]
    return None


# ------------------------------------------------------------------------------------------------------- building


class Builder:
    def __init__(self, material, weather):
        self.material = material
        self.weather = weather
        self.row = 0
        self.cache = {}

    def node(self, kind, x=-600):
        self.row += 120
        return lib.create_material_expression(self.material, kind, x, self.row)

    def one(self, key, kind):
        if key not in self.cache:
            self.cache[key] = self.node(kind, -900)
        return self.cache[key]

    def position(self):
        return self.one("P", unreal.MaterialExpressionWorldPosition)

    def normal(self):
        return self.one("N", unreal.MaterialExpressionVertexNormalWS)

    def eye(self):
        return self.one("Eye", unreal.MaterialExpressionCameraPositionWS)

    def time(self):
        return self.one("T", unreal.MaterialExpressionTime)

    def uv(self):
        return self.one("UV", unreal.MaterialExpressionTextureCoordinate)

    def vertex_colour(self):
        return self.one("VC", unreal.MaterialExpressionVertexColor)

    def local(self):
        return self.one("L", unreal.MaterialExpressionPreSkinnedPosition)

    def scalar(self, name, default):
        if name not in self.cache:
            n = self.node(unreal.MaterialExpressionScalarParameter, -900)
            n.set_editor_property("parameter_name", name)
            n.set_editor_property("default_value", default)
            self.cache[name] = n
        return self.cache[name]

    def colour(self, name, r, g, b):
        if name not in self.cache:
            n = self.node(unreal.MaterialExpressionVectorParameter, -900)
            n.set_editor_property("parameter_name", name)
            n.set_editor_property("default_value", unreal.LinearColor(r, g, b, 1.0))
            self.cache[name] = n
        return self.cache[name]

    def sky(self, name):
        key = "sky " + name
        if key not in self.cache:
            n = self.node(unreal.MaterialExpressionCollectionParameter, -900)
            n.set_editor_property("collection", self.weather)
            n.set_editor_property("parameter_name", name)
            self.cache[key] = n
        return self.cache[key]

    def join(self, source, target, pin, output=""):
        if not lib.connect_material_expressions(source, output, target, pin):
            raise RuntimeError("could not connect " + pin)

    def code(self, text, width, inputs):
        """A custom HLSL node. inputs: list of (name, expression)."""
        n = self.node(unreal.MaterialExpressionCustom, -300)
        pins = []
        for name, *_ in inputs:
            pin = unreal.CustomInput()
            pin.set_editor_property("input_name", name)
            pins.append(pin)
        n.set_editor_property("code", text)
        n.set_editor_property("output_type", getattr(unreal.CustomMaterialOutputType, "CMOT_FLOAT%d" % width))
        n.set_editor_property("inputs", pins)
        for name, source, *output in inputs:
            self.join(source, n, name, *output)
        return n

    def channels(self, source, rgb):
        n = self.node(unreal.MaterialExpressionComponentMask, -100)
        for channel, on in (("r", rgb), ("g", rgb), ("b", rgb), ("a", not rgb)):
            n.set_editor_property(channel, on)
        self.join(source, n, "")
        return n

    def constant(self, value):
        n = self.node(unreal.MaterialExpressionConstant, -300)
        n.set_editor_property("r", value)
        return n

    def constant3(self, r, g, b):
        n = self.node(unreal.MaterialExpressionConstant3Vector, -300)
        n.set_editor_property("constant", unreal.LinearColor(r, g, b, 1.0))
        return n

    def out(self, source, prop):
        if not lib.connect_material_property(source, "", getattr(unreal.MaterialProperty, prop)):
            raise RuntimeError("could not connect " + prop)


def photo(textures):
    colour_map, normal_map, rough_map = textures

    def build(b, material):
        material.set_editor_property("tangent_space_normal", False)

        def sample(name, texture, sampler, uv):
            n = b.node(unreal.MaterialExpressionTextureSampleParameter2D, -500)
            n.set_editor_property("parameter_name", name)
            n.set_editor_property("texture", texture)
            n.set_editor_property("sampler_type", sampler)
            b.join(uv, n, "UVs")
            return n

        tile = b.scalar("Tile", 300.0)
        uv = b.code(PHOTO_UV, 2, [("P", b.position()), ("N", b.normal()), ("Tile", tile)])
        far_uv = b.code(PHOTO_UV_FAR, 2, [("UV", uv)])
        near = sample("ColourMap", colour_map, unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, uv)
        far = sample("ColourMap", colour_map, unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, far_uv)
        normal = sample("NormalMap", normal_map, unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL, uv)
        rough = sample("RoughMap", rough_map, unreal.MaterialSamplerType.SAMPLERTYPE_MASKS, uv)
        # the roughness picture stands in until a set has an occlusion picture; its strength is zero till then
        occlusion = sample("AOMap", rough_map, unreal.MaterialSamplerType.SAMPLERTYPE_MASKS, uv)
        strength = b.scalar("AOStrength", 0.0)
        wet = b.sky("Wetness")
        puddles = b.scalar("Puddles", 0.0)
        shared = [("P", b.position()), ("N", b.normal()), ("Wet", wet), ("Puddles", puddles)]
        b.out(b.code(PHOTO_COLOUR, 3, shared + [
            ("Near", near, "RGB"), ("Far", far, "RGB"), ("Tint", b.colour("Tint", 1.0, 1.0, 1.0)),
            ("AO", occlusion, "R"), ("AOStrength", strength)]), "MP_BASE_COLOR")
        b.out(b.code(PHOTO_ROUGH, 1, shared + [("Rough", rough, "R")]), "MP_ROUGHNESS")
        b.out(b.code(PHOTO_NORMAL, 3, shared + [("Eye", b.eye()), ("M", normal, "RGB")]), "MP_NORMAL")
        b.out(b.code("return lerp(1.0, AO, Strength);", 1, [("AO", occlusion, "R"), ("Strength", strength)]),
              "MP_AMBIENT_OCCLUSION")
        b.out(b.scalar("Metal", 0.0), "MP_METALLIC")

    return build


def ground(b, material):
    material.set_editor_property("tangent_space_normal", False)
    look = b.code(GROUND_COLOUR, 4, [
        ("P", b.position()), ("N", b.normal()), ("Tint", b.colour("Tint", 0.06, 0.1, 0.03)),
        ("Rough", b.scalar("Roughness", 0.9)), ("Pattern", b.scalar("Pattern", 0.0)),
        ("Variation", b.scalar("Variation", 0.5)), ("Wet", b.sky("Wetness"))])
    rough = b.channels(look, False)
    b.out(b.channels(look, True), "MP_BASE_COLOR")
    b.out(rough, "MP_ROUGHNESS")
    b.out(b.scalar("Metal", 0.0), "MP_METALLIC")
    b.out(b.code(GROUND_NORMAL, 3, [
        ("P", b.position()), ("N", b.normal()), ("Eye", b.eye()), ("RoughIn", rough), ("Bump", b.scalar("Bump", 1.0))]),
        "MP_NORMAL")


def surface(b, material):
    material.set_editor_property("tangent_space_normal", False)
    look = b.code(WALL_COLOUR, 4, [
        ("P", b.position()), ("N", b.normal()), ("Tint", b.colour("Tint", 0.3, 0.27, 0.2)),
        ("Rough", b.scalar("Roughness", 0.85)), ("Pattern", b.scalar("Pattern", 0.0)),
        ("Variation", b.scalar("Variation", 0.35)), ("Wet", b.sky("Wetness"))])
    b.out(b.channels(look, True), "MP_BASE_COLOR")
    b.out(b.channels(look, False), "MP_ROUGHNESS")
    b.out(b.scalar("Metal", 0.0), "MP_METALLIC")
    b.out(b.code(WALL_NORMAL, 3, [
        ("P", b.position()), ("N", b.normal()), ("Eye", b.eye()),
        ("Pattern", b.scalar("Pattern", 0.0)), ("Bump", b.scalar("Bump", 1.0))]), "MP_NORMAL")


def canopy(b, material):
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
    material.set_editor_property("two_sided", True)
    colour = b.code(CANOPY_COLOUR, 3, [("P", b.position()), ("Tint", b.colour("Tint", 0.015, 0.055, 0.025))])
    b.out(colour, "MP_BASE_COLOR")
    b.out(colour, "MP_SUBSURFACE_COLOR")
    b.out(b.scalar("Roughness", 0.8), "MP_ROUGHNESS")
    b.out(b.code(CANOPY_MASK, 1, [("P", b.position()), ("Eye", b.eye())]), "MP_OPACITY_MASK")
    b.out(b.code(CANOPY_WIND, 3, [
        ("P", b.position()), ("L", b.local()), ("T", b.time()), ("Wind", b.sky("Wind"))]), "MP_WORLD_POSITION_OFFSET")


def grass(b, material):
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
    material.set_editor_property("two_sided", True)
    colour = b.code(GRASS_COLOUR, 3, [
        ("P", b.position()), ("UV", b.uv()), ("VC", b.vertex_colour()),
        ("Tint", b.colour("Tint", 0.07, 0.13, 0.028)), ("Wet", b.sky("Wetness"))])
    b.out(colour, "MP_BASE_COLOR")
    b.out(colour, "MP_SUBSURFACE_COLOR")
    b.out(b.constant(0.75), "MP_ROUGHNESS")
    b.out(b.code(GRASS_WIND, 3, [
        ("P", b.position()), ("UV", b.uv()), ("T", b.time()), ("Wind", b.sky("Wind"))]), "MP_WORLD_POSITION_OFFSET")


def leaves(b, material):
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
    material.set_editor_property("two_sided", True)
    colour = b.code(LEAF_COLOUR, 3, [
        ("P", b.position()), ("UV", b.uv()), ("VC", b.vertex_colour()),
        ("Tint", b.colour("Tint", 0.05, 0.11, 0.03)), ("Wet", b.sky("Wetness"))])
    b.out(colour, "MP_BASE_COLOR")
    b.out(colour, "MP_SUBSURFACE_COLOR")
    b.out(b.constant(0.8), "MP_ROUGHNESS")
    b.out(b.code(GRASS_WIND, 3, [
        ("P", b.position()), ("UV", b.uv()), ("T", b.time()), ("Wind", b.sky("Wind"))]), "MP_WORLD_POSITION_OFFSET")


def glass(b, material):
    b.out(b.colour("Tint", 0.02, 0.035, 0.045), "MP_BASE_COLOR")
    b.out(b.scalar("Roughness", 0.06), "MP_ROUGHNESS")
    b.out(b.constant(1.0), "MP_SPECULAR")


def water(b, material):
    material.set_editor_property("tangent_space_normal", False)
    b.out(b.colour("Tint", 0.008, 0.03, 0.04), "MP_BASE_COLOR")
    b.out(b.scalar("Roughness", 0.04), "MP_ROUGHNESS")
    b.out(b.code(WATER_NORMAL, 3, [("P", b.position()), ("T", b.time()), ("Wind", b.sky("Wind"))]), "MP_NORMAL")


def rain(b, material):
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    material.set_editor_property("two_sided", True)
    b.out(b.code("return float3(0.5, 0.57, 0.66) * lerp(0.9, 0.12, Night);", 3, [("Night", b.sky("Night"))]),
          "MP_EMISSIVE_COLOR")
    b.out(b.constant(0.22), "MP_OPACITY")


# the ground material comes last: the game takes it to mean the set is there
MATERIALS = [
    ("M_Z1_Surface", surface, True),
    ("M_Z1_Canopy", canopy, True),
    ("M_Z1_Grass", grass, True),
    ("M_Z1_Leaves", leaves, True),
    ("M_Z1_Glass", glass, True),
    ("M_Z1_Water", water, False),
    ("M_Z1_Rain", rain, True),
    ("M_Z1_Ground", ground, True),
]

# downtown's own (z1_city.py). They go before the ground, for the same reason
try:
    import z1_city
    MATERIALS[-1:-1] = z1_city.recipes(unreal, lib)
except Exception:
    unreal.log_error("z1 graphics: no city materials\n" + traceback.format_exc())

WEATHER = [("Wetness", 0.0), ("Wind", 0.25), ("CloudCover", 0.2), ("Night", 0.0)]


def full_path(path):
    return str(unreal.Paths.convert_relative_path_to_full(path))


def on_disk(name):
    folder = full_path(unreal.Paths.project_plugins_dir()) + "/Z1Graphics/Content/Materials/V" + VERSION
    return os.path.isfile(folder + "/" + name + ".uasset")


def note_read(name):
    try:
        with open(full_path(unreal.Paths.project_saved_dir()) + "/" + name) as f:
            return f.read()
    except OSError:
        return ""


def note_write(name, text):
    folder = full_path(unreal.Paths.project_saved_dir())
    os.makedirs(folder, exist_ok=True)
    with open(folder + "/" + name, "w") as f:
        f.write(text)


def save(asset):
    unreal.EditorLoadingAndSavingUtils.save_packages([asset.get_outermost()], False)


def crashed_before():
    """What was being made when the editor last died, and everything that did so earlier."""
    skip = set(note_read("z1_material_skip.txt").split())
    running = note_read("z1_material_running.txt").strip()
    if running:
        skip.add(running)
        note_write("z1_material_skip.txt", "\n".join(sorted(skip)))
        note_write("z1_material_running.txt", "")
    return skip


def make_weather(tools):
    if on_disk("MPC_Z1_Weather"):
        return unreal.load_asset(FOLDER + "/MPC_Z1_Weather")
    collection = tools.create_asset("MPC_Z1_Weather", FOLDER, unreal.MaterialParameterCollection,
                                    unreal.MaterialParameterCollectionFactoryNew())
    values = []
    for name, default in WEATHER:
        value = unreal.CollectionScalarParameter()
        value.set_editor_property("parameter_name", name)
        value.set_editor_property("default_value", default)
        values.append(value)
    collection.set_editor_property("scalar_parameters", values)
    save(collection)
    return collection


def build():
    skip = crashed_before()
    if skip:
        unreal.log_error("z1 graphics: skipping %s, which crashed the editor before" % ", ".join(sorted(skip)))
    wanted = list(MATERIALS)
    if not on_disk("M_Z1_Photo"):
        textures = photo_set()
        if textures:
            wanted.insert(0, ("M_Z1_Photo", photo(textures), True))
        else:
            unreal.log("z1 graphics: no photo textures yet. Run Tools/import_art.py, then restart the editor.")
    missing = [m for m in wanted if not on_disk(m[0]) and m[0] not in skip]
    if not missing or "MPC_Z1_Weather" in skip:
        return
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    note_write("z1_material_running.txt", "MPC_Z1_Weather")
    try:
        weather = make_weather(tools)
    except Exception:
        # an ordinary error, not a crash: don't skip it for good at the next start
        note_write("z1_material_running.txt", "")
        raise
    made = 0
    for name, recipe, instanced in missing:
        note_write("z1_material_running.txt", name)
        try:
            material = tools.create_asset(name, FOLDER, unreal.Material, unreal.MaterialFactoryNew())
            recipe(Builder(material, weather), material)
            if instanced:
                lib.set_material_usage(material, unreal.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES)
            lib.recompile_material(material)
            save(material)  # only a finished material reaches the disk, so the game never loads half of one
            made += 1
        except Exception:
            unreal.log_error("z1 graphics: could not make %s\n%s" % (name, traceback.format_exc()))
    note_write("z1_material_running.txt", "")
    unreal.log("z1 graphics: %d of %d materials made" % (made, len(missing)))


_waiting = None
_settled = 0.0


def _when_ready(delta):
    global _settled
    if unreal.AssetRegistryHelpers.get_asset_registry().is_loading_assets():
        return
    # give the editor a few seconds to finish opening before making anything
    _settled += delta
    if _settled < 5.0:
        return
    unreal.unregister_slate_post_tick_callback(_waiting)
    try:
        build()
    except Exception:
        unreal.log_error("z1 graphics: %s" % traceback.format_exc())


# -game runs this script too, but has no editor: making assets there can crash. It uses the saved materials.
if "-game" not in unreal.SystemLibrary.get_command_line().lower().split():
    _waiting = unreal.register_slate_post_tick_callback(_when_ready)

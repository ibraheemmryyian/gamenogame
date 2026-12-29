"""Builds z1's materials in /Z1Graphics/Materials/V<VERSION> when the editor starts. Nothing to click.

They are generated, not stored in git. To rebuild them after a change here, raise VERSION: a new folder is made and
the old one is left alone. Nothing is ever deleted, and the EditorAssetLibrary is not used: it crashed the editor.
If a material ever takes the editor down, the next start skips that one (see Saved/z1_material_skip.txt).
"""
import os
import traceback

import unreal

import z1_look

VERSION = "5"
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
    // rings where drops land: one drop to each 40 cm square, each in its own time
    float2 Ring(float2 m, float s)
    {
        float2 i = floor(m / 0.4);
        float2 d = frac(m / 0.4) - 0.5 - (float2(H2(i + 7.1), H2(i + 3.7)) - 0.5) * 0.4;
        float r = length(d);
        float age = frac(s * 1.3 + H2(i));
        float off = r - age * 0.4;
        return d / max(r, 0.001) * sin(off * 70.0) * saturate(1.0 - abs(off) * 16.0) * (1.0 - age);
    }
};
FG g;
float2 m = P.xy * 0.01;
"""

GROUND_COLOUR = GROUND_SHARED + """
// the ground just above the water is soaked, so the shore does not meet it in one hard line
Wet = max(Wet, saturate(1.0 - P.z / 40.0));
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
c *= lerp(1.0, Z1_WET_DARKEN, Wet);
float gloss = lerp(Rough, Rough * Z1_WET_GLOSS, Wet);
return float4(max(c, 0.0), lerp(gloss, 0.04, puddle));
"""

GROUND_NORMAL = GROUND_SHARED + """
float fade = saturate(1.0 - length(P - Eye) / 5000.0) * saturate((RoughIn - 0.06) * 12.0);
float e = 0.02;
float du = (g.Relief(m + float2(e, 0)) - g.Relief(m - float2(e, 0))) / (2.0 * e);
float dv = (g.Relief(m + float2(0, e)) - g.Relief(m - float2(0, e))) / (2.0 * e);
float puddle = saturate((g.F2(m / 4.3 + 31.0) - 0.56) * 9.0) * saturate(Wet * 1.5 - 0.5) * step(0.97, N.z);
float rain = saturate((Wet - 0.7) * 6.0) * puddle * saturate(1.0 - length(P - Eye) / 2500.0);
float2 ring = g.Ring(m, T) * rain * 0.35;
return normalize(N - float3(du, dv, 0.0) * Bump * fade - float3(ring, 0.0));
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
c *= lerp(1.0, Z1_WET_DARKEN, Wet);
return float4(clamp(c, 0.0, Z1_ALBEDO_MAX), lerp(Rough, Rough * Z1_WET_GLOSS, Wet));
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
return c * lerp(0.45, 1.55, UV.y) * VC.r * lerp(1.0, Z1_WET_DARKEN, Wet);
"""

GRASS_WIND = """
float phase = dot(P.xy, float2(0.012, 0.009));
float gust = sin(T * 0.7 + dot(P.xy, float2(0.0011, 0.0007))) * 0.5 + 0.5;
float push = UV.y * UV.y * (1.5 + 13.0 * Wind * (0.4 + gust));
// towards the edge of where grass is grown, the blades sink into the ground, so none appears or vanishes at full height
float gone = saturate((length(P.xy - Eye.xy) - FadeStart) / max(FadeSpan, 1.0));
return float3(sin(T * 2.3 + phase) * push, cos(T * 1.9 + phase) * push * 0.6, -gone * UV.y * 70.0);
"""

# Swells big enough to move the surface (the grid near the viewer) and small ripples that only bend the light.
WATER_SHARED = """
struct FA
{
    // x: height in metres, yz: slope
    float3 W(float2 p, float2 d, float len, float amp, float t)
    {
        float k = 6.28318 / len;
        float ph = dot(d, p) * k + t * sqrt(9.81 * k) * 0.7;
        return float3(amp * sin(ph), d * (amp * k * cos(ph)));
    }
};
FA a;
float2 m = P.xy * 0.01;
float A = lerp(0.04, 0.13, Wind);
float3 swell = a.W(m, float2(0.98, 0.20), 9.0, A * 0.5, T) + a.W(m, float2(-0.50, 0.87), 6.1, A * 0.3, T)
    + a.W(m, float2(0.30, -0.95), 4.3, A * 0.2, T);
"""

WATER_OFFSET = WATER_SHARED + """
return float3(0.0, 0.0, swell.x * 100.0 * Waves * Fade);
"""

WATER_NORMAL = WATER_SHARED + """
float3 ripple = a.W(m, float2(-0.90, -0.43), 1.9, 0.008 + 0.012 * Wind, T * 1.3) + a.W(m, float2(0.60, 0.80), 0.9, 0.004 + 0.006 * Wind, T * 1.6)
    + a.W(m, float2(-0.20, -0.98), 0.47, 0.002 + 0.003 * Wind, T * 1.9);
float calm = saturate(1.0 - length(P - Eye) / 9000.0);
float2 slope = swell.yz + ripple.yz * calm;
return normalize(float3(-slope, 1.0));
"""

WATER_COLOUR = WATER_SHARED + """
float3 v = normalize(Eye - P);
float facing = saturate(v.z);
float3 c = lerp(Tint * 2.6, Tint * 0.7, facing);
// crests are thinner and let light through; in a hard wind they break white
float crest = saturate(swell.x / A);
c += float3(0.0, 0.015, 0.014) * crest * Waves;
float foam = saturate((crest - 0.7) * 5.0) * saturate(Wind * 2.0 - 1.0) * Waves * Fade;
c = lerp(c, float3(0.45, 0.48, 0.5), foam);
// D is 0.5 where the ground is level with the water, and goes up by 1 for every 8 m of depth
float depth = (D - 0.5) * 8.0;
c = lerp(c, float3(0.05, 0.065, 0.04), saturate(1.0 - depth / 1.5) * 0.75);
float lap = 0.05 * sin(T * 1.4 + (P.x + P.y) * 0.013) + 0.04 * sin(T * 0.9 + P.y * 0.031);
float surf = saturate(1.0 - abs(depth - 0.1 - lap) / 0.12) * (0.55 + 0.45 * sin(P.x * 0.07 + P.y * 0.05 + T));
return lerp(c, float3(0.5, 0.53, 0.53), surf * 0.7);
"""
# where a point of the world falls on the game's picture of the water's depth
SHORE_AT = """
return P.xy * Scale + Shift;
"""

CLOUD_SHADOW = NOISE + """
float2 m = P.xy * 0.01 + float2(1.0, 0.5) * T * (1.5 + 9.0 * Wind);
float cover = saturate((z.F2(m / 140.0) - 0.45) * 4.0);
float s = 1.0 - Strength * cover;
return float3(s, s, s);
"""

LEAF_COLOUR = NOISE + """
float patchy = z.F2(P.xy * 0.01 / 9.0);
float3 c = lerp(Tint, Tint * float3(1.45, 1.2, 0.75), saturate((patchy - 0.5) * 2.5));
c *= 0.85 + 0.3 * z.N3(P / 45.0);
return c * (0.55 + UV.y) * VC.r * lerp(1.0, Z1_WET_DARKEN, Wet);
"""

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

    def picture(self, name, path, at):
        """a texture the game can swap, looked up where `at` says"""
        n = self.node(unreal.MaterialExpressionTextureSampleParameter2D, -500)
        n.set_editor_property("parameter_name", name)
        # with no texture at all the material would not compile
        n.set_editor_property("texture", unreal.load_asset(path) or unreal.load_asset("/Engine/EngineResources/DefaultTexture"))
        self.join(at, n, "UVs")
        return n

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
        text = z1_look.share(text)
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
        ("P", b.position()), ("N", b.normal()), ("Eye", b.eye()), ("RoughIn", rough), ("Bump", b.scalar("Bump", 1.0)),
        ("Wet", b.sky("Wetness")), ("T", b.time())]),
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
        ("P", b.position()), ("UV", b.uv()), ("T", b.time()), ("Wind", b.sky("Wind")), ("Eye", b.eye()),
        ("FadeStart", b.scalar("FadeStart", 1.0e9)), ("FadeSpan", b.scalar("FadeSpan", 1.0))]), "MP_WORLD_POSITION_OFFSET")


def leaves(b, material):
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
    material.set_editor_property("two_sided", True)
    colour = b.code(LEAF_COLOUR, 3, [
        ("P", b.position()), ("UV", b.uv()), ("VC", b.vertex_colour()),
        ("Tint", b.colour("Tint", 0.05, 0.11, 0.03)), ("Wet", b.sky("Wetness"))])
    b.out(colour, "MP_BASE_COLOR")
    b.out(colour, "MP_SUBSURFACE_COLOR")
    b.out(b.constant(0.8), "MP_ROUGHNESS")
    # the same wind as the grass; bushes and crowns do not sink away
    b.out(b.code(GRASS_WIND, 3, [
        ("P", b.position()), ("UV", b.uv()), ("T", b.time()), ("Wind", b.sky("Wind")), ("Eye", b.eye()),
        ("FadeStart", b.constant(1.0e9)), ("FadeSpan", b.constant(1.0))]), "MP_WORLD_POSITION_OFFSET")


def glass(b, material):
    b.out(b.colour("Tint", 0.02, 0.035, 0.045), "MP_BASE_COLOR")
    b.out(b.scalar("Roughness", 0.06), "MP_ROUGHNESS")
    b.out(b.constant(1.0), "MP_SPECULAR")


def water(b, material):
    material.set_editor_property("tangent_space_normal", False)
    fade = b.one("Fade", unreal.MaterialExpressionVertexColor)
    waves = b.scalar("Waves", 0.0)  # 1 on the grid around the viewer, 0 on the flat far plane
    shared = [("P", b.position()), ("T", b.time()), ("Wind", b.sky("Wind"))]
    at = b.code(SHORE_AT, 2, [("P", b.position()), ("Scale", b.scalar("ShoreScale", 0.0)),
                              ("Shift", b.scalar("ShoreShift", 0.0))])
    # white until the game hands over its own picture: deep water everywhere
    shore = b.picture("Shore", "/Engine/EngineResources/WhiteSquareTexture", at)
    b.out(b.code(WATER_COLOUR, 3, shared + [("Eye", b.eye()), ("Tint", b.colour("Tint", 0.008, 0.03, 0.04)),
                                           ("Waves", waves), ("Fade", fade, "R"), ("D", shore, "R")]), "MP_BASE_COLOR")
    b.out(b.scalar("Roughness", 0.06), "MP_ROUGHNESS")
    b.out(b.constant(0.25), "MP_SPECULAR")  # water reflects about 2% head on
    b.out(b.code(WATER_NORMAL, 3, shared + [("Eye", b.eye())]), "MP_NORMAL")
    b.out(b.code(WATER_OFFSET, 3, shared + [("Waves", waves), ("Fade", fade, "R")]), "MP_WORLD_POSITION_OFFSET")


def cloud_shadow(b, material):
    # a light function on the sun: where it is darker than 1, less sunlight arrives
    material.set_editor_property("material_domain", unreal.MaterialDomain.MD_LIGHT_FUNCTION)
    b.out(b.code(CLOUD_SHADOW, 3, [("P", b.position()), ("T", b.time()), ("Wind", b.sky("Wind")),
                                  ("Strength", b.scalar("Strength", 0.0))]), "MP_EMISSIVE_COLOR")


def rain(b, material):
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    material.set_editor_property("two_sided", True)
    b.out(b.code("return float3(0.5, 0.57, 0.66) * lerp(0.9, 0.12, Night);", 3, [("Night", b.sky("Night"))]),
          "MP_EMISSIVE_COLOR")
    b.out(b.constant(0.22), "MP_OPACITY")


def star(b, material):
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE)
    try:
        # kilometres off, the ground fog would swallow them
        material.set_editor_property("use_translucency_vertex_fog", False)
    except Exception:
        unreal.log_warning("z1 graphics: stars keep the fog")
    # out after dark, and gone as the sky clouds over
    b.out(b.code("return float3(0.75, 0.82, 1.0) * 1.3 * saturate((Night - 0.6) * 2.5) * saturate(1.0 - Cloud * 1.6);", 3,
                 [("Night", b.sky("Night")), ("Cloud", b.sky("CloudCover"))]), "MP_EMISSIVE_COLOR")


# the ground material comes last: the game takes it to mean the set is there
MATERIALS = [
    ("M_Z1_Surface", surface, True),
    ("M_Z1_Canopy", canopy, True),
    ("M_Z1_Grass", grass, True),
    ("M_Z1_Leaves", leaves, True),
    ("M_Z1_Glass", glass, True),
    ("M_Z1_Water", water, False),
    ("M_Z1_Rain", rain, True),
    ("M_Z1_CloudShadow", cloud_shadow, False),
    ("M_Z1_Star", star, True),
    ("M_Z1_Ground", ground, True),
]

# downtown's own (z1_city.py). They go before the ground, for the same reason
try:
    import z1_city
    MATERIALS[-1:-1] = z1_city.recipes(unreal, lib)
except Exception:
    unreal.log_error("z1 graphics: no city materials\n" + traceback.format_exc())

# animals, birds and what people left behind (z1_wild.py)
try:
    import z1_wild
    MATERIALS[-1:-1] = z1_wild.recipes(unreal, lib)
except Exception:
    unreal.log_error("z1 graphics: no wildlife material\n" + traceback.format_exc())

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
    missing = [m for m in MATERIALS if not on_disk(m[0]) and m[0] not in skip]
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
                flag = unreal.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES
                if hasattr(lib, "set_base_material_usage"):  # 5.8's name for it
                    lib.set_base_material_usage(material, flag, True)
                else:
                    lib.set_material_usage(material, flag)
            errors = list(lib.recompile_material(material) or [])
            if errors:  # left unsaved, so the game keeps its plain look and not a checkerboard
                raise RuntimeError("the shader does not compile: " + str(errors[0])[:200])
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

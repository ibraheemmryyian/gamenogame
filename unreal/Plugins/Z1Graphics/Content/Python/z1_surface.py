"""The shader for the photo textures of ground and walls. Tools/import_art.py calls build() for every slot material.

On top of the plain textures: rain darkens and glosses them, puddles collect on flat ground, large soft patches borrow
the texture at another size so the repeat does not show, and walls differ a little from block to block.
Raise VERSION after a change here: the import script then rebuilds the materials in place on its next run.
"""
import os

import unreal

from z1_look import share

# the number after the dash is VERSION in init_unreal.py, whose weather values these materials read
VERSION = "3-5"
WEATHER = "/Z1Graphics/Materials/V5/MPC_Z1_Weather"

lib = unreal.MaterialEditingLibrary

UV = """
float3 an = abs(N);
float2 uv = an.z > 0.7 ? P.xy : (an.x > an.y ? float2(P.y, -P.z) : float2(P.x, -P.z));
return uv / max(Tile, 1.0);
"""
UV_FAR = """
return At * 0.317 + float2(0.37, 0.61);
"""
SHARED = """
struct FP
{
    float H2(float2 p) { float3 q = frac(float3(p.xyx) * 0.1031); q += dot(q, q.yzx + 33.33); return frac((q.x + q.y) * q.z); }
    float N2(float2 p)
    {
        float2 i = floor(p), f = frac(p);
        f = f * f * (3.0 - 2.0 * f);
        return lerp(lerp(H2(i), H2(i + float2(1, 0)), f.x), lerp(H2(i + float2(0, 1)), H2(i + float2(1, 1)), f.x), f.y);
    }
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
FP o;
float2 m = (P.xy + P.zz * 0.7) * 0.01;
// the ground just above the water is soaked (walls are left alone: Puddles is 0 on them)
Wet = max(Wet, saturate(1.0 - P.z / 40.0) * Puddles);
float puddle = saturate((o.N2(m / 4.3 + 31.0) - 0.55) * 8.0) * saturate(Wet * 1.5 - 0.5) * step(0.97, N.z) * Puddles;
"""
COLOUR = SHARED + """
float blot = o.N2(m / 3.1);
float wide = o.N2(m / 11.0 + 19.0);
float3 c = lerp(Near, Far, 0.6 * saturate((blot - 0.45) * 3.0)) * Shade;
c *= 0.82 + 0.36 * wide;
c *= lerp(1.0, AO, 0.35);
return min(c, Z1_ALBEDO_MAX) * lerp(1.0, Z1_WET_DARKEN, Wet);
"""
ROUGH = SHARED + """
return lerp(lerp(Rough, Rough * Z1_WET_GLOSS, Wet), 0.04, puddle);
"""
NORMAL = SHARED + """
float3 an = abs(N);
float3 t = an.z > 0.7 ? float3(1, 0, 0) : (an.x > an.y ? float3(0, 1, 0) : float3(1, 0, 0));
float3 b = an.z > 0.7 ? float3(0, 1, 0) : float3(0, 0, -1);
float fade = saturate(1.2 - length(P - Eye) / 6000.0) * (1.0 - puddle);
float rain = saturate((Wet - 0.7) * 6.0) * puddle * saturate(1.0 - length(P - Eye) / 2500.0);
return normalize(N + (t * M.x + b * M.y) * fade - float3(o.Ring(P.xy * 0.01, T) * rain * 0.35, 0.0));
"""


def weather_values():
    """the weather collection, made first if this runs before the editor's start-up script has"""
    path = str(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_plugins_dir()))
    path = path.rstrip("/") + "/Z1Graphics/Content/Materials/V5/MPC_Z1_Weather.uasset"
    if not os.path.isfile(path):
        import init_unreal
        init_unreal.make_weather(unreal.AssetToolsHelpers.get_asset_tools())
    return unreal.load_asset(WEATHER)


def build(graph, material, textures, tile_cm):
    slot = str(material.get_name())
    ground = slot.startswith("M_ground_")
    material.set_editor_property("tangent_space_normal", False)
    weather = weather_values()

    position = graph.node(unreal.MaterialExpressionWorldPosition, -1400)
    face = graph.node(unreal.MaterialExpressionVertexNormalWS, -1400)
    eye = graph.node(unreal.MaterialExpressionCameraPositionWS, -1400)
    wet = graph.node(unreal.MaterialExpressionCollectionParameter, -1400)
    wet.set_editor_property("collection", weather)
    wet.set_editor_property("parameter_name", "Wetness")
    puddles = graph.constant(1.0 if ground else 0.0)

    uv = graph.code(UV, 2, [("P", position, ""), ("N", face, ""), ("Tile", graph.constant(tile_cm), "")])
    far_uv = graph.code(UV_FAR, 2, [("At", uv, "")])
    colour_kind = unreal.MaterialSamplerType.SAMPLERTYPE_COLOR
    masks = unreal.MaterialSamplerType.SAMPLERTYPE_MASKS
    near = graph.sample(textures["color"], colour_kind, uv)
    far = graph.sample(textures["color"], colour_kind, far_uv)
    rough = graph.sample(textures["roughness"], masks, uv)
    occlusion = graph.sample(textures["ao"], masks, uv)
    bumps = graph.sample(textures["normal"], unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL, uv)

    # the pale paving glares beside the road at its own brightness
    shade = graph.constant(0.75 if slot == "M_ground_pavement" else 1.0)
    shared = [("P", position, ""), ("N", face, ""), ("Wet", wet, ""), ("Puddles", puddles, "")]
    graph.out(graph.code(share(COLOUR), 3, shared + [("Near", near, "RGB"), ("Far", far, "RGB"), ("Shade", shade, ""),
                                              ("AO", occlusion, "R")]), "MP_BASE_COLOR")
    graph.out(graph.code(share(ROUGH), 1, shared + [("Rough", rough, "R")]), "MP_ROUGHNESS")
    time = graph.node(unreal.MaterialExpressionTime, -1400)
    graph.out(graph.code(NORMAL, 3, shared + [("Eye", eye, ""), ("M", bumps, "RGB"), ("T", time, "")]), "MP_NORMAL")
    graph.out(occlusion, "MP_AMBIENT_OCCLUSION", "R")
    if slot in ("M_wall_warehouse", "M_wall_barracks"):
        graph.out(graph.constant(0.6), "MP_METALLIC")


# ------------------------------------------------------------------------------------------------ wind in the trees

SWAY = "2"  # raise after a change here: the import script then rebuilds the tree materials

# Bark and leaves use the same formula from the same position in the tree, so they move as one.
BEND = """
float h = saturate(L.z / 1500.0);
float phase = dot(P.xy, float2(0.0017, 0.0011));
float gust = sin(T * 0.6 + dot(P.xy, float2(0.0004, 0.0003))) * 0.5 + 0.5;
float push = h * h * (4.0 + 34.0 * Wind * (0.4 + gust));
float flutter = h * Wind * 2.5 * sin(T * 5.0 + dot(L, float3(0.11, 0.13, 0.07)));
return float3(sin(T * 1.1 + phase) * push, cos(T * 0.9 + phase * 1.3) * push * 0.6, flutter);
"""


DETAIL = "4"  # the same, for the roughness and occlusion below

# The tree scans came with no roughness or occlusion maps, so both are worked out. Without them every trunk and
# crown is lit evenly all over, which reads as flat.
BARK_ROUGH = "return lerp(0.97, 0.72, saturate(dot(C, float3(0.3, 0.59, 0.11)) * 4.0)) * lerp(1.0, Z1_WET_GLOSS, Wet);"
# cracks are the dark of the photo; the foot of the trunk sits in its own shade
BARK_SHADE = "return lerp(0.45, 1.0, saturate(dot(C, float3(0.3, 0.59, 0.11)) * 7.0)) * lerp(0.6, 1.0, saturate(L.z / 80.0));"
LEAF_ROUGH = "return lerp(0.9, 0.6, saturate(C.g * 3.0)) * lerp(1.0, Z1_WET_GLOSS, Wet);"
# trees get as wet in the rain as the ground under them
WET_COLOUR = "return C * lerp(1.0, Z1_WET_DARKEN, Wet);"
# dark in the heart of the crown, open at its edge
LEAF_SHADE = "return lerp(0.4, 1.0, saturate(length(L.xy) / 220.0));"


def detail(graph, sample, leaf):
    """roughness and occlusion for a tree's bark or leaves, from its colour photo and its own shape"""
    # the position within the tree exists only in the vertex shader, so it is carried to the pixels
    local = graph.node(unreal.MaterialExpressionVertexInterpolator, -1100)
    graph.join(graph.node(unreal.MaterialExpressionPreSkinnedPosition, -1400), local, "")
    colour = [("C", sample, "RGB")]
    wet = graph.node(unreal.MaterialExpressionCollectionParameter, -1400)
    wet.set_editor_property("collection", weather_values())
    wet.set_editor_property("parameter_name", "Wetness")
    wetted = colour + [("Wet", wet, "")]
    # takes the place of the plain photo the caller connected
    darkened = graph.code(share(WET_COLOUR), 3, wetted)
    graph.out(darkened, "MP_BASE_COLOR")
    if leaf:
        graph.out(darkened, "MP_SUBSURFACE_COLOR")
    graph.out(graph.code(share(LEAF_ROUGH if leaf else BARK_ROUGH), 1, wetted), "MP_ROUGHNESS")
    if leaf:
        graph.out(graph.code(LEAF_SHADE, 1, [("L", local, "")]), "MP_AMBIENT_OCCLUSION")
    else:
        graph.out(graph.code(BARK_SHADE, 1, colour + [("L", local, "")]), "MP_AMBIENT_OCCLUSION")


# Trees stop being drawn far off (Z1DressingModule). Over the last stretch the leaves go a clump at a time, so a whole
# crown never vanishes at once. Fade is 1 up close and on anything that is not an instance.
LEAF_FADE = """
float n = frac(sin(dot(floor(P / 25.0), float3(12.9898, 78.233, 37.719))) * 43758.5453);
return n <= Fade ? A : 0.0;
"""


def fade_out(graph, material, sample):
    """the leaves' opacity mask, thinning with distance; also no visible step between levels of detail"""
    try:
        material.set_editor_property("dithered_lod_transition", True)
    except Exception:
        unreal.log_warning("z1 graphics: levels of detail will step on %s" % material.get_name())
    position = graph.node(unreal.MaterialExpressionWorldPosition, -1400)
    fade = graph.node(unreal.MaterialExpressionPerInstanceFadeAmount, -1400)
    graph.out(graph.code(LEAF_FADE, 1, [("P", position, ""), ("Fade", fade, ""), ("A", sample, "A")]), "MP_OPACITY_MASK")


# ------------------------------------------------------------------------------------------ skin, cloth and blood

FLESH = "2"  # raise after a change here: the import script then rebuilds the body materials

# Blood and grime are placed by where a point sits on the body before it moves, so they stay put as it walks.
STAINS = """
struct FB
{
    float H3(float3 p) { float3 q = frac(p * 0.1031); q += dot(q, q.zyx + 31.32); return frac((q.x + q.y) * q.z); }
    float N3(float3 p)
    {
        float3 i = floor(p), f = frac(p);
        f = f * f * (3.0 - 2.0 * f);
        float a = lerp(lerp(H3(i), H3(i + float3(1, 0, 0)), f.x), lerp(H3(i + float3(0, 1, 0)), H3(i + float3(1, 1, 0)), f.x), f.y);
        float b = lerp(lerp(H3(i + float3(0, 0, 1)), H3(i + float3(1, 0, 1)), f.x), lerp(H3(i + float3(0, 1, 1)), H3(i + float3(1, 1, 1)), f.x), f.y);
        return lerp(a, b, f.z);
    }
};
FB q;
// heaviest round the mouth and chest
float high = saturate(1.0 - abs(L.z - 140.0) / 45.0);
float blood = smoothstep(0.62, 0.74, q.N3(L / 14.0) * 0.75 + q.N3(L / 3.5) * 0.25 + 0.16 * high) * Gore;
// dirt climbs from the feet
float grime = saturate(q.N3(L / 27.0 + 9.0) * 1.8 - 0.6 + saturate(1.0 - L.z / 80.0) * 0.5) * Grime;
"""
FLESH_COLOUR = STAINS + """
float3 c = lerp(min(C, Z1_ALBEDO_MAX), min(C, Z1_ALBEDO_MAX) * Z1_DIRT, grime);
return lerp(c, Z1_BLOOD, blood * 0.92);
"""
# cloth is matte; skin keeps its own shine; wet blood shines on both
FLESH_ROUGH = STAINS + """
return lerp(lerp(saturate(R * 1.2 + 0.08), R * 0.9, Skin), 0.22, blood);
"""
UNDER_SKIN = "return C * float3(0.8, 0.25, 0.16);"


def flesh(graph, material, colour, rough, skin):
    """the look of a body from its colour and roughness pictures; Gore and Grime are set on each person's instance"""
    def number(name, default):
        n = graph.node(unreal.MaterialExpressionScalarParameter, -1100)
        n.set_editor_property("parameter_name", name)
        n.set_editor_property("default_value", default)
        return n

    local = graph.node(unreal.MaterialExpressionVertexInterpolator, -1100)
    graph.join(graph.node(unreal.MaterialExpressionPreSkinnedPosition, -1400), local, "")
    stains = [("L", local, ""), ("Gore", number("Gore", 0.0), ""), ("Grime", number("Grime", 0.4), "")]
    graph.out(graph.code(share(FLESH_COLOUR), 3, stains + [("C", colour, "RGB")]), "MP_BASE_COLOR")
    graph.out(graph.code(FLESH_ROUGH, 1, stains + [("R", rough, "G"), ("Skin", graph.constant(1.0 if skin else 0.0), "")]),
              "MP_ROUGHNESS")
    if skin:
        # light soaks a little way in and comes out red: the cheapest of the engine's skin models
        material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_PREINTEGRATED_SKIN)
        graph.out(graph.code(UNDER_SKIN, 3, [("C", colour, "RGB")]), "MP_SUBSURFACE_COLOR")
        graph.out(graph.constant(0.6), "MP_OPACITY")


def sway(graph, material):
    """bends a tree with the weather's wind, the top the most"""
    position = graph.node(unreal.MaterialExpressionWorldPosition, -1400)
    local = graph.node(unreal.MaterialExpressionPreSkinnedPosition, -1400)
    time = graph.node(unreal.MaterialExpressionTime, -1400)
    wind = graph.node(unreal.MaterialExpressionCollectionParameter, -1400)
    wind.set_editor_property("collection", weather_values())
    wind.set_editor_property("parameter_name", "Wind")
    graph.out(graph.code(BEND, 3, [("P", position, ""), ("L", local, ""), ("T", time, ""), ("Wind", wind, "")]),
              "MP_WORLD_POSITION_OFFSET")

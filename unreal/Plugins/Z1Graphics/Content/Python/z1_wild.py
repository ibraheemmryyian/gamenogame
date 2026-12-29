"""The one material of the wildlife folder, made with the others by init_unreal.py.

M_Z1_Wild paints animals, birds, camps and blood. The colour and the roughness come from the mesh itself: UV1 is red and
green, UV2 is blue and roughness. A roughness above 1 glows (fireflies). Rough things get a fine grain that runs along
the body, which reads as fur or cloth, and a soft pale edge; smooth things (eyes, beaks, wet blood) are left clean.

Keep to plain HLSL: no arrays, no loops, no textures.
"""

# raise this after any change below: the game asks for the name that ends in it (Z1WildMeshes.cpp says REVISION too)
REVISION = 2

WILD_SHARED = """
struct FV
{
    float H3(float3 p) { float3 q = frac(p * 0.1031); q += dot(q, q.zyx + 31.32); return frac((q.x + q.y) * q.z); }
    float N3(float3 p)
    {
        float3 i = floor(p);
        float3 f = frac(p);
        f = f * f * (3.0 - 2.0 * f);
        float a = lerp(lerp(H3(i), H3(i + float3(1.0, 0.0, 0.0)), f.x), lerp(H3(i + float3(0.0, 1.0, 0.0)), H3(i + float3(1.0, 1.0, 0.0)), f.x), f.y);
        float b = lerp(lerp(H3(i + float3(0.0, 0.0, 1.0)), H3(i + float3(1.0, 0.0, 1.0)), f.x), lerp(H3(i + float3(0.0, 1.0, 1.0)), H3(i + float3(1.0, 1.0, 1.0)), f.x), f.y);
        return lerp(a, b, f.z);
    }
    // long in x, fine across: hair, thread, wood
    float Hair(float3 p) { return 0.65 * N3(p * float3(0.55, 3.1, 3.1)) + 0.35 * N3(p * float3(1.3, 7.3, 7.3) + 13.7); }
};
FV v;
float furry = saturate((T2.y - 0.6) * 4.0) * step(T2.y, 1.5);
float close = saturate(1.0 - length(P - Eye) / 2600.0);
"""

WILD_COLOUR = WILD_SHARED + """
float3 c = float3(T1.x, T1.y, T2.x);
float hair = v.Hair(L);
c *= 1.0 + (hair - 0.5) * 0.75 * furry * close;
// light caught in the tips of the hair, seen edge on
float3 e = normalize(Eye - P);
float rim = pow(1.0 - saturate(dot(e, N)), 3.0) * furry;
c = lerp(c, c * 1.7 + 0.012, rim * 0.6);
// rain soaks in from above
float soak = Wet * saturate(0.55 + 0.45 * N.z) * furry;
c = min(c, Z1_ALBEDO_MAX) * lerp(1.0, Z1_WET_DARKEN, soak);
float rough = lerp(saturate(T2.y), saturate(T2.y) * Z1_WET_GLOSS, soak);
return float4(max(c, 0.0), clamp(rough, 0.05, 1.0));
"""

WILD_NORMAL = WILD_SHARED + """
float s = 0.22;
float3 g = float3(v.Hair(L + float3(s, 0.0, 0.0)) - v.Hair(L - float3(s, 0.0, 0.0)),
    v.Hair(L + float3(0.0, s, 0.0)) - v.Hair(L - float3(0.0, s, 0.0)),
    v.Hair(L + float3(0.0, 0.0, s)) - v.Hair(L - float3(0.0, 0.0, s)));
return normalize(N - (g - N * dot(g, N)) * 0.35 * furry * close);
"""

WILD_GLOW = """
float on = step(1.5, T2.y);
return float3(T1.x, T1.y, T2.x) * on * T2.y * lerp(0.15, 1.0, Night);
"""


def recipes(unreal, lib):
    """[(name, recipe, instanced)], as MATERIALS in init_unreal.py"""

    def uvs(b, index):
        key = "UV%d" % index
        if key not in b.cache:
            n = b.node(unreal.MaterialExpressionTextureCoordinate, -900)
            n.set_editor_property("coordinate_index", index)
            b.cache[key] = n
        return b.cache[key]

    def wild(b, material):
        material.set_editor_property("tangent_space_normal", False)
        # the pre-skinned position exists only in the vertex shader, so it is carried to the pixels
        through = b.node(unreal.MaterialExpressionVertexInterpolator, -700)
        b.join(b.local(), through, "")
        shared = [("P", b.position()), ("N", b.normal()), ("Eye", b.eye()), ("L", through), ("T1", uvs(b, 1)), ("T2", uvs(b, 2))]
        look = b.code(WILD_COLOUR, 4, shared + [("Wet", b.sky("Wetness"))])
        b.out(b.channels(look, True), "MP_BASE_COLOR")
        b.out(b.channels(look, False), "MP_ROUGHNESS")
        b.out(b.code(WILD_NORMAL, 3, shared), "MP_NORMAL")
        b.out(b.code(WILD_GLOW, 3, [("T1", uvs(b, 1)), ("T2", uvs(b, 2)), ("Night", b.sky("Night"))]), "MP_EMISSIVE_COLOR")

    return [("M_Z1_Wild_r%d" % REVISION, wild, True)]

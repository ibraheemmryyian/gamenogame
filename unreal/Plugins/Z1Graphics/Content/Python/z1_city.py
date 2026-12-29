"""Downtown's two materials, made with the others by init_unreal.py.

M_Z1_City paints every wall, piece of trim and street prop. What a surface is made of, its colour and its dirt come
from the mesh itself (Source/Z1/City/Rules/Z1CityMesh.h): UV1 the kind and the shine, UV2 and
UV3.x the tint, UV3.y the dirt. M_Z1_CityGlass draws a dim room behind each pane, so nothing has to be built there.

The shader text is also compiled as C++ by tools/unreal-preview, which draws the preview pictures with it. Keep to
plain HLSL: no arrays, no loops, no textures.
"""

# raise this after any change below: the game asks for the names that end in it (Z1CityModule.cpp says REVISION too)
REVISION = 2

CITY_SHARED = """
struct FC
{
    float H2(float2 p) { float3 q = frac(float3(p.xyx) * 0.1031); q += dot(q, q.yzx + 33.33); return frac((q.x + q.y) * q.z); }
    float N2(float2 p)
    {
        float2 i = floor(p);
        float2 f = frac(p);
        f = f * f * (3.0 - 2.0 * f);
        return lerp(lerp(H2(i), H2(i + float2(1.0, 0.0)), f.x), lerp(H2(i + float2(0.0, 1.0)), H2(i + float2(1.0, 1.0)), f.x), f.y);
    }
    float F2(float2 p) { return (0.5 * N2(p) + 0.25 * N2(p * 2.03 + 17.1) + 0.125 * N2(p * 4.12 + 51.7)) / 0.875; }
    // x: relief in metres, y: shade, z: 1 in a joint
    float3 Brick(float2 uv)
    {
        float row = floor(uv.y / 0.075);
        float2 b = float2(uv.x / 0.22 + 0.5 * fmod(abs(row), 2.0), uv.y / 0.075);
        float2 at = frac(b);
        float joint = max(step(at.x, 0.055), step(at.y, 0.15));
        float one = H2(floor(b));
        float shade = 0.72 + 0.5 * one + 0.35 * (N2(uv * 38.0) - 0.5);
        shade = shade * lerp(1.0, 0.45, step(0.93, one));
        return float3((1.0 - joint) * (0.008 + 0.004 * one) + N2(uv * 40.0) * 0.002, shade, joint);
    }
    float3 Look(float2 uv, float kind)
    {
        float grit = N2(uv * 40.0);
        if (kind < 0.5) { return float3(grit * 0.0008, 0.95 + 0.1 * N2(uv * 5.0), 0.0); }
        if (kind < 1.5 || (kind > 12.5 && kind < 13.5))
        {
            float grain = N2(float2(uv.x * 4.0, uv.y * 60.0)) + 0.5 * N2(float2(uv.x * 9.0, uv.y * 140.0));
            return float3(grain * 0.002, 0.68 + 0.42 * grain, 0.0);
        }
        if (kind < 2.5) { return Brick(uv); }
        if (kind < 3.5)
        {
            float2 b = uv / float2(2.4, 1.2);
            float joint = max(step(frac(b.x), 0.006), step(frac(b.y), 0.012));
            float2 tie = abs(frac(uv / float2(1.2, 0.6)) - 0.5) * float2(1.2, 0.6);
            float hole = 1.0 - step(0.018, length(tie));
            float pits = step(0.86, N2(uv * 55.0));
            float lift = floor(uv.y / 0.6);
            return float3((1.0 - joint) * 0.006 - hole * 0.01 - pits * 0.002 + grit * 0.001, 0.86 + 0.12 * H2(floor(b)) + 0.1 * H2(float2(lift, 5.0)) + 0.16 * (N2(uv * 7.0) - 0.5) - 0.35 * hole - 0.2 * pits, joint);
        }
        if (kind < 4.5)
        {
            float rib = 0.5 + 0.5 * sin(uv.x * 41.888);
            float lap = step(frac(uv.y / 2.4), 0.01);
            return float3(rib * 0.018 - lap * 0.004, 0.78 + 0.26 * rib - 0.25 * lap, 0.0);
        }
        if (kind < 5.5)
        {
            float row = floor(uv.y / 0.4);
            float2 b = float2(uv.x / 0.8 + 0.5 * fmod(abs(row), 2.0), uv.y / 0.4);
            float2 at = frac(b);
            float joint = max(step(at.x, 0.012), step(at.y, 0.025));
            return float3((1.0 - joint) * 0.007 + F2(uv * 9.0) * 0.006, 0.84 + 0.2 * H2(floor(b)) + 0.25 * (F2(uv * 6.0) - 0.5), joint);
        }
        if (kind < 6.5)
        {
            float soft = F2(uv * 5.0);
            float vein = abs(F2(uv * 0.55 + 9.0) - 0.5);
            float crack = (1.0 - smoothstep(0.0, 0.0035, vein)) * step(0.5, N2(uv * 0.4));
            return float3(soft * 0.004 + grit * 0.0025 - crack * 0.006, 0.9 + 0.2 * (soft - 0.5) + 0.14 * (grit - 0.5) - 0.5 * crack, 0.0);
        }
        if (kind < 7.5) { return float3(grit * 0.0006, 0.93 + 0.14 * N2(uv * 3.0), 0.0); }
        if (kind < 8.5) { return float3(N2(uv * 60.0) * 0.008, 0.65 + 0.7 * N2(uv * 60.0) * (0.7 + 0.6 * N2(uv * 23.0)), 0.0); }
        if (kind < 9.5) { return float3(N2(float2(uv.x * 7.0, uv.y * 2.0)) * 0.02, 0.82 + 0.36 * N2(float2(uv.x * 7.0, uv.y * 2.0)), 0.0); }
        if (kind < 10.5) { return float3(0.0, 1.0, 0.0); }
        if (kind < 11.5)
        {
            float slat = frac(uv.y / 0.09);
            return float3(sin(slat * 3.14159) * 0.012, 0.55 + 0.5 * smoothstep(0.0, 0.3, slat) - 0.35 * step(0.94, slat), 0.0);
        }
        if (kind < 12.5) { return float3(0.0, 0.85 + 0.3 * N2(uv * 25.0), 0.0); }
        if (kind < 14.5)
        {
            float vein = abs(F2(uv * 0.8 + 3.0) - 0.5);
            return float3(grit * 0.003, 0.8 + 0.4 * (F2(uv * 8.0) - 0.5) + 0.3 * (grit - 0.5) - 0.45 * (1.0 - smoothstep(0.0, 0.005, vein)), 0.0);
        }
        if (kind < 15.5) { return float3(N2(uv * 14.0) * 0.012, 0.85 + 0.3 * N2(uv * 14.0), 0.0); }
        if (kind < 16.5)
        {
            // glazed wall tiles, the odd one cracked off
            float2 b = uv / 0.15;
            float joint = max(step(frac(b.x), 0.035), step(frac(b.y), 0.035));
            float gone = step(0.975, H2(floor(b) + 3.0));
            return float3((1.0 - joint) * (1.0 - gone) * 0.004, 0.92 + 0.1 * H2(floor(b)) - 0.35 * gone, max(joint, gone * 0.6));
        }
        if (kind < 17.5) { return float3(grit * 0.0004, 0.94 + 0.08 * N2(uv * 6.0), 0.0); }
        if (kind < 18.5)
        {
            // floor tiles, light and dark by turns
            float2 b = uv / 0.4;
            float joint = max(step(frac(b.x), 0.012), step(frac(b.y), 0.012));
            float dark = step(0.5, frac((floor(b.x) + floor(b.y)) * 0.5));
            float gone = step(0.965, H2(floor(b) + 9.0));
            return float3((1.0 - joint) * (1.0 - gone) * 0.002, lerp(1.0, 0.48, dark) * (0.9 + 0.16 * H2(floor(b))) * lerp(1.0, 0.55, gone), joint);
        }
        if (kind < 19.5)
        {
            float row = floor(uv.y / 0.11);
            float along = uv.x / 1.7 + H2(float2(row, 2.0)) * 7.0;
            float joint = max(step(frac(uv.y / 0.11), 0.045), step(frac(along), 0.004));
            float grain = N2(float2(uv.x * 5.0, uv.y * 90.0)) * 0.6 + 0.4 * N2(float2(uv.x * 1.3 + row * 9.0, uv.y * 30.0));
            return float3((1.0 - joint) * 0.003 + grain * 0.0006, (0.74 + 0.34 * H2(float2(floor(along), row))) * (0.8 + 0.4 * grain), joint);
        }
        if (kind > 20.5 && kind < 21.5)
        {
            // lapped boards: each throws a line of shade on the one under it
            float at = frac(uv.y / 0.14);
            float row = floor(uv.y / 0.14);
            float butt = step(frac(uv.x / 3.1 + H2(float2(row, 4.0))), 0.0016);
            float grain = N2(float2(uv.x * 3.0, uv.y * 70.0));
            return float3((1.0 - at) * 0.014 - butt * 0.004 + grain * 0.0008, (0.86 + 0.12 * H2(float2(row, floor(uv.x / 3.1 + H2(float2(row, 4.0)))))) * (0.92 + 0.14 * grain) * lerp(1.0, 0.42, smoothstep(0.86, 0.97, at)) * lerp(1.0, 0.5, butt), 0.0);
        }
        if (kind > 21.5)
        {
            // shingles in courses, some slipped and some gone
            float row = floor(uv.y / 0.16);
            float2 b = float2(uv.x / 0.24 + 0.5 * fmod(abs(row), 2.0) + 0.15 * H2(float2(row, 8.0)), uv.y / 0.16);
            float2 at = frac(b);
            float one = H2(floor(b) + 13.0);
            float slot = step(at.x, 0.05);
            float gone = step(0.968, one);
            float lap = smoothstep(0.80, 0.96, at.y);
            return float3((1.0 - at.y) * 0.013 * (1.0 - gone) - slot * 0.006, (0.70 + 0.55 * one) * (0.85 + 0.3 * N2(uv * 45.0)) * lerp(1.0, 0.4, max(slot, lap)) * lerp(1.0, 0.35, gone), 0.0);
        }
        // ceiling tiles in a metal grid; some have come down and show the dark over them
        float2 t = uv / 0.6;
        float bar = max(step(frac(t.x), 0.035), step(frac(t.y), 0.035));
        float down = step(0.90, H2(floor(t) + 5.0)) * (1.0 - bar);
        return float3((1.0 - down) * 0.004 + grit * 0.001, lerp(0.92 + 0.12 * step(0.72, N2(uv * 90.0)) * -1.0 + 0.06 * H2(floor(t)), 0.06, down), bar * 0.15);
    }
};
FC w;
float3 an = abs(N);
float2 side = normalize(float2(-N.y, N.x) + float2(0.00001, 0.0));
float2 uv = an.z > 0.7 ? P.xy * 0.01 : float2(dot(P.xy, side), P.z) * 0.01;
float kind = floor(What.x + 0.5);
"""

CITY_UNPACK = """
float3 VC = float3(T2.x, T2.y, T3.x);
float VCA = T3.y;
"""

CITY_DIRT = """
if (kind < 11.5 || kind > 12.5)
{
    // rain streaks, then general dirt, then green where it stays damp
    float streak = w.N2(float2(uv.x * 2.7, uv.y * 0.19)) * 0.6 + w.N2(float2(uv.x * 9.0, uv.y * 0.5)) * 0.25 + w.N2(uv * 0.45) * 0.3;
    if (an.z < 0.7) { c = c * (1.0 - 0.78 * grime * smoothstep(0.42, 0.86, streak)); }
    c = lerp(c, float3(0.048, 0.042, 0.033), grime * grime * 0.62 * saturate(0.25 + w.F2(uv * 1.6 + 5.0)));
    float moss = smoothstep(0.52, 0.72, w.F2(uv * 2.6 + 80.0)) * smoothstep(0.62, 0.9, grime);
    c = lerp(c, float3(0.030, 0.046, 0.014), moss * 0.75);
}
"""

CITY_COLOUR = CITY_SHARED + """
float3 look = w.Look(uv, kind);
float grime = VCA;
float away = saturate((length(P - Eye) - 3500.0) / 9000.0);
float shade = lerp(look.y, 0.95, away);
float3 c = VC * shade;
float rough = lerp(0.88, 0.3, What.y);
// mortar and joints
float joint = look.z * (1.0 - away);
float l = dot(VC, float3(0.3, 0.6, 0.1));
if (kind > 1.5 && kind < 2.5) { c = lerp(c, float3(1.12, 1.06, 0.95) * (l * 1.1 + 0.06), joint); c = lerp(c, VC * 0.9 + 0.01, away * 0.4); }
else { c = c * (1.0 - 0.6 * joint); }
// plaster that has let go shows the brick under it
if (kind > 5.5 && kind < 6.5)
{
    float let = w.F2(uv * 0.42 + 40.0) + 0.05 * (w.N2(uv * 5.0) - 0.5) + 0.02 * (w.N2(uv * 23.0) - 0.5) - 0.70 + 0.10 * grime;
    float3 under = w.Brick(uv);
    float3 raw = lerp(float3(0.150, 0.068, 0.045) * under.y, float3(0.19, 0.175, 0.15), under.z);
    // a ceiling has lath over it, not brick
    if (an.z > 0.7) { raw = float3(0.085, 0.062, 0.042) * lerp(1.0, 0.25, step(0.72, frac(uv.y / 0.045))); }
    c = lerp(c, lerp(float3(0.30, 0.285, 0.25), raw, step(0.012, let)), step(0.0, let));
}
// paint that has flaked down to grey wood or primer
if (kind < 1.5 || (kind > 20.5 && kind < 21.5))
{
    float flake = smoothstep(0.0, 0.02, w.F2(uv * 19.0 + 7.0) * 0.7 + w.F2(uv * 2.3 + 3.0) * 0.3 - 0.70 + 0.13 * grime);
    c = lerp(c, lerp(VC, float3(0.105, 0.095, 0.080), 0.75), flake * (1.0 - What.y));
    rough = lerp(rough, 0.92, flake);
}
// wallpaper: a stripe and a sprig, paler where pictures hung, hanging off in strips
if (kind > 16.5 && kind < 17.5)
{
    float band = step(0.5, frac(uv.x / 0.16));
    float2 sprig = frac(float2(uv.x / 0.08, uv.y / 0.16 + 0.5 * floor(uv.x / 0.08))) - 0.5;
    float fig = 1.0 - smoothstep(0.10, 0.16, length(sprig * float2(1.0, 1.6)));
    c = c * lerp(1.0, 0.86, band * (1.0 - away)) * lerp(1.0, 0.72, fig * (1.0 - band) * (1.0 - away));
    float torn = step(0.735 - 0.08 * grime, w.F2(float2(uv.x * 1.5, uv.y * 0.55) + 60.0));
    c = lerp(c, float3(0.30, 0.28, 0.235) * (0.85 + 0.2 * w.N2(uv * 9.0)), torn);
    float damp = smoothstep(0.55, 0.8, w.F2(uv * 0.6 + 11.0)) * grime;
    c = lerp(c, float3(0.13, 0.10, 0.06), damp * 0.6);
}
// rust
if ((kind > 3.5 && kind < 4.5) || (kind > 6.5 && kind < 7.5) || (kind > 10.5 && kind < 11.5))
{
    float rust = smoothstep(0.60, 0.74, w.F2(uv * float2(1.9, 0.9) + 21.0) + 0.24 * grime - 0.06);
    float3 orange = lerp(float3(0.060, 0.026, 0.014), float3(0.165, 0.068, 0.022), w.N2(uv * 21.0));
    c = lerp(c, orange, rust * 0.9);
    rough = lerp(rough, 0.95, rust);
}
if (kind > 9.5 && kind < 10.5)
{
    // glass panels: dust that the rain has streaked
    float dust = saturate(0.25 + 0.6 * w.N2(float2(uv.x * 5.0, uv.y * 0.5)) + 0.5 * (w.F2(uv * 0.7) - 0.5)) * grime;
    c = lerp(c, float3(0.13, 0.125, 0.11), dust * 0.75);
    return float4(c, lerp(0.07, 0.6, saturate(dust * 1.3)));
}
""" + CITY_DIRT + """
c = min(c, Z1_ALBEDO_MAX) * lerp(1.0, Z1_WET_DARKEN, Wet);
return float4(max(c, 0.0), lerp(rough, rough * Z1_WET_GLOSS, Wet));
"""

# the same colour and dirt over a photo of the surface (unreal/Tools/import_art.py). Mean is the photo's average colour
PHOTO_COLOUR = CITY_UNPACK + CITY_SHARED + """
float grime = VCA;
float3 one = Photo / max(Mean, 0.01);
float grey = dot(Photo, float3(0.3, 0.6, 0.1)) / max(dot(Mean, float3(0.3, 0.6, 0.1)), 0.01);
float3 c = VC * lerp(min(one, 3.0), float3(1.0, 1.0, 1.0) * min(grey, 3.0), 0.6);
""" + CITY_DIRT + """
return clamp(c, 0.0, Z1_ALBEDO_MAX) * lerp(1.0, Z1_WET_DARKEN, Wet);
"""

PHOTO_UV = """
float3 an = abs(N);
float2 side = normalize(float2(-N.y, N.x) + float2(0.00001, 0.0));
float2 uv = an.z > 0.7 ? P.xy : float2(dot(P.xy, side), -P.z);
return uv / Tile;
"""

PHOTO_NORMAL = """
float3 an = abs(N);
float2 side = normalize(float2(-N.y, N.x) + float2(0.00001, 0.0));
float3 t = an.z > 0.7 ? float3(1.0, 0.0, 0.0) : float3(side.x, side.y, 0.0);
float3 b = an.z > 0.7 ? float3(0.0, 1.0, 0.0) : float3(0.0, 0.0, -1.0);
return normalize(N + t * M.x + b * M.y);
"""

CITY_NORMAL = CITY_SHARED + """
float3 t = an.z > 0.7 ? float3(1.0, 0.0, 0.0) : float3(side.x, side.y, 0.0);
float3 b = an.z > 0.7 ? float3(0.0, 1.0, 0.0) : float3(0.0, 0.0, 1.0);
float fade = saturate(1.0 - length(P - Eye) / 4000.0);
if (fade <= 0.0 || kind == 0.0) { return N; }
float e = 0.006;
float du = (w.Look(uv + float2(e, 0.0), kind).x - w.Look(uv - float2(e, 0.0), kind).x) / (2.0 * e);
float dv = (w.Look(uv + float2(0.0, e), kind).x - w.Look(uv - float2(0.0, e), kind).x) / (2.0 * e);
return normalize(N - (t * du + b * dv) * 0.55 * fade);
"""

CITY_METAL = """
float kind = floor(What.x + 0.5);
return (kind > 6.5 && kind < 7.5) ? 0.45 * What.y : 0.0;
"""

# UV: x across the pane 0..1, y the height over the floor in metres
GLASS_COLOUR = """
struct FR
{
    float H2(float2 p) { float3 q = frac(float3(p.xyx) * 0.1031); q += dot(q, q.yzx + 33.33); return frac((q.x + q.y) * q.z); }
    float N2(float2 p)
    {
        float2 i = floor(p);
        float2 f = frac(p);
        f = f * f * (3.0 - 2.0 * f);
        return lerp(lerp(H2(i), H2(i + float2(1.0, 0.0)), f.x), lerp(H2(i + float2(0.0, 1.0)), H2(i + float2(1.0, 1.0)), f.x), f.y);
    }
};
FR r;
float2 side = normalize(float2(-N.y, N.x) + float2(0.00001, 0.0));
float3 V = normalize(P - Eye);
float u = dot(P.xy, side) * 0.01;
float y = UV.y;
float storey = floor(P.z * 0.01 / 3.2 - y / 3.2 + 0.5);
float wall = floor(dot(P.xy, N.xy) * 0.01 + 0.5);
// the ray on into a room 4 m wide, 2.9 high and 5 deep
float3 d = float3(dot(V.xy, side), V.z, max(-dot(V.xy, N.xy), 0.03));
float room = floor(u / 4.0);
float x = u - room * 4.0;
float seed = r.H2(float2(room + storey * 17.0, wall + storey * 3.0));
float tx = d.x > 0.0 ? (4.0 - x) / max(d.x, 0.0001) : x / max(-d.x, 0.0001);
float ty = d.y > 0.0 ? (2.9 - y) / max(d.y, 0.0001) : y / max(-d.y, 0.0001);
float tz = 5.0 / d.z;
float stop = min(tx, min(ty, tz));
float3 h = float3(x, y, 0.0) + d * stop;
float3 paper = lerp(lerp(float3(0.34, 0.31, 0.25), float3(0.25, 0.29, 0.27), step(0.35, seed)), float3(0.33, 0.24, 0.17), step(0.72, seed));
float3 c = paper * (0.85 + 0.3 * r.N2(float2(h.x + h.z, h.y) * 1.3));
if (ty < tx && ty < tz) { c = d.y > 0.0 ? float3(0.33, 0.32, 0.29) : float3(0.12, 0.09, 0.065); }
else if (h.y < 1.0 + 1.0 * r.H2(float2(floor((h.x + h.z) * 1.1), seed * 90.0)) && r.H2(float2(floor((h.x + h.z) * 1.1) + 7.0, seed * 50.0)) > 0.45) { c = float3(0.055, 0.042, 0.032); }
c = c * 0.5 * exp(-0.5 * h.z) * (0.55 + 0.45 * saturate(1.0 - 0.3 * h.z));
// blinds and curtains, by the window
float pane = floor(u);
float shut = r.H2(float2(pane * 3.0 + storey * 29.0, wall));
if (Broken < 0.5)
{
    if (shut < 0.24 && y > 2.3 - shut * 5.2) { c = float3(0.21, 0.20, 0.17) * (0.55 + 0.45 * step(0.3, frac(y * 22.0))); }
    if (shut > 0.90) { c = lerp(float3(0.17, 0.13, 0.095), float3(0.13, 0.15, 0.14), step(0.95, shut)) * (0.6 + 0.4 * sin(u * 48.0 + r.N2(float2(u * 3.0, y)) * 4.0)); }
}
if (Broken > 0.5) { return float4(c * 0.8, 0.95); }
// dirt: a film, thicker in the corners, washed down in streaks
float2 q = abs(UV - float2(0.5, 1.6)) * float2(2.0, 1.4286);
float edge = smoothstep(0.72, 1.0, max(q.x, q.y));
float film = saturate(0.16 + 0.5 * r.N2(float2(u * 6.0, y * 0.8 + storey)) * r.N2(float2(u * 1.3, storey * 5.0 + y * 0.6)) + 0.5 * edge);
c = lerp(c, float3(0.15, 0.142, 0.12), film * 0.72);
// one in nine has a star in it
float hit = r.H2(float2(pane + 31.0, storey + wall));
if (hit > 0.89)
{
    float2 a = float2(frac(u) - 0.35 - 0.3 * r.H2(float2(pane, 3.0)), y - 1.3 - 0.6 * r.H2(float2(pane, 9.0)));
    float turn = atan2(a.y, a.x) * 1.75;
    float ray = abs(frac(turn + 0.12 * r.N2(a * 9.0)) - 0.5);
    float reach = 1.0 - smoothstep(0.15, 0.62, length(a));
    float web = max(1.0 - smoothstep(0.0, 0.006 / max(length(a), 0.02), ray), 1.0 - smoothstep(0.0, 0.004, abs(length(a) - 0.09 - 0.03 * r.N2(a * 20.0))));
    c = lerp(c, float3(0.34, 0.36, 0.35), web * reach * 0.8);
}
return float4(c, lerp(0.05, 0.55, film) * lerp(1.0, 0.5, Wet));
"""

GLASS_SPECULAR = "return Broken > 0.5 ? 0.0 : 0.9;"


def recipes(unreal, lib):
    """[(name, recipe, instanced)], as MATERIALS in init_unreal.py"""

    def uvs(b, index):
        key = "UV%d" % index
        if key not in b.cache:
            n = b.node(unreal.MaterialExpressionTextureCoordinate, -900)
            n.set_editor_property("coordinate_index", index)
            b.cache[key] = n
        return b.cache[key]

    def city(b, material):
        material.set_editor_property("tangent_space_normal", False)
        look = b.code(CITY_UNPACK + CITY_COLOUR, 4, [
            ("P", b.position()), ("N", b.normal()), ("Eye", b.eye()), ("What", uvs(b, 1)),
            ("T2", uvs(b, 2)), ("T3", uvs(b, 3)), ("Wet", b.sky("Wetness"))])
        b.out(b.channels(look, True), "MP_BASE_COLOR")
        b.out(b.channels(look, False), "MP_ROUGHNESS")
        b.out(b.code(CITY_METAL, 1, [("What", uvs(b, 1))]), "MP_METALLIC")
        b.out(b.code(CITY_NORMAL, 3, [
            ("P", b.position()), ("N", b.normal()), ("Eye", b.eye()), ("What", uvs(b, 1))]), "MP_NORMAL")

    def glass(b, material):
        look = b.code(GLASS_COLOUR, 4, [
            ("P", b.position()), ("N", b.normal()), ("Eye", b.eye()), ("UV", b.uv()),
            ("Broken", b.scalar("Broken", 0.0)), ("Wet", b.sky("Wetness"))])
        b.out(b.channels(look, True), "MP_BASE_COLOR")
        b.out(b.channels(look, False), "MP_ROUGHNESS")
        b.out(b.code(GLASS_SPECULAR, 1, [("Broken", b.scalar("Broken", 0.0))]), "MP_SPECULAR")

    def pane(b, material):
        # near the viewer, where the real room is built: thin, dirty, see-through
        material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
        material.set_editor_property("two_sided", True)
        b.out(b.constant3(0.12, 0.125, 0.11), "MP_BASE_COLOR")
        b.out(b.constant(0.12), "MP_ROUGHNESS")
        b.out(b.constant(1.0), "MP_SPECULAR")
        b.out(b.constant(0.22), "MP_OPACITY")

    return [("%s_r%d" % (name, REVISION), recipe, True)
            for name, recipe in (("M_Z1_City", city), ("M_Z1_CityGlass", glass), ("M_Z1_CityPane", pane))]

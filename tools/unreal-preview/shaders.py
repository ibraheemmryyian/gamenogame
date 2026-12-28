"""Turns the shader text of z1_city.py into C++ for the preview: the same words, only 0.5 becomes 0.5f.
usage: python3 shaders.py <out.inc>"""
import os
import re
import sys

here = os.path.dirname(os.path.abspath(__file__))
source = os.path.join(here, "../../unreal/Plugins/Z1Graphics/Content/Python/z1_city.py")
scope = {}
exec(compile(open(source).read(), source, "exec"), scope)


def cpp(text):
    text = re.sub(r"(?<![\w.])(\d+\.\d+)", r"\1f", text)
    return re.sub(r"\b(floor|frac|abs|sin|cos|exp|max|min|step|lerp|saturate|smoothstep|dot|cross|normalize|length|fmod|atan2)\(", r"hl::\1(", text)


with open(sys.argv[1], "w") as f:
    for name, args, out in (
        ("CITY_COLOUR", "float3 P, float3 N, float3 Eye, float2 What, float3 VC, float VCA, float Wet", "float4"),
        ("CITY_NORMAL", "float3 P, float3 N, float3 Eye, float2 What", "float3"),
        ("CITY_METAL", "float2 What", "float"),
        # not used by the picture, but it must compile
        ("PHOTO_COLOUR", "float3 P, float3 N, float3 Eye, float2 What, float2 T2, float2 T3, float3 Photo, float3 Mean, float Wet", "float3"),
        ("PHOTO_UV", "float3 P, float3 N, float Tile", "float2"),
        ("PHOTO_NORMAL", "float3 N, float3 M", "float3"),
        ("GLASS_COLOUR", "float3 P, float3 N, float3 Eye, float2 UV, float Broken, float Wet", "float4"),
        ("GLASS_SPECULAR", "float Broken", "float"),
    ):
        f.write("static %s %s(%s)\n{\n%s\n}\n" % (out, name, args, cpp(scope[name])))

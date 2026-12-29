"""The one look. Every material takes these from here, so nothing looks as if it came from another game: how dark and
how glossy a soaked surface gets, how bright the palest thing may be, and the colour of dirt and blood. Shader code
writes the name and share() puts the number in. Raise VERSION after a change: the import script then rebuilds its
materials (the editor's own are rebuilt when init_unreal.py's VERSION is raised)."""

VERSION = "1"

SHARED = {
    "Z1_WET_DARKEN": "0.62",                    # a soaked surface keeps this much of its colour
    "Z1_WET_GLOSS": "0.45",                     # and this much of its roughness
    "Z1_ALBEDO_MAX": "0.8",                     # nothing is whiter than old paint
    "Z1_DIRT": "float3(0.55, 0.47, 0.37)",      # dirt multiplies a colour by this
    "Z1_BLOOD": "float3(0.075, 0.005, 0.003)",
}


def share(code):
    for name, value in SHARED.items():
        code = code.replace(name, value)
    return code

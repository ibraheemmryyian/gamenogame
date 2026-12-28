# Graphics

Look only: nothing here changes the rules or the server. **Not compiled yet.**

## What it does

- Sun, moon, sky light and volumetric fog by the server's clock; clouds, rain and storms. The server has no weather,
  so it is worked out from the world seed and the clock, and every player sees the same.
- Colour grade, exposure, bloom, vignette and grain.
- Real materials for ground, walls, water and foliage, made by `Plugins/Z1Graphics/Content/Python/init_unreal.py`
  when the editor starts. Without them the flat placeholder colours stay.
- Our own trees (three levels of detail), bushes, ferns, rocks and grass, built in code (`Core/Rules/Z1Models`).
  The same file has the stand-in people, corpses, arms and cars (`Core/Z1Shapes.h`). A pack in a slot replaces ours.

## Speed

Defaults render at 67% and upscale (TSR), with medium shadows and no Lumen reflections below epic. Settings saved
before this keep their other choices but take the new render scale and shadows. `stat unit` or F3 shows the cost.

## Quality

Follows the menu's **Picture** setting (Low, Medium, High). Low turns off Lumen, volumetric fog and clouds.

## Console (the ` key in Play)

- `z1.Weather clear | cloudy | overcast | fog | rain | storm | auto`
- `z1.Hour 18.5` (looks only; `z1.Hour -1` follows the server again)
- `z1.Quality low | medium | high | epic` (empty follows the menu)

## Art slots

As in `docs/unreal/ASSETS.md`: `Content/Z1/Art/<Category>/` first, then `Content/Z1/Open/<Category>/`.

| Category | Names | Note |
|---|---|---|
| Ground | `M_ground_grass`, `_dirt`, `_asphalt`, `_pavement`, `_sand`, `_rock` | |
| Buildings | `M_wall_<type>`, `M_floor`, `M_door`, `M_glass` | world-aligned. `M_door` also paints roofs and rails |
| Trees | `SM_tree_pine`, `_fir`, `_broadleaf`, `_dead`, then `_01`.. | origin at the foot; resized to 15, 16.5, 12 and 9 m |
| Rocks | `SM_rock_01..` | resized to the map's rocks |
| Foliage | `SM_grass_01..`, `SM_fern_01..`, `SM_bush_01..`, `SM_pebble_01..`, `SM_deadfall_01..` | new names, not in ASSETS.md; used at their own size |

A pack's meshes keep their own materials and replace ours. Turn on Nanite for rocks and trees in the editor (select them, right-click,
Nanite, Enable). Restart Play after adding art.

Without a building type's own `M_wall_<type>`, four stand-ins are tried by colour: `M_wall_cabin` (wood),
`M_wall_apartment` (brick), `M_wall_house` (plaster), `M_wall_office` (concrete).

## For the lead, when merging

- `Plugins/Z1Graphics` turns on the editor's Python plugin for this project, with no change to `Z1.uproject`.
- For a packaged build add to `Config/DefaultGame.ini`: `+DirectoriesToAlwaysCook=(Path="/Game/Z1")`,
  `+DirectoriesToAlwaysCook=(Path="/Z1Graphics/Materials")` and
  `+DirectoriesToAlwaysCook=(Path="/Engine/EngineSky/VolumetricClouds")`.
- The sky, sun, fog and trees moved out of `World/Z1WorldActor` into this folder (the lead's table gives them to
  graphics). Materials and pack rocks are still swapped on the world actor from outside.
- The menu's own shadow, resolution, anti-aliasing and view distance settings are left alone.

## Photo materials

Ground and walls use `M_Z1_Photo` (one master, made by `init_unreal.py`) over the textures `Tools/import_art.py` brings
into `Content/Z1/Art/_Textures`. Colour, normal and roughness are needed; an `AmbientOcclusion` texture is used if it
was imported. The script ends by making that master itself, so no restart is needed. Which set goes on which slot is
`PhotoFor` in `Rules/Z1Surface.cpp`, the same as the script's tables (a test compares them).

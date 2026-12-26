# Graphics module (`godot/graphics/`)

How z1 looks in the Godot client: sun and moon with shadows, a sky that follows the server's clock, rain, light
haze, global illumination, ambient occlusion, reflections, bloom, tone mapping, colour grading, better materials for
the ground, buildings, trees, rocks and water, and picture presets from low to ultra.

## What it does

- **Day and night on the game clock.** `sky_clock.gd` is a port of the web build's `client/src/render/env.js`: the same
  hour keys (light colour and strength, ambient level, haze colour, exposure) and the same sun and moon path, so both
  clients show the same sky at the same moment. The hour comes from `Game.hour` and runs on between server updates.
- **Weather everyone shares.** Rain comes from the clock, exactly as `client/src/main.js` works it out
  (`noise2(h / 3.4, 7, seed)`, ported bit for bit from `shared/rng.js` and checked against it in
  `tests/test_graphics.gd`). Rain falls around the camera and stops at roofs; the ground, walls and trees darken and
  shine, puddles form on roads and tracks, water gets rain rings, the wind picks up and the clouds close in.
- **Sky.** `shaders/sky.gdshader`: blue by day, orange towards the sun at dusk, stars and a moon at night, drifting
  clouds that thicken with rain, and a ring of far hills on the horizon so the land seems to go on past the map's edge.
- **Long views.** Haze is light on purpose: on a clear day the far side of the map keeps most of its colour, so the
  whole map and the downtown skyline show from a hill. Heavy rain thickens it somewhat.
- **Materials.** One frame after the world is built, the module gives it new materials:
  - ground (`shaders/terrain.gdshader`): grass that changes across the fields, rock only on steep slopes, asphalt with
    white edge lines and a dashed centre line on straight streets, paving, gravel tracks, shore mud;
  - buildings (`shaders/facade.gdshader`, `shaders/glass.gdshader`): plaster, concrete, brick or cladding by wall
    colour, rain streaks, glass that mirrors the sky from afar and shows the rooms up close, and lights that come on room
    by room at dusk;
  - stand-in trees, rocks and water get wind sway, lichen and wet looks, and waves (the web build's own tree and rock
    models keep their own textured materials).
  When the web build's assets are on disk (`npm run assets`, Poly Haven textures, CC0), the ground and walls use those
  photo textures; without them, built-in patterns stand in. This module adds no asset files of its own.
- **Picture presets** (`graphics_quality.gd`): low, medium, high, ultra. They set shadow size and reach, soft shadows,
  ambient occlusion (SSAO), indirect light (SSIL and SDFGI on high and ultra), screen-space reflections, volumetric light
  shafts, anti-aliasing (TAA, FXAA or MSAA), upscaling (FSR 1 on low, FSR 2 above), render scale, detail distance and
  rain density. A first-time player gets a guess from their graphics card.

## Settings

If the HUD module's `GameSettings` autoload is there, its `quality` setting picks the preset (it knows low, medium and
high; please add **ultra** to its list), and its brightness and lower render scale are respected. Otherwise the preset
is saved in `user://graphics.cfg`. Other modules can change it with
`get_tree().get_first_node_in_group("graphics").set_quality("ultra")`.

## Trying the look

After `--` on the command line: `quality=low|medium|high|ultra`, `hour=18.5`, `rain=0.8` (0 to 1), `timescale=60`
(clock speed), together with the lead's `shot=... pos=... look=... frames=...`. For example, a rainy dusk on ultra:

    godot --path godot -- offline quality=ultra hour=18.8 rain=0.9

## Notes for other modules

- The module owns the only `WorldEnvironment` and the sun/moon light. If another module adds its own, this one turns it
  off and says so in the log.
- It takes over the world module's building materials through `WorldBuildings._mat` (the cache the world module reuses),
  so shells rebuilt later get them too. If that cache is renamed, it says so in the log and leaves buildings as they are.
- Tests: `godot --headless --path godot --script res://tests/run_tests.gd` runs `tests/test_graphics.gd` too.

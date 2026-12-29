# Frame budget: AMD Radeon 780M, 2560x1440

**Every number below is an estimate. Nothing here has been measured.** Type `z1.Profile` in the game to measure it:
it takes about a minute, and adds a table to `unreal/Saved/z1-frame-times.txt`. Do it standing downtown, in a forest,
with `z1.Weather rain` and `z1.Hour 22`, and among a crowd of zombies.

60 fps is 16.7 ms a frame. Default level: **High**, drawn at 67% and stretched to 1440p. Milliseconds of GPU time:

| Part | Downtown | Forest | Rain at night | Horde |
|---|---|---|---|---|
| City, ground, roads | 3.5 | 1.5 | 3.5 | 3.5 |
| Trees and plants | 0.5 | 5.0 | 0.5 | 0.5 |
| Sun shadows (to 110 m) | 1.5 | 2.5 | 0.8 | 1.5 |
| Bounced light (Lumen) | 4.0 | 3.5 | 4.0 | 4.0 |
| Clouds | 1.5 | 1.5 | 2.0 | 1.5 |
| Fog in the air | 0.8 | 0.8 | 1.2 | 0.8 |
| Lamps, rooms, place lights | 0.2 | 0.2 | 1.2 | 0.2 |
| Water | 0.2 | 0.2 | 0.2 | 0.2 |
| Rain, stars | 0.0 | 0.0 | 0.5 | 0.0 |
| People, zombies, animals | 0.3 | 0.5 | 0.3 | 3.0 |
| Upscaling to 1440p | 2.0 | 2.0 | 2.0 | 2.0 |
| Exposure, bloom, grade, blur | 0.8 | 0.8 | 0.8 | 0.8 |
| **Sum at 67%** | **15.3** | **18.5** | **17.0** | **18.0** |

Forest, rain at night and a horde come out over. The resolution governor (`Rules/Z1Budget`) is what closes the gap:
it lowers the picture to as little as 50% when frames run long, which by estimate takes the worst of these to about
16 ms. So High stays the default. A horde may also be short of processor time, which resolution does not help.

If the measurement says otherwise, turn these down first, in this order: shadow reach and tree draw distance
(`Z1SkyModule.cpp`, `Z1DressingModule.cpp`), cloud samples, then make Medium the default.

## Memory (models)

Estimates again. The art import caps body pictures and every normal map of people at 1024 and leaves faces at 2048
(`smaller` in `Tools/import_art.py`): about 200 MB of textures for all thirty people if every one is in view, against
about 400 MB without the cap. Characters and animals get three levels of detail, still models get lower levels too,
and nothing uses Nanite.

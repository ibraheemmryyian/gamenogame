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

## What to switch off first if frames are low

In this order, cheapest loss of looks first. The `z1.Profile` table says which are worth it.

1. Motion blur (the menu's own setting).
2. Shadows from room lights (`Rules/Z1Budget.cpp`, `RoomShadows`).
3. Cloud shadows on the ground (`Z1Lights.cpp`, the light function).
4. Fog in the air (`SetVolumetricFog`, `Z1SkyModule.cpp`).
5. See-through panes on city windows near the player (`Source/Z1/City`, the city's own).
6. Clouds (`r.VolumetricCloud 0`), or fewer samples.
7. Shadow reach and tree draw distance (`Z1SkyModule.cpp`, `Z1DressingModule.cpp`).
8. Make Medium the default.

No two materials were found doing the same job, and no extra texture reads worth removing. The lights outside this
folder already cast no shadows, apart from the player's own torch.

## Memory (art)

Added up from the files, not measured in Unreal. Everything loaded at once, with the sizes the art import holds
pictures to (`cap` in `Tools/import_art.py`):

| What | Pictures | Full size would be |
|---|---|---|
| All 22 zombies (faces 2048, the rest 1024) | 175 MB | 305 MB |
| All 8 survivors | 65 MB | 115 MB |
| 7 animals | 15 MB | 15 MB |
| Furniture, items, cars, props (colour 1024, bumps and shine 512; held items 1024) | 205 MB | 320 MB |
| Trees | 40 MB | 40 MB |
| 14 ground and wall photos (roughness and occlusion 1024) | 130 MB | 190 MB |
| **All of it** | **about 0.65 GB** | **about 1 GB** |

Meshes add under 100 MB. A horde of 40 zombies is about 330,000 triangles before the two lower levels of detail take
over further off. Downtown never needs all of it at once, so the smaller set, which is the default, should sit
comfortably in what a Radeon 780M borrows from a 16 GB laptop; on 8 GB it is worth measuring. `-z1fulltextures` on the
import's command line keeps full sizes.

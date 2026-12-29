# Wildlife

Animals, birds, what people left behind, blood, footprints, insects, and the quiet sounds of a place. **Not yet compiled in Unreal.**
The plan and the rules of play: `docs/plans/2026-12-28-living-world.md`.

| File | What |
|---|---|
| `Rules/Z1Wild` | where each animal and bird is between server messages, and how it holds itself |
| `Rules/Z1WildAir` | which small sounds and insects belong to a place, an hour and the weather |
| `Rules/Z1WildModels`, `Z1WildScenes`, `Z1WildShape` | the shapes, made in code |
| `Z1WildModule` | messages, the E key, drawing |
| `Z1WildMeshes` | shapes to static meshes, the material, finished animals |
| `Plugins/Z1Graphics/Content/Python/z1_wild.py` | the material. After changing it raise `REVISION` there and the `_r1` in `Z1WildMeshes.cpp` |
| `tools/lib/wild-sounds.mjs` | the sounds, written by `node tools/unreal-export-audio.mjs` |

Console: `z1.WildDemo 1` shows one of each animal walking and running in front of you, with a flock (only you see
them). `z1.Wild 0` hides everything here, to see what it costs. `z1.WildYaw` turns imported animals (default -90).

`sh tools/unreal-wild-preview/run.sh out.ppm 1500 700 beasts` draws the shapes without Unreal (needs g++). Its light is not the game's.

## What it costs

The shapes are worked out on another thread while the map loads and become meshes one a frame. At most 22 animals are
drawn, the nearest, each no further than it can be made out (a deer 170 m, a rat 40 m); shadows only close by. Sitting
birds are moved a few times a second, flying ones every frame.

## Keeping their distance

Plain shapes hold up from about 9 m, so no animal comes nearer than that: `SHY` in `shared/wildlife.js`. Set it to 0 when
better animals are in, and boar charge and dogs bite again.

## Better animals

The game's own rigged animals (`ArtSource/Animals`, made by `Tools/art/build_animals.py` from the measurements in
`Rules/Z1WildModels.cpp`) are imported to `Content/Z1/Art/Animals` and replace the code-made shapes. If Fab's Animal
Variety Pack is in the project (`/Game/AnimalVarietyPack`), its animals are used first and ours fill what it lacks.
Meshes are found by the words in their names: stag, doe, pig or boar, fox, wolf or dog, rabbit, rat. Each needs an
idle, a walk and a death animation (a name with "die" or "death"). Birds are still made by code. Never commit the
pack: the repository is public.

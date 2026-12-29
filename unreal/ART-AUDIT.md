# What you see, and how good it is (2026-12-29)

Nothing here has been compiled or imported in Unreal yet. "Checked" means rendered outside Unreal.

## Real models now (checked, in the repository, picked up by `Tools/import_art.py`)

| What | Source | Note |
|---|---|---|
| Weapons and tools in hand | scanned CC0 models | the carbine is a Kriss Vector with the stock cut off |
| Your own arms and hands | Rocketbox arms, posed round each item | they ride with the item; fingers do not move on their own |
| Food, medicine, ammo box and other loot | scanned CC0 | lies on the ground as itself, small things scaled up to be seen |
| Survivors, zombies, bodies | Rocketbox avatars, 30 of them (22 zombies, 8 survivors, some heavier or thinner) | 2048 px faces, shine maps, torn wounds, scratches and clouded eyes on zombies. Still plainer than a paid pack up close: simple hair, stiff clothes |
| Barriers, hydrants, bins, bags, junk, meter boxes, air conditioners, manholes | scanned CC0 | |
| Trees | trunks and limbs from scanned trees, crowns as photographs of their own leaves | 9 kinds, 3,000 to 4,500 triangles each, about 18,000 in the world: check the frame rate |
| Room furniture: chairs, tables, sofas, armchairs, shelves, cupboards, desks, carts, bed frames, cookers, TVs, tills, crates, barrels, pictures, ceiling lamps, pot plants, a wheelchair | scanned CC0, fitted into the space the game blocks | `Tools/art/build_furniture.py`; shelves come empty, unlike the stand-ins |
| House, steel and inside doors | leaves cut from scanned CC0 facades | `Tools/art/build_doors.py` |
| Drop helicopter and supply crate | helicopter made by `Tools/art/build_heli.py`, crate a scanned CC0 one with its own lid | good from the ground; not a scan |
| Fire escapes and street lamps | fire escapes assembled from a scanned CC0 one, lamps made by code with more shape | `Tools/art/build_street.py` |
| Built logs, their sawn ends, stakes and spikes | made by `Tools/art/build_wood.py` | logs keep the photographed bark |
| Rubble, sandbags, bow, arrows, molotov, pill bottles, nails, cloth, jerky, suppressor, plank | made by `Tools/art/build_made.py` | good at game distance, not scans |
| Cars | a scanned car under a tarpaulin, and four kinds made by `Tools/art/build_cars.py`, each weathered, crashed and burnt out, with insides showing through broken windows | plainer than a bought car up close; see FAB-PACKS.md |
| Rocks, grass, ferns, bushes, pebbles, dead wood | scanned CC0, trimmed hard | check the frame rate |

## Still a stand-in

| What | Today |
|---|---|
| The eight outer places | 19 props made by `Tools/art/build_places.py` (crashed plane, excavator, motel sign, chimney, tractor, water tower and more) | simple shapes with weathered paint; good from a few metres off, plain up close |
| Animals | our own rigged meshes with painted fur (stag, doe, boar, rabbit, fox, dog, rat), seven movements each. Smoother and stiffer than scanned or bought ones; the Fab animal pack (FAB-PACKS.md row 6) is still better. Birds are made by code |
| Herbs in the pack | simple shapes |
| Traffic signals, shop doors, balconies, roof gear, news boxes, pallets | made by the downtown code |
| Walls, floors and windows away from the block | flat boxes with photo textures |
| Things you build: walls, fires, metal and cloth parts | simple shapes (building task) |
| Lockbox | simple shapes |
| Hospital beds, kitchen units, fridges, baths, toilets, basins, radiators, rugs, curtains | made by the downtown code; no free scan found for these |

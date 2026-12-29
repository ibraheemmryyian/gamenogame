# Downloads only you can make

Each needs your Epic account, so it is your step. Ranked by how much each would change the look. The game already has
free scanned models for most things (see CREDITS-assets.md), so this is only where they are weak or missing.

| # | What | Improves | Price | Read on |
|---|---|---|---|---|
| 1 | [City Sample Vehicles](https://www.fab.com/listings/2909157b-ddfa-4cef-a925-69dc2467021f) | **the cars**, today one scanned car under a tarpaulin and plain cars made by a script | free, Unreal only | [CG Channel](https://www.cgchannel.com/2022/04/download-epic-games-free-city-sample-assets-for-ue5/); the Fab page did not load for me |
| 2 | [City Sample Crowds](https://www.fab.com/listings/903037e9-e1ac-4f41-96e8-1683c6fa7ad4) | **people**: photo-real bodies, heads, hair and clothes made from MetaHumans. Much heavier than ours, and needs our movements moved onto them, which I have not done | free, Unreal only | [CG Channel](https://www.cgchannel.com/2022/04/download-epic-games-free-city-sample-assets-for-ue5/); the Fab page did not load for me |
| 3 | [Decayed Zombies Pack](https://www.fab.com/listings/e0840ca2-3698-4e02-a1eb-7703639c077b) | five more detailed zombies (8,000 to 16,000 polygons, 4K textures) | paid, price not shown to me | its page. Uses Epic's skeleton, so our zombie movements would have to be moved over by hand |
| 4 | [Bricks Rubble](https://www.fab.com/listings/ca994674-c975-4d18-beee-214543276be6) and [Sandbag Pile](https://www.fab.com/listings/5bb343d3-f805-4a3b-bced-d3cb7e5692e2) | rubble and sandbags as real scans; ours are built by script | free | their pages |
| 5 | [Megaplants: Baltic Pine](https://www.fab.com/listings/a2b04e81-5075-479f-a9d2-4940022f330a) | a richer pine than our trimmed scan | free | its page. It needs Nanite Foliage, which Epic calls experimental. It may be too heavy for the laptop's chip |
| 6 | [Animal Variety Pack](https://www.fab.com/listings/2dd7964c-a601-4264-a53d-465dcae1644c) | **better animals** than our own (made by a script, smooth and simply moved): a stag, a doe, a pig (as the boar), a fox and a wolf (as the dogs), all with movement. Its crow is not used yet | free when I looked on 28 Dec 2026 | its page. Leave it where Fab puts it (`Content/AnimalVarietyPack`): the game looks there by itself, and uses its animals before ours |

Outside Fab I found no free zombies, people or cars of top quality that may go in a public repository. Our people and
zombies are Microsoft's Rocketbox avatars: properly rigged and free, but plainer than a paid pack or MetaHumans.
Unreal's own MetaHuman Creator is also free to use ([licence](https://www.metahuman.com/license)) if you would rather
make survivors by hand; they are heavy for a laptop's built-in graphics.

## How

1. In the Unreal editor open the **Fab** window, sign in, and add the item to the project.
2. Move it **inside the editor** (not in Explorer) into the slot, under `Content/Z1/Art/`. If our model is already
   there, delete ours first. The import script keeps anything in a slot that it did not put there.
3. Play.

| Item | Slot |
|---|---|
| Vehicles | `Vehicles/SM_car_sedan`, `SM_car_hatch`, `SM_car_van`, `SM_car_pickup` (4.65, 4.05, 5.1 and 5.45 m long, facing +X) |
| Bricks Rubble | `Props/SM_rubble_01` |
| Sandbag Pile | `Props/SM_sandbags` |
| Baltic Pine | `Trees/SM_tree_pine_01` |

City Sample's cars have separate moving parts. Each needs turning into one static mesh first: drop it in a level,
select it, and use **Convert to Static Mesh**. If that fights you, add the pack and tell me.

## Licence

Fab content goes under the [Fab Standard License](https://www.fab.com/eula) or the licence its page names: you can
ship it inside the game, but not hand the files out. This repository is public, so **never commit them**
(`unreal/Content/.gitignore` already keeps them out).

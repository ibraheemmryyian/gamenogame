# Downloads only you can make

Each needs your Epic account, so it is your step. Ranked by how much each would change the look. The game already has
free scanned models for most things (see CREDITS-assets.md), so this is only where they are weak or missing.

| # | What | Improves | Price | Read on |
|---|---|---|---|---|
| 1 | [City Sample Vehicles](https://www.fab.com/listings/2909157b-ddfa-4cef-a925-69dc2467021f) | **the cars**, today all the same scanned car under a tarpaulin, stretched four ways | free, Unreal only | [CG Channel](https://www.cgchannel.com/2022/04/download-epic-games-free-city-sample-assets-for-ue5/); the Fab page did not load for me |
| 2 | [Bricks Rubble](https://www.fab.com/listings/ca994674-c975-4d18-beee-214543276be6) | the broken brick on the ground, today made by code | free | its page |
| 3 | [Sandbag Pile](https://www.fab.com/listings/5bb343d3-f805-4a3b-bced-d3cb7e5692e2) | the sandbag positions, today made by code | free | its page |
| 4 | [Megaplants: Baltic Pine](https://www.fab.com/listings/a2b04e81-5075-479f-a9d2-4940022f330a) | the pines, today made by my script | free | its page. It needs Nanite Foliage, which Epic calls experimental. It may be too heavy for the laptop's chip |
| 5 | [Decayed Zombies Pack](https://www.fab.com/listings/e0840ca2-3698-4e02-a1eb-7703639c077b) | five more detailed zombies (8,000 to 16,000 polygons, 4K textures) | paid, price not shown to me | its page. Uses Epic's skeleton, so our zombie movements would have to be moved over by hand |
| 6 | [Animal Variety Pack](https://www.fab.com/listings/2dd7964c-a601-4264-a53d-465dcae1644c) | **the animals**, today shapes made by code: a stag, a doe, a pig (as the boar), a fox and a wolf (as the dogs), all with movement. Its crow is not used yet | free when I looked on 28 Dec 2026 | its page. Leave it where Fab puts it (`Content/AnimalVarietyPack`): the game looks there by itself |

No free source I found has zombies, people or cars of top quality. Our people and zombies are Microsoft's Rocketbox
avatars: properly rigged and free, but plainer than a paid pack.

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

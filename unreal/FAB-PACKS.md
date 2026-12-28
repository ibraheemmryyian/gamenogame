# Free Fab downloads only you can make

Each needs your Epic account, so it is your step. Best first. All are single street props by Quixel Megascans.
The listings showed them as **Free** when read on 2026-12-28 (some stored copies date from October 2026).

| # | Listing | Improves | Object size | Move it to `Content/Z1/Art/Props/` as |
|---|---|---|---|---|
| 1 | [Bricks Rubble](https://www.fab.com/listings/ca994674-c975-4d18-beee-214543276be6) | the broken brick lying around the block | 0.55 x 0.78 x 0.18 m | `SM_rubble_01` |
| 2 | [Trash Bag](https://www.fab.com/listings/fb92e2f3-efaf-457d-873a-d25eaf6e42b6) | the rubbish bags on the pavement | 0.41 x 0.73 x 0.61 m | `SM_trashbag_01` |
| 3 | [Concrete Barrier](https://www.fab.com/listings/744d1b41-3633-4bc4-8bda-a389eed26de1) | the road blocks | 0.49 x 1.7 x 0.65 m (ours is 2.4 m long, so expect small gaps) | `SM_road_barrier` |
| 4 | [Fire Hydrant](https://www.fab.com/listings/3db88dde-1d41-4905-adca-a22832738e68) | the hydrants | 0.47 x 0.42 x 0.79 m | `SM_hydrant` |
| 5 | [Sandbag Pile](https://www.fab.com/listings/5bb343d3-f805-4a3b-bced-d3cb7e5692e2) | the sandbag positions | 0.61 x 0.59 x 0.59 m | `SM_sandbags` |

Fab's pages show the object's size, not the download size. Where Fab asks for a quality, take the middle one:
the laptop's graphics chip is small.

## How

1. In the Unreal editor open the **Fab** window, sign in, and add each one to the project.
2. In the Content Browser drag its static mesh into `Content/Z1/Art/Props/` (**Move here**) and rename it as above.
   Move and rename inside the editor, not in Explorer.
3. Play. The game uses whatever is in a slot and draws its own shape for the rest. If one faces the wrong way, say so.

## Licence

The listings leave the licence field blank. Epic's [announcement](https://forums.unrealengine.com/t/megascans-starter-content-on-fab/2255322)
puts Megascans under the [Fab Standard License](https://www.fab.com/eula): you can ship them inside the game, but not
hand the files out. This repository is public, so **never commit them** (`unreal/Content/.gitignore` already keeps them out).

## Skipped for now

- **City Sample Buildings:** its page shows no price or size, and its wall modules have no place in our buildings.
- **Game Animation Sample:** free, but made for Epic's skeleton. Our people would need the moves transferred by hand.
- **Zombie packs:** not needed. Ten zombies are already in the repository.

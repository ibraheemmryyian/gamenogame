# Art assets in the Unreal client: folders, names, code hookup, budget, sources

A plan, written 2026-12-26 against `claude/z1-unreal-main` at `5c880a3`. Nothing here is built or tested in Unreal yet.
Only licensed art. Nothing taken from another game.

## Read this first: the repository is public

The Fab Standard License (Megascans and most Fab packs) lets you ship assets inside the game and share them with
collaborators through a **private** repository, not hand them out on their own. Committing them to this public repository
would do that. So `unreal/Content/.gitignore` keeps everything out of git except `Data/` and `Z1/Open/`.

- Stay public: licensed art lives only on the build PC. Back it up.
- Or make the repository private (the owner's setting), then commit art with Git LFS
  (GitHub Free includes 10 GB storage and 10 GB transfer a month).

## Folders

```
unreal/Content/
  Data/                 game data (exists)
  Z1/Art/<Category>/    what the game loads, named by slot. Licensed or bought. Not in git.
  Z1/Open/<Category>/   the same names, CC0 or our own. In git.
  (anywhere else)       packs as Fab downloads them. Not in git.
```

Categories: `Trees Rocks Foliage Props Ground Buildings Timber Weapons Vehicles Characters Zombies Anims`.

To use a downloaded asset, **move it inside the Unreal editor** (not in Explorer, which breaks its references) into
`Z1/Art/<Category>/` and rename it to the slot name. The code looks in `Z1/Art`, then `Z1/Open`, then draws today's
placeholder shape, so the game always runs with any slot empty.

## Slot names

`SM_` static mesh, `SK_` skeletal mesh, `A_` animation, `M_` or `MI_` material. Variants end `_01`, `_02`, ...

| Category | Names | Size at scale 1 (match it, or the look won't match the server) |
|---|---|---|
| Trees | `SM_tree_pine_01`, `SM_tree_fir_01`, `SM_tree_broadleaf_01`, `SM_tree_dead_01` | origin at the foot; pine about 15 m, fir 16.5 m; slim trunk (about 0.4 m) |
| Rocks | `SM_rock_01..03` | about 1.6 x 1.0 x 1.3 m |
| Props | `SM_street_lamp`, `SM_hydrant`, `SM_trash_can`, `SM_trashbag`, `SM_road_barrier`, `SM_searchlight` | lamp 6 m, hydrant 0.75 m, can 1 m, bag 0.5 m, barrier 2.4 m long; faces +X |
| Ground | `M_ground_grass`, `_dirt`, `_asphalt`, `_pavement`, `_sand`, `_rock` | UVs repeat every 4 m |
| Buildings (first) | `M_wall_<type>`: hospital office apartment store hardware gas police barracks warehouse tower highrise house cabin barn; `M_floor`, `M_door`, `M_glass` | world-aligned materials, because walls are stretched boxes |
| Buildings (later) | `SM_wall`, `SM_wall_window`, `SM_wall_doorway`, `SM_door`, `SM_floor` | 1 m wide, 3.2 m high, 0.2 m thick; door 2.2 m; window from 0.9 to 2.3 m |
| Downtown walls | `M_city_brick`, `M_city_concrete`, `M_city_stucco`, `M_city_ribbed` | made by `import_art.py`; tint and dirt come from the mesh (UV1 to UV3) |
| Downtown pieces | in Buildings: `SM_fire_escape`, `SM_window_ac`, `SM_balcony`, `SM_blade_sign`, `SM_billboard`, `SM_control_tower_cab`, `SM_mill_chimney`, `SM_roof_windsock`, `SM_quarry_hopper`, `SM_fence_log`, `SM_fence_concrete`, `SM_fence_scrap` (1 m wide, 2.6 m high), `SM_roof_ac`, `SM_water_tank`, `SM_door_shop`, `SM_door_panel`, `SM_door_steel`; in Props: `SM_skid_marks`, `SM_ground_stain`, `SM_glass_spill`, `SM_luggage`, `SM_bedding`, `SM_campfire`, `SM_canopy`, `SM_barricade_heap`, `SM_graffiti`, `SM_missing_posters`, `SM_memorial`, `SM_covered_bodies`, `SM_police_tape`, `SM_shell_casings`, `SM_wheelie_bin`, `SM_payphone`, `SM_shop_vending`, `SM_dropped_goods` (on open ground nothing over 34 cm, on a wall nothing deeper than 45 cm), `SM_traffic_signal`, `SM_kerb`, `SM_manhole`, `SM_news_box`, `SM_pallet`, `SM_rubble`, `SM_papers`, `SM_street_junk`, `SM_leaning_junk`; the whole list is `Table` in `Source/Z1/City/Rules/Z1CityKit.cpp` | a mesh in a slot replaces ours; faces +X, origin at the foot or at the wall it hangs on |
| Furniture | the server's 27 models as `SM_<model>` (`SM_bed_hospital`, `SM_desk_office`, `SM_sofa`, `SM_shelf_metal` ...), and ours: `SM_kitchen_unit`, `SM_fridge`, `SM_bathtub`, `SM_toilet`, `SM_basin`, `SM_rug`, `SM_picture`, `SM_ceiling_lamp`, `SM_radiator`, `SM_curtain`, `SM_door_inner`, `SM_wall_life`, `SM_floor_life`, `SM_wall_heap` | stays inside the metre the server blocks, or it pokes through walls; faces +X, origin at the foot |
| Timber | `SM_log`, `SM_plank`, `SM_stake` | sizes from `shared/timber-spec.json` |
| Weapons | `SM_<item id>` (`SM_pistol`, `SM_rifle`, `SM_axe` ...), ids as in `shared/items.js` | grip at origin, pointing +X; socket `Muzzle` on guns |
| Vehicles | `SM_car_sedan`, `SM_car_hatch`, `SM_car_van`, `SM_car_pickup` | length 4.65 / 4.05 / 5.1 / 5.45 m, height 1.45 / 1.49 / 2.02 / 1.8 m |
| Characters | `SK_survivor_01..05` | about 1.75 m, on the UE5 mannequin skeleton |
| Zombies | `SK_zombie_01..10` | the same skeleton |
| Anims | `A_<survivor or zombie>_<state>` | states follow `Core/Rules/Z1Constants.h` (`Anim`, `Zs`, `Zt`) |

One shared skeleton means one set of animations drives every character. Prefer packs that say "Epic skeleton".

## Code hookup (for the folder owners)

1. **Lead, `Core/Z1Art`:** add `UStaticMesh* Slot(Category, Name)` (and the same for skeletal meshes and materials):
   check `/Game/Z1/Art/<Category>/<Name>` then `/Game/Z1/Open/<Category>/<Name>` with
   `FPackageName::DoesPackageExist`, `LoadObject` if found, else null. Variants: try `_01` to `_10`.
2. **Lead, `Core/Z1Art`:** `Instances()` and `Part()` always paint a flat colour over the mesh. Real art needs a path
   that keeps the mesh's own materials.
3. **Lead, `Config/DefaultGame.ini`:** add `+DirectoriesToAlwaysCook=(Path="/Game/Z1")`. Assets loaded by name are
   otherwise left out of the packaged game.
4. **World:** `BuildTrees` (today a cylinder plus a cone or sphere: a real tree is one mesh at `(X, Y, Z)`, scale `S`,
   yaw `Rot`, one instanced component per variant, picked by `hash32(id, 5)` as the web game does),
   `BuildRocksAndProps`, `BuildFences`, `BuildBuilding` (materials first), `Z1Terrain` (materials; the mesh has no
   tangents, so add them or use world-aligned normals).
5. **Zombies, `Z1HordeActor`:** three tiers. Nearest few dozen: skeletal meshes with animation. Middle: instanced
   static meshes with baked vertex animation (the engine's AnimToTexture plugin). Far crowds: simple static instances.
   How many of each fit is something to measure on the PC.
6. **Player, Vehicles, Building:** look up their slots the same way.

## Budget

Size is not a tight limit (the owner said the game may be well over 8 GB), so favour quality: full-resolution source
meshes and textures wherever they show.

| What | Target | Limit |
|---|---|---|
| Packaged game, zipped download | 20 GB (first test: whatever it takes to look right) | 30 GB |
| `Content/` on the build PC | 60 GB | 100 GB |
| Textures: characters, zombies, hands, weapons, buildings, ground, tree bark and leaves | 4096 px | 8192 px only where a 4096 px one visibly blurs up close |
| Textures: small props and clutter | 2048 px | 4096 px |
| Near zombie or survivor | 50k triangles | 80k |
| Held weapon | 40k triangles | 80k |

These are proposals to measure against, not measurements. What limits quality in play is video memory and frame rate,
not download size: check both on the PC, and if either suffers, lower texture sizes by texture group in the editor (the
source files stay as they are). Zombie triangles matter most, because many are on screen at once.
In the editor, right-click a folder then **Size Map** shows what it costs. After packaging, check that unused pack files
didn't ship. Check free disk space before downloading large packs.

Nanite suits rocks, buildings and props. Epic's page for Nanite Foliage (read for 5.9) calls it experimental, so measure
forest frame rate before relying on it.

## Sources (read 2026-12-26)

| Source | For | Licence | Price |
|---|---|---|---|
| [Megascans on Fab](https://cgchannel.com/2026/11/epic-has-made-megascans-free-again-for-good-this-time) | photoscanned ground, rocks, plants | [Fab Standard](https://www.fab.com/eula) | free (Epic says for good); needs an Epic account |
| [Poly Haven](https://polyhaven.com/license) | textures, models, skies | CC0 | free |
| [ambientCG](https://docs.ambientcg.com/license) | surface materials | CC0 | free |
| [Game Animation Sample](https://www.fab.com/listings/880e319a-a59e-4ed2-b268-b32dac7fa016) | human movement animations | Fab (listing page shows no licence line) | free |
| [Zombies Modular Four Pack](https://www.unrealengine.com/marketplace/en-US/product/zombies-modular-four-pack) | zombies | check on Fab | $71.49 on a stored copy of the old store page; check on Fab |
| [Decayed Zombies Pack](https://www.fab.com/listings/e0840ca2-3698-4e02-a1eb-7703639c077b) | 5 zombies, Epic skeleton | check on listing | not readable |
| [Mixamo](https://community.adobe.com/questions-696/mixamo-faq-licensing-royalties-ownership-eula-and-tos-589400) | animations | free to ship; raw files may not be shared | free |

Building kits and a realistic conifer forest still need picking: Fab listing prices could not be read from the cloud.
[Synty](https://syntystore.com/products/polygon-apocalypse-pack) ($349.99) and
[Quaternius](https://quaternius.itch.io/stylized-nature-megakit) (CC0) are low-poly styles, not a realistic look.
Signing in to Fab, accepting licences and paying are the owner's to do.

## Licence record

For every asset moved into `Z1/`, add a line to `unreal/CREDITS-assets.md`: slot, asset name, author, link, licence,
price, date. CC BY assets also need their credit in the game.

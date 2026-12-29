# z1 in Unreal Engine 5.8 (C++)

The Unreal client, being ported from the Godot client on `claude/z1-godot-main`. It talks to the same Node server as the web game, with the same messages and the same rules. **`server/` and `shared/` are the truth.** One change from here: on this branch `shared/worldgen.js` wears the hills with rain erosion (`shared/erosion.js`), and `Content/Data` is exported from it.

**State: not yet compiled.** The cloud workspaces have no Unreal. Only the plain C++ rules are built and tested there (`sh unreal/Tests/run.sh`).

**Which commit to build, with exact steps: [BUILD.md](BUILD.md).**

## Open and build it on Windows

1. Install **Visual Studio 2022 17.14 or newer** (or Visual Studio 2026), with the workloads **Desktop development with C++**, **Game development with C++** and **.NET desktop development**, plus a **Windows 10 or 11 SDK** (10.0.22621 or newer). The compiler must be MSVC 14.44 or newer; **14.51 does not work with Unreal 5.8**, 14.50 is the recommended one.
2. Get the code: `git fetch` then `git checkout claude/z1-unreal-main` and `git pull`.
3. Start the server in the repository folder: `npm install` (first time) then `npm start`. Start it from this branch: a server from `main` has the old hills, and you would float above or sink into the ground.
4. Double-click `unreal/Z1.uproject`. Say **Yes** when it offers to rebuild the `Z1` module. The first build takes a while.
5. If it only says the module could not be compiled: right-click `Z1.uproject`, choose **Generate Visual Studio project files**, open the `.sln`, build **Development Editor / Win64**, and send the first error from the Output window.
6. In the editor press **Play**. The map is empty until then: everything is spawned from C++. In the editor Esc stops the game, so press **P** for the menu.

The map is 2,048 m a side. A game saved on the older 1,536 m map is renamed to `*.old` when the server starts, and a new world begins.

To join another server or set a name, add to the command line (Editor Preferences > Level Editor > Play > Additional Launch Parameters, with Standalone Game): `-server=ws://host:3000/ws -name=Ana -password=...`. `-offline` starts without a server. Or write `unreal/z1.cfg` with `server=ws://...` and `name=...` lines. To measure speed, open the console (the ` key) in Play and type `z1.Bench`: it looks round from six places and writes `unreal/Saved/z1-benchmark-<date>.txt`. F3 shows frame rate and frame time; a gamepad works (the right stick turns the camera).

## Work animations

Felling, splitting, cutting, sharpening, hammering, shouldering, laying, dropping, throwing, taking back, crafting (wood is hewn, metal hammered), searching, picking up, reloading, melee, pushing doors, pulling things down, butchering, bandaging, lobbing and fitting parts are procedural, so they play on the placeholder shapes with no art. On imported survivors the gesture is laid over the walk or idle clip bone by bone (`Player/Z1SurvivorPose`, `z1.PoseSkeleton 0` turns it off; a body whose bones do not check out, or a pose that comes out broken, plays its clip alone and says so once in the log). **Not yet compiled or seen in the editor.**

A standing tree shows the cut, creaks and leans, and falls the way it was cut (the server sends how much is left; `Player/Rules/Z1Fell`). An axe or blade that lands near the edge skids off; square on, it sticks and is tugged free (damage is the same either way). Windows are vaulted hands first, watchtowers climbed hand over hand, a sled is hauled with the rope behind you, and a shove goes out with both arms. Two players can carry one log: walk up to someone with a log on their shoulder and press E to take the far end, E again or G to let go. The log stays theirs, weighs half as much, and drops to them alone if you part by more than a few metres.

- Poses, timing, impact moment, sounds and camera feel: one block per action in `Source/Z1/Player/Rules/Z1Gesture.cpp`. `Z1Rig.cpp` turns hand targets into the jointed third person body.
- What starts them: `Game.OnSent` (every message this client sends), and for other people the snapshot's animation byte, `swing` and `timber` messages.
- `Game.LocalImpactAt` holds your own `chop`, `hammer` and `place` sounds until the tool lands.
- The "Head bob" setting scales the camera motion; 0 turns it off.

## Real art (people, weapons and hands, props, cars, plants, surface textures): the order of steps

After each pull, in this order. Nothing needs a click.

1. **Build** the editor target, so the project opens with no rebuild prompt:
   `"<engine>\Engine\Build\BatchFiles\Build.bat" Z1Editor Win64 Development -Project="<repo>\unreal\Z1.uproject" -WaitMutex`
2. **Import** (the editor opens, imports, makes the materials and closes by itself):
   `UnrealEditor.exe "<repo>\unreal\Z1.uproject" -ExecutePythonScript="<repo>\unreal\Tools\import_art.py" -unattended -stdout`
3. **Read** `unreal/Saved/z1-art-import.txt`. Its last line starts `Z1 ART IMPORT:` and counts what was imported and what failed.
4. **Play or take pictures** (`-game` works straight after step 2; no second editor start). For zombies with no horde nearby add `-hordedemo=40`.

Expect the first import to take 20 to 40 minutes and about 3 GB of disk (imported assets and the editor's cache of built
pictures and shaders); a later one redoes only what changed and should take a few minutes, mostly the editor opening.
These are estimates: the report's `TIME` line says what it really took. Pictures are held to sizes a built-in graphics
chip can share (`Source/Z1/Graphics/BUDGET.md`); add `-z1fulltextures` to the line for full size.

In an open editor, step 2 is **Tools > Execute Python Script** with Play stopped. Without the import the game draws the placeholder shapes. If people face the wrong way, set `z1.ArtYaw` (default -90) in the console.

Surface textures go to `/Game/Z1/Art/_Textures/T_<asset>_2K_JPG_{Color,NormalDX,Roughness,AmbientOcclusion}` (2048 px, DirectX normals; occlusion only where the set has one). Which asset goes on which wall and ground slot is the table in the script; `Plugins/Z1Graphics/Content/Python/z1_surface.py` shades them.

What is real art and what is still a stand-in: [ART-AUDIT.md](ART-AUDIT.md). Downloads only the owner can make: [FAB-PACKS.md](FAB-PACKS.md).

## Buildings, inside and out

The console variable `z1.City` is read when Play starts: `0` the old plain boxes, `1` only the first finished block (buildings 4 to 7) among plain ones, `2` (default) every building on the map. Looks go by a building's type and how many of its type come before it, never by its place, so the map can grow: six kinds of apartment house, four kinds of shopfront, three of office, and houses, cabins, barns, barracks, warehouses, fuel stations and towers. Places outside town change that by `Building::Site` (`Settle` in `City/Rules/Z1CityPlan.cpp`): the airfield's hangars and control tower, the ironworks' mill, the motel, the landing, the quarry, Kestrel Station, Millbrook, and the older farms and camps. Fences are drawn here too, by whose they are. The log line `z1 city: ...` says how many pieces were made and whether the materials were found. They are made, like the other graphics materials, a few seconds after the editor opens; `import_art.py` then adds photo brick, concrete, plaster and metal under the same paint and dirt. After changing shader text in `z1_city.py`, raise `REVISION` there and in `City/Z1CityModule.cpp`.

`City/Rules/Z1CityStory.cpp` puts scenes on walls, round cars and in the street: camps, looted shops, barricades, crashes, the covered dead. Every building and car gets at most a few, chosen from what it is, and `city_test.cpp` checks that none blocks a walkable cell. `City/Rules/Z1CityLives.cpp` does the same indoors: each flat has one of ten households, a house is all one.

`City/Rules/Z1CityBreak.cpp` moves the outside doors (they swing on `edge`, shake on the `door_bash` sound, and fall or hang when an `edge` says `why: door`) and bursts panes on `why: glass`. Glass on the ground follows from the broken edge itself, so it is there after rejoining. A broken door is not: the server's welcome does not say which open doors are broken, so after rejoining it stands open instead.

Rooms are drawn whatever `z1.City` says: `City/Rules/Z1CityRooms.cpp` repeats `shared/building.js` draw for draw, so every desk and bed stands where the server blocks the way (the log says how many: `z1 city: N pieces of furniture placed`). Change both together; `unreal/Tests/city_test.cpp` compares them. Storeys are built as the viewer comes within 26 m, one a frame, and put away later.

For pictures of the first block, run the game with `-game -z1bench -z1shots`: it saves one picture per view, eight of them of buildings 4 to 7, to `unreal/Saved/Screenshots/z1-<view>.png`, writes the frame rates to `unreal/Saved/z1-benchmark-<date>.txt` and quits.

`tools/unreal-preview/run.sh` draws the same meshes with the same shader text, without Unreal (needs clang). Its light, ground and cars are stand-ins.

## Who owns what

Edit only your own folders. Each task branches off `claude/z1-unreal-main` as `claude/z1-unreal-<name>`; the lead merges. Never merge into `main`.

| Path | Owner | Scope |
|---|---|---|
| `Source/Z1/Core`, `Net`, `World`, `Config/`, `Z1.Build.cs`, `Z1.uproject`, `tools/unreal-export.mjs`, `tools/export-world.mjs`, `Content/Data/` (top level and `world/`) | lead | session state, server link, map rules, terrain, trees, buildings, sky |
| `Source/Z1/Player` | player task | the local pawn (movement and prediction, cameras, first person), combat and weapons, **other players and NPCs** (`Net.OnActors`) |
| `Source/Z1/Building`, `Vehicles`, `Loot` | building task | blueprints and structures, timber (`z1::TimberHook`), cars, loot on the ground, corpses |
| `Source/Z1/Graphics` (new), and the sky, sun, fog and foliage now in `World/Z1WorldActor.cpp` | graphics task | lighting, sky, weather, foliage. Tell the lead before changing other parts of `World` |
| `Source/Z1/Events` (new) | the "everything left" task | world events, server joining, gaps nobody else has |
| `Source/Z1/City` (new), `Plugins/Z1Graphics/Content/Python/z1_city.py`, `tools/unreal-preview` | downtown task | the outsides of all buildings, what rooms are lined and furnished with, stairs and railings, kerbs, street clutter. The plain walls and floors behind them stay in `World/Z1Buildings.cpp` |
| `docs/unreal/ASSETS.md`, `unreal/Content/Z1/`, `ArtSource/`, `Tools/`, `Source/Z1/Art`, `CREDITS-assets.md` | assets task | art. The repository is public: only CC0, MIT (with its notice) or our own files may be committed |
| `Source/Z1/Wildlife` (new), `Plugins/Z1Graphics/Content/Python/z1_wild.py`, `tools/lib/wild-sounds.mjs`, `tools/unreal-wild-preview` | living world task | animals, birds, camps and graves, blood, insects, the quiet sounds of a place. See its `OWNER.md` |
| `Source/Z1/Zombies`, `UI`, `Audio` | zombies task | the horde (`Net.OnZombies`, `OnSwarm`), HUD, menus, map, chat, all sound |

## How the folders meet

Folders do not include each other. Each has one (or more) `AZ1ModuleActor` subclass (`Core/Z1ModuleActor.h`): the game mode finds and spawns every one by itself, so nothing shared needs editing. Explosions, fires, blood and other people's tracers are drawn by `World/Z1Effects` (lead); don't draw them a second time. Order: Platform 5, City 9, World 10, Effects 15, Building 20, Vehicles 30, Loot 40, Zombies 50, Player 60, UI 80, Audio 90.

- `UZ1GameSubsystem` (`Core/Z1GameSubsystem.h`): the map rules (`Rules()`), map data (`Data()`), server state (`You`, `Hour`, `Cards`), shared tables (`Tables`, `Item()`, `HeldItem()`), and events (`OnMessage`, `OnEdgeChanged`, `OnYouChanged`, `OnToast`, `OnLocalSound`...). Bind in `InitModule`.
- `Send(type, body)` sends to the server. `Interact`, `Melee` and `Prompt` ask the folders in order, so the player can use E and the axe without knowing about doors or timber, and the HUD can show the prompt.
- `UZ1NetSubsystem` (`Net/Z1NetSubsystem.h`): binary snapshots (`OnZombies`, `OnActors`, `OnSwarm`) and `OnStatus`.
- `AZ1PlayerPawnBase` (`Core/Z1PlayerPawnBase.h`): the player folder derives its pawn from it. Others read `Game.LocalPlayer` (position, yaw, view ray, held item). With none, you fly a free camera.
- `Core/Z1Art.h`: placeholder shapes and flat colours. `Core/Z1Coords.h`: **use it for every conversion** between game space (metres, +y up) and Unreal (cm, +z up).
- Keys are plain action mappings in `Config/DefaultInput.ini` (`Interact`, `Fire`, `Slot1`...; axes `MoveForward`, `MoveRight`, `Turn`, `LookUp`). Bind them in `SetupPlayerInputComponent` or on the player controller's `InputComponent`. Pass `Turn` and `LookUp` straight to `AddControllerYawInput` and `AddControllerPitchInput` (the mapping already has the engine template's signs); the gamepad's right stick is handled for you. Ask the lead for new keys.

## Code rules

- **Game rules are plain C++**, with no Unreal types, in a folder called `Rules` (`Core/Rules`, `Player/Rules`...), namespace `z1`, tested against the JavaScript: add `unreal/Tests/<name>_test.cpp` and, for fixtures, extend it from your own `tools/unreal-fixtures-<name>.mjs`. `sh unreal/Tests/run.sh` must pass.
- Unreal code cannot be compiled in the cloud, so keep to long-standing engine APIs and include what you use. Say in your report that it is uncompiled.
- 5.8: `FJsonObject::Values` keys are no longer `FString` (write `FString(*Pair.Key)`); `UE_LOG` argument counts are checked; a local that hides a member or outer name is an error. Each `.cpp` compiles on its own (no unity build).
- Placeholder art only (engine shapes, or files we made or CC0, noted in `CREDITS.md`). Never anything from another game.
- Data your folder needs from `shared/` is already in `Content/Data/shared.json`. Anything else: your own `tools/unreal-export-<name>.mjs` writing `Content/Data/<name>/`.

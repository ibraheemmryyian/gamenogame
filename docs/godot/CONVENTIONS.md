# z1 Godot client: conventions

The Godot client lives in `godot/`, beside the web client in `client/`. **Never delete or change the web client.** Both talk to the same Node server (`server/`) with the same messages, and both must play the same game: same map, rules, items, combat and building. Godot's job is better visuals and view distance, not different gameplay.

- Engine: **Godot 4.8 stable, standard build (not .NET), GDScript only.** Renderer: Forward+.
- Integration branch: `claude/z1-godot-main`. The lead owns it and merges module branches into it. Branch your work off it, as `claude/z1-godot-<module>`. Never merge into `main`.
- Run: open `godot/project.godot` in Godot 4.8 and press F5, with the server running (`npm start` in the repo root). Command line arguments after `--`: `server=ws://host:3000/ws`, `name=Ana`, `offline` (no server), `fly` (free camera), `shot=out.png pos=x,y,z look=x,y,z` (save a screenshot after 90 frames and quit).

## Who owns what

| Folder | Owner | Scope |
|---|---|---|
| `godot/core/`, `godot/main.*`, `godot/project.godot`, `godot/data/`, `godot/tests/run_tests.gd`, `tools/export-world.mjs`, `tools/godot-fixtures.mjs` | lead | autoloads, protocol, world data, web asset reader, input actions, module loading and wiring |
| `godot/world/` | lead | terrain, water, trees, rocks, street props, static buildings and interiors, the downtown skyline |
| `godot/graphics/` | graphics task | WorldEnvironment, sun and moon, sky, day and night from `Game.hour`, weather, post-processing, shared materials, quality presets |
| `godot/player/` | player task | the local player: movement and prediction, cameras, first person and view model, combat input, the logic that moves other people (`remote_actors.gd`) |
| `godot/characters/` | characters task | human and zombie models, skinning and animation used by player/, and drawing the horde from `Net.zombies` |
| `godot/vehicles/` | vehicles and building task | every car, parked or driven |
| `godot/building/` | vehicles and building task | structures, blueprints and ghosts, timber pieces (`World.timber`), loot on the ground (doors and windows in the map's own buildings are drawn by world/, which rebuilds them on `edge`) |
| `godot/ui/`, `godot/audio/` | HUD task | HUD, menus, the B blueprint menu, pack and crafting, dialogue and trade, chat, map, journal, settings (autoload `GameSettings`), death screen, and all audio (autoload `GameAudio`) |
| `godot/platform/`, `godot/export_presets.cfg`, `tools/godot/build-windows.sh`, `.github/workflows/godot-windows.yml` | Windows task | which server to join, controller support, performance overlay (F3) and benchmark, Windows export. Build the game with `tools/godot/build-windows.sh`: the editor's Export menu leaves the map data out |

Only edit your own folder. If you need something in `core/` (a new input action, a protocol helper, a World query), write it in your branch's report as a request, or keep a local helper in your folder until the lead adds it. Don't edit `shared/` or `server/`: the server is the authority and stays as it is.

## Structure

- `godot/main.gd` loads each module's root scene if it exists, in this order: `graphics`, `world`, `building`, `vehicles`, `characters`, `player`, `ui` (each `godot/<m>/<m>.tscn`). Keep those file names and root node types (`ui` is a CanvasLayer, the others Node3D). `platform/platform.gd` is an autoload (`Platform`), not a module scene. `main.gd` gives the player scene `world` (a `CorePlayerWorld` over `World`) and `net` (`Net`), and feeds `player/remote_actors.gd` from `Net.actors`. If no camera is current after loading, a free-flying dev camera is added.
- Put everything else inside your folder: scenes, scripts, shaders, assets (`godot/<module>/assets/`). Assets must be CC0 or made by us; note the source in `CREDITS.md` through your report.
- Modules don't call each other directly. They share state through the autoloads below and find each other only through `Game` (for example `Game.local_player`).

## Autoloads (core/)

- **`World`**: the map and its walkable grid. An exact port of `shared/world.js`, checked against it by the tests: `height_at(x, z)`, `node_at(x, z, y)`, `node_y(n, x, z)`, `ground_at`, `neighbor`, `edge`, `can_pass`, `move(e, dx, dz, r)` for sliding collision, `raycast(...)` for sight, `set_edge`, `fell_tree`, plus `trees`, `buildings`, `meta` (cars, rocks, sites, lake) and the constants `EDGE`, `NF`, `FLOOR_H` and so on. `World.timber` is the hook the building task fills in (methods `surface`, `push`, `owns`, `hit`, as in `shared/timber.js`).
- **`Net`**: the WebSocket client. `Net.send(type, body)`; signals `message(type, msg)` for JSON, `zombies(snap)` and `actors(snap)` for the binary snapshots, `status(state, info)` for connecting, joined and lost.
- **`Game`**: session state. `my_id`, `welcome`, `you` (hp, inventory and so on), `hour`, `day`, `cards` (actor id to name and look), `local_player`. Signals `joined(welcome)`, `you_changed(you)`, `time_changed(hour, day)`. `Game` applies `edge`, `felled` and the doors and felled trees in `welcome` to `World` before anyone else hears them.
- **`WebAssets`** (class): reads the models, textures and skies the web build made with `npm run assets` (`client/public/assets/`, or the `HUSH_ASSETS` folder): `prop(name)` gives `{lods: [{mesh, dist}], size}` as Godot meshes and materials, `hdri(name)` a sky picture, `texture(url)`. `ok` is false when the folder isn't there; fall back to stand-in shapes then. The cloud workspaces can't download the asset sources, so test with `godot/tests/fixtures/assets` and say what you couldn't see.
- **`Rng`** (class): `Rng.hash32(a, b, c)`, the same hash as `shared/rng.js`, for picking the same variants as the web build.
- **`Protocol`** (class, not autoload): byte layouts and enums from `shared/protocol.js` and `shared/constants.js` (`ANIM`, `AF`, `ZS`, `ZT`, `MV`).
- **`Keys`**: input actions with the web build's keys: `forward back left right sprint crouch jump interact reload light mode hands shoulder view pack build map journal drop chat demolish pause debug`, mouse `fire aim slot_prev slot_next`, and `slot_1` to `slot_9`.

## The game's rules that Godot must follow

- Messages and their fields: `docs/plans/2026-12-25-contracts.md`. Behaviour: the matching web client code in `client/src/` (for example `client/src/player.js` for movement and prediction, `client/src/main.js` for what is sent when). Port the logic, don't reinvent it, so the server agrees with you.
- Coordinates are the same in both: metres, +y up, the map centred on 0. Yaw: forward is (sin yaw, 0, cos yaw), so yaw 0 faces +z. Give models a forward of +z and set `rotation.y = yaw`. A camera looks down its -z, so a camera's `rotation.y = yaw + PI`.
- The client sends `state` 20 times a second; the server corrects with `pos`. Render other people and zombies about 120 ms behind the newest snapshot and interpolate, as the web client does.
- Zombies are never spawned during play. Never create gameplay state the server didn't send.

## Code and tests

- Typed GDScript (`var x: float`, `:=`), tabs, `snake_case` files and functions, `PascalCase` nodes. A `##` comment at the top of every script saying what it is for. No silent failures: `push_error` with a sentence a person can act on.
- Tests: `godot --headless --path godot --script res://tests/run_tests.gd` (exit code 0 means everything passed). Add yours as `godot/tests/test_<module>.gd` with `static func run(t) -> void` that calls `t.check(ok, "what")`. The runner picks them up. Also run `npm test` in the repo root; the web game's suite must stay green.
- After a change to `shared/worldgen.js` or the seed: `node tools/export-world.mjs` then `node tools/godot-fixtures.mjs`.
- Commit messages say what changed for a player. Don't commit `.godot/` or `*.import` (ignored). Do commit `*.uid` files.

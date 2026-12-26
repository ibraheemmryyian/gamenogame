# Building module (Godot)

Everything players build, ported from the web client so the Godot client plays the same game and sends the server the same messages:

- **Log building** (freeform timber): shoulder logs and planks (two logs or eight planks), see a ghost of where the piece goes and why it can't, place it, stand it up, lay courses, notch corners, lay beams across posts, floors, rafters, braces, ramps and climbing logs, hang a door, cut with the axe (in half, split into planks, sharpen, cut a doorway or window through a wall), take pieces back, put down or throw. Pieces creak and fall when nothing holds them.
- **Blueprints** (the B menu): lay out a plan, hammer it up piece by piece, open gates, light campfires; the 20 blueprints of `shared/buildables.js`.
- **Loot on the ground** and its Take / Steal prompt.
- **The use prompt** for all of the above and for the cars (vehicles module).

| Web game | Here |
|---|---|
| `shared/timber.js` (the single truth for timber, also run by the server) | `timber_rules.gd`, a line-for-line port. 64-bit maths and V8's `Math.hypot`, so it agrees with the server to the last bit |
| `client/src/timber.js` TimberPlay | `timber_play.gd` |
| `client/src/render/timber.js` | `timber_view.gd` (plain shapes for now) |
| `client/src/build.js` (snap, why-not, WorldSync) and `structAction` in `client/src/player.js` | `blueprints.gd` |
| `client/src/render/structures.js` | `structs_view.gd` (each blueprint rises piece by piece; stand-in shapes) |
| loot in `client/src/player.js` findTarget | `loot_view.gd` |
| the timber and building parts of `client/src/main.js` | `building.gd`, the module root |

The PvP fixes of PR #1 (now on main) live on the server: a blueprint can't claim an edge a log wall holds, and a stranger's axe only wears timber down. The client agrees: log walls close the map's cell edges as in the web client, so a blueprint over one says "A wall is there already", and an axe aimed at someone else's piece says "Hack at it" instead of offering to cut it into wood.

## Try it without the server

Open `res://building/demo/practice_yard.tscn` in Godot 4.8 and press **F6**. It's the real map with wood laid out next to a road with parked cars; a stand-in yard (`offline_yard.gd`) answers like the server. Keys: WASD, mouse, **E** pick up or use (hold), **left mouse** place, **R** stand it up or lay it down (or turn a blueprint), **wheel** angle, **G** put down (hold to throw), **Delete** take apart, **B** blueprints (wheel picks one), **1/2/3** bare hands, axe, hammer, **T** camera.

In the full client, `offline` on the command line makes the same yard answer.

## How it plugs in

- `World.timber` is set to the timber rules, so the World autoload's movement, standing height, sight and doors see the logs, as `shared/world.js` does.
- Listens to `Net.message` (`timber`, `tcutfx`, `struct`, `structGone`, `loot`, `lootGone`), `Net.actors` (whose shoulders carry logs) and `Game.joined` (structures and loot in `welcome`).
- Sends `tpick tplace tdrop tcut ttake tdoor tfix` and `build hammer demolish interact`.
- Keys: `interact fire aim reload drop hands demolish build slot_next slot_prev` (the Keys autoload).

### What the lead and the other modules need to connect

1. **Axe and hammer.** In the web client an axe swing at timber sends `tcut` *instead of* `melee`, and a hammer blow sends `hammer {id}` or `tfix {id}`. The player module sends `melee` itself, which makes the server ignore the cut for that swing. Please have the player module call `get_tree().get_first_node_in_group("melee_hooks").strike()` before sending `melee` with a chop item (skip the melee when it returns true), and `get_first_node_in_group("hammer_hooks").hammer_blow()` on its `hammer` event. Until then cuts work in the practice yard only.
2. **The use prompt and the building bar.** `building.gd` publishes `use_target`, `carry_prompt` and `build_plan` (also as `Game` metadata of the same names, with `use_hold` for the hold bar). The HUD's `target`, `busy` and `plan` fields can be fed from them. Other modules can offer things to use through the `interactables` group: `target(eye, cam, dir, player, clear) -> {kind, id, name, verb, detail, hold, score}` and `use(t)`.
3. **The B menu** is the HUD module's: call `start_blueprint(id)` and `stop_blueprint()`. Without it, B picks the last blueprint and the wheel steps through them.
4. **Sounds** come out of `building.gd`'s `sound(name, at, opts)` signal with the web client's sound names (`place`, `hammer`, `chop`, `splinter`, `body_fall`, `door`, `vault`, `pencil`), for the audio module.
5. While a log is on the shoulder the wheel turns it; the player module also changes slot on the wheel. The web client gives the wheel to the log.

## Not done yet

- Blueprints on upper storeys (boards over an upstairs window) aren't offered by the client; the server would still accept them.
- Door and window visuals when edges change: the world module now draws the buildings' doors and windows, so it is the natural owner; if the lead wants it here, it needs a hook from the world module.
- Proper art for logs, planks and blueprints (bark, grain, nails), dust and chip effects are simple.
- Working out where a carried log would go takes about 15 to 20 ms in GDScript in the cloud test machine (with many logs nearby), so the ghost is updated every 60 ms instead of the web client's 45 ms. On a gaming PC it should be several times faster; if it still causes a hitch next to a large build, it can move to a worker thread.

## When the server's building rules change

Another task is reworking log building on the server and web client. The Godot side is built to follow it:

- The rules are one file, `timber_rules.gd`, ported function by function from `shared/timber.js`. Port the changed functions, then `node tools/godot/timber-fixtures.mjs` re-records the answers from the new JS and the tests show every place the port still differs.
- Blueprint data (`data/buildables.json`) is exported from `shared/buildables.js`; `npm test` fails until it is re-exported.
- Messages are only sent and read in `timber_play.gd` (timber) and `building.gd` (blueprints, loot), and the stand-in yard mirrors them in `offline_yard.gd`; new or renamed messages change there.
- Drawing (`timber_view.gd`, `structs_view.gd`) only reads pieces and structures, so new piece kinds need a shape there and nothing else.

## Tests

`godot --headless --path godot --script res://tests/run_tests.gd` runs `tests/test_building.gd`, which runs everything in `building/tests/`:

- `test_timber_rules.gd`: 260 placements recorded from `shared/timber.js` by `node tools/godot/timber-fixtures.mjs`, plus standing heights, rays, what leans on what, cuts and openings, body pushing and closed cell edges.
- `test_blueprints.gd`: 400 snap and why-not cases on the real map, recorded from `client/src/build.js` by `node tools/godot/blueprint-fixtures.mjs`.
- `test_play.gd`: end to end on the real map with the stand-in yard: shoulder logs, lay eight courses, the wall closes the cell edges and a blueprint over it is refused; cut a log with the axe (no wood lost, not with a zombie in front); stand a post and take it back; lay out a campfire and put it together.

`data/buildables.json` comes from `node tools/godot/export-building-data.mjs`; `npm test` checks it is current.

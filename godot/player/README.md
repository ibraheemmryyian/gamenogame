# Player module (Godot)

The local player for the native z1 client: movement, the two cameras, guns and blows, recoil, hit markers, the body and its animation, the first-person hands, and what people hold. Other people from the server's snapshots are drawn by `RemoteActors` with the same body.

It follows the web client line by line, so the Godot client moves, aims and fights like the browser game and sends the server the same messages:

| Web client | Here |
|---|---|
| `client/src/player.js` `Player` | `core/player_motor.gd` `PlayerMotor` |
| `client/src/player.js` `Hands`, `aimPoint`, `rayCapsules` | `core/hands.gd`, `core/player_math.gd` |
| `client/src/main.js` `playFrame`, `act`, `hitmark`, `meleeYaw` | `player_controller.gd` |
| `client/src/render/viewmodel.js` | `visual/view_model.gd` |
| `client/src/render/actors.js` | `visual/character_rig.gd`, `remote_actors.gd` |
| `client/src/input.js` keys | `core/player_input.gd` |
| `shared/items.js`, `shared/constants.js` | `data/player_data.json`, written by `node tools/export-player-data.mjs` |

## Try it

Open `godot/project.godot` in Godot 4.8, open `res://player/demo/player_demo.tscn` and press **F6**. It is a practice yard with walls, a ramp and five dummies; a pretend server (`offline_server.gd`) answers shots and blows with the real server's hit rules, so hit markers and headshots show without running the Node server.

Controls are the web game's: WASD, Shift to run, C to crouch, Space to jump, left mouse to fire or strike, right mouse to aim, R reload, V fire mode, 1 to 6 or the wheel for the belt, X empty hands, **T first person or over the shoulder**, Q swap shoulder, Esc frees the mouse.

## Tests

```
godot --headless --path godot --import
godot --headless --path godot -s res://player/tests/run_tests.gd
```

225 checks: speeds against the shared table, jump height, long frames, soft corrections, mouse look, weapon timing (680 rpm, single shots, reloads, eating, fists, no shooting while sprinting), aim convergence, both cameras and their wall checks, box walls and sliding, the heightfield, melee aim, the whole controller scene sending `state`, `fire` and `melee`, the body's strafing and backing-off legs, every item model, and the server's headshot rule.

## Plugging it into the client

```gdscript
var player: PlayerController = preload("res://player/player.tscn").instantiate()
player.world = my_world          # a PlayerWorld; see below
player.net = my_network_client   # needs send(type: String, body: Dictionary) -> bool
player.bodies_provider = func(): return zombies.bodies() + remote_actors.bodies()
add_child(player)
# forward server messages: welcome, you, pos, hurt, hitmark, dead, spawned
network.message.connect(player.on_message)   # automatic if net has a message(type, msg) signal
```

- **Sends**: `state` 20 times a second, `fire {o, d, seed}`, `melee {yaw, pitch}`, `throw {d}`, `reload`, `equip {slot}`, `use {i}`. The server decides every hit; headshots and lag-fair melee (it rewinds targets 0.12 s) stay on the server as on main.
- **Signals** for the HUD and audio modules: `hit_marker(head, kill, melee)`, `fired(item, origin, dir, hit, what)`, `swung`, `thrown`, `footstep(mv, at)`, `landed(speed)`, `jumped(kind)`, `dry_fire`, `reload_started`, `view_changed(view)`, `hurt(dmg, from_dir)`, `notice(text)`, `died(msg)`.
- **Other people**: decode the ACTORS frame (`shared/protocol.js` `decodeActors`) and call `RemoteActors.apply(list, time)`; forward `shot`, `swing` and `blood` to `RemoteActors.on_message`.
- `PlayerCrosshair` draws the crosshair (opened by the weapon's spread) and the hit marker. The HUD module can replace it and listen to `hit_marker`.

### The world

The player only asks `PlayerWorld` (`core/player_world.gd`) for the floor under it, to slide a circle along walls, and to cast rays. Three versions exist:

- `PlayerWorld`: a flat plain, for tests.
- `HeightfieldPlayerWorld`: the exported terrain (`godot/world/height.bin`) with buildings as solid boxes, so you can't go inside yet.
- `PhysicsPlayerWorld`: any Godot colliders the world module builds, falling back to the heightfield where there is no collider.

For the closest match to the server, the world module should port `shared/world.js` (nav cells, doors, windows, storeys) behind the same interface and implement `window_ahead` so Space climbs through broken windows (the vault is already in the motor). The server checks movement against that grid, so a Godot world that differs from it can get position corrections (`pos` messages), which the player glides into.

## Not here yet

- The real character and prop models. The web client's MakeHuman bodies, motion-capture clips and Poly Haven props are built by `npm run assets` and are not in the repository, so the body and items are stand-ins built from capsules and boxes. `CharacterRig.update_pose()` and `HeldItems.make()` are the two places to swap in imported models.
- Interacting with the world (E: doors, loot, cars, trees, NPCs), building plans and the log on the shoulder: they need the world, loot and building modules' data.
- Sounds: the audio module listens to the signals above.

`data/player_data.json` is read with `FileAccess`. When exporting the game, add `*.json` to the export's non-resource include filter.

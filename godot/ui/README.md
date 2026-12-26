# HUD, menus and settings (Godot)

The Godot client's interface, ported from the browser build (`client/src/ui/`). Same layout, same words, same colours and the same two fonts (Stardos Stencil and Archivo Narrow, both under the SIL Open Font Licence, licences in `fonts/`).

![HUD in the demo room](../../docs/img/godot-hud.png)

## Try it

```
Godot_v4.8-stable_win64.exe --path godot res://ui/demo.tscn
```

A plain room with the HUD, menus and sounds. Click Play, then: WASD and Shift to walk and run (footsteps change on the concrete pad), left click fires a pistol, R reloads, 1 to 6 pick a belt slot, Enter opens chat, Esc pauses, G throws a grenade nearby (blast, ringing ears, compass mark), H brings a crowd of the dead, F3 hurts you, K kills you.

## What is here

| File | What it does | Web original |
|---|---|---|
| `hud.gd` (`Hud`) | compass, loudness strip, threat word, vitals, chat, held item and ammo, six-slot belt, crosshair, hit marks, damage arcs, use prompt, building bar, name tags, blood and flash | `hud.js` |
| `hud_compass.gd` (`HudCompass`) | the compass with heard-sound marks | `strip.js` Compass |
| `noise_strip.gd` (`NoiseStrip`) | the chalk loudness line and the dead under it | `strip.js` Strip |
| `menus.gd` (`Menus`) | title, pause, settings, death, notices, "Click to look around" | `screens.js` |
| `game_settings.gd` (autoload `GameSettings`) | every setting, saved to `user://settings.cfg`, applied to window, viewport, audio buses and input map; key rebinding | `main.js` settings, `input.js` |
| `logic.gd` (`UiLogic`) | bearings, loudness scale, wording, inventory moves, vitals | `logic.js` |
| `style.gd` (`UiStyle`) | colours, fonts, type scale, menu theme | `style.css` |
| `data/game_data.json` | items, noise table, sound labels, default keys | written by `node tools/export-ui-data.mjs` |

## Hooks for the rest of the game

**HUD.** Add one `Hud` node, then once a frame:

```gdscript
hud.update_view(delta, {
	"you": {"loudness": 7, "stamina": 80, "hp": 64, "food": 50, "water": 40, "infection": 0, "bleed": 0, "weight": 12,
		"inv": [["pistol", 1, {"mag": 7}], ["bandage", 3], null, ...], "slot": 0, "reserve": 30},
	"yaw": camera_yaw, "threat": {"awakeNear": 3, "awakeFar": 20, "agit": 0.1},
	"item": "pistol", "meta": {"sup": true}, "ammo": 7, "reloading": false, "mode": "Single shots",
	"spread": 0.01, "pxPerRad": viewport_h / 2 / tan(fov / 2), "aim": false,
	"target": {"verb": "Open", "name": "Door", "detail": "", "key": "interact"}, "hold": 0.0,
	"busy": null, "plan": null, "net": "", "tags": [{"name": "Marta", "a": 1.0, "x": 640, "y": 300}],
})
```

These are the fields `client/src/main.js` gives the web HUD, so the player and combat code can fill them the same way. Events:

- `hud.heard(m, me, mine)` for every sound message, `m = {k, r, x, z}`; with `mine = true` it drives the loudness strip
- `hud.hitmark(head, kill)` when our blow or bullet lands
- `hud.hurt(yaw, dx, dz, dmg)` when we are hit, from direction `dx, dz`
- `hud.toast(text, "bad" | "good" | "")`, `hud.say(from, text)`, `hud.open_chat(true)`, signal `chat_done(text)`
- `hud.strip.set_dead([[distance, awake], ...])` for the scratches under the line
- `hud.icon_provider = func(id): return texture` once item pictures exist; until then the belt shows names, as the web does before its icons load

**Player module.** `PlayerGlue.connect_player(controller, hud)` wires the player module's signals (`fired`, `swung`, `footstep`, `landed`, `hit_marker`, `hurt`, `notice`, `view_changed` and the rest, from `claude/z1-godot-player`) to the HUD and the sound engine. The player module draws its own crosshair and hit marker; set `hud.draw_crosshair = false` to keep just one. Its input actions (`move_forward`, `toggle_view`, `slot_1` ...) are registered here on the same keys, so rebinding in Settings moves both names.

**Menus.** Add one `Menus` node. Signals: `play_pressed(name)`, `resume_pressed`, `journal_pressed`, `quit_pressed`, `respawn_pressed(at)`, `settings_closed`. Calls: `title_progress(f)`, `title_ready()`, `title_waiting(text)`, `title_fail(text)`, `show_title(on)`, `open_pause()`, `open_settings()`, `close_all()`, `top()` (the screen that owns the keyboard, or null while playing), `show_death({days, by, kills}, beds)`, `show_notice(title, text, [label, callable])`, `show_resume(on)`.

**Settings.** `GameSettings.get_value("fov")`, signal `GameSettings.changed(key)`. The web settings keep their names: `name sens fov volume music invert quality view`. Extras: `window vsync fps_cap render_scale msaa fxaa shadows ssao glow view_distance brightness head_bob shoulder aim_sens sfx ambience ui_volume mute_unfocused toggle_crouch toggle_aim`. `GameSettings.graphics()` gives the renderer one dictionary (with `shadow_size` and `view_distance`). Render scale, anti-aliasing, shadow atlas size, SSAO, glow and brightness are applied here directly; view distance and camera settings are for the renderer and player code to read.

**Controls.** Input actions are registered at start from the web key table, so nothing in `project.godot` changes: `forward back left right sprint crouch jump interact reload light mode hands shoulder view pack build map journal drop chat demolish`, plus `fire aim belt_prev belt_next belt_1`…`belt_6 pause`. Use `Input.is_action_pressed("forward")`. Players rebind keys on the Controls page; an action that already exists in the project keeps its own events.

## Tests

From the repository root, after the editor or `--import` has scanned the project once:

```
godot --headless --path godot --import
godot --headless --path godot --script res://tests/test_ui_audio.gd
node --test test/export-sounds.test.js
```

The Godot checks compare the port with the web logic on cases that `tools/export-ui-data.mjs` computes from `client/src/ui/logic.js`, then drive the HUD, menus, settings and sound engine.

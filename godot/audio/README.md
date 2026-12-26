# Sound (Godot)

Every sound in the browser build is computed in code (`client/src/audio/synth.js`): guns, footsteps on six surfaces, the dead, weather, the horde, the dread music, and the combat sounds from PR #2 (impacts on hard, wood, metal and dirt, ricochets, bullets passing your head, brass and shotgun shells, light, mid and heavy swings, hit ticks). Godot cannot run that code, so `node tools/export-sounds.mjs` renders the same recipes with the same seeds into `sfx/` (233 Ogg files, about 4 MB, plus `manifest.json`). Run it again after changing a recipe; it needs ffmpeg for Ogg and writes WAV without it.

`game_audio.gd` (autoload `GameAudio`) is the port of `client/src/audio/index.js`: 3D positioned voices with distance falloff, sound travel time, walls muffling what is behind them, rooms and the valley answering, ducking after gunshots, ringing ears after a blast, the horde bed that thickens as the dead wake, wind, rain, city and forest beds, birds that go quiet before trouble, the three dread layers and the far bell, breath and heartbeat.

## Hooks

```gdscript
GameAudio.listener(camera.global_position, yaw, pitch, room)   # each frame; room "" outdoors, "room" or "hall" indoors
GameAudio.update(delta, {"zeds": [{id, x, y, z, state, type}, ...], "agit": 0.2, "hour": 14.5, "rain": 0.0,
	"hp": 80, "stamina": 60, "panting": false, "dead": false, "tension": 0.3, "city": 0.0})
GameAudio.sound(m, my_id)            # a server `sound` message {k, x, y, z, r, by}
GameAudio.shot("rifle")              # your own gun: report, tail and duck
GameAudio.swing(UiLogic.item("axe")) # your own swing, weight from the item
GameAudio.step(3, "concrete")        # your footstep: 1 sneak, 2 walk, 3 run
GameAudio.step_at(speed, pos, "grass")  # someone else's footstep
GameAudio.impact(hit_pos, dir, "metal") # a bullet stops: "hard", "wood", "metal", "dirt" or "water"; sometimes ricochets
GameAudio.whizz(pos)                 # a round passing close
GameAudio.shell("pistol", pos, "concrete")
GameAudio.hit_confirm(kill)          # the tick when a hit counts
GameAudio.use("bandage")
GameAudio.play(name, pos, {r, gain, rate, delay, bus, travel, priority})   # any positional sound by recipe name
GameAudio.own(name, gain, {bus, rate, delay, pan, wet})                     # any sound at the listener
```

Optional: set `GameAudio.world` to an object with `audio_raycast(a, b) -> 0..1`, `audio_room(pos)`, `audio_surface(pos)` and `audio_city(pos)` to use the game's own world data. Without it, walls come from the physics world and surfaces default to dirt.

## Buses

Created at start if missing: `World` (low-pass for deafness), `Duck`, `Sfx` with distance and wall tiers (`Sfx_Far`, `Sfx_Distant`, `Sfx_Muffled`, `Sfx_Blocked`, `Sfx_Wet`), `Horde` with the same tiers, `Ambience`, `Ambience_Indoor`, `Music`, `UI`, and a limiter on `Master`. The volume settings drive `Master`, `Music`, `Sfx`, `Horde`, `Ambience` and `UI`.

## Differences from the browser build

- The web convolves with three generated impulse responses; Godot uses its reverb effect tuned to the same three spaces (room, hall, valley).
- The web gives each voice its own low-pass and reverb send. Godot routes each voice through a distance or wall bus instead (near, far past 60 m, distant past 180 m, muffled, blocked), which sounds close but steps rather than slides.
- Panning uses Godot's 3D panner rather than the browser's HRTF.

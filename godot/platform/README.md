# PC build: Windows export, server file, controller, performance overlay, benchmark

Owned by the Windows packaging task. Everything here is around the game, not part of it.

## Build the Windows game

```
tools/godot/build-windows.sh            # build/z1-windows-<commit>.zip
tools/godot/build-windows.sh --smoke    # also export a Linux copy and run a short headless benchmark with it
```

Linux only (it's what GitHub Actions runs). It downloads Godot 4.8's editor and export templates from Godot's own
release page, checks them against Godot's published SHA-512 sums, and keeps them in `~/.cache/z1-godot`. Nothing paid,
no accounts, no code signing. The zip holds one folder: `z1.exe` (the game, with everything inside it), `z1.console.exe`
(the same game with a log window), `z1.cfg` (which server to join), `Run benchmark.bat` and `README.txt` for players.

`.github/workflows/godot-windows.yml` runs the Godot tests and this build on every push to `claude/z1-godot-main` and
attaches the folder to the run as a download (Actions > the run > Artifacts).

The map data in `godot/data/` is in a folder Godot ignores (`.gdignore`), which also keeps it out of exports, so the
build script exports from a copy without that marker. Exporting from the editor's Project > Export menu therefore makes a
game without its map; use the script. (Lead: dropping `data/.gdignore` and adding `data/world/surface.png.import` with
`importer="keep"` would make the editor export work too.)

## Autoload `Platform` (`platform.gd`)

Registered after `Net` in `project.godot`.

- **Server.** Reads `[connection] server=... name=...` from `z1.cfg` beside the .exe, then from `user://connection.cfg`,
  and sets `Net.url` and `Net.player_name` before `main.gd` connects. `server=` and `name=` on the command line win.
  `Platform.save_connection(url, name)` saves to `user://connection.cfg` for a menu to call; `Platform.config_source`
  says where the address came from.
- **User folder.** `project.godot` sets a custom user folder, so settings (`GameSettings`, `user://settings.cfg`),
  identity tokens, logs and benchmark fallbacks live in `%APPDATA%\z1` on Windows and `~/.local/share/z1` on Linux.
- **Controller** (`controller.gd`). Adds pad events to the game's actions under both the `Keys` names and the player
  module's names (forward/move_forward, view/toggle_view, mode/fire_mode, shoulder/swap_shoulder). Events carry the
  meta `z1pad`; key rebinding in Settings erases only key events, so pads survive it. Actions registered later by a
  module are picked up within half a second. The right stick sends mouse motion (scaled by `GameSettings` `sens`), so
  any camera that reads the mouse turns with a pad. A pad press while the mouse is free and no control has focus grabs
  the mouse. Layout: left stick move, right stick look, RT fire, LT aim, A jump, B crouch, X reload, Y use, LB/RB item,
  L3 sprint, R3 shoulder, D-pad up light / down view / left map / right fire mode, Back pack, Start pause.
- **Performance overlay** (`perf_overlay.gd`). F3 (the `debug` action) toggles it; `-- perf` starts with it shown.
  FPS, average and worst frame time over the last 120 frames, CPU and physics time, draw calls, triangles, objects,
  video memory, graphics card and render size.
- **Benchmark** (`benchmark.gd`). `-- offline fly bench`. A fixed flight computed from the map: over Haven, a full turn
  on the highest hill at eye height, down into downtown along its most open street at eye height, low through the
  densest forest, over the lake, and a slow turn 360 m above the whole map. 3 s warm-up, about 3 minutes, vsync off
  unless `bench-vsync`. Writes `z1-benchmark-<date>.txt` (summary), `.json` and `-frames.csv` beside the .exe, or in
  `user://benchmarks` if that folder is read-only, opens the folder, and quits. Per part: average fps, 1% low (average
  of the slowest 1% of frames), median, p95, p99 and worst frame time, frames over 33 ms, draw calls, triangles; plus
  CPU, RAM, GPU, driver, screen, render scale, the player's settings and the build's commit. Options: `bench-quick`,
  `bench-out=<folder>`, `bench-shots=<folder>` (a picture halfway through each part), `bench-stay`.

Tests: `godot/tests/test_platform.gd`.

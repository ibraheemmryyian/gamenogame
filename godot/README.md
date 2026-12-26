# z1 native prototype (Godot)

This draws the **whole z1 map at once**: all 18,333 trees, all buildings, cars and rocks, out to the edge of the 1.5 km map. Nothing is capped and nothing is cut off by distance. The browser build draws only the nearest 620 trees.

The world is the game's own: `tools/export-world.mjs` generates it from the same seed the server uses and writes it to `godot/data/world/`. The trees, buildings and cars are simple stand-in shapes for now, so judge the view distance and smoothness, not the art.

![Whole map from the north-west hills](../docs/img/godot-prototype-whole-map.png)

## Run it on your PC

1. Download Godot 4.8 (the standard build, not .NET) from https://godotengine.org/download. It's free and open source, with no account or installer: unzip it and run the program inside.
2. In Godot's Project Manager choose **Import**, pick `godot/project.godot` from this repository, then **Import & Edit**.
3. Press **F5** (or the play button at the top right).

You can also run it from a terminal: `Godot_v4.8-stable_win64.exe --path godot`

Controls: click to grab the mouse, WASD to move, Shift for speed, E/Q to go up and down, F to switch between flying and walking (Space jumps), Esc frees the mouse. The top-left corner shows frames per second, draw calls and triangles.

## Regenerate the world

`node tools/export-world.mjs [seed]` rewrites `godot/data/world/`. Run it after a worldgen change (a bigger map, a new downtown) and the prototype picks it up.

## Connect to the game server

Start the server in the repository root with `npm start`, then run the Godot project. It connects to `ws://localhost:3000/ws`. For another server, pass `-- server=ws://host:3000/ws name=YourName` on the command line. How the project is organised: `docs/godot/CONVENTIONS.md`.

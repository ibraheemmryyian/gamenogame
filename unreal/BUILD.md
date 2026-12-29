# Which version to build, and how

**Build this commit:** `17cb49a` (the 2,048 m map, scanned trees, sharper people and zombies)
**Fallback if it fails:** `9166e41` (the 1,536 m map), then `03d7cc8` (older, much less in it)
**The next build, once `17cb49a` runs:** `778c9a1`, with the new sound engine (see below)

Read this file as it is at the tip of `claude/z1-unreal-main` (on GitHub, or before you check anything out): the copy inside the commit you check out is older than these steps.

Checked without Unreal on `17cb49a`: all the C++ rule tests pass, the code was read for things that stop a UE 5.8 build, and the art import script ran to the end against a stand-in for the editor, also with every download failing. 233 of 237 server tests pass on the same server code (the other four could not load because the `ws` and `three` packages are not installed where they were run). **It has never been compiled in Unreal**, so a first error is possible.

A saved world from the 1,536 m map is renamed to `*.old` when the new server starts, and a new world begins. If you go back to a fallback, start its server once with `npm start -- --fresh`: the newer world is set aside, not deleted.

## Steps (Windows, Command Prompt)

Keep the repository in a folder whose path has no spaces. Change `UE` if your engine is somewhere else.

**Window 1, the server:**

```
cd /d <your z1 folder>
git fetch
git checkout 17cb49a
npm install
npm start
```

Leave it open. The server must run from the same commit as the game, or you float above or sink into the hills.

**Window 2, the game, in this order** (sounds, then compile, then art: the art import needs the compiled game):

```
cd /d <your z1 folder>
set UE=C:\Program Files\Epic Games\UE_5.8

node tools\unreal-export-audio.mjs

"%UE%\Engine\Build\BatchFiles\Build.bat" Z1Editor Win64 Development -Project="%CD%\unreal\Z1.uproject" -WaitMutex > build.log 2>&1

start /wait "" "%UE%\Engine\Binaries\Win64\UnrealEditor.exe" "%CD%\unreal\Z1.uproject" -ExecutePythonScript="%CD%\unreal\Tools\import_art.py" -unattended

start /wait "" "%UE%\Engine\Binaries\Win64\UnrealEditor.exe" "%CD%\unreal\Z1.uproject" -game -z1bench -z1shots -ExecCmds="z1.Hour 14,z1.Weather clear" -windowed -resx=2560 -resy=1440 -log
```

The `node` line writes the sounds (about 240 files, not kept in git). Without it, sounds are missing. The last line takes the pictures (`unreal\Saved\Screenshots\`), writes the frame rates (`unreal\Saved\z1-benchmark-<date>.txt`), then spends about four minutes timing what each part of the picture costs and closes. **Send `unreal\Saved\z1-results.txt`**: it holds both. To play instead, drop `-z1bench -z1shots -ExecCmds=...`.

The art step downloads surface pictures from ambientCG.com. If a download fails, `unreal\Saved\z1-art-import.txt` says `FAILED` for that surface and the rest goes on: run the same line again once you are online.

## The next build: the new sound engine (`778c9a1`)

Do this only after `17cb49a` compiles and runs, so that a sound problem cannot be mistaken for anything else. Nothing needs importing again, and your saved world carries over.

1. In window 1 press `Ctrl+C`, then `git checkout 778c9a1` and `npm start` (the server changed too, so both sides must move).
2. In window 2 close the game, run the same `Build.bat` line, then the game line without `-z1bench -z1shots -ExecCmds=...`.

It adds three pitch bands (walls and corners take the high notes first), buildings that block and bend street noise, echoes off building fronts for shots and blasts, and zombies that stop caring about a machine that keeps running. Checked without Unreal: all the C++ rule tests pass and 237 of 241 server tests pass (the same four cannot load). If it fails, go back with `git checkout 17cb49a`.

## If frames drop (Radeon 780M)

There are now about 33,000 trees, each 3,000 to 4,500 triangles close up. Try these in order and watch the frame rate (F3):

1. Press `P` for the menu: **Shadows** to Low or Off.
2. Same menu: **Render scale** down, and **Picture** to Low.
3. Plain trees instead of scanned ones: close the game and delete the folder `unreal\Content\Z1\Art\Trees`. The next art import brings them back.

## If something fails, send this file

| What failed | File |
|---|---|
| Compile | `build.log` in your z1 folder (the first line with `error`) |
| Art import | `unreal\Saved\z1-art-import.txt` |
| Crash or black / flat-coloured world | `unreal\Saved\Logs\Z1.log`, and the newest folder in `unreal\Saved\Crashes\` |

## Settings to try in the console (the ` key, while playing)

| Type | What it does |
|---|---|
| `z1.Exposure 1` | twice as bright (`-1` half) |
| `z1.AutoResolution 0` | never lowers the picture's resolution when frames run slow |
| `z1.Profile` | stand still for a minute: times each part of the picture into `unreal\Saved\z1-frame-times.txt` |
| `z1.Hour 14`, `z1.Weather rain` | time of day and weather, for looks only |
| `z1.Quality low` | `low`, `medium`, `high` or `epic` |
| `z1.WildDemo 1` | one of each animal and a flock in front of you |
| `z1.City 1` or `0` (set before Play starts) | only the first city block finished, or plain boxes |
| `z1.PoseSkeleton 0` | turns off the new arm movements on imported characters |

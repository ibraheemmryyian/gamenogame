# Which version to build, and how

**Build this commit:** `9166e41`
**Fallback if it fails:** `03d7cc8` (older, much less in it)

Read this file as it is at the tip of `claude/z1-unreal-main` (on GitHub, or before you check anything out): the copy inside the commit you check out is older than these steps.

Checked without Unreal on `9166e41`: all the C++ rule tests pass, 233 of 237 server tests pass (the other four could not load because the `ws` and `three` packages are not installed where they were run), and the code was read for things that stop a UE 5.8 build. **It has never been compiled in Unreal**, so a first error is possible.

## Steps (Windows, Command Prompt)

Keep the repository in a folder whose path has no spaces. Change `UE` if your engine is somewhere else.

**Window 1, the server:**

```
cd /d <your z1 folder>
git fetch
git checkout 9166e41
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

The `node` line writes the sounds (about 240 files, not kept in git). Without it, sounds are missing. The last line takes the pictures (`unreal\Saved\Screenshots\`), writes the frame rates (`unreal\Saved\z1-benchmark-<date>.txt`) and closes. To play instead, drop `-z1bench -z1shots -ExecCmds=...`.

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
| `z1.Hour 14`, `z1.Weather rain` | time of day and weather, for looks only |
| `z1.Quality low` | `low`, `medium`, `high` or `epic` |
| `z1.WildDemo 1` | one of each animal and a flock in front of you |
| `z1.City 1` or `0` (set before Play starts) | only the first city block finished, or plain boxes |
| `z1.PoseSkeleton 0` | turns off the new arm movements on imported characters |

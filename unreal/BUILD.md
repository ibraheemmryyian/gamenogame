# Which version to build, and how

**Build this commit: `e2bf173`** (tonight's test, Dec 29). It has the 2,048 m map, scanned trees, new people and zombies, animals, the new sound engine, and an on-screen line saying what to do now.

**It has never been compiled in Unreal.** If the compile stops, send `build.log`. That is quicker than going back to an older version.

## Steps (Windows, Command Prompt)

Close Unreal first. Keep the z1 folder in a path with no spaces, and change `UE` if your engine is somewhere else.

**Window 1, the server** (leave it open):

```
cd /d <your z1 folder>
git fetch
git checkout e2bf173
npm install
npm start
```

**Window 2, the game.** First the sounds and the compile:

```
cd /d <your z1 folder>
set UE=C:\Program Files\Epic Games\UE_5.8
node tools\unreal-export-audio.mjs
"%UE%\Engine\Build\BatchFiles\Build.bat" Z1Editor Win64 Development -Project="%CD%\unreal\Z1.uproject" -WaitMutex > build.log 2>&1
```

Open `build.log`. Go on only if it says `Result: Succeeded` near the end.

Then the art. It downloads pictures from ambientCG.com and closes by itself. The first time is slow. If the editor closes by itself with a crash during this step, run the same line again: it leaves out the one thing it died on and finishes the rest.

```
start /wait "" "%UE%\Engine\Binaries\Win64\UnrealEditor.exe" "%CD%\unreal\Z1.uproject" -ExecutePythonScript="%CD%\unreal\Tools\import_art.py" -unattended
```

Then the test run. It flies the camera round, takes pictures, writes the frame rates and closes by itself:

```
start /wait "" "%UE%\Engine\Binaries\Win64\UnrealEditor.exe" "%CD%\unreal\Z1.uproject" -game -z1bench -z1shots -ExecCmds="z1.Hour 14,z1.Weather clear" -windowed -resx=2560 -resy=1440 -log
```

Then play:

```
start /wait "" "%UE%\Engine\Binaries\Win64\UnrealEditor.exe" "%CD%\unreal\Z1.uproject" -game -windowed -resx=2560 -resy=1440 -log
```

## The two screenshots

- **Street:** the test run takes it. It is `z1-downtown street.png` in `unreal\Saved\Screenshots\`.
- **Room:** while playing, walk into a building downtown (the tall ones in the middle of the map, `M` opens the map) and press `Windows` + `PrtScn`. It lands in your `Pictures\Screenshots` folder.

## If something fails, send this

| What failed | Send |
|---|---|
| `git checkout` refuses | the message it prints |
| Compile | `build.log` in your z1 folder |
| Art | `unreal\Saved\z1-art-import.txt` |
| Crash, or a black or flat-coloured world | `unreal\Saved\Logs\Z1.log`, and the newest folder in `unreal\Saved\Crashes\` |

## If frames drop

`F3` shows the frame rate. Try these in order:

1. `P` for the menu: **Shadows** to Low or Off.
2. Same menu: **Render scale** down, and **Picture** to Low.
3. Close the game and delete `unreal\Content\Z1\Art\Trees` for plain trees. The next art import brings them back.

## If you need something that runs right now

`9dda4d3` (Dec 27) is the last version known to have compiled on your PC. Most of the new work is not in it. In window 1: `Ctrl+C`, `git checkout 9dda4d3`, `npm install`, `npm start -- --fresh`. In window 2: the `Build.bat` line, then the play line. `--fresh` sets your newer world aside and does not delete it.

## Settings to try in the console (the ` key, while playing)

| Type | What it does |
|---|---|
| `z1.Exposure 1` | twice as bright (`-1` half) |
| `z1.AutoResolution 0` | never lowers the picture's resolution when frames run slow |
| `z1.Hour 14`, `z1.Weather rain` | time of day and weather, for looks only |
| `z1.Quality low` | `low`, `medium`, `high` or `epic` |
| `z1.WildDemo 1` | one of each animal and a flock in front of you |

## What was checked, without Unreal

On `e2bf173`: all the C++ rule tests pass, 240 of 244 server tests pass (the other four could not load because the `ws` and `three` packages are not installed where they were run), the code was read for things that stop a UE 5.8 build, and the art import ran against a stand-in for the editor, also with every download failing.

Read this file at the tip of `claude/z1-unreal-tonight`: the copy inside `e2bf173` is older.

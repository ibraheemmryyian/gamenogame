# Which version to build, and how

**Build this commit:** `03d7cc8`
**Fallback if it fails:** `03d7cc8` (this is the first named one)

Checked without Unreal: the C++ rule tests pass, and the code was read for things that stop a UE 5.8 build. **It has never been compiled in Unreal**, so a first error is possible.

## Steps (Windows, Command Prompt)

Keep the repository in a folder whose path has no spaces. Change `UE` if your engine is somewhere else.

**Window 1, the server:**

```
cd /d <your z1 folder>
git fetch
git checkout 03d7cc8
npm install
npm start
```

Leave it open. The server must run from the same commit as the game, or you float above or sink into the hills.

**Window 2, the game, in this order** (compile first: the art import needs the compiled game):

```
cd /d <your z1 folder>
set UE=C:\Program Files\Epic Games\UE_5.8

"%UE%\Engine\Build\BatchFiles\Build.bat" Z1Editor Win64 Development -Project="%CD%\unreal\Z1.uproject" -WaitMutex > build.log 2>&1

start /wait "" "%UE%\Engine\Binaries\Win64\UnrealEditor.exe" "%CD%\unreal\Z1.uproject" -ExecutePythonScript="%CD%\unreal\Tools\import_art.py" -unattended

start /wait "" "%UE%\Engine\Binaries\Win64\UnrealEditor.exe" "%CD%\unreal\Z1.uproject" -game -z1bench -z1shots -ExecCmds="z1.Hour 14,z1.Weather clear" -windowed -resx=2560 -resy=1440 -log
```

The last line takes the pictures (`unreal\Saved\Screenshots\`), writes the frame rates (`unreal\Saved\z1-benchmark-<date>.txt`) and closes. To play instead, drop `-z1bench -z1shots -ExecCmds=...`.

## If something fails, send this file

| What failed | File |
|---|---|
| Compile | `build.log` in your z1 folder (the first line with `error`) |
| Art import | `unreal\Saved\z1-art-import.txt` |
| Crash or black / flat-coloured world | `unreal\Saved\Logs\Z1.log`, and the newest folder in `unreal\Saved\Crashes\` |

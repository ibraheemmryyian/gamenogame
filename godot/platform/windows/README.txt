z1 for Windows
==============

Play: double-click z1.exe.
The first start can take a minute while your graphics card prepares the game's shaders; later starts are quick.

Which server you join
---------------------
The game joins the server written in z1.cfg in this folder. Open z1.cfg in Notepad, put the address of the
server after "server=", save, and start the game again. The address looks like ws://192.168.1.20:3000/ws
for a server on your home network, or wss://example.com/ws for one on the internet.
If z1.cfg has no server, the game looks for one on this PC (ws://localhost:3000/ws).

Controls
--------
Keyboard and mouse as in the browser game (WASD, mouse to look, Tab for your pack, Esc to pause).
Controller (Xbox, PlayStation and most others): left stick moves, right stick looks, right trigger fires,
left trigger aims, A jump, B crouch, X reload, Y use/pick up, LB/RB change item, click the left stick to sprint,
click the right stick to swap shoulder, D-pad up flashlight, down camera view, left map, right fire mode,
View/Back opens your pack, Menu/Start pauses.
F3 shows the frame rate, frame time and draw calls.

Benchmark
---------
Double-click "Run benchmark.bat". The game flies the same route over the map every time (about three minutes):
Haven, a full turn on the highest hill, downtown at street level, the thickest forest, the lake, and the whole map
from high up. Don't touch the mouse or keys while it runs. When it ends it opens this folder with three new files:
  z1-benchmark-<date>.txt         a summary to read or send back
  z1-benchmark-<date>.json        the same numbers for tools
  z1-benchmark-<date>-frames.csv  the time of every frame
If this folder can't be written to, they go to %APPDATA%\z1\benchmarks instead.

Your settings
-------------
Settings, key bindings and the saved server are kept in %APPDATA%\z1 (paste that into the Explorer address bar).
Deleting that folder resets them. The game's log is in %APPDATA%\z1\logs.

If Windows says "Windows protected your PC": the game isn't signed with a paid certificate. Click "More info",
then "Run anyway". If something goes wrong, z1.console.exe starts the same game with a window that shows its log.

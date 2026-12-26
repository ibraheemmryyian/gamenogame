@echo off
rem Runs the z1 benchmark: a fixed three-minute flight over the map. Results are saved in this folder.
cd /d "%~dp0"
echo The z1 benchmark is starting. Don't touch the mouse or keys until it ends; this folder opens with the results.
start "" "%~dp0z1.exe" -- offline fly bench %*

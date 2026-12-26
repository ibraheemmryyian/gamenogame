@echo off
rem Double-click to host a HUSH server on this PC. Leave the window open while people play; Ctrl+C saves and stops.
title HUSH server
cd /d "%~dp0"
where node >nul 2>nul
if errorlevel 1 (
  echo.
  echo Node.js is not installed. Get the LTS installer from https://nodejs.org, install it, then double-click this file again.
  echo.
  pause
  exit /b 1
)
node tools\host\host.mjs %*
echo.
echo The server has stopped.
pause

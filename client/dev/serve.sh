#!/bin/sh
# (re)start the render harness dev server on port 3210
P=$(netstat -ano | grep ':3210 ' | grep LISTEN | awk '{print $5}' | head -1); [ -n "$P" ] && taskkill //PID $P //F > /dev/null
cd "$(dirname "$0")/../.." && (npx vite --config client/dev/vite.config.mjs > "${TMP:-/tmp}/vite-render.log" 2>&1 &); sleep 3

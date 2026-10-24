@echo off
title FM-1 Open - Web Simulator Preview
cd /d "%~dp0build\preview"
echo ============================================================
echo   FM-1 Open - Web Simulator Preview (WASM + Web Audio)
echo ============================================================
echo.
echo Launching simulator at http://localhost:8088 ...
echo Keep this window open while testing. Close or press Ctrl+C to stop.
echo.
start http://localhost:8088
python -m http.server 8088

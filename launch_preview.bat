@echo off
title EPIC2 - Web Simulator Preview
cd /d "%~dp0build\preview"
echo ============================================================
echo   EPIC2 - Web Simulator Preview (WASM + Web Audio)
echo ============================================================
echo.
echo Launching simulator at http://localhost:8092 ...
echo Keep this window open while testing. Close or press Ctrl+C to stop.
echo.
start http://localhost:8092
python -m http.server 8092

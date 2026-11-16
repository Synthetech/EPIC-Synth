@echo off
title EPIC Synth - Standalone WebAssembly Emulator
cd /d "%~dp0web"
echo ============================================================
echo   EPIC Synth - Standalone WebAssembly DSP Emulator
echo ============================================================
echo.
echo Launching synth at http://localhost:8080 ...
echo Press Ctrl+C in this terminal window to stop the emulator server.
echo.
start http://localhost:8080
python -m http.server 8080


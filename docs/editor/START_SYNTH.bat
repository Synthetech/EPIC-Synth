@echo off
title Beepy Synth Pro Controller
cd /d "%~dp0"

echo ===================================================
echo   Beepy Synth Pro - Web Controller & Sound Engine  
echo ===================================================
echo.

:: 1. If Node.js is installed globally, use it
where node >nul 2>nul
if %ERRORLEVEL% EQU 0 (
    echo Starting server with Node.js on http://localhost:8085...
    start http://localhost:8085/
    node server.js
    goto :eof
)

:: 2. If development emsdk node exists on this PC, use it
if exist "C:\SYNTH_CODE\BP_Synth_Emulator\emsdk\node\24.19.0_64bit\node.exe" (
    echo Starting server with bundled Node on http://localhost:8085...
    start http://localhost:8085/
    "C:\SYNTH_CODE\BP_Synth_Emulator\emsdk\node\24.19.0_64bit\node.exe" server.js
    goto :eof
)

:: 3. Universal Windows Fallback: Built-in PowerShell (Runs on EVERY Windows PC with zero install!)
echo Starting native Windows server on http://localhost:8085...
start http://localhost:8085/
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0server.ps1"

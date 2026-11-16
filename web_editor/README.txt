======================================================
  Beepy Synth Pro - Web Controller & Sound Engine
======================================================

HOW TO RUN:

• On Windows:
  Double-click START_SYNTH.bat
  (Works on ANY Windows 10/11 PC with zero installation!)

• On Mac:
  Double-click START_SYNTH.command
  (Uses Python 3 or Node.js, built into macOS)
  *Note for Mac: Use Google Chrome, Brave, or Microsoft Edge
   for full USB MIDI hardware support (Safari does not support Web MIDI).

• On Linux:
  Run ./START_SYNTH.sh in terminal

------------------------------------------------------
WHY CAN'T I JUST DOUBLE-CLICK "index.html"?
------------------------------------------------------
Modern web browsers (Chrome, Edge, Brave, Opera) strictly block
Web MIDI hardware access and WebAssembly audio when opening HTML
files directly as local file:// paths due to browser security models.

Double-clicking the launcher script runs a tiny local server on
http://localhost:8085/ which gives you full MIDI communication,
the internal sound engine, and preset saving.
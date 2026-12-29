#!/bin/bash
cd "$(dirname "$0")"

echo "==================================================="
echo "  Beepy Synth Pro - Web Controller & Sound Engine  "
echo "==================================================="
echo ""

# Function to launch browser (prefer Chrome / Brave / Edge on macOS for full Web MIDI support)
launch_browser() {
    sleep 1
    if [ "$(uname)" = "Darwin" ]; then
        if open -a "Google Chrome" "http://localhost:8085/" 2>/dev/null; then
            return
        elif open -a "Brave Browser" "http://localhost:8085/" 2>/dev/null; then
            return
        elif open -a "Microsoft Edge" "http://localhost:8085/" 2>/dev/null; then
            return
        else
            open "http://localhost:8085/"
        fi
    elif [ "$(uname)" = "Linux" ]; then
        xdg-open "http://localhost:8085/" 2>/dev/null || sensible-browser "http://localhost:8085/" 2>/dev/null
    fi
}

# 1. Try Python 3 (built into / standard on macOS)
if command -v python3 >/dev/null 2>&1; then
    echo "Starting server with Python 3 on http://localhost:8085..."
    launch_browser &
    python3 server.py
    exit 0
fi

# 2. Try Node.js
if command -v node >/dev/null 2>&1; then
    echo "Starting server with Node.js on http://localhost:8085..."
    launch_browser &
    node server.js
    exit 0
fi

# 3. Try legacy python
if command -v python >/dev/null 2>&1; then
    echo "Starting server with Python on http://localhost:8085..."
    launch_browser &
    python server.py
    exit 0
fi

echo "==================================================="
echo "[ERROR] Python 3 or Node.js is required on Mac/Linux."
echo "Most Macs have Python 3 installed. If prompted, allow"
echo "Command Line Tools or install Python from python.org."
echo "==================================================="
read -p "Press Enter to exit..."

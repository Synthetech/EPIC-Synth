#!/bin/bash
cd "$(dirname "$0")"

echo "==================================================="
echo "  Beepy Synth Pro - Web Controller & Sound Engine  "
echo "==================================================="
echo ""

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

if command -v python3 >/dev/null 2>&1; then
    echo "Starting server with Python 3 on http://localhost:8085..."
    launch_browser &
    python3 server.py
    exit 0
fi

if command -v node >/dev/null 2>&1; then
    echo "Starting server with Node.js on http://localhost:8085..."
    launch_browser &
    node server.js
    exit 0
fi

if command -v python >/dev/null 2>&1; then
    echo "Starting server with Python on http://localhost:8085..."
    launch_browser &
    python server.py
    exit 0
fi

echo "==================================================="
echo "[ERROR] Python 3 or Node.js is required to run."
echo "==================================================="
read -p "Press Enter to exit..."

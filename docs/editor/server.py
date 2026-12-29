#!/usr/bin/env python3
import http.server
import json
import os
import sys
import urllib.parse

PORT = 8085
BASE_DIR = os.path.dirname(os.path.abspath(__file__))

MIME_TYPES = {
    '.html': 'text/html; charset=utf-8',
    '.js': 'application/javascript; charset=utf-8',
    '.wasm': 'application/wasm',
    '.css': 'text/css; charset=utf-8',
    '.jpg': 'image/jpeg',
    '.jpeg': 'image/jpeg',
    '.png': 'image/png',
    '.svg': 'image/svg+xml',
    '.ico': 'image/x-icon'
}

class SynthHandler(http.server.BaseHTTPRequestHandler):
    def log_message(self, format, *args):
        # Keep terminal output clean
        pass

    def end_headers(self):
        self.send_header('Cache-Control', 'no-cache, no-store, must-revalidate')
        super().end_headers()

    def do_POST(self):
        if self.path == '/api/save_default_bundle':
            content_length = int(self.headers.get('Content-Length', 0))
            body = self.rfile.read(content_length).decode('utf-8')
            try:
                payload = json.loads(body)
                if 'presets' in payload:
                    preset_path = os.path.join(BASE_DIR, 'js', 'default_user_presets.js')
                    preset_js = f"// Automatically bundled default User Presets for Beepy Synth Pro\nwindow.DEFAULT_USER_PRESETS = {json.dumps(payload['presets'], indent=2)};\n"
                    with open(preset_path, 'w', encoding='utf-8') as f:
                        f.write(preset_js)
                if 'eepromB64' in payload:
                    eeprom_path = os.path.join(BASE_DIR, 'js', 'default_eeprom_data.js')
                    eeprom_js = f'// Automatically bundled default 64KB Virtual EEPROM image\nwindow.DEFAULT_EEPROM_B64 = "{payload["eepromB64"]}";\n'
                    with open(eeprom_path, 'w', encoding='utf-8') as f:
                        f.write(eeprom_js)
                res_bytes = json.dumps({'success': True}).encode('utf-8')
                self.send_response(200)
                self.send_header('Content-Type', 'application/json')
                self.send_header('Content-Length', str(len(res_bytes)))
                self.end_headers()
                self.wfile.write(res_bytes)
                print("[Server] Successfully saved default_user_presets.js & default_eeprom_data.js!")
            except Exception as e:
                err_bytes = json.dumps({'error': str(e)}).encode('utf-8')
                self.send_response(500)
                self.send_header('Content-Type', 'application/json')
                self.send_header('Content-Length', str(len(err_bytes)))
                self.end_headers()
                self.wfile.write(err_bytes)
            return
        self.send_error(404, "Endpoint not found")

    def do_GET(self):
        parsed = urllib.parse.urlparse(self.path)
        path = urllib.parse.unquote(parsed.path).lstrip('/')
        if not path:
            path = 'index.html'
        file_path = os.path.normpath(os.path.join(BASE_DIR, path))
        if not file_path.startswith(BASE_DIR) or not os.path.isfile(file_path):
            self.send_error(404, "File not found")
            return

        ext = os.path.splitext(file_path)[1].lower()
        content_type = MIME_TYPES.get(ext, 'application/octet-stream')

        try:
            with open(file_path, 'rb') as f:
                content = f.read()
            self.send_response(200)
            self.send_header('Content-Type', content_type)
            self.send_header('Content-Length', str(len(content)))
            self.end_headers()
            self.wfile.write(content)
        except Exception as e:
            self.send_error(500, f"Error reading file: {e}")

if __name__ == '__main__':
    server_address = ('', PORT)
    try:
        httpd = http.server.HTTPServer(server_address, SynthHandler)
    except Exception as e:
        print(f"[ERROR] Could not start server on port {PORT}: {e}")
        print("Is another server already running on port 8085?")
        sys.exit(1)

    print("==========================================================")
    print(f"  Beepy Synth Pro Web Server running on http://localhost:{PORT}")
    print("  Keep this window open while using the synth.")
    print("==========================================================")
    try:
        httpd.serve_forever()
    except KeyboardInterrupt:
        print("\nStopping server...")
        httpd.server_close()

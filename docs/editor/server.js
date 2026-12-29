const http = require('http');
const fs = require('fs');
const path = require('path');

const mime = {
    '.html': 'text/html',
    '.js': 'application/javascript',
    '.wasm': 'application/wasm',
    '.css': 'text/css',
    '.jpg': 'image/jpeg',
    '.png': 'image/png',
    '.ico': 'image/x-icon',
    '.svg': 'image/svg+xml'
};

const server = http.createServer((req, res) => {
    // API endpoint to save synced presets into a portable JS file inside WebController/js/
    if (req.method === 'POST' && req.url === '/api/save_default_bundle') {
        let body = '';
        req.on('data', chunk => { body += chunk; });
        req.on('end', () => {
            try {
                const payload = JSON.parse(body);
                if (payload.presets) {
                    const presetJs = `// Automatically bundled default User Presets for Beepy Synth Pro\nwindow.DEFAULT_USER_PRESETS = ${JSON.stringify(payload.presets, null, 2)};\n`;
                    fs.writeFileSync(path.join(__dirname, 'js', 'default_user_presets.js'), presetJs);
                }
                if (payload.eepromB64) {
                    const eepromJs = `// Automatically bundled default 64KB Virtual EEPROM image\nwindow.DEFAULT_EEPROM_B64 = "${payload.eepromB64}";\n`;
                    fs.writeFileSync(path.join(__dirname, 'js', 'default_eeprom_data.js'), eepromJs);
                }
                res.writeHead(200, { 'Content-Type': 'application/json' });
                res.end(JSON.stringify({ success: true }));
                console.log('[Server] Successfully saved default_user_presets.js & default_eeprom_data.js!');
            } catch (err) {
                res.writeHead(500, { 'Content-Type': 'application/json' });
                res.end(JSON.stringify({ error: err.message }));
            }
        });
        return;
    }

    // Static file serving
    let decoded = decodeURIComponent(req.url.split('?')[0]);
    if (decoded === '/' || decoded === '') decoded = '/index.html';
    let p = path.join(__dirname, decoded);

    fs.readFile(p, (err, data) => {
        if (err) {
            res.writeHead(404);
            res.end('Not found');
        } else {
            res.setHeader('Cache-Control', 'no-cache, no-store, must-revalidate');
            res.setHeader('Content-Type', mime[path.extname(p).toLowerCase()] || 'application/octet-stream');
            res.end(data);
        }
    });
});

server.listen(8085, () => {
    console.log('WebController server running on http://localhost:8085');
});

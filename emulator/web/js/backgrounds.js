/**
 * backgrounds.js - Dynamic Test Background Selector for Beepy Synth Pro GUI
 * Supports static manifest, dynamic File System Directory Scanning, and Drag & Drop
 */

class BackgroundManager {
    constructor() {
        this.selectEl = document.getElementById('bg-image-select');
        this.btnScan = document.getElementById('btn-browse-bg-folder');
        this.inputFolder = document.getElementById('input-bg-folder');
        this.bgEl = document.getElementById('bg-wallpaper');
        this.storageKey = 'bp_synth_active_background';
        this.customListKey = 'bp_synth_custom_pics';
        this.frostStorageKey = 'bp_synth_frost_blur';

        // Frost elements
        this.frostSlider = document.getElementById('slider-frost');
        this.frostBadge = document.getElementById('frost-val-badge');

        // Known default images
        this.baseImages = [
            "haniaipics-ai-generated-8886048.jpg",
            "haniaipics-ai-generated-8886107.jpg",
            "pixelalexart-hexagon-8794674.jpg",
            "thedigitalartist-background-texture-1382002.jpg",
            "thedigitalartist-hexagon-866195.jpg"
        ];

        // Map of identifier -> { label, url, isBlob }
        this.imagesMap = new Map();

        this.init();
    }

    init() {
        if (!this.selectEl || !this.bgEl) return;

        this.loadImages();
        this.attachEvents();

        // Restore saved background & frost (default to haniaipics-ai-generated-8886107.jpg)
        const defaultBg = 'Test Pics/haniaipics-ai-generated-8886107.jpg';
        let saved = localStorage.getItem(this.storageKey);
        if (!saved || !localStorage.getItem('bp_synth_bg_default_set_v2')) {
            saved = defaultBg;
            localStorage.setItem(this.storageKey, defaultBg);
            localStorage.setItem('bp_synth_bg_default_set_v2', 'true');
        }
        this.applyBackground(saved);

        let savedFrost = localStorage.getItem(this.frostStorageKey);
        if (!savedFrost || !localStorage.getItem('bp_synth_frost_default_v3')) {
            savedFrost = '13';
            localStorage.setItem(this.frostStorageKey, '13');
            localStorage.setItem('bp_synth_frost_default_v3', 'true');
        }
        this.setFrost(savedFrost);
    }

    formatLabel(filename) {
        // Create user-friendly label from filename
        const clean = filename.replace(/\.[^/.]+$/, "");
        if (clean.length > 28) {
            return clean.substring(0, 26) + '...';
        }
        return clean;
    }

    loadImages() {
        this.imagesMap.clear();

        // 1. None option
        this.imagesMap.set('none', { label: 'None (Default Dark)', url: 'none' });

        // 2. Load from window.testPicsManifest or baseImages
        const manifestList = (window.testPicsManifest && Array.isArray(window.testPicsManifest))
            ? window.testPicsManifest
            : this.baseImages;

        manifestList.forEach(filename => {
            const path = `Test Pics/${encodeURIComponent(filename)}`;
            this.imagesMap.set(path, {
                label: this.formatLabel(filename),
                url: path,
                filename: filename
            });
        });

        // 3. Load dynamically scanned / saved pictures from localStorage
        try {
            const custom = JSON.parse(localStorage.getItem(this.customListKey) || '[]');
            if (Array.isArray(custom)) {
                custom.forEach(item => {
                    if (item && item.url && !this.imagesMap.has(item.url)) {
                        this.imagesMap.set(item.url, {
                            label: item.label || item.filename,
                            url: item.url,
                            filename: item.filename
                        });
                    }
                });
            }
        } catch (e) {
            console.warn('Error loading custom backgrounds:', e);
        }

        this.renderOptions();
    }

    renderOptions(activeKey = null) {
        const curVal = activeKey || this.selectEl.value || localStorage.getItem(this.storageKey) || 'none';
        this.selectEl.innerHTML = '';

        // Standard Options
        this.imagesMap.forEach((info, key) => {
            const opt = document.createElement('option');
            opt.value = key;
            opt.textContent = info.label;
            if (key === curVal) opt.selected = true;
            this.selectEl.appendChild(opt);
        });

        // Divider & Scan Action Option
        const optScan = document.createElement('option');
        optScan.value = '__action_scan__';
        optScan.textContent = '📂 Scan / Select "Test Pics" Folder...';
        this.selectEl.appendChild(optScan);
    }

    applyBackground(key) {
        if (!this.imagesMap.has(key)) {
            // Default to none if key not found
            key = 'none';
        }

        const info = this.imagesMap.get(key);
        if (!info || key === 'none') {
            this.bgEl.style.backgroundImage = 'none';
            this.bgEl.style.opacity = '0';
            this.selectEl.value = 'none';
            localStorage.setItem(this.storageKey, 'none');
            return;
        }

        this.bgEl.style.backgroundImage = `url("${info.url}")`;
        this.bgEl.style.opacity = '0.78';
        this.selectEl.value = key;
        localStorage.setItem(this.storageKey, key);
    }

    attachEvents() {
        // Dropdown change
        this.selectEl.addEventListener('change', (e) => {
            const val = e.target.value;
            if (val === '__action_scan__') {
                this.scanFolder();
                // revert select to previous value until scan completes
                const saved = localStorage.getItem(this.storageKey) || 'none';
                this.selectEl.value = saved;
            } else {
                this.applyBackground(val);
            }
        });

        // Scan button click
        if (this.btnScan) {
            this.btnScan.addEventListener('click', (e) => {
                e.preventDefault();
                this.scanFolder();
            });
        }

        // Folder input change fallback
        if (this.inputFolder) {
            this.inputFolder.addEventListener('change', (e) => {
                this.handleFiles(e.target.files);
            });
        }

        // Frost slider live adjustment
        if (this.frostSlider) {
            this.frostSlider.addEventListener('input', (e) => {
                this.setFrost(e.target.value);
            });
        }

        // Drag & Drop onto body or footer
        window.addEventListener('dragover', (e) => {
            e.preventDefault();
        });

        window.addEventListener('drop', (e) => {
            e.preventDefault();
            if (e.dataTransfer && e.dataTransfer.files && e.dataTransfer.files.length > 0) {
                this.handleFiles(e.dataTransfer.files);
            }
        });
    }

    setFrost(val) {
        val = Math.max(0, Math.min(30, parseInt(val, 10) || 0));
        document.documentElement.style.setProperty('--glass-blur', `${val}px`);
        if (this.frostSlider) this.frostSlider.value = val;
        if (this.frostBadge) this.frostBadge.textContent = `${val}px`;
        localStorage.setItem(this.frostStorageKey, val.toString());
    }

    async scanFolder() {
        // Attempt 1: Modern File System Access API (Chromium / Edge)
        if (window.showDirectoryPicker) {
            try {
                const dirHandle = await window.showDirectoryPicker({
                    id: 'bp_synth_test_pics',
                    mode: 'read'
                });
                
                const newFiles = [];
                for await (const entry of dirHandle.values()) {
                    if (entry.kind === 'file') {
                        const file = await entry.getFile();
                        if (file.type.startsWith('image/') || /\.(jpg|jpeg|png|webp|bmp|svg|gif)$/i.test(file.name)) {
                            newFiles.push(file);
                        }
                    }
                }

                if (newFiles.length > 0) {
                    this.handleFiles(newFiles);
                    return;
                }
            } catch (err) {
                if (err.name !== 'AbortError') {
                    console.warn('showDirectoryPicker failed or cancelled, falling back to input:', err);
                } else {
                    return; // user clicked cancel
                }
            }
        }

        // Attempt 2: Fallback to HTML input folder picker
        if (this.inputFolder) {
            this.inputFolder.click();
        }
    }

    handleFiles(filesList) {
        if (!filesList || filesList.length === 0) return;

        let firstKey = null;
        const customToSave = [];

        for (let i = 0; i < filesList.length; i++) {
            const file = filesList[i];
            if (!file.type.startsWith('image/') && !/\.(jpg|jpeg|png|webp|bmp|svg|gif)$/i.test(file.name)) {
                continue;
            }

            // If the file exists directly in Test Pics folder, we can also point to relative path:
            const relPath = `Test Pics/${encodeURIComponent(file.name)}`;
            const objUrl = URL.createObjectURL(file);
            const key = relPath;

            const item = {
                label: this.formatLabel(file.name),
                url: relPath, // relative path to Test Pics
                fallbackUrl: objUrl,
                filename: file.name
            };

            this.imagesMap.set(key, item);
            customToSave.push({
                label: item.label,
                url: item.url,
                filename: item.filename
            });

            if (!firstKey) firstKey = key;
        }

        // Save custom list to localStorage
        try {
            const existing = JSON.parse(localStorage.getItem(this.customListKey) || '[]');
            const merged = [...existing];
            customToSave.forEach(newItem => {
                if (!merged.some(m => m.filename === newItem.filename)) {
                    merged.push(newItem);
                }
            });
            localStorage.setItem(this.customListKey, JSON.stringify(merged));
        } catch (e) {}

        this.renderOptions(firstKey);
        if (firstKey) {
            this.applyBackground(firstKey);
        }
    }
}

document.addEventListener('DOMContentLoaded', () => {
    window.backgroundManager = new BackgroundManager();
});

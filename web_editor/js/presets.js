/**
 * ============================================================================
 * BEEPY SYNTH PRO - Preset Librarian & Reordering Manager (H523)
 * Handles 256 Presets (128 Factory in Flash + 128 User in EEPROM)
 * 4-Slot Staging Dock ("T1..T4"), Drag & Drop, Category Tagging, SysEx Backup
 * ============================================================================
 */

class PresetManager {
    constructor() {
        this.CATEGORIES = [
            'INIT', 'LEAD', 'BASS', 'PAD', 'STRINGS',
            'PLUCK', 'ARP', 'GATER', 'KEYS', 'FX'
        ];

        this.TOTAL_PRESETS = 128;
        this.activeBank = 0; // 0 = Bank P (Factory), 1 = Bank U (User) - actively playing preset
        this.activeSlot = 0; // 0..127 - actively playing preset
        this.viewBank = 0;   // 0 = Bank P, 1 = Bank U - bank currently viewed in librarian
        this.popoutBank = 0; // Bank currently being inspected in popout
        this.popoutSlot = 0; // Slot currently being inspected in popout
        this.filterCategory = -1; // -1 = All
        this.searchQuery = '';
        this.dragMode = 'swap'; // 'swap', 'copy'
        this.draggedSource = null; // { type: 'row'|'dock', index: number }
        this.lastPopoutInteractionTime = 0;

        // Staging Dock (4 temporary slots)
        this.stagingDock = [null, null, null, null];

        // Track dirty (modified) user slots
        this.dirtySlots = new Set();

        // 128 Factory Presets
        this.factoryPresets = this.initFactoryPresets();

        // 128 User Presets (initially loaded from localStorage or initialized)
        this.userPresets = this.loadLocalUserPresets();
        this.committedUserPresets = this.clonePresetArray(this.userPresets);

        this.initDOMElements();
        this.bindEvents();
        this.renderHeaderBezel();
        this.renderTable();
        this.renderDock();

        // Apply initial active preset (0: SUPER SAW) to GUI immediately on boot
        if (this.factoryPresets[0] && this.factoryPresets[0].data && this.factoryPresets[0].isLoaded) {
            this.applyPresetToGUI(this.factoryPresets[0].data);
        }

        // Auto-sync Bank U if MIDI output is already connected on startup
        const midi = window.synthMidi || window.midi;
        if (midi && midi.activeOutput) {
            setTimeout(() => this.onMidiConnected(), 800);
        }

        // Immediately sync all User Presets into Virtual EEPROM for internal WASM engine
        this.syncAllUserPresetsToWasm();
        if (window.wasmSynthAudio && window.wasmSynthAudio.readyPromise) {
            window.wasmSynthAudio.readyPromise.then(() => {
                this.syncAllUserPresetsToWasm();
            });
        }
    }

    syncAllUserPresetsToWasm() {
        if (!window.wasmSynthAudio) return;
        const fullEeprom = new Uint8Array(131072);
        if (window.wasmSynthAudio.virtualEeprom) {
            fullEeprom.set(window.wasmSynthAudio.virtualEeprom.subarray(0, 0x0100), 0);
        }
        for (let s = 0; s < this.TOTAL_PRESETS; s++) {
            const p = this.userPresets[s];
            if (p && p.data) {
                const patch512 = (p.data.length >= 512) ? p.data : this.expand160To512(p.data);
                const addr = 0x0100 + (s * 512);
                fullEeprom.set(patch512, addr);
            }
        }
        if (typeof window.wasmSynthAudio.loadFullEeprom === 'function') {
            window.wasmSynthAudio.loadFullEeprom(fullEeprom);
        } else if (typeof window.wasmSynthAudio.writeEeprom === 'function') {
            for (let s = 0; s < this.TOTAL_PRESETS; s++) {
                const p = this.userPresets[s];
                if (p && p.data) {
                    const patch512 = (p.data.length >= 512) ? p.data : this.expand160To512(p.data);
                    window.wasmSynthAudio.writeEeprom(0x0100 + (s * 512), patch512);
                }
            }
        }
    }

    get currentBank() { return this.activeBank; }
    set currentBank(b) { this.activeBank = b; }
    get currentSlot() { return this.activeSlot; }
    set currentSlot(s) { this.activeSlot = s; }

    expand160To512(data160) {
        if (!data160) return new Uint8Array(512);
        if (data160.length >= 512) return new Uint8Array(data160);
        const buf = new Uint8Array(512);
        // Name: 12 ASCII characters
        for (let i = 0; i < 12; i++) {
            buf[i] = (i < 10 && data160[i]) ? data160[i] : 32;
        }
        buf[12] = 0;
        // Category
        buf[13] = data160[10] || 0;
        // Sound params: raw160[11..159] -> buf[14..162]
        for (let i = 0; i < 149; i++) {
            buf[14 + i] = data160[11 + i] || 0;
        }
        // Engine mode mapping (0=Super, 2=Classic Poly, 3=Classic Mono, 4=4-OP FM)
        const origEng = data160[11] || 0;
        if (origEng === 0) {
            buf[14] = 0; // Super Osc
            buf[170] = 0;
        } else if (origEng === 4) {
            buf[14] = 4; // 4-OP FM
            buf[170] = 0;
        } else {
            buf[14] = (origEng === 3) ? 3 : 2; // Classic Poly (2) or Classic Mono (3)
            buf[170] = (origEng === 3) ? 1 : 0; // 1=Mono, 0=Poly
            if (origEng === 1) {
                if (buf[17] === 0 && buf[15] !== 0) buf[17] = buf[15];
                if (buf[20] === 0 && buf[16] !== 0) buf[20] = buf[16];
            }
        }
        // Phase 2: Dual Filters & Pre-Drive defaults
        buf[163] = 127; // flt2_cutoff
        buf[164] = 0;   // flt2_reso
        buf[165] = 0;   // flt2_type
        buf[166] = 0;   // flt_routing = Serial
        buf[167] = 0;   // flt_link = Off
        buf[168] = 0;   // drive_amt = 0
        buf[169] = 0;   // drive_curve = Off
        // Phase 3: Classic Enhancements defaults
        buf[184] = 96;  // super_stereo_width = 96
        // Phase 4: Expressive Gater
        const gaterPtnVal = ((data160[125] || 0) << 8) | (data160[126] || 0);
        const ptn16 = (gaterPtnVal !== 0) ? gaterPtnVal : 0xAAAA;
        for (let s = 0; s < 16; s++) {
            const on = (ptn16 & (1 << (15 - s))) !== 0;
            const vol = on ? 3 : 0;
            const len = on ? 3 : 1; // 3 = TIE / 100% full hold
            buf[185 + s] = vol;
            buf[217 + s] = len;
            buf[185 + s + 16] = vol;
            buf[217 + s + 16] = len;
        }
        buf[249] = 16; // active steps
        // Phase 4: Sequencer
        const seqRange = data160[147] || 16;
        buf[332] = (seqRange >= 1 && seqRange <= 32) ? seqRange : 16;
        const seqTies = (data160[144] || 0) | ((data160[145] || 0) << 8);
        for (let s = 0; s < 16; s++) {
            const note = data160[128 + s] || 0;
            const tied = (seqTies & (1 << s)) !== 0;
            buf[266 + s] = (note > 0) ? 100 : 0;
            buf[298 + s] = tied ? 3 : 2;
            buf[250 + s] = note;
            buf[266 + s + 16] = buf[266 + s];
            buf[298 + s + 16] = buf[298 + s];
        }
        buf[330] = data160[144] || 0;
        buf[331] = data160[145] || 0;
        return buf;
    }

    initFactoryPresets() {
        const presets = [];
        const factoryData = (typeof window !== 'undefined' && Array.isArray(window.FACTORY_PRESETS_DATA)) ? window.FACTORY_PRESETS_DATA : [];

        for (let i = 0; i < this.TOTAL_PRESETS; i++) {
            let src = (i < factoryData.length && factoryData[i]) ? factoryData[i] : null;
            let data = this.expand160To512(src);
            let nameStr = '';
            for (let b = 0; b < 12; b++) {
                const charCode = data[b];
                nameStr += (charCode >= 32 && charCode <= 126) ? String.fromCharCode(charCode) : ' ';
            }
            nameStr = nameStr.trimEnd() || `PRESET ${i + 1}`;
            const category = (typeof data[13] === 'number') ? data[13] : 0;
            const isLoaded = (data[0] !== 0 || data[14] !== 0);

            presets.push({
                name: nameStr.padEnd(12, ' ').substring(0, 12),
                category: category,
                data: data,
                isLoaded: isLoaded
            });
        }
        return presets;
    }

    loadLocalUserPresets() {
        let saved = localStorage.getItem('epic_user_presets') || localStorage.getItem('beepy_user_presets');
        let parsed = null;
        if (saved) {
            try { parsed = JSON.parse(saved); } catch(e) {}
        }

        const seedPresets = (window.EPIC_USER_PRESETS && Array.isArray(window.EPIC_USER_PRESETS))
            ? window.EPIC_USER_PRESETS
            : (this.factoryPresets || []);

        // If user presets were previously saved in browser localStorage, preserve every user-saved slot
        if (parsed && Array.isArray(parsed) && parsed.length > 0) {
            const loaded = [];
            for (let idx = 0; idx < this.TOTAL_PRESETS; idx++) {
                const p = parsed[idx];
                const seed = seedPresets[idx] || (this.factoryPresets ? this.factoryPresets[idx] : {}) || {};

                // Check if p has valid sound parameters (not all zeroes)
                let pHasSound = false;
                if (p && p.data && p.data.length >= 160) {
                    const checkArr = (p.data instanceof Uint8Array) ? p.data : new Uint8Array(p.data);
                    const slice = (checkArr.length >= 512) ? checkArr.subarray(14, 160) : checkArr.subarray(11, 150);
                    pHasSound = slice.some(b => b > 0);
                }

                // Check if name is clean and non-null
                const pNameClean = p && typeof p.name === 'string' && p.name.trim().length > 0 &&
                                   !p.name.includes('\0') && !/^[\x00-\x1F\x7F-\xFF]+$/.test(p.name.trim());

                // If p was overwritten with an INIT name (e.g. from an empty hardware dump), but seed has a custom saved patch, restore seed!
                const pIsInit = !pNameClean || p.name.trim().startsWith('INIT ') || p.name.trim().startsWith('USER ');
                const seedHasCustom = seed && seed.name && typeof seed.name === 'string' &&
                                      !seed.name.trim().startsWith('INIT ') && !seed.name.trim().startsWith('USER ');
                const preferSeed = (pIsInit && seedHasCustom) || !pNameClean || !pHasSound;

                let name = preferSeed ? (seed.name || `INIT ${String(idx + 1).padStart(3, '0')}`) : p.name;
                name = name.padEnd(12, ' ').substring(0, 12);
                let category = preferSeed ? (seed.category || 0) : ((p && typeof p.category === 'number') ? p.category : (seed.category || 0));

                let dataBytes = null;
                if (!preferSeed && pHasSound && p && p.data && (p.data.length === 512 || (Array.isArray(p.data) && p.data.length === 512))) {
                    dataBytes = new Uint8Array(p.data);
                } else if (!preferSeed && pHasSound && p && p.data && p.data.length >= 160) {
                    dataBytes = this.expand160To512(p.data);
                } else if (seed.data && (seed.data.length === 512 || (Array.isArray(seed.data) && seed.data.length === 512))) {
                    dataBytes = new Uint8Array(seed.data);
                } else if (seed.data && seed.data.length >= 160) {
                    dataBytes = this.expand160To512(seed.data);
                } else {
                    dataBytes = new Uint8Array(512);
                }

                loaded.push({
                    name: name,
                    category: category,
                    data: dataBytes,
                    isLoaded: true
                });
            }
            setTimeout(() => this.saveLocalUserPresets(), 100);
            return loaded;
        }

        // Seeding initial user bank from native 512-byte EPIC_USER_PRESETS if available
        if (window.EPIC_USER_PRESETS && Array.isArray(window.EPIC_USER_PRESETS) && window.EPIC_USER_PRESETS.length === this.TOTAL_PRESETS) {
            return window.EPIC_USER_PRESETS.map((p, idx) => ({
                name: (p.name || `USER ${idx + 1}`).padEnd(12, ' ').substring(0, 12),
                category: (typeof p.category === 'number') ? p.category : 0,
                data: (p.data && p.data.length >= 512) ? new Uint8Array(p.data) : this.expand160To512(p.data),
                isLoaded: true
            }));
        }

        // Default: mirror factory presets with complete sound parameters
        return this.factoryPresets.map((p, idx) => ({
            name: (idx < 36) ? p.name : `INIT ${String(idx + 1).padStart(3, '0')}`.padEnd(12, ' '),
            category: p.category,
            data: new Uint8Array(p.data),
            isLoaded: true
        }));
    }

    saveLocalUserPresets() {
        const payload = this.userPresets.map(p => ({
            name: p.name,
            category: p.category,
            data: Array.from(p.data || [])
        }));
        localStorage.setItem('epic_user_presets', JSON.stringify(payload));
        localStorage.setItem('beepy_user_presets', JSON.stringify(payload));

        // Automatically update the bundled disk files so sharing the WebController folder always has the latest sounds!
        this.debouncedSaveBundleToDisk(payload);
    }

    debouncedSaveBundleToDisk(payload) {
        if (this._diskBundleTimer) clearTimeout(this._diskBundleTimer);
        this._diskBundleTimer = setTimeout(() => {
            try {
                let eepromB64 = localStorage.getItem('bpsynth_eeprom');
                if (!eepromB64 && window.wasmSynthAudio && window.wasmSynthAudio.getEepromBase64) {
                    eepromB64 = window.wasmSynthAudio.getEepromBase64();
                }
                fetch('/api/save_default_bundle', {
                    method: 'POST',
                    headers: { 'Content-Type': 'application/json' },
                    body: JSON.stringify({ presets: payload, eepromB64: eepromB64 || '' })
                }).then(r => r.json()).then(res => {
                    console.log("[PresetManager] Bundled default_user_presets.js updated on disk:", res);
                }).catch(() => {});
            } catch(e) {}
        }, 800);
    }

    clonePresetArray(arr) {
        if (!Array.isArray(arr)) return [];
        return arr.map(p => ({
            name: p.name,
            category: (typeof p.category === 'number') ? p.category : 0,
            data: (p.data && p.data.length >= 160) ? new Uint8Array(p.data) : new Uint8Array(160),
            isLoaded: !!p.isLoaded
        }));
    }

    initDOMElements() {
        // Header Bezel
        this.elHeaderBezel = document.getElementById('header-preset-bezel');
        this.elNumBadge    = document.getElementById('header-preset-num');
        this.elCatBadge    = document.getElementById('header-preset-cat');
        this.elNameDisplay = document.getElementById('header-preset-name');
        this.btnBankToggle = document.getElementById('btn-bank-toggle');
        this.bankToggleVal = document.getElementById('bank-toggle-val');
        this.btnPrev       = document.getElementById('btn-preset-prev');
        this.btnNext       = document.getElementById('btn-preset-next');
        this.btnToggleArrowNav = document.getElementById('btn-toggle-arrow-nav');
        this.btnModalArrowNav  = document.getElementById('btn-modal-arrow-nav');
        const storedNav = localStorage.getItem('epic_arrow_preset_nav');
        this.arrowPresetNavEnabled = (storedNav !== null) ? (storedNav === 'true') : true;
        this.btnToggleDeviceSync = document.getElementById('btn-toggle-device-sync');
        this.btnModalDeviceSync  = document.getElementById('btn-modal-device-sync');
        const storedSync = localStorage.getItem('epic_device_sync_enabled');
        this.deviceSyncEnabled = (storedSync !== null) ? (storedSync === 'true') : true;
        this.btnOpenModal  = document.getElementById('btn-open-preset-manager');
        this.btnQuickSave  = document.getElementById('btn-quick-save');
        this.selectMidiCh  = document.getElementById('global-midi-ch-select');

        // Modal & Grid
        this.modal          = document.getElementById('preset-manager-modal');
        this.btnCloseModal  = document.getElementById('btn-close-preset-modal');
        this.tabFactory     = document.getElementById('tab-bank-factory');
        this.tabUser        = document.getElementById('tab-bank-user');
        this.reorderBar     = document.getElementById('preset-reorder-bar');
        this.dragModeSelect = document.getElementById('drag-mode-select');
        this.gridContainer  = document.getElementById('preset-grid-container');
        this.presetGrid     = document.getElementById('preset-grid');
        this.searchInput    = document.getElementById('preset-search-input');
        this.catFilterWrap  = document.getElementById('category-filter-pills');
        this.footerStats    = document.getElementById('preset-footer-stats');

        // Floating Pop-out Inspector
        this.popout           = document.getElementById('preset-popout');
        if (this.popout && this.popout.parentNode !== document.body) {
            document.body.appendChild(this.popout);
        }
        if (this.popout) {
            this.popout.addEventListener('click', (e) => {
                e.stopPropagation();
                this.lastPopoutInteractionTime = Date.now();
            });
            this.popout.addEventListener('mousedown', (e) => {
                e.stopPropagation();
                this.lastPopoutInteractionTime = Date.now();
            });
        }
        this.popoutSlotBadge  = document.getElementById('popout-slot-badge');
        this.popoutNameInput  = document.getElementById('popout-name-input');
        this.popoutCatSelect  = document.getElementById('popout-cat-select');
        this.popoutBtnCopy    = document.getElementById('popout-btn-copy');
        this.popoutBtnCopySlot= document.getElementById('popout-btn-copy-slot');
        this.popoutBtnRevert  = document.getElementById('popout-btn-revert');
        this.popoutBtnSave    = document.getElementById('popout-btn-save');
        this.popoutCloseBtn   = document.getElementById('popout-close-btn');

        this.popoutSlot       = 0;

        // Populate Category select options in popout
        if (this.popoutCatSelect) {
            this.popoutCatSelect.innerHTML = '';
            this.CATEGORIES.forEach((cat, idx) => {
                const opt = document.createElement('option');
                opt.value = idx;
                opt.textContent = cat;
                this.popoutCatSelect.appendChild(opt);
            });
        }

        // Interactive "Copy To" Cursor Follower & Confirm Dialog
        this.mouseCopyBadge   = document.getElementById('mouse-copy-badge');
        this.copyBadgeSource  = document.getElementById('copy-badge-source');
        this.confirmDialog    = document.getElementById('preset-confirm-dialog');
        this.confirmMsg       = document.getElementById('confirm-dialog-message');
        this.confirmBtnCancel = document.getElementById('confirm-btn-cancel');
        this.confirmBtnAlt    = document.getElementById('confirm-btn-alt');
        this.confirmBtnYes    = document.getElementById('confirm-btn-yes');
        this.copyModeSource   = null;
        this.confirmPendingAction = null;
        this.confirmPendingAltAction = null;

        // Custom Themed Quick Save Dialog & Toast
        this.saveDialog        = document.getElementById('preset-save-dialog');
        this.saveSlotInput     = document.getElementById('save-slot-input');
        this.saveSlotCurName   = document.getElementById('save-slot-current-name');
        this.saveNameInput     = document.getElementById('save-name-input');
        this.saveCatSelect     = document.getElementById('save-cat-select');
        this.saveBtnCancel     = document.getElementById('save-btn-cancel');
        this.saveBtnConfirm    = document.getElementById('save-btn-confirm');
        this.presetToast       = document.getElementById('preset-toast');
        this.toastTimer        = null;

        // Toolbar Buttons
        this.btnSyncAll    = document.getElementById('btn-sync-all-presets');
        this.btnUploadAll  = document.getElementById('btn-upload-all-presets');
        this.btnExportSyx  = document.getElementById('btn-export-syx');
        this.btnImportSyx  = document.getElementById('btn-import-syx');
        this.inputSyxFile  = document.getElementById('input-syx-file');
        this.btnSaveAll    = document.getElementById('btn-save-all-presets');
        this.btnPullActive = document.getElementById('btn-pull-active-preset');
        this.btnPullActiveModal = document.getElementById('btn-pull-active-preset-modal');
        this.btnPushActive = document.getElementById('btn-push-active-preset');
        this.btnPushActiveModal = document.getElementById('btn-push-active-preset-modal');
    }

    bindEvents() {
        // Bank Toggle from Header
        if (this.btnBankToggle) {
            this.btnBankToggle.addEventListener('click', (e) => {
                e.stopPropagation();
                this.toggleActiveBank();
            });
        }
        if (this.elNumBadge) {
            this.elNumBadge.addEventListener('click', (e) => {
                e.stopPropagation();
                this.toggleActiveBank();
            });
        }

        // Header Bezel Nav
        if (this.btnPrev) {
            this.btnPrev.addEventListener('click', () => this.stepPreset(-1));
        }
        if (this.btnNext) {
            this.btnNext.addEventListener('click', () => this.stepPreset(1));
        }
        if (this.btnToggleArrowNav) {
            this.btnToggleArrowNav.addEventListener('click', () => this.toggleArrowNav());
        }
        if (this.btnModalArrowNav) {
            this.btnModalArrowNav.addEventListener('click', () => this.toggleArrowNav());
        }
        this.updateArrowNavUI();
        if (this.btnToggleDeviceSync) {
            this.btnToggleDeviceSync.addEventListener('click', () => this.toggleDeviceSync());
        }
        if (this.btnModalDeviceSync) {
            this.btnModalDeviceSync.addEventListener('click', () => this.toggleDeviceSync());
        }
        this.updateDeviceSyncUI();
        if (this.btnOpenModal) {
            this.btnOpenModal.addEventListener('click', () => this.openModal());
        }
        if (this.btnCloseModal) {
            this.btnCloseModal.addEventListener('click', () => this.closeModal());
        }
        if (this.modal) {
            this.modal.addEventListener('click', (e) => {
                if (e.target === this.modal) this.closeModal();
            });
        }

        // Quick Save from Header
        if (this.btnQuickSave) {
            this.btnQuickSave.addEventListener('click', () => this.quickSaveActivePatch());
        }

        // Pull Active from Header & Modal
        if (this.btnPullActive) {
            this.btnPullActive.addEventListener('click', () => this.pullActivePresetFromHardware());
        }
        if (this.btnPullActiveModal) {
            this.btnPullActiveModal.addEventListener('click', () => this.pullActivePresetFromHardware());
        }

        // Push Active to Hardware from Header & Modal
        if (this.btnPushActive) {
            this.btnPushActive.addEventListener('click', () => this.pushActivePresetToHardware());
        }
        if (this.btnPushActiveModal) {
            this.btnPushActiveModal.addEventListener('click', () => this.pushActivePresetToHardware());
        }

        // Custom Quick Save Dialog Actions
        if (this.saveBtnCancel) {
            this.saveBtnCancel.addEventListener('click', () => this.closeSaveDialog());
        }
        if (this.saveDialog) {
            let mouseDownOnBackdrop = false;
            this.saveDialog.addEventListener('mousedown', (e) => {
                mouseDownOnBackdrop = (e.target === this.saveDialog);
            });
            this.saveDialog.addEventListener('click', (e) => {
                const timeSinceDropdown = Date.now() - (window._lastDropdownClickTime || 0);
                if (e.target === this.saveDialog && mouseDownOnBackdrop && timeSinceDropdown > 350) {
                    this.closeSaveDialog();
                }
                mouseDownOnBackdrop = false;
            });
        }
        if (this.saveSlotInput) {
            this.saveSlotInput.addEventListener('input', () => this.updateSaveDialogSlotPreview());
        }
        if (this.saveBtnConfirm) {
            this.saveBtnConfirm.addEventListener('click', () => this.executeQuickSave());
        }
        [this.saveSlotInput, this.saveNameInput].forEach(inp => {
            if (inp) {
                inp.addEventListener('keydown', (e) => {
                    if (e.key === 'Enter') {
                        e.preventDefault();
                        this.executeQuickSave();
                    } else if (e.key === 'Escape') {
                        e.preventDefault();
                        this.closeSaveDialog();
                    }
                });
            }
        });

        // MIDI Channel Select
        if (this.selectMidiCh) {
            this.selectMidiCh.addEventListener('change', (e) => {
                const ch = parseInt(e.target.value, 10) || 0;
                const midi = window.synthMidi || window.midi;
                if (midi) {
                    midi.midiChannel = ch;
                    // Send CC or SysEx if connected
                    midi.sendCC(109, ch); // CC 109 = Global MIDI Channel
                }
            });
        }

        // Bank Tabs
        if (this.tabFactory) {
            this.tabFactory.addEventListener('click', () => {
                this.closePopout();
                this.setBank(0);
            });
        }
        if (this.tabUser) {
            this.tabUser.addEventListener('click', () => {
                this.closePopout();
                this.setBank(1);
            });
        }

        // Drag Mode Selector
        if (this.dragModeSelect) {
            this.dragModeSelect.addEventListener('change', (e) => {
                this.dragMode = e.target.value;
            });
        }

        // Search Input
        if (this.searchInput) {
            this.searchInput.addEventListener('input', (e) => {
                this.searchQuery = e.target.value.toLowerCase().trim();
                this.renderTable();
            });
        }

        // Category Filter Pills
        if (this.catFilterWrap) {
            this.catFilterWrap.querySelectorAll('.cat-pill').forEach(btn => {
                btn.addEventListener('click', () => {
                    this.catFilterWrap.querySelectorAll('.cat-pill').forEach(b => b.classList.remove('active'));
                    btn.classList.add('active');
                    this.filterCategory = parseInt(btn.getAttribute('data-cat'), 10);
                    this.renderTable();
                });
            });
        }

        // Pop-out Close Button
        if (this.popoutCloseBtn) {
            this.popoutCloseBtn.addEventListener('click', () => this.closePopout());
        }

        // Pop-out Name Input
        if (this.popoutNameInput) {
            this.popoutNameInput.addEventListener('focus', () => {
                this._focusedSlot = this.popoutSlot;
                this._focusedBank = this.popoutBank;
            });
            this.popoutNameInput.addEventListener('keydown', (e) => {
                e.stopPropagation();
                if (e.key === 'Enter') {
                    this.commitPopoutName();
                    this.closePopout();
                } else if (e.key === 'Escape') {
                    this.closePopout();
                }
            });
            this.popoutNameInput.addEventListener('keyup', (e) => e.stopPropagation());
        }

        // Pop-out Category Select
        if (this.popoutCatSelect) {
            this.popoutCatSelect.addEventListener('click', (e) => {
                e.stopPropagation();
                this.lastPopoutInteractionTime = Date.now();
            });
            this.popoutCatSelect.addEventListener('change', (e) => {
                e.stopPropagation();
                this.lastPopoutInteractionTime = Date.now();
                const newCat = parseInt(e.target.value, 10);
                if (this.popoutBank === 1) {
                    if (this.userPresets[this.popoutSlot].category === newCat) return;
                    this.userPresets[this.popoutSlot].category = newCat;
                    this.markSlotDirty(this.popoutSlot);
                    this.renderTable();
                    if (this.popoutBtnRevert) {
                        this.popoutBtnRevert.disabled = false;
                        this.popoutBtnRevert.style.opacity = '1';
                        this.popoutBtnRevert.style.cursor = 'pointer';
                        this.popoutBtnRevert.title = 'Revert uncommitted changes to this slot';
                    }
                    if (this.activeBank === 1 && this.activeSlot === this.popoutSlot) {
                        this.renderHeaderBezel();
                    }
                }
            });
        }

        // Pop-out Copy to Dock
        if (this.popoutBtnCopy) {
            this.popoutBtnCopy.addEventListener('click', () => {
                const patch = (this.popoutBank === 0) ? this.factoryPresets[this.popoutSlot] : this.userPresets[this.popoutSlot];
                let targetDock = this.stagingDock.findIndex(d => d === null);
                if (targetDock === -1) targetDock = 0;

                let srcData;
                if (this.popoutBank === this.activeBank && this.popoutSlot === this.activeSlot) {
                    srcData = this.captureCurrentGuiToPreset(patch.name, patch.category);
                } else if (patch.data && patch.data.length >= 512) {
                    srcData = new Uint8Array(patch.data);
                } else if (patch.data && patch.data.length >= 160) {
                    srcData = this.expand160To512(patch.data);
                } else {
                    srcData = new Uint8Array(512);
                }

                const nameStr = (patch.name || `PATCH ${this.popoutSlot + 1}`).padEnd(12, ' ').substring(0, 12);
                for (let i = 0; i < 12; i++) {
                    srcData[i] = nameStr.charCodeAt(i);
                }
                srcData[12] = 0;
                srcData[13] = (patch.category || 0) & 0x0F;

                this.stagingDock[targetDock] = {
                    name: patch.name,
                    category: patch.category,
                    data: srcData,
                    sourceSlot: this.popoutSlot
                };
                this.renderDock();
                const dockEl = document.getElementById(`dock-slot-${targetDock}`);
                if (dockEl) {
                    dockEl.classList.remove('just-docked');
                    void dockEl.offsetWidth; // trigger reflow
                    dockEl.classList.add('just-docked');
                }
                this.closePopout();
            });
        }

        // Pop-out Copy to Slot -> Interactive Target Mode
        if (this.popoutBtnCopySlot) {
            this.popoutBtnCopySlot.addEventListener('click', (e) => {
                e.stopPropagation();
                const srcSlot = this.popoutSlot;
                const srcBank = this.popoutBank;
                const srcBankLetter = (srcBank === 0) ? 'P' : 'U';
                const srcPreset = (srcBank === 0) ? this.factoryPresets[srcSlot] : this.userPresets[srcSlot];
                const srcNum = String(srcSlot + 1).padStart(3, '0');

                let srcData;
                // If this is the active preset currently loaded, capture live GUI state to ensure all tweaks are included
                if (srcBank === this.activeBank && srcSlot === this.activeSlot) {
                    srcData = this.captureCurrentGuiToPreset(srcPreset.name, srcPreset.category);
                    srcPreset.data = new Uint8Array(srcData);
                    srcPreset.isLoaded = true;
                } else if (srcPreset && srcPreset.data && srcPreset.data.length >= 512) {
                    srcData = new Uint8Array(srcPreset.data);
                } else if (srcPreset && srcPreset.data && srcPreset.data.length >= 160) {
                    srcData = this.expand160To512(srcPreset.data);
                } else {
                    srcData = new Uint8Array(512);
                }

                const nameStr = (srcPreset.name || `PATCH ${srcSlot + 1}`).padEnd(12, ' ').substring(0, 12);
                for (let i = 0; i < 12; i++) {
                    srcData[i] = nameStr.charCodeAt(i);
                }
                srcData[12] = 0;
                srcData[13] = (srcPreset.category || 0) & 0x0F;

                this.closePopout();

                this.startCopyMode({
                    bank: srcBank,
                    slot: srcSlot,
                    bankLetter: srcBankLetter,
                    slotNum: srcNum,
                    name: srcPreset.name.trim(),
                    category: srcPreset.category,
                    data: srcData
                });
            });
        }

        // Confirmation Dialog buttons
        if (this.confirmBtnYes) {
            this.confirmBtnYes.addEventListener('click', () => {
                if (this.confirmDialog) this.confirmDialog.classList.add('hidden');
                if (this.confirmBtnAlt) this.confirmBtnAlt.classList.add('hidden');
                if (this.confirmPendingAction) {
                    this.confirmPendingAction();
                    this.confirmPendingAction = null;
                }
                this.confirmPendingAltAction = null;
            });
        }
        if (this.confirmBtnAlt) {
            this.confirmBtnAlt.addEventListener('click', () => {
                if (this.confirmDialog) this.confirmDialog.classList.add('hidden');
                if (this.confirmBtnAlt) this.confirmBtnAlt.classList.add('hidden');
                if (this.confirmPendingAltAction) {
                    this.confirmPendingAltAction();
                    this.confirmPendingAltAction = null;
                }
                this.confirmPendingAction = null;
            });
        }
        if (this.confirmBtnCancel) {
            this.confirmBtnCancel.addEventListener('click', () => {
                if (this.confirmDialog) this.confirmDialog.classList.add('hidden');
                if (this.confirmBtnAlt) this.confirmBtnAlt.classList.add('hidden');
                this.confirmPendingAction = null;
                this.confirmPendingAltAction = null;
                this.cancelCopyMode();
            });
        }

        // Mouse follower move tracking
        window.addEventListener('mousemove', (e) => {
            if (this.copyModeSource && this.mouseCopyBadge && !this.mouseCopyBadge.classList.contains('hidden')) {
                this.mouseCopyBadge.style.left = `${e.clientX}px`;
                this.mouseCopyBadge.style.top = `${e.clientY}px`;
            }
        });

        // Pop-out Revert
        if (this.popoutBtnRevert) {
            this.popoutBtnRevert.addEventListener('mousedown', () => {
                this._isReverting = true;
            });
            this.popoutBtnRevert.addEventListener('click', () => {
                try {
                    if (this.popoutBank === 1) {
                        if (!this.dirtySlots.has(this.popoutSlot)) {
                            this.showToast("No changes to revert.");
                            this.closePopout();
                            return;
                        }
                        const orig = (this.committedUserPresets && this.committedUserPresets[this.popoutSlot])
                            ? this.committedUserPresets[this.popoutSlot]
                            : null;
                        if (orig) {
                            this.userPresets[this.popoutSlot] = {
                                name: orig.name,
                                category: orig.category,
                                data: new Uint8Array(orig.data || 160),
                                isLoaded: !!orig.isLoaded
                            };
                            this.dirtySlots.delete(this.popoutSlot);
                            this.saveLocalUserPresets();
                            this.renderTable();
                            if (this.activeBank === 1 && this.activeSlot === this.popoutSlot) {
                                this.renderHeaderBezel();
                                if (orig.data && orig.isLoaded) {
                                    this.applyPresetToGUI(orig.data);
                                }
                            }
                            this.showToast(`Reverted U:${String(this.popoutSlot + 1).padStart(3, '0')} to saved state.`);
                        }
                        this.closePopout();
                    }
                } finally {
                    this._isReverting = false;
                }
            });
        }

        // Pop-out Save to Hardware
        if (this.popoutBtnSave) {
            this.popoutBtnSave.addEventListener('click', () => {
                if (this.popoutBank === 1) {
                    this.handlePopoutSave(this.popoutSlot);
                }
            });
        }

        // Close pop-out if clicked outside
        document.addEventListener('click', (e) => {
            if (Date.now() - this.lastPopoutInteractionTime < 400) return;
            if (this.popout && !this.popout.classList.contains('hidden')) {
                if (!this.popout.contains(e.target) && 
                    !e.target.closest('.btn-popout') && 
                    !e.target.closest('#preset-confirm-dialog') &&
                    !e.target.closest('.preset-card')) {
                    this.closePopout();
                }
            }
        });

        // Global Esc key
        window.addEventListener('keydown', (e) => {
            if (e.key === 'Escape') {
                if (this.confirmDialog && !this.confirmDialog.classList.contains('hidden')) {
                    this.confirmDialog.classList.add('hidden');
                    if (this.confirmBtnAlt) this.confirmBtnAlt.classList.add('hidden');
                    this.confirmPendingAction = null;
                    this.confirmPendingAltAction = null;
                    this.cancelCopyMode();
                } else if (this.copyModeSource) {
                    this.cancelCopyMode();
                } else if (this.popout && !this.popout.classList.contains('hidden')) {
                    this.closePopout();
                } else if (this.modal && !this.modal.classList.contains('hidden')) {
                    this.closeModal();
                }
            }
        });

        // Helper: verify if user is actively typing in a text field
        const isTextTyping = (el) => {
            if (!el) return false;
            if (el.isContentEditable) return true;
            const tag = el.tagName;
            if (tag === 'TEXTAREA') return true;
            if (tag === 'INPUT') {
                const type = (el.type || 'text').toLowerCase();
                return (type === 'text' || type === 'password' || type === 'search' || type === 'number' || type === 'email' || type === 'url' || type === 'tel');
            }
            return false;
        };

        // Global 2D Grid Arrow Keys and < > for Auditioning Presets
        window.addEventListener('keydown', (e) => {
            const isLeft = (e.key === 'ArrowLeft' || e.key === '<');
            const isRight = (e.key === 'ArrowRight' || e.key === '>');
            const isUp = (e.key === 'ArrowUp');
            const isDown = (e.key === 'ArrowDown');

            if (!isLeft && !isRight && !isUp && !isDown) return;
            if (!this.arrowPresetNavEnabled) return;

            const activeEl = document.activeElement;
            const targetEl = e.target;
            if (isTextTyping(activeEl) || isTextTyping(targetEl)) return;

            e.preventDefault();
            e.stopPropagation();

            const isModalOpen = (this.modal && !this.modal.classList.contains('hidden'));

            if (isModalOpen) {
                if (isUp) this.stepPresetGrid(-1, 0);
                else if (isDown) this.stepPresetGrid(1, 0);
                else if (isLeft) this.stepPresetGrid(0, -1);
                else if (isRight) this.stepPresetGrid(0, 1);
            } else {
                if (isUp) this.stepPreset(-5);
                else if (isDown) this.stepPreset(5);
                else if (isLeft) this.stepPreset(-1);
                else if (isRight) this.stepPreset(1);
            }
        }, true);

        // Dock Clear buttons
        document.querySelectorAll('.btn-dock-clear').forEach(btn => {
            btn.addEventListener('click', (e) => {
                e.stopPropagation();
                const slotIdx = parseInt(btn.closest('.dock-slot').getAttribute('data-dock'), 10);
                this.clearDockSlot(slotIdx);
            });
        });

        // Dock Slot Drag & Drop
        document.querySelectorAll('.dock-slot').forEach(dockEl => {
            const dockIdx = parseInt(dockEl.getAttribute('data-dock'), 10);

            dockEl.addEventListener('dragover', (e) => {
                e.preventDefault();
                e.dataTransfer.dropEffect = 'copy';
                dockEl.classList.add('drag-hover');
            });

            dockEl.addEventListener('dragleave', () => {
                dockEl.classList.remove('drag-hover');
            });

            dockEl.addEventListener('drop', (e) => {
                e.preventDefault();
                dockEl.classList.remove('drag-hover');
                this.handleDropOnDock(dockIdx);
            });

            dockEl.setAttribute('draggable', 'true');
            dockEl.addEventListener('dragstart', (e) => {
                if (!this.stagingDock[dockIdx]) {
                    e.preventDefault();
                    return;
                }
                this.draggedSource = { type: 'dock', index: dockIdx };
                e.dataTransfer.setData('text/plain', `dock:${dockIdx}`);
                dockEl.classList.add('is-dragging');
            });

            dockEl.addEventListener('dragend', () => {
                dockEl.classList.remove('is-dragging');
                this.draggedSource = null;
            });
        });

        // Librarian Toolbar Actions
        if (this.btnSyncAll) {
            this.btnSyncAll.addEventListener('click', () => {
                if (this.viewBank === 1) {
                    this.dumpAllUserPatchesFromHardware();
                } else {
                    this.syncAllNamesFromHardware(0);
                }
            });
        }
        if (this.btnUploadAll) {
            this.btnUploadAll.addEventListener('click', () => this.uploadAllUserPresetsToDevice());
        }
        if (this.btnExportSyx) {
            this.btnExportSyx.addEventListener('click', () => this.exportSyxBackup());
        }
        if (this.btnImportSyx) {
            this.btnImportSyx.addEventListener('click', () => {
                if (this.inputSyxFile) this.inputSyxFile.click();
            });
        }
        if (this.inputSyxFile) {
            this.inputSyxFile.addEventListener('change', (e) => this.handleSyxFileSelected(e));
        }
        if (this.btnSaveAll) {
            this.btnSaveAll.addEventListener('click', () => this.commitAllUserPatches());
        }
    }

    openModal() {
        if (!this.modal) return;
        this.modal.classList.remove('hidden');
        this.setBank(this.activeBank);
        this.renderDock();
    }

    closeModal() {
        if (!this.modal) return;
        this.closePopout();
        this.cancelCopyMode();
        if (this.confirmDialog) this.confirmDialog.classList.add('hidden');
        this.confirmPendingAction = null;
        this.modal.classList.add('hidden');
    }

    setBank(bank) {
        this.viewBank = bank;
        if (this.tabFactory) this.tabFactory.classList.toggle('active', bank === 0);
        if (this.tabUser) this.tabUser.classList.toggle('active', bank === 1);
        const dragControl = document.querySelector('.drag-mode-control');
        if (dragControl) {
            dragControl.style.opacity = (bank === 1) ? '1' : '0.4';
            dragControl.style.pointerEvents = (bank === 1) ? 'auto' : 'none';
        }
        // Changing viewed bank only refreshes the librarian grid! It never changes the playing patch or header bezel!
        this.renderTable();
    }

    stepPreset(delta) {
        let newSlot = (this.activeSlot + delta) % this.TOTAL_PRESETS;
        if (newSlot < 0) newSlot += this.TOTAL_PRESETS;
        this.loadPreset(this.activeBank, newSlot);
    }

    getGridColumns() {
        if (!this.presetGrid) return 5;
        try {
            const style = window.getComputedStyle(this.presetGrid);
            const cols = style.getPropertyValue('grid-template-columns').trim().split(/\s+/).length;
            return (cols > 0) ? cols : 5;
        } catch (e) {
            return 5;
        }
    }

    stepPresetGrid(rowDelta, colDelta) {
        if (!this.presetGrid) {
            this.stepPreset(rowDelta * 5 + colDelta);
            return;
        }
        const visibleCards = Array.from(this.presetGrid.querySelectorAll('.preset-card:not(.dimmed)'));
        if (visibleCards.length === 0) {
            this.stepPreset(rowDelta * 5 + colDelta);
            return;
        }

        const targetBank = this.viewBank;
        let currIdx = visibleCards.findIndex(c => parseInt(c.getAttribute('data-slot'), 10) === this.activeSlot && targetBank === this.activeBank);
        if (currIdx === -1) {
            currIdx = 0;
        }

        const cols = this.getGridColumns();
        const total = visibleCards.length;

        let nextIdx;
        if (rowDelta !== 0) {
            nextIdx = currIdx + (rowDelta * cols);
            if (nextIdx < 0) {
                const remCol = currIdx % cols;
                const lastRowStart = Math.floor((total - 1) / cols) * cols;
                nextIdx = lastRowStart + remCol;
                if (nextIdx >= total) nextIdx -= cols;
                if (nextIdx < 0) nextIdx = 0;
            } else if (nextIdx >= total) {
                nextIdx = currIdx % cols;
                if (nextIdx >= total) nextIdx = total - 1;
            }
        } else {
            nextIdx = (currIdx + colDelta + total) % total;
        }

        const targetSlot = parseInt(visibleCards[nextIdx].getAttribute('data-slot'), 10);
        this.loadPreset(targetBank, targetSlot);
    }

    updateArrowNavUI() {
        if (this.btnToggleArrowNav) {
            this.btnToggleArrowNav.classList.toggle('active', this.arrowPresetNavEnabled);
            this.btnToggleArrowNav.textContent = this.arrowPresetNavEnabled ? '▲▼ / ◀▶ KEYS' : 'KEYS: OFF';
            this.btnToggleArrowNav.title = `Laptop Arrow Keys (Up/Down/Left/Right or < >) to change presets is ${this.arrowPresetNavEnabled ? 'ENABLED' : 'DISABLED'} (Click to toggle)`;
        }
        if (this.btnModalArrowNav) {
            this.btnModalArrowNav.classList.toggle('active', this.arrowPresetNavEnabled);
            this.btnModalArrowNav.textContent = this.arrowPresetNavEnabled ? '▲▼ / ◀▶ AUDITION: ON' : 'AUDITION: OFF';
            this.btnModalArrowNav.title = `Laptop Arrow Keys (Up/Down/Left/Right or < >) to change presets is ${this.arrowPresetNavEnabled ? 'ENABLED' : 'DISABLED'} (Click to toggle)`;
        }
    }

    toggleArrowNav(forceState) {
        this.arrowPresetNavEnabled = (forceState !== undefined) ? !!forceState : !this.arrowPresetNavEnabled;
        localStorage.setItem('epic_arrow_preset_nav', this.arrowPresetNavEnabled ? 'true' : 'false');
        this.updateArrowNavUI();
    }

    updateDeviceSyncUI() {
        const text = this.deviceSyncEnabled ? '&#8646; DEVICE SYNC: ON' : '&#8646; DEVICE SYNC: OFF';
        const title = this.deviceSyncEnabled
            ? 'Live Device Sync is ON: Selecting presets pulls & mirrors the hardware in real time for fast editing. (Click to switch to Web Library mode)'
            : 'Live Device Sync is OFF: Selecting presets loads from Web/Emulator library (use PUSH to send to hardware). (Click to switch to Device Sync mode)';

        if (this.btnToggleDeviceSync) {
            this.btnToggleDeviceSync.classList.toggle('active', this.deviceSyncEnabled);
            this.btnToggleDeviceSync.innerHTML = text;
            this.btnToggleDeviceSync.title = title;
        }
        if (this.btnModalDeviceSync) {
            this.btnModalDeviceSync.classList.toggle('active', this.deviceSyncEnabled);
            this.btnModalDeviceSync.innerHTML = text;
            this.btnModalDeviceSync.title = title;
        }
    }

    toggleDeviceSync(forceState) {
        this.deviceSyncEnabled = (forceState !== undefined) ? !!forceState : !this.deviceSyncEnabled;
        localStorage.setItem('epic_device_sync_enabled', this.deviceSyncEnabled ? 'true' : 'false');
        this.updateDeviceSyncUI();
        if (this.deviceSyncEnabled) {
            this.showToast('&#8646; Device Sync ON: Presets mirror hardware in real time');
            const midi = window.synthMidi || window.midi;
            if (midi && midi.activeOutput && typeof midi.requestActivePreset === 'function') {
                midi.requestActivePreset();
            }
        } else {
            this.showToast('&#8646; Device Sync OFF: Presets load Web Library (use PUSH to send to synth)');
        }
    }

    toggleActiveBank() {
        const nextBank = (this.activeBank === 0) ? 1 : 0;
        console.log(`[PresetManager] Toggling active bank to ${nextBank === 0 ? 'P (Factory)' : 'U (User)'}`);
        this.loadPreset(nextBank, this.activeSlot);
        if (this.modal && !this.modal.classList.contains('hidden')) {
            this.setBank(nextBank);
        }
    }

    getActivePreset() {
        const bankArr = (this.activeBank === 0) ? this.factoryPresets : this.userPresets;
        return bankArr[this.activeSlot] || { name: 'INIT', category: 0 };
    }

    loadPreset(bank, slot) {
        this.activeBank = bank;
        this.activeSlot = Math.max(0, Math.min(this.TOTAL_PRESETS - 1, slot));
        this.renderHeaderBezel();

        // Fast highlight of active card without rebuilding DOM (preserves double-click & focus)
        if (this.presetGrid) {
            const prevActive = this.presetGrid.querySelector('.preset-card.active');
            if (prevActive) prevActive.classList.remove('active');
            if (this.viewBank === this.activeBank) {
                const newActive = this.presetGrid.querySelector(`.preset-card[data-slot="${this.activeSlot}"]`);
                if (newActive) {
                    newActive.classList.add('active');
                    if (typeof newActive.scrollIntoView === 'function') {
                        newActive.scrollIntoView({ block: 'nearest', behavior: 'smooth' });
                    }
                }
            }
        }

        const targetArr = (bank === 0) ? this.factoryPresets : this.userPresets;
        const currentPreset = targetArr[this.activeSlot];
        const midi = window.synthMidi || window.midi;
        const isDeviceConnected = !!(midi && midi.activeOutput);

        if (this.deviceSyncEnabled && isDeviceConnected) {
            // WORKFLOW 1: Fast Device Editing (Live Mirror)
            // Silence previous notes and send Program Change + Patch Dump Request to hardware
            midi.sendRawMidi([0xB0, 120, 0], 'GUI CC 120 (ALL SOUND OFF)');
            midi.sendRawMidi([0xB0, 123, 0], 'GUI CC 123 (ALL NOTES OFF)');
            if (window.virtualKeybed) {
                if (typeof window.virtualKeybed.resetArpSeqVisualizer === 'function') {
                    window.virtualKeybed.resetArpSeqVisualizer();
                } else {
                    window.virtualKeybed.heldPhysicalKeys.clear();
                    window.virtualKeybed.activeNotes.clear();
                    document.querySelectorAll('.piano-key.active, .piano-key.arp-active, .piano-key.seq-active').forEach(el => {
                        el.classList.remove('active', 'arp-active', 'seq-active');
                    });
                }
            }
            if (window.wasmSynthAudio) {
                window.wasmSynthAudio.clearAudioBuffer();
            }

            midi.sendProgramChange(this.activeSlot, this.activeBank);
            if (this._patchDumpTimeout) clearTimeout(this._patchDumpTimeout);
            this._patchDumpTimeout = setTimeout(() => {
                const curMidi = window.synthMidi || window.midi;
                if (curMidi && curMidi.activeOutput && this.deviceSyncEnabled) {
                    curMidi.requestPatchDump(this.activeBank, this.activeSlot);
                }
            }, 60);
        } else {
            // WORKFLOW 2: Web / Emulator Library Mode
            // 1. If preset data is already cached in memory, apply immediately to GUI
            if (currentPreset && currentPreset.data && currentPreset.data.length >= 160 && (currentPreset.isLoaded || currentPreset.data.slice(11, 100).some(b => b > 0))) {
                console.log(`[PresetManager] Applying cached preset data for Bank ${bank === 0 ? 'P' : 'U'} Slot ${this.activeSlot + 1}`);
                this.applyPresetToGUI(currentPreset.data);
            }

            // 2. Synchronize Virtual EEPROM slot in WASM engine if User Bank
            if (bank === 1 && currentPreset && currentPreset.data && currentPreset.data.length >= 160) {
                const synth = window.wasmSynthAudio || window.wasmSynth;
                if (synth && typeof synth.writeEeprom === 'function') {
                    const patch512 = (currentPreset.data.length >= 512) ? currentPreset.data : this.expand160To512(currentPreset.data);
                    synth.writeEeprom(0x0100 + (this.activeSlot * 512), patch512);
                }
            }

            // 3. Dispatch MIDI commands to synthesizer
            if (isDeviceConnected) {
                // Cut notes and silence previous preset (stops any held arp notes)
                midi.sendRawMidi([0xB0, 120, 0], 'GUI CC 120 (ALL SOUND OFF)');
                midi.sendRawMidi([0xB0, 123, 0], 'GUI CC 123 (ALL NOTES OFF)');
                if (window.virtualKeybed) {
                    if (typeof window.virtualKeybed.resetArpSeqVisualizer === 'function') {
                        window.virtualKeybed.resetArpSeqVisualizer();
                    } else {
                        window.virtualKeybed.heldPhysicalKeys.clear();
                        window.virtualKeybed.activeNotes.clear();
                        document.querySelectorAll('.piano-key.active, .piano-key.arp-active, .piano-key.seq-active').forEach(el => {
                            el.classList.remove('active', 'arp-active', 'seq-active');
                        });
                    }
                }
                if (window.wasmSynthAudio) {
                    window.wasmSynthAudio.clearAudioBuffer();
                }

                midi.sendProgramChange(this.activeSlot, this.activeBank);
                if (currentPreset && currentPreset.data && currentPreset.data.length >= 160) {
                    midi.sendAuditionPatch(currentPreset.data);
                }
            }
        }
    }

    handleProgramChange(slot) {
        this.activeSlot = Math.max(0, Math.min(this.TOTAL_PRESETS - 1, slot));
        this.renderHeaderBezel();
        if (this.presetGrid && this.viewBank === this.activeBank) {
            const prevActive = this.presetGrid.querySelector('.preset-card.active');
            if (prevActive) prevActive.classList.remove('active');
            const newActive = this.presetGrid.querySelector(`.preset-card[data-slot="${this.activeSlot}"]`);
            if (newActive) newActive.classList.add('active');
        }
        if (window.virtualKeybed) {
            if (typeof window.virtualKeybed.resetArpSeqVisualizer === 'function') {
                window.virtualKeybed.resetArpSeqVisualizer();
            } else {
                window.virtualKeybed.heldPhysicalKeys.clear();
                window.virtualKeybed.activeNotes.clear();
                document.querySelectorAll('.piano-key.active, .piano-key.arp-active, .piano-key.seq-active').forEach(el => {
                    el.classList.remove('active', 'arp-active', 'seq-active');
                });
            }
        }

        if (this.deviceSyncEnabled) {
            const midi = window.synthMidi || window.midi;
            if (midi && midi.activeOutput) {
                midi.requestPatchDump(this.activeBank, this.activeSlot);
            }
        } else {
            const targetArr = (this.activeBank === 0) ? this.factoryPresets : this.userPresets;
            if (targetArr[this.activeSlot] && targetArr[this.activeSlot].data && targetArr[this.activeSlot].data.length >= 160) {
                this.applyPresetToGUI(targetArr[this.activeSlot].data);
            }
        }
    }

    handlePatchDump(bank, slot, rawBytes) {
        if (!rawBytes || rawBytes.length < 160) return;

        // If performing automated sequential full dump from H5 hardware, process directly without cache interference!
        if (this.isDumpingAllPatches && bank === 1) {
            const targetArr = this.userPresets;
            if (targetArr[slot]) {
                targetArr[slot].data = new Uint8Array(rawBytes);
                targetArr[slot].isLoaded = true;
                let nameStr = '';
                for (let i = 0; i < 12; i++) {
                    const b = rawBytes[i];
                    nameStr += (b >= 32 && b <= 126) ? String.fromCharCode(b) : ' ';
                }
                targetArr[slot].name = nameStr.trimEnd() || `PATCH ${slot + 1}`;
                targetArr[slot].category = (typeof rawBytes[13] === 'number') ? rawBytes[13] : (rawBytes[10] || 0);
                console.log(`[Preset Dump] Received Slot U:${slot + 1} "${targetArr[slot].name}" (Cat: ${targetArr[slot].category})`);
            }
            this.advanceToNextDumpSlot(slot);
            return;
        }

        const isUserPull = !!this.isPullingActive;
        this.isPullingActive = false;

        // 1. If this slot was recently saved in the Web Controller, reject incoming hardware echo dumps (unless explicit pull)!
        if (!isUserPull && bank === 1 && this.lastSavedSlot === slot && (Date.now() - (this.lastSavedTime || 0)) < 4000) {
            console.log(`[PresetManager] Ignoring hardware dump echo for freshly saved Slot U:${slot + 1}`);
            return;
        }

        // Clear any dirty flag for this slot since we now have fresh data from hardware
        if (this.dirtySlots) {
            this.dirtySlots.delete(slot);
        }

        const targetArr = (bank === 0) ? this.factoryPresets : this.userPresets;
        if (targetArr[slot]) {
            let nameStr = '';
            for (let i = 0; i < 12; i++) {
                const b = rawBytes[i];
                nameStr += (b >= 32 && b <= 126) ? String.fromCharCode(b) : ' ';
            }
            nameStr = nameStr.trimEnd();
            const dumpName = nameStr || `PATCH ${slot + 1}`;
            const isGenericDump = dumpName.startsWith('USER ') || dumpName.startsWith('INIT ');
            const localHasCustom = targetArr[slot].name && !targetArr[slot].name.trim().startsWith('USER ') && !targetArr[slot].name.trim().startsWith('INIT ');

            // Always accept sound data from hardware dump
            targetArr[slot].data = new Uint8Array(rawBytes);
            if (isGenericDump && localHasCustom && !this.isPullingActive && !this.deviceSyncEnabled) {
                console.log(`[PresetManager] Preserving local custom name "${targetArr[slot].name}" against generic dump "${dumpName}" while updating sound data`);
            } else {
                targetArr[slot].name = dumpName;
            }
            targetArr[slot].category = (typeof rawBytes[13] === 'number') ? rawBytes[13] : (rawBytes[10] || 0);
            targetArr[slot].isLoaded = true;

            if (bank === 1) {
                if (!this.isDumpingAllPatches) {
                    this.saveLocalUserPresets();
                    if (window.wasmSynthAudio && typeof window.wasmSynthAudio.writeEeprom === 'function') {
                        const patch512 = (targetArr[slot].data.length >= 512) ? targetArr[slot].data : this.expand160To512(targetArr[slot].data);
                        window.wasmSynthAudio.writeEeprom(0x0100 + (slot * 512), patch512);
                    }
                }
                if (this.committedUserPresets) {
                    this.committedUserPresets[slot] = {
                        name: targetArr[slot].name,
                        category: targetArr[slot].category,
                        data: new Uint8Array(targetArr[slot].data),
                        isLoaded: true
                    };
                }
            }
        }

        // Always sync active state and GUI controls to the patch dump from synth
        this.activeBank = (bank === 0) ? 0 : 1;
        this.activeSlot = slot;
        this.renderHeaderBezel();
        if (this.presetGrid && this.viewBank === this.activeBank) {
            const prevActive = this.presetGrid.querySelector('.preset-card.active');
            if (prevActive) prevActive.classList.remove('active');
            const newActive = this.presetGrid.querySelector(`.preset-card[data-slot="${this.activeSlot}"]`);
            if (newActive) newActive.classList.add('active');
        }
        console.log(`[PresetManager] Applying patch dump to GUI: "${targetArr[slot]?.name || ''}" (Bank ${bank === 0 ? 'P' : 'U'}, Slot ${slot + 1})`);
        this.applyPresetToGUI(targetArr[slot].data);
        if (!this.isDumpingAllPatches) {
            this.showToast(`✓ Received ${bank === 0 ? 'P' : 'U'}:${String(slot + 1).padStart(3, '0')} "${targetArr[slot].name}" from Synth!`);
        }
        this.isPullingActive = false;
    }

    applyPresetToGUI(rawBytes) {
        if (!rawBytes || rawBytes.length < 160) return;
        const d = (rawBytes instanceof Uint8Array) ? rawBytes : new Uint8Array(rawBytes);

        // Apply to WASM worklet audio engine if active
        const synth = window.wasmSynthAudio || window.wasmSynth;
        if (synth && typeof synth.loadPreset === 'function') {
            synth.loadPreset(d);
        }
        const midi = window.synthMidi || window.midi;
        if (midi && typeof midi.clearCcCache === 'function') {
            midi.clearCcCache();
        }
        const toSigned = (b) => (b > 127 ? b - 256 : b);
        const is512 = (d.length >= 512);
        const off = is512 ? 3 : 0;

        try {
            // Helper to safely set rotary knob value without triggering onChange
            const setKnob = (cc, val) => {
                if (window.ccToKnobs && window.ccToKnobs.has(cc)) {
                    window.ccToKnobs.get(cc).forEach(k => k.setValue(val, false));
                }
                if (typeof window.handleVisualizerSync === 'function') {
                    window.handleVisualizerSync(cc, val);
                }
            };

            const setKnobById = (id, val) => {
                const el = document.getElementById(id);
                if (el && el._rotaryKnob) {
                    el._rotaryKnob.setValue(val, false);
                    const cc = parseInt(el.dataset.cc, 10);
                    if (!isNaN(cc) && typeof window.handleVisualizerSync === 'function') {
                        window.handleVisualizerSync(cc, val);
                    }
                }
            };

            // Helper to safely set select element value and sync custom glass dropdown
            const setSelect = (id, val) => {
                const sel = document.getElementById(id);
                if (sel) {
                    sel.value = String(val);
                    if (window.glassDropdowns && typeof window.glassDropdowns.syncSelect === 'function') {
                        window.glassDropdowns.syncSelect(sel);
                    }
                }
            };

            // Helper to safely set checkbox switch and its visual state
            const setSwitch = (id, isOn) => {
                const sw = document.getElementById(id);
                if (sw) {
                    sw.checked = !!isOn;
                }
            };

            // 1. Voice Engine
            let engineMode = 0;
            const rawEng = d[11 + off];
            if (is512) {
                if (rawEng === 0) engineMode = 0;
                else if (rawEng === 4) engineMode = 4;
                else if (rawEng === 2 && (d[22] > 0 || (d[23] > 0 && d[17] === 0 && d[19] === 0))) engineMode = 4;
                else engineMode = (rawEng === 3 || d[170] === 1) ? 3 : 1;
            } else {
                if (rawEng === 0) engineMode = 0;
                else if (rawEng === 4) engineMode = 4;
                else if (rawEng === 3) engineMode = 3;
                else engineMode = 1;
            }
            if (typeof window.switchEngine === 'function') {
                window.switchEngine(engineMode, false);
            }

            // 2. Oscillators & Engine-specific Controls
            const polyWave1 = (rawEng === 1 && d[14 + off] === 0 && d[12 + off] !== 0) ? d[12 + off] : d[14 + off];
            const polyWave2 = d[15 + off];
            const monoWave1 = d[27 + off];
            const monoWave2 = d[28 + off];
            setSelect('poly2-wave1-select', (engineMode === 3) ? monoWave1 : polyWave1);
            setSelect('mono-wave1-select', (engineMode === 1 || engineMode === 2) ? polyWave1 : monoWave1);

            setSelect('poly2-wave2-select', (engineMode === 3) ? monoWave2 : polyWave2);
            setSelect('mono-wave2-select', (engineMode === 1 || engineMode === 2) ? polyWave2 : monoWave2);

            const rawW3 = is512 ? ((d[178] !== undefined && d[178] !== 0) ? d[178] : d[29 + off]) : d[29 + off];
            setSelect('mono-wave3-select', (rawW3 <= 4) ? rawW3 : (rawW3 & 0x03));

            setSelect('super-wave-select', d[24 + off] <= 2 ? d[24 + off] : 0);
            if (is512) {
                setKnobById('super-stereo-width-knob', d[184] !== undefined ? d[184] : 96);
            }

            // FM
            setSelect('fm-template-select', d[19 + off] <= 5 ? d[19 + off] : 0);
            setKnob(53, d[20 + off]); // fm_index
            setKnob(54, Math.max(0, Math.min(126, toSigned(d[21 + off]) + 63))); // fm_envdep
            setKnob(55, d[22 + off]); // fm_feedback
            setKnob(56, Math.max(0, Math.min(126, toSigned(d[23 + off]) + 63))); // fm_ratio

            // Tuning & Detune
            const poly2Off1 = (rawEng === 1 && d[17 + off] === 0 && d[13 + off] !== 0) ? toSigned(d[13 + off]) : toSigned(d[17 + off]);
            const poly2Off2 = toSigned(d[18 + off]);
            const monoTune1 = Math.max(-24, Math.min(24, Math.round((toSigned(d[31 + off]) * 24) / 63)));
            const monoTune2 = Math.max(-24, Math.min(24, Math.round((toSigned(d[32 + off]) * 24) / 63)));
            const off1Val = (engineMode === 3) ? monoTune1 : poly2Off1;
            const off2Val = (engineMode === 3) ? monoTune2 : poly2Off2;
            const cc11Val = Math.max(0, Math.min(127, Math.round(((off1Val + 24) * 127) / 48)));
            const cc12Val = Math.max(0, Math.min(127, Math.round(((off2Val + 24) * 127) / 48)));
            setKnob(11, cc11Val);
            setKnob(12, cc12Val);

            const detuneVal = (engineMode === 1 || engineMode === 2) ? d[16 + off] : ((engineMode === 3) ? d[30 + off] : d[25 + off]);
            setKnob(94, detuneVal);

            // HardSync
            const isSync = d[26 + off] > 0;
            setSwitch('poly-sync-switch', isSync);
            if (typeof window.updateHardSyncUI === 'function') {
                window.updateHardSyncUI(isSync);
            }

            // Phase 3 Classic Enhancements
            if (is512) {
                setSelect('sub-wave-select', d[171] || 0);
                setSelect('sub-oct-select', d[172] || 0);
                const subVolVal = d[173] || 0;
                const fmDepthVal = d[174] || 0;
                const fmEnvVal = Math.max(0, Math.min(126, toSigned(d[175] || 0) + 63));
                setKnobById('sub-vol-knob', subVolVal);
                setKnobById('fm-depth-knob', fmDepthVal);
                setKnobById('fm-env-mod-knob', fmEnvVal);
                setKnobById('analog-drift-knob', d[177] || 0);
                setKnobById('super-stereo-width-knob', d[184] !== undefined ? d[184] : 96);

                // Classic Mono
                setKnobById('mono-drift-knob', d[177] || 0);
            }

            // 3. Amp & Tremolo
            setKnob(41, d[34 + off]); // Amp Atk
            setKnob(42, d[35 + off]); // Amp Dec
            setKnob(43, d[36 + off]); // Amp Sus
            setKnob(44, d[37 + off]); // Amp Rel
            
            const isLegato = d[38 + off] > 0;
            setSwitch('amp-legato-switch', isLegato);
            const legatoContainer = document.getElementById('amp-legato-container');
            if (legatoContainer) legatoContainer.classList.toggle('active', isLegato);

            setKnob(50, d[39 + off]); // Amp Velocity
            setKnob(7, d[40 + off]);  // Amp Volume
            setKnob(57, d[41 + off]); // Trem Depth
            setKnob(58, d[42 + off]); // Trem Speed
            setSelect('trem-wave-select', d[43 + off] <= 5 ? d[43 + off] : 0);
            setKnob(82, d[44 + off]); // Trem Atk
            setKnob(83, d[45 + off]); // Trem Sus
            setKnob(84, d[46 + off]); // Trem Rel

            const isTremInv = d[47 + off] > 0;
            setSwitch('trem-invert-switch', isTremInv);
            const tremInvVal = document.getElementById('trem-invert-val');
            const tremInvContainer = document.getElementById('trem-inv-container');
            if (tremInvVal) tremInvVal.textContent = isTremInv ? 'ON' : 'OFF';
            if (tremInvContainer) tremInvContainer.classList.toggle('active', isTremInv);
            if (window.visualizers && typeof window.visualizers.setInvert === 'function') {
                window.visualizers.setInvert('trem', isTremInv);
            }
            setSelect('trem-dest-select', d[48 + off] <= 2 ? d[48 + off] : 0);
            if (typeof window.updateTremGreyout === 'function') {
                window.updateTremGreyout(d[44 + off]);
            }

            // 4. Pitch & Vibrato
            setKnob(31, d[49 + off]); // Pitch Atk
            setKnob(32, d[50 + off]); // Pitch Dec
            setKnob(33, d[51 + off]); // Pitch Sus
            const monoPdp = toSigned(d[33 + off]);
            const pitchPdp = toSigned(d[52 + off]);
            const pitchDepthCC = pitchPdp + 63;
            setKnob(30, Math.max(0, Math.min(126, pitchDepthCC)));
            ['poly-xpitch-knob', 'mono-xpitch-knob', 'poly-sync-eg-knob', 'mono-sync-eg-knob'].forEach(id => {
                const el = document.getElementById(id);
                if (el && el._rotaryKnob) {
                    el._rotaryKnob.setValue(Math.max(0, Math.min(126, ((engineMode === 1 || engineMode === 3) ? monoPdp : pitchPdp) + 63)), false);
                }
            });
            if (typeof window.updatePitchEGGreyout === 'function') {
                window.updatePitchEGGreyout(pitchDepthCC);
            }

            setKnob(5, d[53 + off]);  // Glide / Portamento
            setKnob(108, d[54 + off]);// Pitch Bend Range

            setKnob(60, d[55 + off]); // Vibrato Speed
            setKnob(59, d[56 + off]); // Vibrato Depth
            setSelect('vibr-wave-select', d[57 + off] <= 5 ? d[57 + off] : 0);
            setKnob(2, d[58 + off]);  // Vibrato Atk (CC 2)
            setKnob(3, d[59 + off]);  // Vibrato Sus (CC 3)
            setKnob(4, d[60 + off]);  // Vibrato Rel (CC 4)

            const isVibrInv = d[61 + off] > 0;
            setSwitch('vibr-invert-switch', isVibrInv);
            const vibrInvVal = document.getElementById('vibr-invert-val');
            const vibrInvContainer = document.getElementById('vibr-inv-container');
            if (vibrInvVal) vibrInvVal.textContent = isVibrInv ? 'ON' : 'OFF';
            if (vibrInvContainer) vibrInvContainer.classList.toggle('active', isVibrInv);
            if (window.visualizers && typeof window.visualizers.setInvert === 'function') {
                window.visualizers.setInvert('vibr', isVibrInv);
            }
            setSelect('vibr-dest-select', d[62 + off] <= 2 ? d[62 + off] : 0);
            if (typeof window.updateVibrGreyout === 'function') {
                window.updateVibrGreyout(d[58 + off]);
            }

            // 5. PWM
            if (typeof window.updatePwmModeUI === 'function') {
                window.updatePwmModeUI(d[63 + off], d[64 + off]);
            }
            setKnob(99, d[63 + off]); // PWM Waveshape
            setKnob(69, d[64 + off]); // PWM Depth
            setKnob(70, d[65 + off]); // PWM Rate
            if (typeof window.updatePwmModeUI === 'function') {
                window.updatePwmModeUI(d[63 + off], d[64 + off]);
            }

            // 6. Filter & Key Tracking
            setKnob(74, d[66 + off]); // Cutoff
            setKnob(71, d[67 + off]); // Resonance
            const fltType = d[68 + off] <= 4 ? d[68 + off] : 1;
            setSelect('filter-mode-select', fltType);
            if (window.visualizers && typeof window.visualizers.updateFilter === 'function') {
                window.visualizers.updateFilter('type', fltType);
            }

            setKnob(45, d[69 + off]); // Filter Atk
            setKnob(46, d[70 + off]); // Filter Dec
            setKnob(47, d[71 + off]); // Filter Sus
            setKnob(48, d[72 + off]); // Filter Rel
            const fltEgDepth = toSigned(d[73 + off]);
            const fltEgCC = Math.max(0, Math.min(126, fltEgDepth + 63));
            setKnob(49, fltEgCC); // Filter Env Depth
            const fltSvg = document.getElementById('flt-env-svg');
            if (fltSvg) {
                fltSvg.classList.toggle('graph-flipped', fltEgCC < 63);
            }

            setKnob(51, d[74 + off]); // Filter Velocity
            setSelect('vcf-lfo-wave-select', d[75 + off] <= 5 ? d[75 + off] : 0);
            setKnob(72, d[76 + off]); // Filter LFO Depth
            setKnob(66, d[77 + off]); // Filter LFO Speed
            setKnob(115, d[78 + off]);// Filter LFO Atk
            setKnob(116, d[79 + off]);// Filter LFO Sus
            setKnob(117, d[80 + off]);// Filter LFO Rel

            const isVcfInv = d[81 + off] > 0;
            setSwitch('vcf-invert-switch', isVcfInv);
            const vcfInvVal = document.getElementById('vcf-invert-val');
            const vcfInvContainer = document.getElementById('vcf-inv-container');
            if (vcfInvVal) vcfInvVal.textContent = isVcfInv ? 'ON' : 'OFF';
            if (vcfInvContainer) vcfInvContainer.classList.toggle('active', isVcfInv);
            if (window.visualizers && typeof window.visualizers.setInvert === 'function') {
                window.visualizers.setInvert('vcf', isVcfInv);
            }
            setSelect('vcf-lfo-dest-select', d[82 + off] <= 2 ? d[82 + off] : 0);
            if (typeof window.updateVcfGreyout === 'function') {
                window.updateVcfGreyout(d[78 + off]);
            }

            const isKeyTrk = d[83 + off] > 0;
            setSwitch('filter-keytrack-switch', isKeyTrk);
            const keyTrackVal = document.getElementById('filter-keytrack-val');
            const keyTrackContainer = document.getElementById('filter-keytrack-container');
            if (keyTrackVal) keyTrackVal.textContent = isKeyTrk ? 'ON' : 'OFF';
            if (keyTrackContainer) keyTrackContainer.classList.toggle('active', isKeyTrk);
            if (typeof window.updateKeytrackUI === 'function') {
                window.updateKeytrackUI(isKeyTrk);
            }
            setKnob(62, d[84 + off]); // Key Track Depth
            setKnob(63, d[85 + off]); // Key Track Curve

            // Phase 2: Dual Filters & Pre-Drive
            if (is512) {
                const flt2Cutoff = d[163] !== undefined ? d[163] : 127;
                const flt2Reso = d[164] || 0;
                const flt2Type = d[165] || 0;
                const fltLinked = d[167] > 0;
                setKnobById('flt2-cutoff-knob', flt2Cutoff);
                setKnobById('flt2-reso-knob', flt2Reso);
                setSelect('flt2-type-select', flt2Type);
                setSelect('flt-routing-select', d[166] || 0);
                setSwitch('flt-link-switch', fltLinked);
                setKnobById('drive-amt-knob', d[168] || 0);
                setSelect('drive-curve-select', d[169] || 0);
                setKnobById('flt-fm-amt-knob', d[182] || 0);
                setSelect('flt-fm-src-select', d[183] || 0);
                if (window.visualizers) {
                    if (typeof window.visualizers.updateFilterLink === 'function') {
                        window.visualizers.updateFilterLink(fltLinked);
                    }
                    if (typeof window.visualizers.updateFilter2 === 'function') {
                        window.visualizers.updateFilter2('cutoff', flt2Cutoff);
                        window.visualizers.updateFilter2('reso', flt2Reso);
                        window.visualizers.updateFilter2('type', flt2Type);
                    }
                }
            } else if (window.visualizers) {
                if (typeof window.visualizers.updateFilterLink === 'function') {
                    window.visualizers.updateFilterLink(false);
                }
                if (typeof window.visualizers.updateFilter2 === 'function') {
                    window.visualizers.updateFilter2('type', 0);
                }
            }

            // Paraphonic Mode (per-preset setting at offset 333)
            const isPara = (is512 && d[333] !== undefined) ? (d[333] > 0) : false;
            if (typeof window.updateParaphonicUI === 'function') {
                window.updateParaphonicUI(isPara, true);
            }

            // Panning FX (offsets 334..339)
            const panMode = (is512 && d[334] !== undefined && d[334] <= 15) ? d[334] : 0;
            let panDepth = (is512 && d[335] !== undefined && d[335] <= 127) ? d[335] : 64;
            let panRate = (is512 && d[336] !== undefined && d[336] <= 127) ? d[336] : 64;
            let panCenter = (is512 && d[337] !== undefined && d[337] <= 127) ? d[337] : 64;
            // Default uninitialized or zeroed centers to 64 (center)
            if (panDepth === 0 && panRate === 0 && panCenter === 0) {
                panDepth = 64;
                panRate = 64;
                panCenter = 64;
            } else if (panCenter === 0 && (panMode === 0 || (panDepth === 0 && panRate === 0))) {
                panCenter = 64;
            }
            const panEnvMod = (is512 && d[338] !== undefined && d[338] <= 3) ? d[338] : 0;
            const panPol = (is512 && d[339] !== undefined && d[339] <= 2) ? d[339] : 0;
            if (typeof window.updatePanUI === 'function') {
                window.updatePanUI(panMode, panDepth, panRate, panCenter, panEnvMod, panPol, false);
            }
            setSelect('pan-mode-select', panMode);
            setSelect('pan-env-select', panEnvMod);
            setSelect('pan-pol-select', panPol);

            // 7. Effects
            // Delay
            const isDelay = d[86 + off] > 0;
            setSwitch('delay-switch', isDelay);
            setSelect('delay-mode-select', d[87 + off] <= 5 ? d[87 + off] : 0);
            setKnob(14, d[88 + off]); // Time
            setKnob(15, d[89 + off]); // Feedback
            setKnob(16, d[90 + off]); // Wet Mix
            setKnob(19, d[91 + off]); // Xpand
            setKnob(18, d[92 + off]); // Wow/Flut
            if (typeof window.updateDelayGreyout === 'function') {
                window.updateDelayGreyout(isDelay);
            }

            // Chorus
            const isChorus = d[93 + off] > 0;
            setSwitch('chorus-switch', isChorus);
            setKnob(91, d[94 + off]); // Rate
            setKnob(92, d[95 + off]); // Depth
            setKnob(93, d[96 + off]); // Mix
            if (typeof window.updateChorusGreyout === 'function') {
                window.updateChorusGreyout(isChorus);
            }

            // Phaser
            const isPhaser = d[97 + off] > 0;
            setSwitch('phaser-switch', isPhaser);
            setKnob(27, d[98 + off]);  // Rate
            setKnob(28, d[99 + off]);  // Depth
            setKnob(29, d[100 + off]); // Feedback
            setSelect('phaser-stages-select', d[101 + off] <= 2 ? d[101 + off] : 1);
            setKnob(109, d[102 + off]);// Mix
            if (typeof window.updatePhaserGreyout === 'function') {
                window.updatePhaserGreyout(isPhaser);
            }

            // Reverb
            const isReverb = d[103 + off] > 0;
            setSwitch('reverb-switch', isReverb);
            setSelect('reverb-mode-select', d[104 + off] <= 5 ? d[104 + off] : 0);
            setKnob(87, d[105 + off]); // Decay
            setKnob(88, d[106 + off]); // Damp
            setKnob(89, d[107 + off]); // Mix
            if (typeof window.updateReverbGreyout === 'function') {
                window.updateReverbGreyout(isReverb);
            }

            // Ring Mod
            const isRingMod = d[108 + off] > 0;
            setSwitch('ringmod-switch', isRingMod);
            setKnob(103, d[109 + off]); // Freq
            setKnob(104, d[110 + off]); // Depth
            setKnob(105, d[111 + off]); // Mix
            setKnob(106, d[112 + off]); // LFO Depth
            const isRingTrk = d[113 + off] > 0;
            setSwitch('ringmod-trk', isRingTrk);
            if (typeof window.updateRingModGreyout === 'function') {
                window.updateRingModGreyout(isRingMod);
            }

            // 8. ModWheels
            setSelect('modwheel-1-select', d[114 + off] <= 12 ? d[114 + off] : 0);
            setSelect('modwheel-2-select', d[115 + off] <= 12 ? d[115 + off] : 0);
            setSelect('modwheel-3-select', d[116 + off] <= 12 ? d[116 + off] : 0);

            // 9. Arpeggiator
            const isArp = d[117 + off] > 0;
            setSwitch('arp-switch', isArp);
            if (typeof window.updateArpGreyout === 'function') {
                window.updateArpGreyout(isArp);
            }
            setSwitch('arp-hold-switch', d[118 + off] > 0);
            setSwitch('arp-octplus-switch', d[119 + off] > 0);
            const arpNoteSizeVal = (d[120 + off] === 0 || d[120 + off] > 5) ? 2 : d[120 + off];
            setSelect('arp-notesize-select', arpNoteSizeVal);
            setSelect('arp-mode-select', d[121 + off] <= 8 ? d[121 + off] : 0);
            const tempoVal = (d[122 + off] === 0 || d[122 + off] === 120) ? 51 : d[122 + off];
            setKnob(35, tempoVal);
            const arpScaleVal = (window.stepSequencer && typeof window.stepSequencer.scaleIdx === 'number')
                ? window.stepSequencer.scaleIdx
                : 0;
            setSelect('arp-scale-select', arpScaleVal);

            // 10. Trance Gater
            const isGater = d[123 + off] > 0;
            setSwitch('gater-switch', isGater);
            const noteSize = (typeof d[127 + off] === 'number' && d[127 + off] <= 5) ? d[127 + off] : 3;

            if (window.tranceGater) {
                if (is512) {
                    const stepVols = Array.from(d.slice(185, 217));
                    const stepLens = Array.from(d.slice(217, 249));
                    const activeSteps = (d[249] >= 1 && d[249] <= 32) ? d[249] : 16;
                    window.tranceGater.loadPresetGater({
                        isEnabled: isGater ? 1 : 0,
                        stepVols: stepVols,
                        stepLens: stepLens,
                        activeSteps: activeSteps,
                        noteSize: noteSize
                    });
                } else {
                    let ptn16 = ((d[125] || 0) << 8) | (d[126] || 0);
                    if (ptn16 === 0) ptn16 = 0xAAAA;
                    const stepVols = new Array(32).fill(0);
                    const stepLens = new Array(32).fill(1);
                    for (let s = 0; s < 16; s++) {
                        const on = (ptn16 & (1 << (15 - s))) !== 0;
                        stepVols[s] = on ? 3 : 0;
                        stepLens[s] = on ? 3 : 1;
                        stepVols[s + 16] = stepVols[s];
                        stepLens[s + 16] = stepLens[s];
                    }
                    window.tranceGater.loadPresetGater({
                        isEnabled: isGater ? 1 : 0,
                        stepVols: stepVols,
                        stepLens: stepLens,
                        activeSteps: 16,
                        noteSize: noteSize
                    });
                }
            }

            // 11. Step Sequencer
            if (window.stepSequencer) {
                const seqNotes = [];
                for (let i = 0; i < 16; i++) {
                    seqNotes.push(d[128 + off + i]);
                }
                if (is512) {
                    for (let i = 0; i < 16; i++) {
                        seqNotes.push(d[250 + i] || 0);
                    }
                    const seqVels = Array.from(d.slice(266, 298));
                    const seqLens = Array.from(d.slice(298, 330));
                    const tiesLow = (d[144 + off] & 0xFF) | ((d[145 + off] & 0xFF) << 8);
                    const tiesHigh = (d[330] & 0xFF) | ((d[331] & 0xFF) << 8);
                    const seqTies = (tiesLow | (tiesHigh << 16)) >>> 0;
                    const seqNoteSize = d[146 + off] <= 5 ? d[146 + off] : 3;
                    const seqRange = (d[332] >= 1 && d[332] <= 32) ? d[332] : ((d[147 + off] >= 1 && d[147 + off] <= 16) ? d[147 + off] : 16);
                    const seqPlayMode = d[148 + off] <= 3 ? d[148 + off] : 0;
                    const seqLoopMode = d[149 + off] <= 3 ? d[149 + off] : 0;
                    const seqScaleIdx = d[150 + off] <= 8 ? d[150 + off] : 0;
                    const seqBeatLoop = (d[151 + off] !== undefined && d[151 + off] !== 255) ? d[151 + off] : 0;

                    window.stepSequencer.loadPresetSequence({
                        notes: seqNotes,
                        velocities: seqVels,
                        gateLengths: seqLens,
                        ties: seqTies,
                        noteSize: seqNoteSize,
                        range: seqRange,
                        playMode: seqPlayMode,
                        loopMode: seqLoopMode,
                        scaleIdx: seqScaleIdx,
                        beatLoop: seqBeatLoop
                    });
                } else {
                    const seqTies = (d[144] & 0xFF) | ((d[145] & 0xFF) << 8);
                    const seqNoteSize = d[146] <= 5 ? d[146] : 3;
                    const seqRange = (d[147] >= 1 && d[147] <= 16) ? d[147] : 16;
                    const seqPlayMode = d[148] <= 3 ? d[148] : 0;
                    const seqLoopMode = d[149] <= 3 ? d[149] : 0;
                    const seqScaleIdx = d[150] <= 8 ? d[150] : 0;
                    const seqBeatLoop = (d[151] !== undefined && d[151] !== 255) ? d[151] : 0;

                    window.stepSequencer.loadPresetSequence({
                        notes: seqNotes,
                        ties: seqTies,
                        noteSize: seqNoteSize,
                        range: seqRange,
                        playMode: seqPlayMode,
                        loopMode: seqLoopMode,
                        scaleIdx: seqScaleIdx,
                        beatLoop: seqBeatLoop
                    });
                }
            }

            // 12. Re-evaluate FX and Filter limitations
            if (typeof window.evaluateFxAndFilterLimits === 'function') {
                window.evaluateFxAndFilterLimits();
            }
        } catch (err) {
            console.error("[PresetManager] Error applying preset to GUI:", err);
        }
    }

    captureCurrentGuiToPreset(name, category) {
        // Start from active patch data or clean 512B template
        const activePatch = this.getActivePreset();
        const data = new Uint8Array(512);
        if (activePatch && activePatch.data && activePatch.data.length >= 512) {
            data.set(activePatch.data);
        } else if (activePatch && activePatch.data && activePatch.data.length >= 160) {
            data.set(this.expand160To512(activePatch.data));
        }

        // Helpers to read GUI controls
        const getKnob = (cc, defVal = 0) => {
            if (window.ccToKnobs && window.ccToKnobs.has(cc)) {
                const list = window.ccToKnobs.get(cc);
                if (list && list.length > 0 && typeof list[0].value === 'number') {
                    return list[0].value;
                }
            }
            return defVal;
        };

        const getKnobById = (id, defVal = 0) => {
            const el = document.getElementById(id);
            if (el && el._rotaryKnob && typeof el._rotaryKnob.value === 'number') {
                return el._rotaryKnob.value;
            }
            return defVal;
        };

        const getSelect = (id, defVal = 0) => {
            const el = document.getElementById(id);
            if (!el) return defVal;
            const parsed = parseInt(el.value, 10);
            return isNaN(parsed) ? defVal : parsed;
        };

        const getSwitch = (id) => {
            const el = document.getElementById(id);
            return (el && el.checked) ? 1 : 0;
        };

        const toSignedByte = (val) => {
            let v = Math.round(val);
            if (v < 0) v = (v + 256) & 0xFF;
            return v & 0xFF;
        };

        // 1. Name (0..11) & Null terminator (12)
        const nameStr = (name || 'USER').padEnd(12, ' ').substring(0, 12);
        for (let i = 0; i < 12; i++) {
            data[i] = nameStr.charCodeAt(i);
        }
        data[12] = 0;

        // 2. Category (13)
        data[13] = (typeof category === 'number') ? (category & 0x0F) : 0;

        // 3. Engine Mode (14) & Classic PlayMode (170)
        let activeEngine = 0;
        const activeTab = document.querySelector('.engine-tab-btn.active');
        if (activeTab && activeTab.dataset.engine !== undefined) {
            activeEngine = parseInt(activeTab.dataset.engine, 10) || 0;
        } else if (typeof window.currentEngineMode === 'number') {
            activeEngine = window.currentEngineMode;
        }

        if (activeEngine === 0) {
            data[14] = 0; // Super
            data[170] = 0;
        } else if (activeEngine === 4) {
            data[14] = 4; // FM (canonical hardware 4)
            data[170] = 0;
        } else if (activeEngine === 3) {
            data[14] = 3; // Classic Mono
            data[170] = 1; // Mono
        } else {
            data[14] = 2; // Classic Poly
            data[170] = 0; // Poly
        }

        // 4. Oscillators per Engine (Stored at 15..36)
        const cc11 = getKnob(11, 64);
        const cc12 = getKnob(12, 64);
        const off1Val = Math.max(-24, Math.min(24, Math.round((cc11 * 48) / 127) - 24));
        const off2Val = Math.max(-24, Math.min(24, Math.round((cc12 * 48) / 127) - 24));
        const cc94 = getKnob(94, 20);

        if (activeEngine === 1 || activeEngine === 2) {
            // Classic Poly active: update poly1/poly2 waveforms, tune, and detune
            const w1 = getSelect('poly2-wave1-select', 0);
            const w2 = getSelect('poly2-wave2-select', 0);
            data[15] = w1;
            data[16] = toSignedByte(off1Val);
            data[17] = w1;
            data[18] = w2;
            data[19] = cc94;
            data[20] = toSignedByte(off1Val);
            data[21] = toSignedByte(off2Val);
        } else if (activeEngine === 3) {
            // Classic Mono active: update mono waveforms, tune, and detune
            data[30] = getSelect('mono-wave1-select', 0);
            data[31] = getSelect('mono-wave2-select', 0);
            data[32] = getSelect('mono-wave3-select', 0);
            data[33] = cc94;
            data[34] = toSignedByte(Math.round((off1Val * 63) / 24));
            data[35] = toSignedByte(Math.round((off2Val * 63) / 24));
        } else if (activeEngine === 0) {
            // Super Osc active: update super wave and spread
            data[27] = getSelect('super-wave-select', 0);
            data[28] = cc94;
        }

        // Always capture non-shared engine-specific selects
        data[22] = getSelect('fm-template-select', 0);
        data[23] = getKnob(53, 0); // index
        data[24] = toSignedByte(Math.max(-63, Math.min(63, getKnob(54, 63) - 63))); // envdep
        data[25] = getKnob(55, 0); // feedback
        data[26] = toSignedByte(Math.max(-63, Math.min(63, getKnob(56, 63) - 63))); // ratio
        data[27] = getSelect('super-wave-select', 0);
        data[29] = getSwitch('poly-sync-switch') ? 1 : 0;
        data[32] = getSelect('mono-wave3-select', 0);

        const xpEl = (activeEngine === 3)
            ? (document.getElementById('mono-sync-eg-knob') || document.getElementById('poly-sync-eg-knob'))
            : (document.getElementById('poly-sync-eg-knob') || document.getElementById('mono-sync-eg-knob'));
        const xpVal = (xpEl && xpEl._rotaryKnob) ? xpEl._rotaryKnob.value : getKnob(30, 63);
        data[36] = toSignedByte(Math.max(-63, Math.min(63, xpVal - 63)));

        // 5. Amp & Tremolo (37..51)
        data[37] = getKnob(41, 10); // Amp Atk
        data[38] = getKnob(42, 30); // Amp Dec
        data[39] = getKnob(43, 127);// Amp Sus
        data[40] = getKnob(44, 40); // Amp Rel
        data[41] = getSwitch('amp-legato-switch');
        data[42] = getKnob(50, 0);  // Amp Velocity
        data[43] = getKnob(7, 100); // Amp Volume
        data[44] = getKnob(57, 0);  // Trem Depth
        data[45] = getKnob(58, 64); // Trem Speed
        data[46] = getSelect('trem-wave-select', 0);
        data[47] = getKnob(82, 0);  // Trem Atk
        data[48] = getKnob(83, 127);// Trem Sus
        data[49] = getKnob(84, 0);  // Trem Rel
        data[50] = getSwitch('trem-invert-switch');
        data[51] = getSelect('trem-dest-select', 0);

        // 6. Pitch & Vibrato (52..65)
        data[52] = getKnob(31, 10); // Pitch Atk
        data[53] = getKnob(32, 30); // Pitch Dec
        data[54] = getKnob(33, 127);// Pitch Sus
        const pitchDepthEl = document.getElementById('pitch-depth-knob');
        const pitchDepthVal = (pitchDepthEl && pitchDepthEl._rotaryKnob) ? pitchDepthEl._rotaryKnob.value : getKnob(30, 63);
        data[55] = toSignedByte(Math.max(-63, Math.min(63, pitchDepthVal - 63)));
        data[56] = getKnob(5, 0);   // Glide
        data[57] = getKnob(108, 12);// Pitch Bend Range
        data[58] = getKnob(60, 64); // Vibrato Speed
        data[59] = getKnob(59, 0);  // Vibrato Depth
        data[60] = getSelect('vibr-wave-select', 0);
        data[61] = getKnob(2, 0);   // Vibrato Atk (CC 2)
        data[62] = getKnob(3, 127); // Vibrato Sus (CC 3)
        data[63] = getKnob(4, 0);   // Vibrato Rel (CC 4)
        data[64] = getSwitch('vibr-invert-switch');
        data[65] = getSelect('vibr-dest-select', 0);

        // 7. PWM (66..68)
        data[66] = getKnob(99, 0);  // PWM wave
        data[67] = getKnob(69, 0);  // PWM depth
        data[68] = getKnob(70, 64); // PWM rate

        // 8. Filter & Tracking (69..88)
        data[69] = getKnob(74, 127);// Cutoff
        data[70] = getKnob(71, 0);  // Reso
        data[71] = getSelect('filter-mode-select', 1);
        data[72] = getKnob(45, 10); // Flt Atk
        data[73] = getKnob(46, 30); // Flt Dec
        data[74] = getKnob(47, 127);// Flt Sus
        data[75] = getKnob(48, 40); // Flt Rel
        data[76] = toSignedByte(Math.max(-63, Math.min(63, getKnob(49, 63) - 63))); // Flt env depth
        data[77] = getKnob(51, 0);  // Flt Vel
        data[78] = getSelect('vcf-lfo-wave-select', 0);
        data[79] = getKnob(72, 0);  // Flt LFO depth
        data[80] = getKnob(66, 64); // Flt LFO speed
        data[81] = getKnob(115, 0); // Flt LFO atk
        data[82] = getKnob(116, 127);// Flt LFO sus
        data[83] = getKnob(117, 0); // Flt LFO rel
        data[84] = getSwitch('vcf-invert-switch');
        data[85] = getSelect('vcf-lfo-dest-select', 0);
        data[86] = getSwitch('filter-keytrack-switch');
        data[87] = getKnob(62, 0);  // Key Track Depth
        data[88] = getKnob(63, 64); // Key Track Curve

        // 9. Effects (89..116)
        // Delay (89..95)
        data[89] = getSwitch('delay-switch');
        data[90] = getSelect('delay-mode-select', 0);
        data[91] = getKnob(14, 50); // Delay Time
        data[92] = getKnob(15, 40); // Delay Feedback
        data[93] = getKnob(16, 35); // Delay Mix
        data[94] = getKnob(19, 0);  // Delay Xpand
        data[95] = getKnob(18, 0);  // Delay Wow

        // Chorus (96..99)
        data[96] = getSwitch('chorus-switch');
        data[97] = getKnob(91, 40); // Chorus Rate
        data[98] = getKnob(92, 50); // Chorus Depth
        data[99] = getKnob(93, 35); // Chorus Mix

        // Phaser (100..105)
        data[100] = getSwitch('phaser-switch');
        data[101] = getKnob(27, 35); // Phaser Rate
        data[102] = getKnob(28, 45); // Phaser Depth
        data[103] = getKnob(29, 50); // Phaser Feedback
        data[104] = getSelect('phaser-stages-select', 1);
        data[105] = getKnob(109, 35); // Phaser Mix

        // Reverb (106..110)
        data[106] = getSwitch('reverb-switch');
        data[107] = getSelect('reverb-mode-select', 0);
        data[108] = getKnob(87, 64); // Reverb Decay
        data[109] = getKnob(88, 40); // Reverb Damp
        data[110] = getKnob(89, 50); // Reverb Mix

        // Ring Mod (111..116)
        data[111] = getSwitch('ringmod-switch');
        data[112] = getKnob(103, data[112] || 0);
        data[113] = getKnob(104, data[113] || 0);
        data[114] = getKnob(105, data[114] || 0);
        data[115] = getKnob(106, data[115] || 0);
        data[116] = getSwitch('ringmod-trk');

        // ModWheels (117..119)
        data[117] = getSelect('modwheel-1-select', data[117] || 0);
        data[118] = getSelect('modwheel-2-select', data[118] || 0);
        data[119] = getSelect('modwheel-3-select', data[119] || 0);

        // 10. Arp & Gater (120..130)
        data[120] = getSwitch('arp-switch');
        data[121] = getSwitch('arp-hold-switch');
        data[122] = getSwitch('arp-octplus-switch');
        data[123] = getSelect('arp-notesize-select', 2);
        data[124] = getSelect('arp-mode-select', 0);
        data[125] = getKnob(35, 51); // Tempo

        const isGaterLive = (window.tranceGater && typeof window.tranceGater.isEnabled === 'number')
            ? (window.tranceGater.isEnabled > 0 ? 1 : 0)
            : getSwitch('gater-switch');
        data[126] = isGaterLive;
        data[127] = 0;
        let curPattern = 0xAAAA;
        let curNoteSize = 3;
        if (window.tranceGater) {
            curNoteSize = (typeof window.tranceGater.noteSize === 'number') ? window.tranceGater.noteSize : 3;
            curPattern = 0;
            for (let s = 0; s < 16; s++) {
                if (window.tranceGater.stepVols[s] > 0) {
                    curPattern |= (1 << (15 - s));
                }
            }
        }
        data[128] = (curPattern >> 8) & 0xFF;
        data[129] = curPattern & 0xFF;
        data[130] = curNoteSize & 0x07;

        // 11. Legacy Sequencer Compatibility (131..153)
        if (window.stepSequencer) {
            for (let i = 0; i < 16; i++) {
                data[131 + i] = (typeof window.stepSequencer.notes[i] === 'number') ? (window.stepSequencer.notes[i] & 0x7F) : 0;
            }
            const ties = window.stepSequencer.tieMask || 0;
            data[147] = ties & 0xFF;
            data[148] = (ties >> 8) & 0xFF;
            data[149] = (typeof window.stepSequencer.noteSize === 'number') ? (window.stepSequencer.noteSize & 0x07) : 3;
            data[150] = (typeof window.stepSequencer.stepRange === 'number') ? Math.max(1, Math.min(16, window.stepSequencer.stepRange)) : 16;
            data[151] = (typeof window.stepSequencer.playMode === 'number') ? (window.stepSequencer.playMode & 0x03) : 0;
            data[152] = (typeof window.stepSequencer.loopMode === 'number') ? (window.stepSequencer.loopMode & 0x03) : 0;
            data[153] = (typeof window.stepSequencer.scaleIdx === 'number') ? (window.stepSequencer.scaleIdx & 0x0F) : 0;
            data[154] = (typeof window.stepSequencer.beatLoopMode === 'number') ? (window.stepSequencer.beatLoopMode & 0xFF) : 0;
        }

        // Phase 2: Dual Filters & Pre-Drive (163..169)
        data[163] = getKnobById('flt2-cutoff-knob', 127);
        data[164] = getKnobById('flt2-reso-knob', 0);
        data[165] = getSelect('flt2-type-select', 0);
        data[166] = getSelect('flt-routing-select', 0);
        data[167] = getSwitch('flt-link-switch');
        data[168] = getKnobById('drive-amt-knob', 0);
        data[169] = getSelect('drive-curve-select', 0);

        // Phase 3: Classic Mode Enhancements (171..184)
        data[171] = getSelect('sub-wave-select', 0);
        data[172] = getSelect('sub-oct-select', 0);
        data[173] = getKnobById('sub-vol-knob', 0);
        data[174] = getKnobById('fm-depth-knob', 0);
        data[175] = toSignedByte(Math.max(-63, Math.min(63, getKnobById('fm-env-mod-knob', 63) - 63)));
        data[176] = 0; // pwm_phase_mode (control removed from Web UI; keep struct byte zeroed for 512B compat)
        const isMonoActive = document.getElementById('subpanel-engine-3') && document.getElementById('subpanel-engine-3').classList.contains('active');
        data[177] = isMonoActive ? getKnobById('mono-drift-knob', 0) : getKnobById('analog-drift-knob', 0);
        data[178] = getSelect('mono-wave3-select', 0);
        data[179] = 0;
        data[180] = 0;
        data[181] = 127;
        data[182] = getKnobById('flt-fm-amt-knob', 0);
        data[183] = getSelect('flt-fm-src-select', 0);
        data[184] = getKnobById('super-stereo-width-knob', 96);

        // Phase 4: Expressive Trance Gater (185..249)
        if (window.tranceGater) {
            for (let s = 0; s < 32; s++) {
                data[185 + s] = (window.tranceGater.stepVols && typeof window.tranceGater.stepVols[s] === 'number') ? (window.tranceGater.stepVols[s] & 3) : 0;
                data[217 + s] = (window.tranceGater.stepLens && typeof window.tranceGater.stepLens[s] === 'number') ? (window.tranceGater.stepLens[s] & 3) : 1;
            }
            data[249] = (typeof window.tranceGater.activeSteps === 'number') ? Math.max(1, Math.min(32, window.tranceGater.activeSteps)) : 16;
        }

        // Phase 4: Sequencer Expansion (250..332)
        if (window.stepSequencer) {
            for (let s = 0; s < 16; s++) {
                data[250 + s] = (window.stepSequencer.notes && typeof window.stepSequencer.notes[16 + s] === 'number') ? (window.stepSequencer.notes[16 + s] & 0x7F) : 0;
            }
            for (let s = 0; s < 32; s++) {
                data[266 + s] = (window.stepSequencer.velocities && typeof window.stepSequencer.velocities[s] === 'number') ? (window.stepSequencer.velocities[s] & 0x7F) : 100;
                data[298 + s] = (window.stepSequencer.gateLengths && typeof window.stepSequencer.gateLengths[s] === 'number') ? (window.stepSequencer.gateLengths[s] & 3) : 2;
            }
            const fullTies = (window.stepSequencer.tieMask || 0) >>> 0;
            data[330] = (fullTies >> 16) & 0xFF;
            data[331] = (fullTies >> 24) & 0xFF;
            data[332] = (typeof window.stepSequencer.stepRange === 'number') ? Math.max(1, Math.min(32, window.stepSequencer.stepRange)) : 16;
        }

        // Phase 5: Paraphonic Mode (333)
        data[333] = getSwitch('paraphonic-switch');

        // Phase 6: Panning FX (334..339)
        const panModeSel = document.getElementById('pan-mode-select');
        const panEnvSel = document.getElementById('pan-env-select');
        const panPolSel = document.getElementById('pan-pol-select');
        data[334] = panModeSel ? parseInt(panModeSel.value, 10) : 0;
        data[335] = (window.panKnobs && window.panKnobs.depth) ? window.panKnobs.depth.value : 64;
        data[336] = (window.panKnobs && window.panKnobs.rate) ? window.panKnobs.rate.value : 64;
        data[337] = (window.panKnobs && window.panKnobs.center) ? window.panKnobs.center.value : 64;
        data[338] = panEnvSel ? parseInt(panEnvSel.value, 10) : 0;
        data[339] = panPolSel ? parseInt(panPolSel.value, 10) : 0;

        return data;
    }

    renderHeaderBezel() {
        const patch = this.getActivePreset();
        const catName = this.CATEGORIES[patch.category] || 'INIT';
        const numStr = String(this.activeSlot + 1).padStart(3, '0');
        const isUser = (this.activeBank === 1);
        const bankLetter = isUser ? 'U' : 'P';

        if (this.elNumBadge) {
            this.elNumBadge.textContent = `${bankLetter}: ${numStr}`;
            this.elNumBadge.className = `preset-num-badge bank-${bankLetter.toLowerCase()}`;
            this.elNumBadge.title = `Active Bank: ${bankLetter} (${isUser ? 'User' : 'Factory'}). Click to switch bank.`;
        }
        if (this.bankToggleVal) {
            this.bankToggleVal.textContent = bankLetter;
            this.bankToggleVal.className = `bank-toggle-badge badge-${bankLetter.toLowerCase()}`;
        }
        if (this.btnBankToggle) {
            this.btnBankToggle.classList.toggle('bank-u', isUser);
            this.btnBankToggle.title = `Current Bank: ${bankLetter} (${isUser ? 'User' : 'Factory'}). Click to toggle.`;
        }
        if (this.elCatBadge) {
            this.elCatBadge.textContent = catName;
            this.elCatBadge.className = `preset-cat-badge cat-${catName.toLowerCase()}`;
        }
        if (this.elNameDisplay) {
            this.elNameDisplay.textContent = patch.name;
        }
    }

    renderDock() {
        for (let i = 0; i < 4; i++) {
            const dockEl = document.getElementById(`dock-slot-${i}`);
            if (!dockEl) continue;
            const item = this.stagingDock[i];
            const nameEl = dockEl.querySelector('.dock-name');
            const clearBtn = dockEl.querySelector('.btn-dock-clear');

            if (item) {
                dockEl.classList.add('occupied');
                const catStr = this.CATEGORIES[item.category] || 'INIT';
                nameEl.textContent = `[${catStr}] ${item.name}`;
                if (clearBtn) clearBtn.style.display = 'block';
            } else {
                dockEl.classList.remove('occupied');
                nameEl.textContent = '[ EMPTY ]';
                if (clearBtn) clearBtn.style.display = 'none';
            }
        }
    }

    clearDockSlot(slotIdx) {
        this.stagingDock[slotIdx] = null;
        this.renderDock();
    }

    renderTable() {
        if (!this.presetGrid) return;
        this.presetGrid.innerHTML = '';

        const bankArr = (this.viewBank === 0) ? this.factoryPresets : this.userPresets;
        const isUserBank = (this.viewBank === 1);
        const bankLetter = (this.viewBank === 0) ? 'P' : 'U';
        let renderedCount = 0;

        for (let slot = 0; slot < this.TOTAL_PRESETS; slot++) {
            const p = bankArr[slot];
            const slotNum = String(slot + 1).padStart(3, '0');
            const catName = this.CATEGORIES[p.category] || 'INIT';
            const catLower = catName.toLowerCase();

            // Search filter
            if (this.searchQuery && !p.name.toLowerCase().includes(this.searchQuery) && !catName.toLowerCase().includes(this.searchQuery)) {
                continue;
            }

            renderedCount++;
            const isCurrent = (this.viewBank === this.activeBank && slot === this.activeSlot);
            const isDirty = isUserBank && this.dirtySlots.has(slot);
            const isDimmed = (this.filterCategory !== -1 && p.category !== this.filterCategory);

            const card = document.createElement('div');
            card.className = `preset-card ${isCurrent ? 'active' : ''} ${isDirty ? 'dirty' : ''} ${isUserBank ? 'bank-u' : 'bank-p'} ${isDimmed ? 'dimmed' : ''}`;
            card.setAttribute('data-slot', slot);

            // Slot number
            const slotEl = document.createElement('span');
            slotEl.className = 'preset-card-slot';
            slotEl.textContent = `${bankLetter}:${slotNum}`;
            card.appendChild(slotEl);

            // Category tag
            const catEl = document.createElement('span');
            catEl.className = `preset-card-cat cat-${catLower}`;
            catEl.textContent = catName;
            card.appendChild(catEl);

            // Patch name
            const nameEl = document.createElement('span');
            nameEl.className = 'preset-card-name';
            nameEl.textContent = p.name;
            nameEl.title = p.name;
            card.appendChild(nameEl);

            // Single click: load / select immediately (or choose copy destination)
            card.addEventListener('click', (e) => {
                if (this.copyModeSource) {
                    e.stopPropagation();
                    this.promptConfirmCopy(this.copyModeSource, slot);
                    return;
                }
                this.closePopout();
                this.loadPreset(this.viewBank, slot);
            });

            // Double click: open edit inspector pop-out
            card.addEventListener('dblclick', (e) => {
                e.preventDefault();
                e.stopPropagation();
                this.openPopout(slot, card);
            });

            // Right click: also open edit inspector pop-out
            card.addEventListener('contextmenu', (e) => {
                e.preventDefault();
                e.stopPropagation();
                this.openPopout(slot, card);
            });

            // Drag & drop on card (presets from both banks can be dragged to Staging Dock T1-T4)
            card.setAttribute('draggable', 'true');
            this.bindCardDragEvents(card, slot);

            this.presetGrid.appendChild(card);
        }

        if (this.footerStats) {
            this.footerStats.textContent = `Showing ${renderedCount} / ${this.TOTAL_PRESETS} Presets`;
        }
    }

    bindCardDragEvents(card, slot) {
        card.addEventListener('dragstart', (e) => {
            if (this.copyModeSource) {
                e.preventDefault();
                return;
            }
            this.draggedSource = { type: 'row', index: slot };
            e.dataTransfer.setData('text/plain', `row:${slot}`);
            card.classList.add('is-dragging');
        });

        card.addEventListener('dragend', () => {
            card.classList.remove('is-dragging');
            if (this.presetGrid) {
                this.presetGrid.querySelectorAll('.drag-hover').forEach(el => el.classList.remove('drag-hover'));
            }
            this.draggedSource = null;
        });

        card.addEventListener('dragover', (e) => {
            if (this.copyModeSource) {
                e.preventDefault();
                return;
            }
            // Disallow row-to-row drag-over highlight on Factory Bank
            if (this.viewBank === 0 && this.draggedSource && this.draggedSource.type === 'row') {
                return;
            }
            e.preventDefault();
            e.dataTransfer.dropEffect = 'move';
            card.classList.add('drag-hover');
        });

        card.addEventListener('dragleave', () => {
            card.classList.remove('drag-hover');
        });

        card.addEventListener('drop', (e) => {
            if (this.copyModeSource) {
                e.preventDefault();
                return;
            }
            e.preventDefault();
            if (this.presetGrid) {
                this.presetGrid.querySelectorAll('.drag-hover').forEach(el => el.classList.remove('drag-hover'));
            }
            if (this.viewBank === 0) return; // Factory presets cannot be reordered
            this.handleDropOnRow(slot);
        });
    }

    handleDropOnDock(dockIdx) {
        if (!this.draggedSource) return;

        if (this.draggedSource.type === 'row') {
            const srcSlot = this.draggedSource.index;
            const srcPreset = (this.viewBank === 0) ? this.factoryPresets[srcSlot] : this.userPresets[srcSlot];
            if (!srcPreset) return;

            let srcData;
            if (this.viewBank === this.activeBank && srcSlot === this.activeSlot) {
                srcData = this.captureCurrentGuiToPreset(srcPreset.name, srcPreset.category);
            } else if (srcPreset.data && srcPreset.data.length >= 160) {
                srcData = new Uint8Array(srcPreset.data);
            } else {
                srcData = new Uint8Array(160);
            }

            const nameStr = (srcPreset.name || `PATCH ${srcSlot + 1}`).padEnd(10, ' ').substring(0, 10);
            for (let i = 0; i < 10; i++) {
                srcData[i] = nameStr.charCodeAt(i);
            }
            srcData[10] = (srcPreset.category || 0) & 0x0F;

            // Move to dock
            this.stagingDock[dockIdx] = {
                name: srcPreset.name,
                category: srcPreset.category,
                data: srcData,
                sourceSlot: srcSlot
            };

            this.renderDock();
            const dockEl = document.getElementById(`dock-slot-${dockIdx}`);
            if (dockEl) {
                dockEl.classList.remove('just-docked');
                void dockEl.offsetWidth;
                dockEl.classList.add('just-docked');
            }
        } else if (this.draggedSource.type === 'dock') {
            // Swap between dock slots
            const srcDock = this.draggedSource.index;
            const temp = this.stagingDock[dockIdx];
            this.stagingDock[dockIdx] = this.stagingDock[srcDock];
            this.stagingDock[srcDock] = temp;
            this.renderDock();
        }
    }

    handleDropOnRow(targetSlot) {
        if (!this.draggedSource) return;

        if (this.draggedSource.type === 'dock') {
            const dockIdx = this.draggedSource.index;
            const dockItem = this.stagingDock[dockIdx];
            if (!dockItem) return;
            if (this.viewBank !== 1) return; // Guard: only user bank can receive drops

            const existingTarget = this.userPresets[targetSlot];

            if (this.dragMode === 'swap' && existingTarget) {
                // Swap target slot with dock slot
                const swappedTargetData = new Uint8Array(existingTarget.data || 160);
                const newTargetData = new Uint8Array(dockItem.data || 160);
                const targetName = (dockItem.name || `PATCH ${targetSlot + 1}`).padEnd(10, ' ').substring(0, 10);
                for (let i = 0; i < 10; i++) newTargetData[i] = targetName.charCodeAt(i);
                newTargetData[10] = (dockItem.category || 0) & 0x0F;

                this.stagingDock[dockIdx] = {
                    name: existingTarget.name,
                    category: existingTarget.category,
                    data: swappedTargetData,
                    sourceSlot: targetSlot
                };

                this.userPresets[targetSlot] = {
                    name: dockItem.name.padEnd(9, ' ').substring(0, 9),
                    category: dockItem.category,
                    data: newTargetData,
                    isLoaded: true
                };
                this.markSlotDirty(targetSlot);
            } else if (this.dragMode === 'copy') {
                // Copy dock preset into target slot; KEEP dock slot intact
                const copyData = new Uint8Array(dockItem.data || 160);
                const targetName = (dockItem.name || `PATCH ${targetSlot + 1}`).padEnd(10, ' ').substring(0, 10);
                for (let i = 0; i < 10; i++) copyData[i] = targetName.charCodeAt(i);
                copyData[10] = (dockItem.category || 0) & 0x0F;

                this.userPresets[targetSlot] = {
                    name: dockItem.name.padEnd(9, ' ').substring(0, 9),
                    category: dockItem.category,
                    data: copyData,
                    isLoaded: true
                };
                this.markSlotDirty(targetSlot);
            }

            this.saveLocalUserPresets();
            this.renderDock();
            this.renderTable();
            if (this.activeBank === 1 && this.activeSlot === targetSlot) {
                this.renderHeaderBezel();
                const activePatch = this.userPresets[this.activeSlot];
                if (activePatch && activePatch.data && activePatch.data.length >= 160) {
                    this.applyPresetToGUI(activePatch.data);
                    const midi = window.synthMidi || window.midi;
                    if (midi && midi.activeOutput) {
                        midi.sendAuditionPatch(activePatch.data);
                    }
                }
            }
        } else if (this.draggedSource.type === 'row') {
            const srcSlot = this.draggedSource.index;
            if (srcSlot === targetSlot) return;
            if (this.viewBank !== 1) return; // Guard: only user bank can be reordered

            if (this.dragMode === 'swap') {
                const temp = this.userPresets[targetSlot];
                this.userPresets[targetSlot] = this.userPresets[srcSlot];
                this.userPresets[srcSlot] = temp;
                this.markSlotDirty(targetSlot);
                this.markSlotDirty(srcSlot);
            } else if (this.dragMode === 'copy') {
                this.userPresets[targetSlot] = {
                    name: this.userPresets[srcSlot].name,
                    category: this.userPresets[srcSlot].category,
                    data: new Uint8Array(this.userPresets[srcSlot].data || 160),
                    isLoaded: true
                };
                this.markSlotDirty(targetSlot);
            }

            this.saveLocalUserPresets();
            this.renderTable();
            if (this.activeBank === 1 && (this.activeSlot === targetSlot || this.activeSlot === srcSlot)) {
                this.renderHeaderBezel();
                const activePatch = this.userPresets[this.activeSlot];
                if (activePatch && activePatch.data && activePatch.data.length >= 160) {
                    this.applyPresetToGUI(activePatch.data);
                    const midi = window.synthMidi || window.midi;
                    if (midi && midi.activeOutput) {
                        midi.sendAuditionPatch(activePatch.data);
                    }
                }
            }
        }
    }

    openPopout(slot, cardEl) {
        if (!this.popout) return;
        this._isOpeningPopout = true;
        if (this.popoutNameInput && document.activeElement === this.popoutNameInput) {
            this.popoutNameInput.blur();
        }
        this.popoutBank = this.viewBank;
        this.popoutSlot = slot;
        this._focusedSlot = slot;
        this._focusedBank = this.viewBank;
        const isUserBank = (this.popoutBank === 1);
        const patch = (this.popoutBank === 0) ? this.factoryPresets[slot] : this.userPresets[slot];
        const slotNum = String(slot + 1).padStart(3, '0');
        const bankLetter = (this.popoutBank === 0) ? 'P' : 'U';

        this.popout.classList.toggle('bank-u', isUserBank);
        if (this.popoutSlotBadge) {
            this.popoutSlotBadge.textContent = `${bankLetter}: ${slotNum}`;
        }
        if (this.popoutNameInput) {
            this.popoutNameInput.value = patch.name.trim();
            this.popoutNameInput.disabled = !isUserBank;
        }
        this._isOpeningPopout = false;
        if (this.popoutCatSelect) {
            let cat = patch.category;
            if ((cat === 0 || cat === 10) && this.activeBank !== undefined && this.activeSlot !== undefined) {
                const activePatch = (this.activeBank === 0) ? this.factoryPresets[this.activeSlot] : this.userPresets[this.activeSlot];
                if (activePatch && activePatch.category !== undefined && activePatch.category !== 0) {
                    cat = activePatch.category;
                }
            }
            this.popoutCatSelect.value = cat;
            this.popoutCatSelect.disabled = !isUserBank;
        }
        if (this.popoutBtnSave) {
            this.popoutBtnSave.disabled = !isUserBank;
            this.popoutBtnSave.style.display = isUserBank ? 'block' : 'none';
            if (isUserBank) {
                const isTargetActive = (slot === this.activeSlot && this.activeBank === 1);
                const isTargetInit = this.isInitSlot(slot);
                if (isTargetActive) {
                    this.popoutBtnSave.title = "Save live sound and edits to this slot (EEPROM)";
                } else if (isTargetInit) {
                    this.popoutBtnSave.title = "Save currently playing sound to this empty slot (EEPROM)";
                } else {
                    this.popoutBtnSave.title = "Save live sound or rename this slot (EEPROM)";
                }
            }
        }
        if (this.popoutBtnRevert) {
            const isDirty = isUserBank && this.dirtySlots.has(slot);
            this.popoutBtnRevert.style.display = isUserBank ? 'block' : 'none';
            this.popoutBtnRevert.disabled = !isDirty;
            this.popoutBtnRevert.title = isDirty
                ? "Revert uncommitted changes to this slot"
                : "No changes to revert (slot is up to date)";
            this.popoutBtnRevert.style.opacity = isDirty ? '1' : '0.4';
            this.popoutBtnRevert.style.cursor = isDirty ? 'pointer' : 'default';
        }

        // Smart positioning: hover right over/next to clicked card
        const liveCard = (this.presetGrid ? this.presetGrid.querySelector(`.preset-card[data-slot="${slot}"]`) : null) || cardEl;
        const rect = liveCard ? liveCard.getBoundingClientRect() : { left: 0, top: 0, width: 0, height: 0 };
        const popoutWidth = 320;
        const popoutHeight = 220;

        let left, top;
        if (rect.width > 0 && rect.height > 0) {
            // Center horizontally on the card, clamped within viewport
            left = rect.left + (rect.width / 2) - (popoutWidth / 2);
            if (left + popoutWidth > window.innerWidth - 16) {
                left = window.innerWidth - popoutWidth - 16;
            }
            if (left < 16) left = 16;

            // Position below card, or above if near bottom of screen
            top = rect.bottom + 6;
            if (top + popoutHeight > window.innerHeight - 16) {
                top = Math.max(16, rect.top - popoutHeight - 6);
            }
        } else {
            // Viewport center fallback
            left = (window.innerWidth - popoutWidth) / 2;
            top = (window.innerHeight - popoutHeight) / 2;
        }

        this.popout.style.left = `${Math.round(left)}px`;
        this.popout.style.top = `${Math.round(top)}px`;
        this.popout.classList.remove('hidden');

        if (isUserBank && this.popoutNameInput) {
            setTimeout(() => {
                this.popoutNameInput.focus();
                this.popoutNameInput.select();
            }, 40);
        }
    }

    closePopout() {
        if (!this.popout) return;
        // If there were uncommitted edits in popoutNameInput, restore the original preset name
        if (this.popoutNameInput && this.popoutSlot !== undefined) {
            const patch = (this.popoutBank === 0) ? this.factoryPresets[this.popoutSlot] : this.userPresets[this.popoutSlot];
            if (patch) {
                this.popoutNameInput.value = (patch.name || '').trim();
            }
            if (document.activeElement === this.popoutNameInput) {
                this.popoutNameInput.blur();
            }
        }
        this.popout.classList.add('hidden');
    }

    commitPopoutName() {
        if (this._isReverting || this._isOpeningPopout) return;
        const targetSlot = (this._focusedSlot !== undefined) ? this._focusedSlot : this.popoutSlot;
        const targetBank = (this._focusedBank !== undefined) ? this._focusedBank : this.popoutBank;
        if (!this.popoutNameInput || targetBank === 0) return;
        if (targetSlot < 0 || targetSlot >= this.TOTAL_PRESETS) return;
        let newName = this.popoutNameInput.value.trim();
        if (!newName) newName = "UNTITLED";
        const currentName = (this.userPresets[targetSlot]?.name || "").trim();
        if (currentName === newName) return; // Exact match when trimmed - no change!
        newName = newName.padEnd(9, ' ').substring(0, 9);
        this.userPresets[targetSlot].name = newName;
        this.markSlotDirty(targetSlot);
        this.renderTable();
        if (this.popoutBtnRevert && this.popoutSlot === targetSlot) {
            this.popoutBtnRevert.disabled = false;
            this.popoutBtnRevert.style.opacity = '1';
            this.popoutBtnRevert.style.cursor = 'pointer';
            this.popoutBtnRevert.title = 'Revert uncommitted changes to this slot';
        }
        if (this.activeBank === 1 && this.activeSlot === targetSlot) {
            this.renderHeaderBezel();
        }
    }

    startCopyMode(sourceInfo) {
        this.copyModeSource = sourceInfo;
        // Presets can only be stored in Bank U; switch view to Bank U so destination slots are visible
        if (this.viewBank !== 1) {
            this.setBank(1);
        }
        if (this.mouseCopyBadge) {
            if (this.copyBadgeSource) {
                this.copyBadgeSource.textContent = `${sourceInfo.bankLetter}:${sourceInfo.slotNum} [${sourceInfo.name}] ➔ USER BANK`;
            }
            this.mouseCopyBadge.classList.remove('hidden');
        }
        if (this.presetGrid) {
            this.presetGrid.classList.add('copy-target-mode');
        }
    }

    cancelCopyMode() {
        const prevSource = this.copyModeSource;
        this.copyModeSource = null;
        if (this.mouseCopyBadge) {
            this.mouseCopyBadge.classList.add('hidden');
        }
        if (this.presetGrid) {
            this.presetGrid.classList.remove('copy-target-mode');
        }
        // If we switched viewed bank from Bank P to Bank U solely for copy mode, return view to Bank P on cancel
        if (prevSource && prevSource.bank === 0 && this.viewBank === 1) {
            this.setBank(0);
        }
    }

    promptConfirmCopy(source, dstSlot) {
        const dstNumStr = String(dstSlot + 1).padStart(3, '0');
        const srcNumStr = String(source.slot + 1).padStart(3, '0');
        const msg = `Copy ${source.bankLetter}:${srcNumStr} [${source.name}] to U:${dstNumStr}?`;

        if (this.mouseCopyBadge) this.mouseCopyBadge.classList.add('hidden');

        if (this.confirmDialog && this.confirmMsg) {
            this.confirmMsg.textContent = msg;
            if (this.confirmBtnYes) this.confirmBtnYes.textContent = "YES";
            if (this.confirmBtnCancel) this.confirmBtnCancel.textContent = "CANCEL";
            if (this.confirmBtnAlt) this.confirmBtnAlt.classList.add('hidden');
            this.confirmPendingAction = () => {
                let copyData;
                if (source.data && source.data.length >= 512) {
                    copyData = new Uint8Array(source.data);
                } else if (source.data && source.data.length >= 160) {
                    copyData = this.expand160To512(source.data);
                } else {
                    copyData = new Uint8Array(512);
                }

                const cleanName = (source.name || `PATCH ${dstSlot + 1}`).trim().substring(0, 9).padEnd(9, ' ');
                const nameStr = cleanName.padEnd(12, ' ').substring(0, 12);
                for (let i = 0; i < 12; i++) {
                    copyData[i] = nameStr.charCodeAt(i);
                }
                copyData[12] = 0;
                copyData[13] = (source.category || 0) & 0x0F;

                this.userPresets[dstSlot] = {
                    name: cleanName,
                    category: source.category,
                    data: copyData,
                    isLoaded: true
                };

                // Sync to WASM Virtual EEPROM
                const synth = window.wasmSynthAudio || window.wasmSynth;
                if (synth && typeof synth.writeEeprom === 'function') {
                    synth.writeEeprom(0x0100 + (dstSlot * 512), copyData);
                }

                // Transmit full 512-byte patch dump to physical synth if connected
                const midi = window.synthMidi || window.midi;
                if (midi && midi.activeOutput) {
                    midi.sendPatchDump(1, dstSlot, copyData);
                    this.dirtySlots.delete(dstSlot);
                    if (this.committedUserPresets) {
                        this.committedUserPresets[dstSlot] = {
                            name: cleanName,
                            category: source.category,
                            data: new Uint8Array(copyData),
                            isLoaded: true
                        };
                    }
                    this.lastSavedSlot = dstSlot;
                    this.lastSavedTime = Date.now();
                } else {
                    this.markSlotDirty(dstSlot);
                }

                this.saveLocalUserPresets();
                // Complete copy mode without resetting bank so user sees their new patch in Bank U
                this.copyModeSource = null;
                if (this.presetGrid) {
                    this.presetGrid.classList.remove('copy-target-mode');
                }
                this.renderTable();
                if (this.activeBank === 1 && this.activeSlot === dstSlot) {
                    this.renderHeaderBezel();
                    this.applyPresetToGUI(copyData);
                }
                this.showToast(`✓ Copied "${cleanName.trim()}" to U:${dstNumStr}!`);
            };
            this.confirmDialog.classList.remove('hidden');
        }
    }

    promptCopyTo(srcSlot) {
        const srcBank = (this.activeBank === 0) ? 'P' : 'U';
        const srcPreset = (this.activeBank === 0) ? this.factoryPresets[srcSlot] : this.userPresets[srcSlot];
        const targetStr = prompt(`Copy ${srcBank}:${String(srcSlot + 1).padStart(3, '0')} "${srcPreset.name}" to User Slot # (1..128):`, String(srcSlot + 1));
        if (!targetStr) return;

        const targetNum = parseInt(targetStr, 10);
        if (isNaN(targetNum) || targetNum < 1 || targetNum > this.TOTAL_PRESETS) {
            alert("Invalid slot number! Please enter 1 to 128.");
            return;
        }

        const dstSlot = targetNum - 1;
        const targetExisting = this.userPresets[dstSlot];

        if (targetExisting.category !== 10 && !targetExisting.name.startsWith("INIT")) {
            if (!confirm(`Overwrite User Slot U:${String(targetNum).padStart(3, '0')} ("${targetExisting.name}")?`)) {
                return;
            }
        }

        this.userPresets[dstSlot] = {
            name: srcPreset.name,
            category: srcPreset.category,
            data: new Uint8Array(srcPreset.data || 160),
            isLoaded: true
        };

        this.markSlotDirty(dstSlot);
        this.saveLocalUserPresets();
        this.setBank(1); // Switch view to user bank to see result
        this.renderTable();
        alert(`Copied "${srcPreset.name}" to User Slot U:${String(targetNum).padStart(3, '0')}. Click "COMMIT ALL" to write to hardware EEPROM.`);
    }

    markSlotDirty(slot) {
        this.dirtySlots.add(slot);
        this.saveLocalUserPresets();
    }

    showToast(message, isWarning = false) {
        if (!this.presetToast) return;
        if (this.toastTimer) clearTimeout(this.toastTimer);
        this.presetToast.textContent = message;
        this.presetToast.className = isWarning ? 'preset-toast toast-warning' : 'preset-toast';
        this.presetToast.classList.remove('hidden');
        this.toastTimer = setTimeout(() => {
            if (this.presetToast) this.presetToast.classList.add('hidden');
        }, 2600);
    }

    pullActivePresetFromHardware() {
        const midi = window.synthMidi || window.midi;
        if (!midi || !midi.activeOutput) {
            this.showToast("Cannot pull: MIDI Out not connected!", true);
            return;
        }
        this.lastSavedTime = 0;
        if (this.dirtySlots) this.dirtySlots.delete(this.activeSlot);
        this.isPullingActive = true;
        const bankName = (this.activeBank === 0) ? 'P' : 'U';
        const slotNum = String(this.activeSlot + 1).padStart(3, '0');
        this.showToast(`⤓ Requesting ${bankName}:${slotNum} from Synth...`);
        midi.requestPatchDump(this.activeBank, this.activeSlot);
    }

    pushActivePresetToHardware() {
        const midi = window.synthMidi || window.midi;
        if (!midi || !midi.activeOutput) {
            this.showToast("Cannot push: MIDI Out not connected!", true);
            return;
        }
        const currentPreset = (this.activeBank === 0)
            ? this.factoryPresets[this.activeSlot]
            : this.userPresets[this.activeSlot];
        if (!currentPreset || !currentPreset.data) {
            this.showToast("Cannot push: active preset has no sound data!", true);
            return;
        }
        const targetSlot = this.activeSlot;
        const patch512 = (currentPreset.data.length >= 512) ? currentPreset.data : this.expand160To512(currentPreset.data);
        midi.sendPatchDump(1, targetSlot, patch512);

        const slotNum = String(targetSlot + 1).padStart(3, '0');
        this.showToast(`✓ Pushed "${currentPreset.name.trim()}" to Hardware Slot U:${slotNum}!`);
    }

    quickSaveActivePatch() {
        if (!this.saveDialog) return;

        let defaultSlot = this.activeSlot + 1;
        if (defaultSlot < 1 || defaultSlot > this.TOTAL_PRESETS) defaultSlot = 1;
        const currentPreset = (this.activeBank === 0)
            ? this.factoryPresets[this.activeSlot]
            : this.userPresets[this.activeSlot];

        if (this.saveSlotInput) this.saveSlotInput.value = defaultSlot;
        if (this.saveNameInput) this.saveNameInput.value = (currentPreset?.name || 'USER').trim();
        if (this.saveCatSelect) this.saveCatSelect.value = currentPreset?.category || 0;

        this.updateSaveDialogSlotPreview();
        this.saveDialog.classList.remove('hidden');
        if (this.saveNameInput) {
            setTimeout(() => {
                this.saveNameInput.focus();
                this.saveNameInput.select();
            }, 60);
        }
    }

    updateSaveDialogSlotPreview() {
        if (!this.saveSlotInput || !this.saveSlotCurName) return;
        let slot = parseInt(this.saveSlotInput.value, 10) - 1;
        if (isNaN(slot) || slot < 0 || slot >= this.TOTAL_PRESETS) {
            this.saveSlotCurName.textContent = '(Enter slot 1-128)';
            this.saveSlotCurName.style.color = '#ef4444';
            return;
        }
        const existing = this.userPresets[slot];
        const existingName = existing?.name?.trim() || `USER ${slot + 1}`;
        this.saveSlotCurName.textContent = `(Slot contains: "${existingName}")`;
        this.saveSlotCurName.style.color = 'var(--text-muted)';
    }

    closeSaveDialog() {
        if (this.saveDialog) {
            this.saveDialog.classList.add('hidden');
        }
    }

    executeQuickSave() {
        const midi = window.synthMidi || window.midi;
        if (!midi || !midi.activeOutput) {
            this.showToast("⚠️ MIDI not connected! Saved to browser memory only.", true);
        }

        let targetSlot = parseInt(this.saveSlotInput ? this.saveSlotInput.value : '1', 10) - 1;
        if (isNaN(targetSlot) || targetSlot < 0 || targetSlot >= this.TOTAL_PRESETS) {
            this.showToast("⚠️ Invalid Slot: Please enter a number between 1 and 128", true);
            return;
        }

        let rawName = this.saveNameInput ? this.saveNameInput.value.trim() : 'USER';
        if (!rawName) rawName = `USER ${targetSlot + 1}`;
        const formattedName = rawName.substring(0, 9).padEnd(9, ' ');

        let cat = this.saveCatSelect ? (parseInt(this.saveCatSelect.value, 10) || 0) : 0;

        // Capture live sound parameters from current GUI controls
        const capturedData = this.captureCurrentGuiToPreset(formattedName, cat);

        // Update local preset in array with real captured sound data
        this.userPresets[targetSlot] = {
            name: formattedName,
            category: cat,
            data: capturedData,
            isLoaded: true
        };

        // Persist to browser storage
        this.dirtySlots.delete(targetSlot);
        if (this.committedUserPresets) {
            this.committedUserPresets[targetSlot] = {
                name: formattedName,
                category: cat,
                data: new Uint8Array(capturedData),
                isLoaded: true
            };
        }

        // Also sync slot into Virtual EEPROM across main thread & AudioWorklet
        const synth = window.wasmSynthAudio || window.wasmSynth;
        if (synth && typeof synth.writeEeprom === 'function') {
            synth.writeEeprom(0x0100 + (targetSlot * 512), capturedData);
        }

        this.saveLocalUserPresets();

        this.lastSavedSlot = targetSlot;
        this.lastSavedTime = Date.now();

        // Refresh live playing sound & transmit patch dump to hardware EEPROM
        if (synth && typeof synth.loadPreset === 'function') {
            synth.loadPreset(capturedData);
        }
        if (midi && midi.activeOutput) {
            midi.sendPatchDump(1, targetSlot, capturedData);
        }

        // Switch active selection to the newly saved User Preset
        this.activeBank = 1;
        this.activeSlot = targetSlot;
        this.viewBank = 1;

        // Immediately update Preset Bar and Preset Browser grid
        this.renderHeaderBezel();
        this.renderTable();

        this.closeSaveDialog();

        const slotNumStr = String(targetSlot + 1).padStart(3, '0');
        this.showToast(`✓ Saved successfully to User Slot U:${slotNumStr} [${formattedName.trim()}]!`);
    }

    isInitSlot(slot) {
        const patch = this.userPresets[slot];
        if (!patch) return true;
        const name = (patch.name || '').trim().toUpperCase();
        if (name.startsWith('INIT') || name.startsWith('!INIT') || name.startsWith('EMPTY') || name.startsWith('USER ') || !name) {
            return true;
        }
        if (patch.category === 0 || patch.category === 10) {
            if (!patch.isLoaded || !patch.data || patch.data.length < 160) return true;
            const hasData = patch.data.slice(11, 100).some(b => b > 0);
            if (!hasData) return true;
        }
        if (!patch.isLoaded || !patch.data || patch.data.length < 160) {
            return true;
        }
        return false;
    }

    handlePopoutSave(slot) {
        if (slot < 0 || slot >= this.TOTAL_PRESETS || this.popoutBank !== 1) return;

        let rawName = this.popoutNameInput ? this.popoutNameInput.value.trim() : '';
        if (!rawName) {
            rawName = (this.userPresets[slot]?.name || `USER ${slot + 1}`).trim();
        }
        const formattedName = rawName.substring(0, 9).padEnd(9, ' ');
        const cat = this.popoutCatSelect ? parseInt(this.popoutCatSelect.value, 10) : (this.userPresets[slot]?.category || 0);

        const isTargetActive = (slot === this.activeSlot && this.activeBank === 1);
        const isTargetInit = this.isInitSlot(slot);

        // Case 1: Slot is already the active sound, or is an unpopulated INIT slot.
        // Save the live playing sound (captured from current GUI controls) to this slot!
        if (isTargetActive || isTargetInit) {
            this.executeSaveLiveSoundToSlot(slot, formattedName, cat);
            this.closePopout();
            return;
        }

        // Case 2: Target slot already contains a saved user patch and is NOT currently active.
        // Prompt user whether to overwrite with currently playing sound or rename only.
        const currentTargetName = (this.userPresets[slot]?.name || `USER ${slot + 1}`).trim();
        const slotNumStr = String(slot + 1).padStart(3, '0');

        if (this.confirmDialog && this.confirmMsg) {
            this.confirmMsg.textContent = `User Slot U:${slotNumStr} contains "${currentTargetName}". Overwrite with currently playing sound?`;
            if (this.confirmBtnYes) this.confirmBtnYes.textContent = "SAVE SOUND";
            if (this.confirmBtnCancel) this.confirmBtnCancel.textContent = "CANCEL";
            if (this.confirmBtnAlt) {
                this.confirmBtnAlt.textContent = "RENAME ONLY";
                this.confirmBtnAlt.classList.remove('hidden');
            }

            this.confirmPendingAction = () => {
                this.executeSaveLiveSoundToSlot(slot, formattedName, cat);
            };

            this.confirmPendingAltAction = () => {
                this.executeRenameSlotOnly(slot, formattedName, cat);
            };

            this.closePopout();
            this.confirmDialog.classList.remove('hidden');
        } else {
            this.executeSaveLiveSoundToSlot(slot, formattedName, cat);
            this.closePopout();
        }
    }

    executeSaveLiveSoundToSlot(slot, formattedName, cat) {
        const midi = window.synthMidi || window.midi;
        if (!midi || !midi.activeOutput) {
            this.showToast("⚠️ MIDI not connected! Saved to browser memory only.", true);
        }

        // Capture live sound parameters from current GUI controls
        const capturedData = this.captureCurrentGuiToPreset(formattedName, cat);

        // Update local preset in array with real captured sound data
        this.userPresets[slot] = {
            name: formattedName,
            category: cat,
            data: capturedData,
            isLoaded: true
        };

        // Persist to browser storage
        this.dirtySlots.delete(slot);
        if (this.committedUserPresets) {
            this.committedUserPresets[slot] = {
                name: formattedName,
                category: cat,
                data: new Uint8Array(capturedData),
                isLoaded: true
            };
        }

        // Also sync slot into Virtual EEPROM across main thread & AudioWorklet
        const synth = window.wasmSynthAudio || window.wasmSynth;
        if (synth && typeof synth.writeEeprom === 'function') {
            synth.writeEeprom(0x0100 + (slot * 512), capturedData);
        }

        this.saveLocalUserPresets();

        this.lastSavedSlot = slot;
        this.lastSavedTime = Date.now();

        // Refresh live playing sound & transmit patch dump to hardware EEPROM
        if (synth && typeof synth.loadPreset === 'function') {
            synth.loadPreset(capturedData);
        }
        if (midi && midi.activeOutput) {
            midi.sendPatchDump(1, slot, capturedData);
        }

        // Switch active selection to this User Preset
        this.activeBank = 1;
        this.activeSlot = slot;
        this.viewBank = 1;

        // Immediately update Preset Bar and Preset Browser grid
        this.renderHeaderBezel();
        this.renderTable();

        const slotNumStr = String(slot + 1).padStart(3, '0');
        this.showToast(`✓ Saved live sound to User Slot U:${slotNumStr} [${formattedName.trim()}]!`);
    }

    executeRenameSlotOnly(slot, formattedName, cat) {
        const patch = this.userPresets[slot];
        if (!patch) return;

        patch.name = formattedName;
        patch.category = cat;

        if (patch.data && patch.data.length >= 160) {
            const rawData = new Uint8Array(patch.data);
            const nameStr = formattedName.padEnd(10, ' ').substring(0, 10);
            for (let i = 0; i < 10; i++) {
                rawData[i] = nameStr.charCodeAt(i);
            }
            rawData[10] = (cat || 0) & 0x0F;
            patch.data = rawData;
        }

        this.dirtySlots.delete(slot);
        if (this.committedUserPresets) {
            this.committedUserPresets[slot] = {
                name: formattedName,
                category: cat,
                data: patch.data ? new Uint8Array(patch.data) : new Uint8Array(160),
                isLoaded: !!patch.isLoaded
            };
        }
        // Also sync slot into Virtual EEPROM across main thread & AudioWorklet
        const synth = window.wasmSynthAudio || window.wasmSynth;
        if (synth && typeof synth.writeEeprom === 'function' && patch.data) {
            const patch512 = (patch.data.length >= 512) ? patch.data : this.expand160To512(patch.data);
            synth.writeEeprom(0x0100 + (slot * 512), patch512);
        }

        this.saveLocalUserPresets();

        this.lastSavedSlot = slot;
        this.lastSavedTime = Date.now();

        const midi = window.synthMidi || window.midi;
        if (midi && midi.activeOutput && patch.data && patch.data.length >= 160) {
            midi.sendPatchDump(1, slot, patch.data);
            setTimeout(() => {
                if (midi && midi.activeOutput) {
                    midi.sendProgramChange(slot, 1);
                }
            }, 60);
        }

        this.renderHeaderBezel();
        this.renderTable();

        const slotNumStr = String(slot + 1).padStart(3, '0');
        this.showToast(`✓ Renamed U:${slotNumStr} to [${formattedName.trim()}]!`);
    }

    saveSinglePatchToHardware(slot) {
        this.handlePopoutSave(slot);
    }

    commitAllUserPatches() {
        if (this.dirtySlots.size === 0) {
            this.showToast("All User Presets are already up to date!");
            return;
        }

        const midi = window.synthMidi || window.midi;
        if (!midi || !midi.activeOutput) {
            this.showToast("⚠️ MIDI not connected! Presets are saved in local browser storage.", true);
            return;
        }

        if (this.confirmDialog && this.confirmMsg) {
            const isInternal = (midi.activeOutput && midi.activeOutput.id === 'wasm-internal');
            this.confirmMsg.textContent = isInternal
                ? "SAVE all presets to Internal Synth Virtual EEPROM?"
                : "SAVE changes to physical BeepySynth Pro?";
            if (this.confirmBtnYes) this.confirmBtnYes.textContent = "SAVE";
            if (this.confirmBtnCancel) this.confirmBtnCancel.textContent = "CANCEL";
            if (this.confirmBtnAlt) this.confirmBtnAlt.classList.add('hidden');
            this.confirmPendingAction = () => {
                const slots = Array.from(this.dirtySlots);
                const paceMs = isInternal ? 4 : 180;

                slots.forEach((slot, idx) => {
                    const patch = this.userPresets[slot];
                    if (this.committedUserPresets && patch) {
                        this.committedUserPresets[slot] = {
                            name: patch.name,
                            category: patch.category,
                            data: patch.data ? new Uint8Array(patch.data) : new Uint8Array(160),
                            isLoaded: !!patch.isLoaded
                        };
                    }
                    setTimeout(() => {
                        const m = window.synthMidi || window.midi;
                        if (m && patch && patch.data && patch.data.length >= 160) {
                            let rawData = (patch.data.length >= 512) ? new Uint8Array(patch.data) : this.expand160To512(patch.data);
                            const nameStr = (patch.name || `USER ${slot + 1}`).padEnd(12, ' ').substring(0, 12);
                            for (let i = 0; i < 12; i++) {
                                rawData[i] = nameStr.charCodeAt(i);
                            }
                            rawData[12] = 0;
                            rawData[13] = (patch.category || 0) & 0x0F;
                            patch.data = rawData;
                            m.sendPatchDump(1, slot, rawData);
                        }
                        if (idx === slots.length - 1) {
                            if (window.saveWasmEeprom) window.saveWasmEeprom();
                            this.showToast("✓ All User Presets successfully SAVED!");
                        }
                    }, idx * paceMs);
                });

                this.dirtySlots.clear();
                this.saveLocalUserPresets();
                this.renderTable();
                this.showToast(`Saving ${slots.length} presets...`);
            };
            this.confirmDialog.classList.remove('hidden');
        }
    }

    uploadAllUserPresetsToDevice() {
        const midi = window.synthMidi || window.midi;
        if (!midi || !midi.activeOutput) {
            this.showToast("⚠️ MIDI not connected! Connect USB-Midi first.", true);
            return;
        }

        const confirmMsg = "UPLOAD ALL 128 User Bank presets to physical synthesizer?\n\nThis will write all 128 sound patches and names from the editor directly into the synthesizer's permanent storage.\n(Takes ~10 seconds)";
        if (!confirm(confirmMsg)) return;

        const btn = this.btnUploadAll || document.getElementById('btn-upload-all-presets');
        const origBtnText = btn ? btn.innerHTML : '';
        if (btn) {
            btn.disabled = true;
            btn.style.opacity = '0.7';
        }

        let slot = 0;
        const total = this.TOTAL_PRESETS; // 128
        const paceMs = 85; // 85ms per patch: safe for Flash sector writes, total ~10.8s

        this.showToast(`Starting full upload of 128 presets to synthesizer...`);

        const sendNext = () => {
            if (slot >= total) {
                if (btn) {
                    btn.disabled = false;
                    btn.style.opacity = '1';
                    btn.innerHTML = `&#10003; ALL 128 UPLOADED!`;
                    setTimeout(() => { btn.innerHTML = origBtnText; }, 3500);
                }
                // Switch hardware to U:001
                if (midi && midi.activeOutput) {
                    midi.sendProgramChange(0, 1);
                }
                this.dirtySlots.clear();
                this.saveLocalUserPresets();
                this.renderTable();
                this.showToast(`✓ All 128 User Presets successfully uploaded to synth!`);
                return;
            }

            const patch = this.userPresets[slot];
            if (patch && patch.data && patch.data.length >= 160) {
                let rawData = (patch.data.length >= 512) ? new Uint8Array(patch.data) : this.expand160To512(patch.data);
                const nameStr = (patch.name || `USER ${slot + 1}`).padEnd(12, ' ').substring(0, 12);
                for (let i = 0; i < 12; i++) {
                    rawData[i] = nameStr.charCodeAt(i);
                }
                rawData[12] = 0;
                rawData[13] = (patch.category || 0) & 0x0F;
                if (rawData[14] === 2) {
                    rawData[14] = 4; // Canonical FM
                }
                midi.sendPatchDump(1, slot, rawData);
            }

            if (btn) {
                btn.innerHTML = `&#8679; UPLOADING (${slot + 1}/128)...`;
            }

            slot++;
            setTimeout(sendNext, paceMs);
        };

        sendNext();
    }

    onMidiConnected() {
        if (this._syncTimer) clearTimeout(this._syncTimer);
        const midi = window.synthMidi || window.midi;
        if (midi && midi.activeOutput) {
            console.log(`[PresetManager] Connected to ${midi.activeOutput.name || 'hardware'}.`);
            if (this.deviceSyncEnabled && typeof midi.requestActivePreset === 'function') {
                this._syncTimer = setTimeout(() => {
                    console.log("[PresetManager] Live Device Sync active: querying active preset from hardware...");
                    midi.requestActivePreset();
                }, 200);
            }
        }
    }

    updateSyncButtonState(inProgress, customText = null) {
        if (!this.btnSyncAll) return;
        if (customText) {
            this.btnSyncAll.innerHTML = customText;
        } else if (inProgress) {
            this.btnSyncAll.innerHTML = `&#8635; SYNCING...`;
        } else {
            this.btnSyncAll.innerHTML = `&#8635; SYNC ALL`;
        }
        this.btnSyncAll.disabled = inProgress;
    }

    armSyncTimeout() {
        if (this.syncTimeout) clearTimeout(this.syncTimeout);
        this.syncTimeout = setTimeout(() => {
            if (this.isSyncing) {
                console.warn(`[Preset Sync] Timeout waiting for chunk ${this.syncChunk}`);
                this.isSyncing = false;
                this.updateSyncButtonState(false, "&#9888; SYNC TIMED OUT");
                setTimeout(() => this.updateSyncButtonState(false), 2500);
            }
        }, 3000);
    }

    syncUserBankFromHardware() {
        this.syncAllNamesFromHardware(1);
    }

    syncAllNamesFromHardware(targetBank = null) {
        const midi = window.synthMidi || window.midi;
        if (!midi || !midi.activeOutput) {
            alert("MIDI not connected! Please connect USB MIDI.");
            return;
        }

        const b = (targetBank !== null) ? targetBank : this.viewBank;
        this.syncBank = b;
        this.syncChunk = 0;
        this.isSyncing = true;
        this.updateSyncButtonState(true, `&#8635; SYNCING (1/16)...`);

        console.log(`[Preset Sync] Starting sequential ping-pong sync for Bank ${b === 0 ? 'P' : 'U'}...`);
        midi.requestPatchNamesChunk(this.syncBank, 0);
        this.armSyncTimeout();
    }

    handleNamesChunk(bank, chunk, rawBytes) {
        // Each chunk delivers 8 presets * (10 name + 1 cat + 1 res = 12 bytes) = 96 raw bytes
        const bankArr = (bank === 0) ? this.factoryPresets : this.userPresets;
        const startSlot = chunk * 8;
        const count = Math.floor(rawBytes.length / 12);

        for (let i = 0; i < count; i++) {
            const slot = startSlot + i;
            if (slot >= this.TOTAL_PRESETS) break;
            const offset = i * 12;
            if (offset + 12 <= rawBytes.length) {
                let nameStr = "";
                for (let c = 0; c < 9; c++) {
                    const ch = rawBytes[offset + c];
                    nameStr += (ch >= 32 && ch <= 126) ? String.fromCharCode(ch) : " ";
                }
                const cat = rawBytes[offset + 10];
                bankArr[slot].name = nameStr.padEnd(9, ' ').substring(0, 9);
                bankArr[slot].category = (cat < this.CATEGORIES.length) ? cat : 0;
            }
        }

        // Sequential ping-pong handshake: request next chunk as soon as previous arrives
        if (this.isSyncing && bank === this.syncBank && chunk === this.syncChunk) {
            this.syncChunk++;
            if (this.syncChunk < 16) {
                this.updateSyncButtonState(true, `&#8635; SYNCING (${this.syncChunk + 1}/16)...`);
                this.armSyncTimeout();
                const m = window.synthMidi || window.midi;
                if (m && m.activeOutput) {
                    m.requestPatchNamesChunk(this.syncBank, this.syncChunk);
                }
            } else {
                // All 16 chunks received successfully!
                this.isSyncing = false;
                if (this.syncTimeout) clearTimeout(this.syncTimeout);
                if (this.syncBank === 1) {
                    this.saveLocalUserPresets();
                    this.committedUserPresets = this.clonePresetArray(this.userPresets);
                }
                this.renderTable();
                if (this.activeBank === this.syncBank) {
                    this.renderHeaderBezel();
                }
                console.log(`[Preset Sync] Bank ${this.syncBank === 0 ? 'P' : 'U'} successfully synchronized from hardware!`);
                this.updateSyncButtonState(false, `&#10003; SYNC COMPLETE!`);
                setTimeout(() => this.updateSyncButtonState(false), 2000);
            }
        } else {
            this.renderTable();
            if (this.activeBank === bank) {
                this.renderHeaderBezel();
            }
        }
    }

    dumpAllUserPatchesFromHardware(onComplete = null) {
        const midi = window.synthMidi || window.midi;
        if (!midi || !midi.activeOutput) {
            alert("MIDI not connected! Please connect USB MIDI to your physical H5 synth.");
            return;
        }

        this.dirtySlots.clear();
        this.lastSavedSlot = null;
        this.isDumpingAllPatches = true;
        this.dumpCurrentSlot = 0;
        this.dumpTotalSlots = this.TOTAL_PRESETS;
        this.dumpOnCompleteCallback = onComplete;

        this.updateSyncButtonState(true, `&#8635; DUMPING (1/128)...`);
        console.log("[PresetManager] Starting rock-solid sequential dump of all 128 User presets from H5...");
        this.requestDumpForSlot(0);
    }

    requestDumpForSlot(slot) {
        if (!this.isDumpingAllPatches) return;
        const midi = window.synthMidi || window.midi;
        if (!midi || !midi.activeOutput) {
            this.isDumpingAllPatches = false;
            this.updateSyncButtonState(false);
            return;
        }

        this.dumpCurrentSlot = slot;
        this.updateSyncButtonState(true, `&#8635; DUMPING (${slot + 1}/128)...`);

        if (this.dumpSlotTimeout) clearTimeout(this.dumpSlotTimeout);
        // Generous 1500ms timeout in case of dropped packet
        this.dumpSlotTimeout = setTimeout(() => {
            console.warn(`[Preset Dump] Slot U:${slot + 1} timed out, advancing to next...`);
            this.advanceToNextDumpSlot(slot);
        }, 1500);

        midi.requestPatchDump(1, slot);
    }

    advanceToNextDumpSlot(currentSlot) {
        if (!this.isDumpingAllPatches) return;
        if (this.dumpSlotTimeout) clearTimeout(this.dumpSlotTimeout);

        const nextSlot = currentSlot + 1;
        if (nextSlot < this.dumpTotalSlots) {
            // Give STM32 H5 90ms to complete OLED DMA & USB transmission cleanly
            setTimeout(() => this.requestDumpForSlot(nextSlot), 90);
        } else {
            this.finishFullDump();
        }
    }

    finishFullDump() {
        // All 128 user presets dumped successfully!
        this.isDumpingAllPatches = false;
        if (this.dumpSlotTimeout) clearTimeout(this.dumpSlotTimeout);
        this.saveLocalUserPresets();
        this.committedUserPresets = this.clonePresetArray(this.userPresets);

        // Automatically flash directly into Virtual EEPROM across main thread & AudioWorklet
        this.syncAllUserPresetsToWasm();

        this.renderTable();
        if (this.activeBank === 1) {
            this.renderHeaderBezel();
            if (this.userPresets[this.activeSlot] && this.userPresets[this.activeSlot].data) {
                this.applyPresetToGUI(this.userPresets[this.activeSlot].data);
            }
        }
        this.updateSyncButtonState(false, `&#10003; ALL 128 SOUNDS DUMPED!`);
        this.showToast("All 128 User sounds dumped & saved to browser synth!");
        setTimeout(() => this.updateSyncButtonState(false), 2500);

        if (typeof this.dumpOnCompleteCallback === 'function') {
            const cb = this.dumpOnCompleteCallback;
            this.dumpOnCompleteCallback = null;
            cb();
        }
    }

    exportSyxBackup() {
        const midi = window.synthMidi || window.midi;
        const isInternal = (midi && midi.activeOutput && midi.activeOutput.id === 'wasm-internal');

        // Check if presets are currently blank/unloaded (e.g. only names synced)
        const hasUnloaded = this.userPresets.some(p => !p.data || !p.data.slice(11, 100).some(b => b > 0));

        if (hasUnloaded && !isInternal && midi && midi.activeOutput) {
            if (confirm("Full sound parameters have not been dumped from your physical H5 synth yet (only names are currently in memory).\n\nWould you like to dump all 128 sound presets from your H5 now before creating the backup? (Takes ~5 seconds)")) {
                this.dumpAllUserPatchesFromHardware(() => {
                    this.performSyxFileDownload();
                });
                return;
            }
        }

        this.performSyxFileDownload();
    }

    performSyxFileDownload() {
        // Construct SysEx .syx stream: 128 individual patch dumps
        // Each patch: [F0, 7D, 42, 50, 35, 01, 03, 12, ...nibbles(bank, slot, 160B), F7]
        const syxBytes = [];

        for (let slot = 0; slot < this.TOTAL_PRESETS; slot++) {
            const p = this.userPresets[slot];
            const raw = new Uint8Array(160);
            if (p.data && p.data.length === 160) {
                raw.set(p.data);
            }
            // Put name and category into raw
            for (let i = 0; i < 9; i++) {
                raw[i] = (i < p.name.length) ? p.name.charCodeAt(i) : 32;
            }
            raw[9] = 0;
            raw[10] = p.category;

            syxBytes.push(0xF0, 0x7D, 0x42, 0x50, 0x35, 0x01, 0x03, 0x12);
            // Payload nibbles: bank(1), slot
            syxBytes.push(0x00, 0x01); // bank 1
            syxBytes.push((slot >> 4) & 0x0F, slot & 0x0F);
            // 160 bytes as 320 nibbles
            for (let b = 0; b < 160; b++) {
                syxBytes.push((raw[b] >> 4) & 0x0F, raw[b] & 0x0F);
            }
            syxBytes.push(0xF7);
        }

        const blob = new Blob([new Uint8Array(syxBytes)], { type: 'application/octet-stream' });
        const url = URL.createObjectURL(blob);
        const a = document.createElement('a');
        const timestamp = new Date().toISOString().slice(0, 10);
        a.href = url;
        a.download = `BeepySynthPro_UserPresets_Backup_${timestamp}.syx`;
        document.body.appendChild(a);
        a.click();
        document.body.removeChild(a);
        URL.revokeObjectURL(url);
    }

    handleSyxFileSelected(e) {
        const file = e.target.files && e.target.files[0];
        if (!file) return;

        const reader = new FileReader();
        reader.onload = (event) => {
            const buffer = new Uint8Array(event.target.result);
            this.parseAndLoadSyxBuffer(buffer);
        };
        reader.readAsArrayBuffer(file);
    }

    parseAndLoadSyxBuffer(bytes, isAutoRestore = false) {
        // Search for F0 ... F7 messages with cmd 0x03, subCmd 0x12
        let count = 0;
        let pos = 0;

        while (pos < bytes.length) {
            if (bytes[pos] === 0xF0) {
                let end = pos + 1;
                while (end < bytes.length && bytes[end] !== 0xF7) {
                    end++;
                }
                if (end < bytes.length && bytes[end] === 0xF7) {
                    const msg = bytes.subarray(pos, end + 1);
                    if (msg.length >= 8 + 4 + 320 &&
                        msg[1] === 0x7D && msg[2] === 0x42 && msg[3] === 0x50 && msg[4] === 0x35 &&
                        msg[6] === 0x03 && msg[7] === 0x12) {

                        const bank = ((msg[8] & 0x0F) << 4) | (msg[9] & 0x0F);
                        const slot = ((msg[10] & 0x0F) << 4) | (msg[11] & 0x0F);

                        if (slot >= 0 && slot < this.TOTAL_PRESETS) {
                            const raw = new Uint8Array(160);
                            for (let b = 0; b < 160; b++) {
                                const offset = 12 + (b * 2);
                                raw[b] = ((msg[offset] & 0x0F) << 4) | (msg[offset + 1] & 0x0F);
                            }

                            let nameStr = "";
                            for (let c = 0; c < 9; c++) {
                                const ch = raw[c];
                                nameStr += (ch >= 32 && ch <= 126) ? String.fromCharCode(ch) : " ";
                            }

                            this.userPresets[slot] = {
                                name: nameStr.padEnd(9, ' ').substring(0, 9),
                                category: raw[10],
                                data: raw,
                                isLoaded: true
                            };
                            this.markSlotDirty(slot);
                            count++;
                        }
                    }
                    pos = end + 1;
                    continue;
                }
            }
            pos++;
        }

        if (count > 0) {
            this.setBank(1);
            this.saveLocalUserPresets();
            this.committedUserPresets = this.clonePresetArray(this.userPresets);

            // Automatically flash directly into Virtual EEPROM across main thread & AudioWorklet
            this.syncAllUserPresetsToWasm();

            // Immediately apply active preset to engine if Bank U is active
            if (this.activeBank === 1 && this.userPresets[this.activeSlot] && this.userPresets[this.activeSlot].data) {
                this.applyPresetToGUI(this.userPresets[this.activeSlot].data);
                const midi = window.synthMidi || window.midi;
                if (midi) {
                    midi.sendAuditionPatch(this.userPresets[this.activeSlot].data);
                }
            }

            this.dirtySlots.clear();
            this.renderTable();
            this.renderHeaderBezel();
            if (isAutoRestore) {
                console.log(`[PresetManager] Auto-loaded ${count} presets from backup!`);
                this.showToast(`Auto-loaded ${count} User Presets from Backup!`);
            } else {
                alert(`Restored all ${count} presets from .SYX backup!\n\nAll sound parameters and names are loaded and saved to your synth.`);
            }
        } else {
            if (!isAutoRestore) {
                alert("No valid Beepy Synth Pro SysEx patch dumps found in that file.");
            }
        }
    }
    exportFirmwareSet() {
        console.log("[PresetManager] Exporting User Bank firmware set (128 x 512 bytes)");
        const userArray = this.userPresets.map((p, idx) => {
            let cleanName = (p.name || `USER ${idx + 1}`).trim().padEnd(12, ' ').substring(0, 12);
            let rawBytes = p.data;
            if (!rawBytes || rawBytes.length < 512) {
                const b = new Uint8Array(512);
                if (rawBytes) b.set(rawBytes.subarray(0, Math.min(rawBytes.length, 512)));
                rawBytes = b;
            }
            return {
                slot: idx + 1,
                name: cleanName,
                category: p.category || 0,
                data: Array.from(rawBytes)
            };
        });

        // 1. JSON
        const jsonStr = JSON.stringify(userArray, null, 2);

        // 2. C Header
        let hStr = "/* Automatically generated EPIC2 User Presets Backup */\n";
        hStr += "#ifndef USER_PRESETS_BACKUP_H\n";
        hStr += "#define USER_PRESETS_BACKUP_H\n\n";
        hStr += "#include <stdint.h>\n\n";
        hStr += "#define BACKUP_USER_PRESETS_COUNT 128\n\n";
        hStr += "static const uint8_t backup_user_presets[128][512] = {\n";
        userArray.forEach((p, idx) => {
            const bytesList = p.data.join(', ');
            hStr += `    /* ${String(idx + 1).padStart(3, ' ')}: "${p.name}" */\n`;
            hStr += `    { ${bytesList} }${idx < 127 ? ',' : ''}\n`;
        });
        hStr += "};\n\n";
        hStr += "#endif /* USER_PRESETS_BACKUP_H */\n";

        this.downloadFile('user_presets_backup.json', jsonStr, 'application/json');
        setTimeout(() => {
            this.downloadFile('user_presets_backup.h', hStr, 'text/x-c');
        }, 300);

        this.showToast("Exported user_presets_backup.json and .h!");
    }

    downloadFile(filename, text, mimeType) {
        const blob = new Blob([text], { type: mimeType });
        const url = URL.createObjectURL(blob);
        const a = document.createElement('a');
        a.href = url;
        a.download = filename;
        document.body.appendChild(a);
        a.click();
        document.body.removeChild(a);
        URL.revokeObjectURL(url);
    }
}

// Instantiate PresetManager on DOM load
window.addEventListener('DOMContentLoaded', () => {
    window.presetManager = new PresetManager();
});

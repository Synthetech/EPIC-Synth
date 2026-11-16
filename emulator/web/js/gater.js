/**
 * ============================================================================
 * AETHERIUS SYNTH PRO - Trance Gater 16-Step Pattern Matrix
 * ============================================================================
 */

class TranceGaterModule {
    constructor() {
        this.patterns = [
            0xAAAA, // P1: 1010 1010 1010 1010 (16th alternating)
            0xCCCC, // P2: 1100 1100 1100 1100 (8th alternating)
            0x7777, // P3: 0111 0111 0111 0111 (Sidechain ducking style)
            0x8888, // P4: 1000 1000 1000 1000 (Onbeat 8ths)
            0x4444, // P5: 0100 0100 0100 0100 (Offbeat 8ths)
            0xDB6D, // P6: 1101 1011 0110 1101 (3-step polyrhythm)
            0xB6DB, // P7: 1011 0110 1101 1011 (Syncopated)
            0xF0F0  // P8: 1111 0000 1111 0000 (Quarter notes)
        ];
        this.activeSlot = 0;
        this.noteSizes = [3, 3, 3, 3, 3, 3, 3, 3]; // default 1/8 (index 3)
        this.isEnabled = 0;
        this.slew = 10;
    }

    init() {
        this.renderPads();
        this.attachEvents();
        this.updateUI();
        this.updateSwitchUI();
    }

    renderPads() {
        const grid = document.getElementById('gater-pad-grid');
        if (!grid) return;
        grid.innerHTML = '';

        for (let i = 0; i < 16; i++) {
            const col = document.createElement('div');
            col.className = 'gater-step-col';

            const num = document.createElement('span');
            num.className = 'gater-step-num';
            num.textContent = (i + 1).toString().padStart(2, '0');

            const pad = document.createElement('div');
            pad.className = 'gater-pad';
            pad.dataset.step = i;

            col.appendChild(num);
            col.appendChild(pad);
            grid.appendChild(col);

            pad.addEventListener('click', () => this.toggleStep(i));
        }
    }

    attachEvents() {
        // Preset Slot Selector
        const slotSelect = document.getElementById('gater-slot-select');
        if (slotSelect) {
            slotSelect.addEventListener('change', (e) => {
                this.activeSlot = parseInt(e.target.value, 10);
                if (window.synthMidi) window.synthMidi.sendGaterSlotIndex(this.activeSlot);
                this.updateUI();
            });
        }

        // Note Division Selector
        const sizeSelect = document.getElementById('gater-size-select');
        if (sizeSelect) {
            sizeSelect.addEventListener('change', (e) => {
                const size = parseInt(e.target.value, 10);
                this.noteSizes[this.activeSlot] = size;
                if (window.synthMidi) window.synthMidi.sendGaterNoteSize(size);
            });
        }

        // Gater Switch Toggle
        const sw = document.getElementById('gater-switch');
        if (sw) {
            sw.addEventListener('change', (e) => {
                this.isEnabled = e.target.checked ? 1 : 0;
                this.updateSwitchUI();
                if (window.synthMidi) window.synthMidi.sendGaterSwitch(this.isEnabled);
            });
        }

        // Quick Preset Action Buttons
        const btnClear = document.getElementById('gater-btn-clear');
        if (btnClear) {
            btnClear.addEventListener('click', () => {
                this.patterns[this.activeSlot] = 0x0000;
                if (window.synthMidi) window.synthMidi.sendGaterPattern(0x0000);
                this.updateUI();
            });
        }

        const btnFill = document.getElementById('gater-btn-fill');
        if (btnFill) {
            btnFill.addEventListener('click', () => {
                this.patterns[this.activeSlot] = 0xFFFF;
                if (window.synthMidi) window.synthMidi.sendGaterPattern(0xFFFF);
                this.updateUI();
            });
        }

        const btnInvert = document.getElementById('gater-btn-invert');
        if (btnInvert) {
            btnInvert.addEventListener('click', () => {
                this.patterns[this.activeSlot] = (~this.patterns[this.activeSlot]) & 0xFFFF;
                if (window.synthMidi) window.synthMidi.sendGaterPattern(this.patterns[this.activeSlot]);
                this.updateUI();
            });
        }

        // Sync from H5 Button
        const btnSync = document.getElementById('gater-btn-sync');
        if (btnSync) {
            btnSync.addEventListener('click', () => {
                if (window.synthMidi) {
                    window.synthMidi.requestGaterDump();
                    this.showSyncStatus("Querying H5 EEPROM...", "#fbbf24");
                }
            });
        }

        // Save to EEPROM Button (opens themed confirmation dialog)
        const btnSave = document.getElementById('gater-btn-save-eeprom');
        if (btnSave) {
            btnSave.addEventListener('click', () => {
                this.openSaveConfirmDialog();
            });
        }

        // Themed Dialog Action Buttons
        const btnDialogOk = document.getElementById('gater-btn-ok');
        if (btnDialogOk) {
            btnDialogOk.addEventListener('click', (e) => {
                e.stopPropagation();
                this.handleSaveOk();
            });
        }

        const btnDialogCancel = document.getElementById('gater-btn-cancel');
        if (btnDialogCancel) {
            btnDialogCancel.addEventListener('click', (e) => {
                e.stopPropagation();
                this.closeSaveConfirmDialog();
            });
        }

        // Close dialog on clicking dark backdrop
        const gaterDialog = document.getElementById('gater-confirm-dialog');
        if (gaterDialog) {
            gaterDialog.addEventListener('click', (e) => {
                if (e.target === gaterDialog) {
                    this.closeSaveConfirmDialog();
                }
            });
        }

        // Keyboard navigation (Escape to close, Enter to confirm/dismiss)
        window.addEventListener('keydown', (e) => {
            const dlg = document.getElementById('gater-confirm-dialog');
            if (dlg && !dlg.classList.contains('hidden')) {
                if (e.key === 'Escape') {
                    this.closeSaveConfirmDialog();
                } else if (e.key === 'Enter') {
                    e.preventDefault();
                    this.handleSaveOk();
                }
            }
        });
    }

    openSaveConfirmDialog() {
        const dialog = document.getElementById('gater-confirm-dialog');
        const msgEl = document.getElementById('gater-confirm-message');
        const iconEl = document.getElementById('gater-confirm-icon');
        const btnCancel = document.getElementById('gater-btn-cancel');
        const btnOk = document.getElementById('gater-btn-ok');
        if (!dialog || !msgEl || !btnOk || !btnCancel) return;

        const slotNum = this.activeSlot + 1;
        this._isGaterConfirming = false;

        if (this._gaterDialogTimer) {
            clearTimeout(this._gaterDialogTimer);
            this._gaterDialogTimer = null;
        }

        // Stage 1: "Save Pattern # ?" with OK and CANCEL
        if (iconEl) iconEl.innerHTML = '&#128190;'; // 💾
        msgEl.textContent = `Save Pattern ${slotNum}?`;
        btnCancel.classList.remove('hidden');
        btnCancel.textContent = 'CANCEL';
        btnOk.classList.remove('hidden');
        btnOk.textContent = 'OK';

        dialog.classList.remove('hidden');
        btnOk.focus();
    }

    handleSaveOk() {
        const dialog = document.getElementById('gater-confirm-dialog');
        const msgEl = document.getElementById('gater-confirm-message');
        const iconEl = document.getElementById('gater-confirm-icon');
        const btnCancel = document.getElementById('gater-btn-cancel');
        const btnOk = document.getElementById('gater-btn-ok');

        if (!this._isGaterConfirming) {
            // Stage 1 -> Transmit to hardware EEPROM and switch to Stage 2
            this._isGaterConfirming = true;
            const slotNum = this.activeSlot + 1;

            if (window.synthMidi) {
                window.synthMidi.sendGaterSaveEEPROM(this.activeSlot);
            }

            // Stage 2: "Pattern # Saved!" confirmation
            if (iconEl) iconEl.innerHTML = '&#10003;'; // ✓
            if (msgEl) msgEl.textContent = `Pattern ${slotNum} Saved!`;
            if (btnCancel) btnCancel.classList.add('hidden');
            if (btnOk) {
                btnOk.textContent = 'OK';
                btnOk.focus();
            }

            // Auto-close after 3.5 seconds if user doesn't click OK
            this._gaterDialogTimer = setTimeout(() => {
                this.closeSaveConfirmDialog();
            }, 3500);
        } else {
            // Stage 2 -> User clicked OK to dismiss
            this.closeSaveConfirmDialog();
        }
    }

    closeSaveConfirmDialog() {
        const dialog = document.getElementById('gater-confirm-dialog');
        if (dialog) dialog.classList.add('hidden');
        if (this._gaterDialogTimer) {
            clearTimeout(this._gaterDialogTimer);
            this._gaterDialogTimer = null;
        }
        this._isGaterConfirming = false;
    }

    showSyncStatus(msg, color = '#fbbf24') {
        const el = document.getElementById('gater-sync-status');
        if (el) {
            el.textContent = msg;
            el.style.color = color;
            clearTimeout(this._syncTimer);
            this._syncTimer = setTimeout(() => {
                el.textContent = '';
            }, 3500);
        }
    }

    loadDump(patterns, noteSizes, slot, sw, slew) {
        if (Array.isArray(patterns) && patterns.length === 8) {
            const preservedPtn0 = this.patterns[0];
            this.patterns = [...patterns];
            if (preservedPtn0 && preservedPtn0 !== 0xAAAA) {
                this.patterns[0] = preservedPtn0;
            }
        }
        if (Array.isArray(noteSizes) && noteSizes.length === 8) {
            const preservedSz0 = this.noteSizes[0];
            this.noteSizes = [...noteSizes];
            if (preservedSz0 !== undefined) {
                this.noteSizes[0] = preservedSz0;
            }
        }
        if (slot !== undefined && slot >= 0 && slot < 8) {
            this.activeSlot = slot;
            const slotSelect = document.getElementById('gater-slot-select');
            if (slotSelect) {
                slotSelect.value = this.activeSlot;
                if (window.glassDropdowns) {
                    window.glassDropdowns.syncSelect(slotSelect);
                }
            }
        }
        if (sw !== undefined) {
            this.isEnabled = sw ? 1 : 0;
            this.updateSwitchUI();
        }
        if (slew !== undefined) {
            this.slew = slew;
        }

        this.updateUI();
        this.updateSwitchUI();
        this.showSyncStatus("✓ Patterns Synced from H5 EEPROM", "#34d399");
    }

    updateSwitchUI() {
        const sw = document.getElementById('gater-switch');
        const swLabel = document.getElementById('gater-switch-label');
        const container = document.getElementById('gater-controls-container');
        const headerControls = document.getElementById('gater-header-controls');
        const isOn = this.isEnabled === 1;

        if (sw) sw.checked = isOn;
        if (swLabel) swLabel.textContent = isOn ? 'ON' : 'OFF';
        if (container) container.classList.toggle('gater-disabled', !isOn);
        if (headerControls) headerControls.classList.toggle('gater-disabled', !isOn);
    }

    toggleStep(stepIndex) {
        // Step 0 is MSB (bit 15), Step 15 is LSB (bit 0)
        const bitMask = 1 << (15 - stepIndex);
        this.patterns[this.activeSlot] ^= bitMask;
        
        if (window.synthMidi) window.synthMidi.sendGaterPattern(this.patterns[this.activeSlot]);
        this.updateUI();
    }

    updateUI() {
        const pattern = this.patterns[this.activeSlot];
        const pads = document.querySelectorAll('.gater-pad');
        
        pads.forEach((pad, idx) => {
            const isSet = (pattern & (1 << (15 - idx))) !== 0;
            if (isSet) {
                pad.classList.add('active');
            } else {
                pad.classList.remove('active');
            }
        });

        // Update hex readout
        const hexDisplay = document.getElementById('gater-hex-val');
        if (hexDisplay) {
            hexDisplay.textContent = '0x' + pattern.toString(16).toUpperCase().padStart(4, '0');
        }

        const sizeSelect = document.getElementById('gater-size-select');
        if (sizeSelect) {
            sizeSelect.value = this.noteSizes[this.activeSlot];
            if (window.glassDropdowns) {
                window.glassDropdowns.syncSelect(sizeSelect);
            }
        }
    }
}

window.tranceGater = new TranceGaterModule();

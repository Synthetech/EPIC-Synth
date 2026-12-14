/**
 * ============================================================================
 * EPIC SYNTH 2.0 - 32-Step Expressive Trance Gater
 * Features:
 * - 32 independent steps with Page 1 (1-16) and Page 2 (17-32) tabs
 * - Per-step 4-level volume: OFF (0), GHOST/LOW (1: 33%), NORM/MED (2: 66%), ACCENT/FULL (3: 100%)
 * - Per-step 4-mode gate length: 25% (0), 50% (1), 75% (2), 100% HOLD/TIE (3)
 * - Authentic consecutive step tying (---) with visual glowing tie bridge
 * - Active steps range (1..32)
 * - Rate / Note Division (1/1, 1/2, 1/4, 1/8, 1/16, 1/32)
 * - Slew / Smooth filter control
 * ============================================================================
 */

class TranceGaterModule {
    constructor() {
        this.stepVols = new Uint8Array(32);
        this.stepLens = new Uint8Array(32);
        this.activeSteps = 16;
        this.activePage = 0;    // 0: Steps 1-16, 1: Steps 17-32
        this.noteSize = 4;      // default 1/16 note (index 4)
        this.isEnabled = 0;
        this.slew = 10;
        this.depth = 127;
        this.activeSlot = 0;
        this._lastPlayheadStep = -1;

        // Initialize with classic trance rhythm: 1110 1010 1110 1010
        this.applyTemplateRhythm(0xEAEA);
    }

    init() {
        this.renderPads();
        this.attachEvents();
        this.updateUI();
        this.updateSwitchUI();
    }

    applyTemplateRhythm(ptn16) {
        for (let s = 0; s < 16; s++) {
            const on = (ptn16 & (1 << (15 - s))) !== 0;
            const nextOn = (ptn16 & (1 << (15 - ((s + 1) % 16)))) !== 0;
            const vol = on ? 3 : 0;
            const len = (on && nextOn) ? 3 : (on ? 3 : 1);
            this.stepVols[s] = vol;
            this.stepLens[s] = len;
            this.stepVols[s + 16] = vol;
            this.stepLens[s + 16] = len;
        }
        this.activeSteps = 16;
    }

    loadPresetGater(cfg, sendMidi = false) {
        if (!cfg) return;
        if (typeof cfg.isEnabled === 'number') this.isEnabled = cfg.isEnabled > 0 ? 1 : 0;
        if (typeof cfg.noteSize === 'number') this.noteSize = Math.max(0, Math.min(5, cfg.noteSize));
        if (typeof cfg.activeSteps === 'number') this.activeSteps = Math.max(1, Math.min(32, cfg.activeSteps));
        if (typeof cfg.slew === 'number') this.slew = Math.max(0, Math.min(127, cfg.slew));

        if (cfg.stepVols && cfg.stepVols.length) {
            for (let i = 0; i < 32; i++) {
                this.stepVols[i] = (i < cfg.stepVols.length) ? (cfg.stepVols[i] & 3) : 0;
            }
        }
        if (cfg.stepLens && cfg.stepLens.length) {
            for (let i = 0; i < 32; i++) {
                this.stepLens[i] = (i < cfg.stepLens.length) ? (cfg.stepLens[i] & 3) : 1;
            }
        }

        this.updateSwitchUI();
        this.updateUI();
        if (sendMidi) {
            this.syncToEngine();
        }
    }

    setActivePage(page) {
        // Obsolete: All 32 steps are permanently visible across 2 rows.
    }

    setActiveSteps(steps) {
        this.activeSteps = Math.max(1, Math.min(32, parseInt(steps, 10) || 16));
        const valDisp = document.getElementById('gater-active-steps-val');
        if (valDisp) valDisp.textContent = this.activeSteps;
        const rangeInput = document.getElementById('gater-active-steps-range');
        if (rangeInput && parseInt(rangeInput.value, 10) !== this.activeSteps) {
            rangeInput.value = this.activeSteps;
        }
        this.updateUI();
        this.syncToEngine();
        const midi = window.synthMidi || window.midi;
        if (midi && typeof midi.sendGaterActiveSteps === 'function') {
            midi.sendGaterActiveSteps(this.activeSteps);
        }
    }

    toggleStepVol(stepIndex) {
        // Cycle volume: 0 (Off) -> 3 (Accent/Full) -> 2 (Norm) -> 1 (Ghost) -> 0
        const cur = this.stepVols[stepIndex];
        let next;
        if (cur === 0) next = 3;
        else if (cur === 3) next = 2;
        else if (cur === 2) next = 1;
        else next = 0;

        this.stepVols[stepIndex] = next;
        this.updateUI();
        this.syncToEngine();

        const midi = window.synthMidi || window.midi;
        if (midi && typeof midi.sendGaterStep === 'function') {
            midi.sendGaterStep(stepIndex, this.stepVols[stepIndex], this.stepLens[stepIndex]);
        }
    }

    cycleStepLen(stepIndex) {
        // Cycle length: 0 (25%) -> 1 (50%) -> 2 (75%) -> 3 (TIE 100%) -> 0
        this.stepLens[stepIndex] = (this.stepLens[stepIndex] + 1) & 3;
        this.updateUI();
        this.syncToEngine();

        const midi = window.synthMidi || window.midi;
        if (midi && typeof midi.sendGaterStep === 'function') {
            midi.sendGaterStep(stepIndex, this.stepVols[stepIndex], this.stepLens[stepIndex]);
        }
    }

    syncToEngine() {
        // Sync live to hardware/WASM engine via discrete live-tweak SysEx
        const midi = window.synthMidi || window.midi;
        if (midi) {
            if (typeof midi.sendGaterActiveSteps === 'function') {
                midi.sendGaterActiveSteps(this.activeSteps);
            }
            if (typeof midi.sendGaterFullSteps === 'function') {
                midi.sendGaterFullSteps(this.stepVols, this.stepLens);
            }
            if (typeof midi.sendGaterNoteSize === 'function') {
                midi.sendGaterNoteSize(this.noteSize);
            }
        }
    }

    renderPads() {
        const grid = document.getElementById('gater-pad-grid');
        if (!grid) return;
        grid.innerHTML = '';

        for (let stepIdx = 0; stepIdx < 32; stepIdx++) {
            const col = document.createElement('div');
            col.className = 'gater-step-col';
            col.dataset.step = stepIdx;

            // Step Header Number
            const num = document.createElement('span');
            num.className = 'gater-step-num';
            num.textContent = (stepIdx + 1).toString().padStart(2, '0');

            // Interactive Pad
            const pad = document.createElement('div');
            pad.className = 'gater-pad epic-gater-pad';
            pad.dataset.step = stepIdx;
            pad.title = `Step ${stepIdx + 1}: Click to cycle Volume (MUTE / FULL / MED / LOW)`;

            // Volume Fill Bar inside Pad
            const volFill = document.createElement('div');
            volFill.className = 'gater-pad-vol-fill';
            pad.appendChild(volFill);

            // Volume Level Text Badge
            const volLabel = document.createElement('span');
            volLabel.className = 'gater-pad-vol-label';
            pad.appendChild(volLabel);

            // Gate Length Pill Selector
            const lenPill = document.createElement('button');
            lenPill.type = 'button';
            lenPill.className = 'gater-step-len-pill';
            lenPill.dataset.step = stepIdx;
            lenPill.title = `Click or Right-Click to cycle Gate Length (25%, 50%, 75%, TIE)`;

            // Visual Tie Bridge Connector to next step
            const tieBridge = document.createElement('div');
            tieBridge.className = 'gater-tie-bridge';

            col.appendChild(num);
            col.appendChild(pad);
            col.appendChild(lenPill);
            col.appendChild(tieBridge);
            grid.appendChild(col);

            // Events
            pad.addEventListener('click', (e) => {
                e.preventDefault();
                this.toggleStepVol(stepIdx);
            });

            pad.addEventListener('contextmenu', (e) => {
                e.preventDefault();
                this.cycleStepLen(stepIdx);
            });

            lenPill.addEventListener('click', (e) => {
                e.preventDefault();
                e.stopPropagation();
                this.cycleStepLen(stepIdx);
            });
        }
    }

    updateUI() {
        const lenLabels = ['25%', '50%', '75%', 'TIE'];

        for (let stepIdx = 0; stepIdx < 32; stepIdx++) {
            const col = document.querySelector(`.gater-step-col[data-step="${stepIdx}"]`);
            if (!col) continue;

            const pad = col.querySelector('.epic-gater-pad');
            const volFill = col.querySelector('.gater-pad-vol-fill');
            const volLabel = col.querySelector('.gater-pad-vol-label');
            const lenPill = col.querySelector('.gater-step-len-pill');
            const tieBridge = col.querySelector('.gater-tie-bridge');

            const vol = this.stepVols[stepIdx] & 3;
            const len = this.stepLens[stepIdx] & 3;
            const isPastActive = stepIdx >= this.activeSteps;

            col.classList.toggle('step-inactive-range', isPastActive);

            if (pad) {
                pad.classList.remove('vol-0', 'vol-1', 'vol-2', 'vol-3');
                pad.classList.add(`vol-${vol}`);
                pad.classList.toggle('active', vol > 0);
            }

            if (volFill) {
                const heights = ['0%', '33%', '66%', '100%'];
                volFill.style.height = heights[vol];
            }

            if (volLabel) {
                const vTexts = ['-', 'LOW', 'MED', 'FULL'];
                volLabel.textContent = vTexts[vol];
            }

            if (lenPill) {
                lenPill.textContent = lenLabels[len];
                lenPill.className = `gater-step-len-pill len-mode-${len}`;
                if (len === 3) lenPill.classList.add('is-tied');
            }

            if (tieBridge) {
                // Show glowing connector bar if current step is active and TIE (100% hold into next step)
                const isTied = (vol > 0 && len === 3 && stepIdx < this.activeSteps - 1);
                tieBridge.classList.toggle('active-tie', isTied);
            }
        }

        // Active steps readout
        const actLabel = document.getElementById('gater-active-steps-val');
        if (actLabel) actLabel.textContent = this.activeSteps;

        // Size selector sync
        const sizeSelect = document.getElementById('gater-size-select');
        if (sizeSelect) {
            sizeSelect.value = String(this.noteSize);
            if (window.glassDropdowns) window.glassDropdowns.syncSelect(sizeSelect);
        }

        // Hex readout for first 16 steps
        let ptn16 = 0;
        for (let s = 0; s < 16; s++) {
            if (this.stepVols[s] > 0) ptn16 |= (1 << (15 - s));
        }
        const hexDisplay = document.getElementById('gater-hex-val');
        if (hexDisplay) {
            hexDisplay.textContent = '0x' + ptn16.toString(16).toUpperCase().padStart(4, '0');
        }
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
        if (!isOn) {
            document.querySelectorAll('.gater-step-col.playing-step').forEach(c => c.classList.remove('playing-step'));
            this._lastPlayheadStep = -1;
        }
    }

    attachEvents() {
        // Gater Switch Toggle
        const sw = document.getElementById('gater-switch');
        if (sw) {
            sw.addEventListener('change', (e) => {
                this.isEnabled = e.target.checked ? 1 : 0;
                this.updateSwitchUI();
                const midi = window.synthMidi || window.midi;
                if (midi && typeof midi.sendGaterSwitch === 'function') {
                    midi.sendGaterSwitch(this.isEnabled === 1);
                }
                if (window.wasmSynthAudio && typeof window.wasmSynthAudio.sendSysEx === 'function') {
                    window.wasmSynthAudio.sendSysEx([0xF0, 0x00, 0x22, 0x77, 0x01, 0x13, this.isEnabled ? 1 : 0, 0xF7]);
                }
            });
        }

        // Active Steps Slider / Number
        const rangeInput = document.getElementById('gater-active-steps-range');
        if (rangeInput) {
            rangeInput.addEventListener('input', (e) => {
                this.setActiveSteps(e.target.value);
            });
        }

        // Note Division Selector
        const sizeSelect = document.getElementById('gater-size-select');
        if (sizeSelect) {
            sizeSelect.addEventListener('change', (e) => {
                this.noteSize = parseInt(e.target.value, 10);
                this.syncToEngine();
            });
        }

        // Quick Macro Buttons
        const btnClear = document.getElementById('gater-btn-clear');
        if (btnClear) {
            btnClear.addEventListener('click', () => {
                this.stepVols.fill(0);
                this.stepLens.fill(1);
                this.updateUI();
                this.syncToEngine();
            });
        }

        const btnFill = document.getElementById('gater-btn-fill');
        if (btnFill) {
            btnFill.addEventListener('click', () => {
                for (let i = 0; i < this.activeSteps; i++) {
                    this.stepVols[i] = 3;
                    this.stepLens[i] = 1; // 50% gate
                }
                this.updateUI();
                this.syncToEngine();
            });
        }

        const btnTiedTrance = document.getElementById('gater-btn-tied-trance');
        if (btnTiedTrance) {
            btnTiedTrance.addEventListener('click', () => {
                // Apply authentic tied-trance rhythm (3 tied, 2 spaced, 3 tied, 2 spaced)
                this.applyTemplateRhythm(0xEAEA);
                this.updateUI();
                this.syncToEngine();
            });
        }

        const btnInvert = document.getElementById('gater-btn-invert');
        if (btnInvert) {
            btnInvert.addEventListener('click', () => {
                for (let i = 0; i < this.activeSteps; i++) {
                    this.stepVols[i] = (this.stepVols[i] === 0) ? 3 : 0;
                }
                this.updateUI();
                this.syncToEngine();
            });
        }
    }

    setLivePlayhead(step) {
        if (this._lastPlayheadStep === step) return;
        this._lastPlayheadStep = step;

        if (window.virtualKeybed) {
            if (step >= 0 && step < 32 && this.isEnabled === 1) {
                window.virtualKeybed.gaterVirtualStep = step;
                window.virtualKeybed.lastGaterTime = performance.now();
                window.virtualKeybed.setGaterActiveStep(step);
            } else {
                window.virtualKeybed.clearGaterHighlight();
            }
        } else {
            document.querySelectorAll('.gater-step-col.playing-step').forEach(c => c.classList.remove('playing-step'));
            if (step >= 0 && step < 32 && this.isEnabled === 1) {
                const col = document.querySelector(`.gater-step-col[data-step="${step}"]`);
                if (col) col.classList.add('playing-step');
            }
        }
    }
}

window.tranceGater = new TranceGaterModule();

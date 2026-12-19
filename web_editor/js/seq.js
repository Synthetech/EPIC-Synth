/**
 * ============================================================================
 * BEEPY SYNTH PRO - Step Sequencer Matrix & Pitch Grid (H523)
 * Unified Preset Sequencer (23-byte embedded per-patch sequence)
 * Modes: OFF (0), KEY (1), FREE (2)
 * Loop: Fwd (0), Rev (1), Bnce (2), Brwn (3)
 * Step Record: Button click armed, note entry with silent advance
 * ============================================================================
 */

class StepSequencerModule {
    constructor() {
        this.notes = [
            60, 62, 64, 65, 67, 69, 71, 72, 60, 62, 64, 65, 67, 69, 71, 72,
            60, 62, 64, 65, 67, 69, 71, 72, 60, 62, 64, 65, 67, 69, 71, 72
        ];
        this.velocities = new Array(32).fill(100);
        this.gateLengths = new Array(32).fill(2);
        this.activePage = 0; // 0 = Steps 1-16, 1 = Steps 17-32
        this.tieMask = 0x00000000;
        this.stepRange = 16;
        this.playMode = 0;      // 0=OFF, 1=KEY, 2=FREE
        this.noteSize = 3;      // default 1/8 (index 3)
        this.loopMode = 0;      // 0=Fwd, 1=Rev, 2=Bnce, 3=Brwn
        this.scaleIdx = 0;      // 0=OFF..8=MIX
        this.beatLoopMode = 0;  // 0=ALL, 1..14=Legacy B1..B4, 15=B1-4, 16..254=8-bit beatmask (B1..B8)
        this.isSingleMode = true; // true = SINGLE (Beat Jump), false = MULTI (Combi)
        this.pendingBeatLoopTimer = null;
        this.activeBeats = [1, 2, 3, 4, 5, 6, 7, 8];
        this.userRangePreference = 16;
        this.beatLoopNames = [
            "ALL (1-32)",
            "B1 (1-4)",
            "B2 (5-8)",
            "B3 (9-12)",
            "B4 (13-16)",
            "1-2 (1-8)",
            "2-3 (5-12)",
            "3-4 (9-16)",
            "1,3 (1-4, 9-12)",
            "2,4 (5-8, 13-16)",
            "1,4 (1-4, 13-16)",
            "1-3 (1-12)",
            "2-4 (5-16)",
            "1,2,4 (1-8, 13-16)",
            "1,3,4 (1-4, 9-16)",
            "B1-4 (1-16)"
        ];
        this.isSyncing = false;

        // Step Record State (Button-click armed only; NO hotkey combos)
        this.isStepRecActive = false;
        this.recCursor = 0;     // 0..15

        this.noteNames = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"];
        this._syncTimer = null;
        this._lastPlayheadStep = -1;
    }

    init() {
        this.renderStepCards();
        this.attachGlobalEvents();
        this.updateUI();
        this.updateModeUI();
        this.setBeatLoopMode(this.beatLoopMode, true);
        this.updateActiveSteps();
        this.updateRecCursorUI();

        // Listen for incoming MIDI notes from external MIDI keyboards
        if (window.synthMidi && typeof window.synthMidi.registerNoteListener === 'function') {
            window.synthMidi.registerNoteListener((event) => {
                if (event.type === 'noteon' && this.isStepRecActive && event.velocity > 0) {
                    this.handleRecordNote(event.note);
                }
            });
        }
    }

    midiToName(midi) {
        if (midi === 0) return 'REST';
        const octave = Math.floor(midi / 12) - 1;
        const note = this.noteNames[midi % 12];
        return `${note}${octave}`;
    }

    setActivePage(page) {
        // Obsolete: All 32 steps are permanently visible across 2 rows.
    }

    renderStepCards() {
        const container = document.getElementById('seq-grid-container');
        if (!container) return;
        container.innerHTML = '';
        const gateLabels = ['25%', '50%', '75%', 'TIE'];

        for (let i = 0; i < 32; i++) {
            const stepIdx = i;
            const card = document.createElement('div');
            card.className = 'seq-step-card' + (stepIdx < this.stepRange ? ' active-step' : ' inactive-step');
            card.dataset.step = stepIdx;

            // 1. Step Header (Click to audition step pitch)
            const header = document.createElement('span');
            header.className = 'gater-step-num';
            header.textContent = (stepIdx + 1).toString().padStart(2, '0');
            header.title = 'Click to audition this step note';

            header.addEventListener('click', (e) => {
                e.stopPropagation();
                this.setRecCursor(stepIdx);
                this.auditionStep(stepIdx);
            });

            // 2. Note Select Dropdown (Pitch)
            const select = document.createElement('select');
            select.className = 'seq-note-select';
            select.dataset.step = stepIdx;
            
            // 0 = REST option
            const restOpt = document.createElement('option');
            restOpt.value = 0;
            restOpt.textContent = 'REST';
            select.appendChild(restOpt);

            // Populate notes C0 (12) to G9 (127)
            for (let note = 12; note <= 127; note++) {
                const opt = document.createElement('option');
                opt.value = note;
                opt.textContent = this.midiToName(note);
                select.appendChild(opt);
            }
            select.value = this.notes[stepIdx] || 0;

            select.addEventListener('change', (e) => {
                if (this.isSyncing) return;
                const newNote = parseInt(e.target.value, 10);
                this.notes[stepIdx] = newNote;
                this.syncToPatch();
                if (window.synthMidi) window.synthMidi.sendSeqStepPitch(stepIdx, newNote);
                if (this.isStepRecActive) {
                    this.setRecCursor(stepIdx);
                }
            });

            // 3. Velocity Box & Interactive Slider
            const velBox = document.createElement('div');
            velBox.className = 'seq-step-vel-box';
            velBox.title = `Step ${stepIdx + 1} Velocity: 0-127`;

            const velHeader = document.createElement('div');
            velHeader.className = 'seq-vel-header';
            const velLabel = document.createElement('span');
            velLabel.className = 'seq-vel-label';
            velLabel.textContent = 'VEL';
            const velVal = document.createElement('span');
            velVal.className = 'seq-vel-val';
            const curVel = (this.velocities[stepIdx] !== undefined) ? this.velocities[stepIdx] : 100;
            velVal.textContent = curVel;
            velHeader.appendChild(velLabel);
            velHeader.appendChild(velVal);

            const velSlider = document.createElement('input');
            velSlider.type = 'range';
            velSlider.className = 'seq-vel-slider';
            velSlider.min = 0;
            velSlider.max = 127;
            velSlider.value = curVel;
            velSlider.dataset.step = stepIdx;

            velSlider.addEventListener('input', (e) => {
                const v = parseInt(e.target.value, 10);
                this.velocities[stepIdx] = v;
                velVal.textContent = v;
                this.syncToPatch();
                if (window.synthMidi && typeof window.synthMidi.sendSeqStepVelocity === 'function') {
                    window.synthMidi.sendSeqStepVelocity(stepIdx, v);
                }
            });

            velBox.appendChild(velHeader);
            velBox.appendChild(velSlider);

            // 4. Gate Length Pill Button (25%, 50%, 75%, 100% TIE)
            const gatePill = document.createElement('button');
            gatePill.type = 'button';
            gatePill.className = 'seq-step-gate-pill btn-tie';
            gatePill.dataset.step = stepIdx;
            gatePill.title = `Click or Right-Click to cycle Gate Length (25%, 50%, 75%, 100% TIE)`;
            const curGate = (this.gateLengths[stepIdx] !== undefined) ? (this.gateLengths[stepIdx] & 3) : 1;
            gatePill.textContent = gateLabels[curGate];
            if (curGate === 3) gatePill.classList.add('is-tied', 'active');

            const cycleGate = (delta) => {
                let g = (this.gateLengths[stepIdx] !== undefined) ? this.gateLengths[stepIdx] : 1;
                g = (g + delta + 4) % 4;
                this.gateLengths[stepIdx] = g;
                gatePill.textContent = gateLabels[g];
                const bitMask = (1 << stepIdx) >>> 0;
                if (g === 3) {
                    this.tieMask = ((this.tieMask | bitMask) >>> 0);
                    gatePill.classList.add('is-tied', 'active');
                } else {
                    this.tieMask = ((this.tieMask & ~bitMask) >>> 0);
                    gatePill.classList.remove('is-tied', 'active');
                }
                this.syncToPatch();
                if (window.synthMidi) {
                    if (typeof window.synthMidi.sendSeqStepGateLength === 'function') {
                        window.synthMidi.sendSeqStepGateLength(stepIdx, g);
                    }
                    window.synthMidi.sendSeqTieMask(this.tieMask >>> 0);
                }
            };

            gatePill.addEventListener('click', (e) => {
                e.stopPropagation();
                cycleGate(1);
            });
            gatePill.addEventListener('contextmenu', (e) => {
                e.preventDefault();
                e.stopPropagation();
                cycleGate(-1);
            });

            // Clicking step card selects it as active record cursor
            card.addEventListener('click', (e) => {
                if (e.target.tagName !== 'SELECT' && 
                    e.target.tagName !== 'INPUT' &&
                    !e.target.closest('.glass-dropdown-wrapper') && 
                    !e.target.classList.contains('seq-step-gate-pill') &&
                    !e.target.classList.contains('btn-tie')) {
                    this.setRecCursor(stepIdx);
                }
            });

            card.appendChild(header);
            card.appendChild(select);
            card.appendChild(velBox);
            card.appendChild(gatePill);
            container.appendChild(card);
        }
    }

    updateStepCards() {
        const gateLabels = ['25%', '50%', '75%', 'TIE'];

        const selects = document.querySelectorAll('.seq-note-select');
        selects.forEach((sel) => {
            const stepIdx = parseInt(sel.dataset.step, 10);
            if (!isNaN(stepIdx) && this.notes[stepIdx] !== undefined) {
                sel.value = this.notes[stepIdx];
                if (window.glassDropdowns) {
                    window.glassDropdowns.syncSelect(sel);
                }
            }
        });

        const velSliders = document.querySelectorAll('.seq-vel-slider');
        velSliders.forEach((sl) => {
            const stepIdx = parseInt(sl.dataset.step, 10);
            if (!isNaN(stepIdx)) {
                const v = (this.velocities[stepIdx] !== undefined) ? this.velocities[stepIdx] : 100;
                sl.value = v;
                const card = sl.closest('.seq-step-card');
                if (card) {
                    const valDisp = card.querySelector('.seq-vel-val');
                    if (valDisp) valDisp.textContent = v;
                }
            }
        });

        const gatePills = document.querySelectorAll('.seq-step-gate-pill');
        gatePills.forEach((gp) => {
            const stepIdx = parseInt(gp.dataset.step, 10);
            if (!isNaN(stepIdx)) {
                const g = (this.gateLengths[stepIdx] !== undefined) ? (this.gateLengths[stepIdx] & 3) : 1;
                gp.textContent = gateLabels[g];
                const isTied = (g === 3) || ((this.tieMask & (1 << stepIdx)) !== 0);
                gp.classList.toggle('is-tied', isTied);
                gp.classList.toggle('active', isTied);
            }
        });
    }

    getActiveStepPool(blMode = this.beatLoopMode) {
        switch (blMode) {
            case 1: return [0, 1, 2, 3];
            case 2: return [4, 5, 6, 7];
            case 3: return [8, 9, 10, 11];
            case 4: return [12, 13, 14, 15];
            case 5: return [0, 1, 2, 3, 4, 5, 6, 7];
            case 6: return [4, 5, 6, 7, 8, 9, 10, 11];
            case 7: return [8, 9, 10, 11, 12, 13, 14, 15];
            case 8: return [0, 1, 2, 3, 8, 9, 10, 11];
            case 9: return [4, 5, 6, 7, 12, 13, 14, 15];
            case 10: return [0, 1, 2, 3, 12, 13, 14, 15];
            case 11: return [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11]; // 1-2-3 (1-12)
            case 12: return [4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15]; // 2-3-4 (5-16)
            case 13: return [0, 1, 2, 3, 4, 5, 6, 7, 12, 13, 14, 15]; // 1-2-4
            case 14: return [0, 1, 2, 3, 8, 9, 10, 11, 12, 13, 14, 15]; // 1-3-4
            case 15: return [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15]; // B1-4 (1-16)
            case 0:
            case 255:
                return [
                    0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15,
                    16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31
                ];
            default:
                if (blMode >= 16 && blMode < 255) {
                    const pool = [];
                    for (let b = 0; b < 8; b++) {
                        if (blMode & (1 << b)) {
                            const base = b * 4;
                            pool.push(base, base + 1, base + 2, base + 3);
                        }
                    }
                    if (pool.length > 0) return pool;
                }
                return [
                    0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15,
                    16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31
                ];
        }
    }

    modeToBeats(mode) {
        switch (mode) {
            case 1: return [1];
            case 2: return [2];
            case 3: return [3];
            case 4: return [4];
            case 5: return [1, 2];
            case 6: return [2, 3];
            case 7: return [3, 4];
            case 8: return [1, 3];
            case 9: return [2, 4];
            case 10: return [1, 4];
            case 11: return [1, 2, 3];
            case 12: return [2, 3, 4];
            case 13: return [1, 2, 4];
            case 14: return [1, 3, 4];
            case 15: return [1, 2, 3, 4];
            case 0:
            case 255:
                return [1, 2, 3, 4, 5, 6, 7, 8];
            default:
                if (mode >= 16 && mode < 255) {
                    const beats = [];
                    for (let b = 0; b < 8; b++) {
                        if (mode & (1 << b)) beats.push(b + 1);
                    }
                    if (beats.length > 0) return beats;
                }
                return [1, 2, 3, 4, 5, 6, 7, 8];
        }
    }

    beatsToMode(beats) {
        if (!beats || beats.length === 0) return 0;
        const sorted = [...new Set(beats.filter(b => b >= 1 && b <= 8))].sort((a, b) => a - b);
        if (sorted.length === 0 || sorted.length >= 8) return 0;
        if (sorted.every(b => b <= 4)) {
            if (sorted.length === 1) return sorted[0];
            if (sorted.length === 4) return 15; // B1-4 (1-16)
            const k = sorted.join('-');
            const map = {
                '1-2': 5,
                '2-3': 6,
                '3-4': 7,
                '1-3': 8,
                '2-4': 9,
                '1-4': 10,
                '1-2-3': 11,
                '2-3-4': 12,
                '1-2-4': 13,
                '1-3-4': 14
            };
            return map[k] !== undefined ? map[k] : 15;
        }
        let mask = 0;
        for (const b of sorted) mask |= (1 << (b - 1));
        return (mask === 0 || mask === 255) ? 0 : mask;
    }

    getBeatLoopLabel(mode) {
        if (mode === 0 || mode === 255) return 'ALL (1-32)';
        if (mode < this.beatLoopNames.length) return this.beatLoopNames[mode];
        const beats = this.modeToBeats(mode);
        if (beats.length === 1) {
            const b = beats[0];
            return `B${b} (${(b - 1) * 4 + 1}-${b * 4})`;
        }
        return `B${beats.join(',')} (${beats.length * 4} stp)`;
    }

    updateModeUI() {
        const btn = document.getElementById('seq-beatloop-mode-btn');
        const text = document.getElementById('seq-bl-mode-text');
        const isAll = (this.beatLoopMode === 0);
        if (btn) {
            btn.classList.toggle('single-mode', !isAll && this.isSingleMode);
            btn.classList.toggle('multi-mode', !isAll && !this.isSingleMode);
            btn.classList.toggle('inactive-all', isAll);
        }
        if (text) text.textContent = this.isSingleMode ? 'SINGLE' : 'MULTI';
    }

    getBpm() {
        const tempoKnob = document.querySelector('#seq-tempo-knob');
        if (tempoKnob && tempoKnob.dataset.value) {
            const val = parseInt(tempoKnob.dataset.value, 10);
            if (!isNaN(val)) return Math.round(40 + ((val * 200) / 127));
        }
        if (window.ccToKnobs && window.ccToKnobs.has(35)) {
            const kList = window.ccToKnobs.get(35);
            if (kList && kList.length > 0 && typeof kList[0].value === 'number') {
                return Math.round(40 + ((kList[0].value * 200) / 127));
            }
        }
        return 120;
    }

    /**
     * Apply a new set of active beats.
     * In Quantized Switching:
     * - The clicked beat bar glows/pulses amber (.cued) indicating it is armed/queued.
     * - The currently playing beat stays lit solid cyan (.active) until the beat completes.
     * - On the downbeat: the old beat turns off and the new beat turns solid cyan!
     */
    applyBeatSelection(targetBeats) {
        if (!Array.isArray(targetBeats) || targetBeats.length === 0) {
            targetBeats = [1, 2, 3, 4, 5, 6, 7, 8];
        }
        const newMode = this.beatsToMode(targetBeats);

        // If clicking the currently active mode and no transition pending, ignore
        if (newMode === this.beatLoopMode && !this.pendingBeatLoopTimer) {
            return;
        }

        // Cancel any pending fallback timer
        if (this.pendingBeatLoopTimer) {
            clearTimeout(this.pendingBeatLoopTimer);
            this.pendingBeatLoopTimer = null;
        }

        // 1. Immediately reflect ALL BEATS master button and SINGLE/MULTI mode button state
        const allBtn = document.getElementById('seq-beatloop-all-btn');
        if (allBtn) {
            allBtn.classList.toggle('active', newMode === 0);
        }
        const modeBtn = document.getElementById('seq-beatloop-mode-btn');
        if (modeBtn) {
            const willBeAll = (newMode === 0);
            modeBtn.classList.toggle('single-mode', !willBeAll && this.isSingleMode);
            modeBtn.classList.toggle('multi-mode', !willBeAll && !this.isSingleMode);
            modeBtn.classList.toggle('inactive-all', willBeAll);
        }

        // 2. Transmit armed mode and appropriate range to STM32 hardware via SysEx
        const targetPool = this.getActiveStepPool(newMode);
        const targetRange = Math.min(this.userRangePreference || targetPool.length, targetPool.length);
        this.stepRange = targetRange;

        if (window.synthMidi) {
            window.synthMidi.sendSeqBeatLoop(newMode);
            window.synthMidi.sendSeqRange(targetRange);
        }
        this.syncToPatch();

        // 3. Sequencer visual cueing (Quantized downbeat transition):
        // - Badge indicates target queued
        const badge = document.getElementById('seq-beatloop-badge');
        if (badge) {
            badge.textContent = (newMode === 0) ? 'ALL (1-32)' : `QUEUED: ${this.getBeatLoopLabel(newMode)}`;
        }

        // - Target beats start glowing/pulsing amber (.cued).
        // - Currently active beats stay lit solid cyan (.active) until downbeat.
        const beatBars = document.querySelectorAll('.seq-beat-bar');
        const fromAll = (this.beatLoopMode === 0);
        beatBars.forEach(bar => {
            const b = parseInt(bar.dataset.beat, 10);
            const isTarget = targetBeats.includes(b);
            // If dropping from ALL to a single beat, only keep beat 1 lit while target pulses
            const isCurrent = fromAll ? (b === 1) : this.activeBeats.includes(b);

            if (isTarget) {
                bar.classList.add('cued');
            }
            if (isCurrent && !isTarget) {
                bar.classList.add('active');
            }
            if (!isTarget && !isCurrent) {
                bar.classList.remove('cued', 'active');
            }
        });

        // Fallback Quantized Downbeat Timer (for when MIDI clock is offline):
        const bpm = this.getBpm();
        const beatDurationMs = Math.max(150, Math.round(60000 / bpm));

        this.pendingBeatLoopTimer = setTimeout(() => {
            this.pendingBeatLoopTimer = null;
            this.setBeatLoopMode(newMode);
        }, beatDurationMs);
    }

    setBeatLoopMode(mode, fromMidi = false) {
        if (this.pendingBeatLoopTimer) {
            clearTimeout(this.pendingBeatLoopTimer);
            this.pendingBeatLoopTimer = null;
        }

        const prevPool = this.getActiveStepPool(this.beatLoopMode);
        const prevPoolSize = prevPool.length;
        const wasAtFull = (this.stepRange >= prevPoolSize);

        const m = (typeof mode === 'number' && mode >= 0 && mode < 255) ? mode : 0;
        this.beatLoopMode = m;
        this.activeBeats = this.modeToBeats(m);
        if (m === 0) {
            this.isSingleMode = true;
        } else {
            this.isSingleMode = (this.activeBeats.length <= 1);
        }
        this.updateModeUI();

        // Clear all cued animations & lock into active
        const beatBars = document.querySelectorAll('.seq-beat-bar');
        beatBars.forEach(bar => {
            bar.classList.remove('cued');
            const b = parseInt(bar.dataset.beat, 10);
            bar.classList.toggle('active', this.activeBeats.includes(b));
        });

        // Update badge & buttons
        const badge = document.getElementById('seq-beatloop-badge');
        if (badge) badge.textContent = this.getBeatLoopLabel(m);

        const allBtn = document.getElementById('seq-beatloop-all-btn');
        if (allBtn) allBtn.classList.toggle('active', m === 0);

        const pool = this.getActiveStepPool(m);
        const poolSize = pool.length;

        if (m === 0 && wasAtFull) {
            this.stepRange = poolSize;
            this.userRangePreference = poolSize;
        } else {
            this.stepRange = Math.min(this.userRangePreference || poolSize, poolSize);
        }

        const stepsKnobEl = document.querySelector('.knob-container[data-cc="122"]');
        if (stepsKnobEl && window.ccToKnobs && window.ccToKnobs.has(122)) {
            window.ccToKnobs.get(122).forEach(k => {
                const maxSteps = (m === 0) ? 32 : poolSize;
                k.max = maxSteps;
                stepsKnobEl.dataset.max = maxSteps;
                k.setValue(this.stepRange, false);
            });
        }

        this.updateActiveSteps();
    }

    updateActiveSteps() {
        const pool = this.getActiveStepPool(this.beatLoopMode);
        const poolSize = pool.length;
        const effectiveRange = Math.max(1, Math.min(this.stepRange, poolSize));

        const cards = document.querySelectorAll('.seq-step-card');
        cards.forEach((card) => {
            const stepIdx = parseInt(card.dataset.step, 10);
            if (!pool.includes(stepIdx)) {
                card.classList.add('beat-inactive');
                card.classList.remove('active-step', 'inactive-step');
            } else {
                card.classList.remove('beat-inactive');
                const pos = pool.indexOf(stepIdx);
                if (pos < effectiveRange) {
                    card.classList.add('active-step');
                    card.classList.remove('inactive-step');
                } else {
                    card.classList.remove('active-step');
                    card.classList.add('inactive-step');
                }
            }
        });
    }

    // Step Record Mode Controls
    toggleStepRec() {
        this.isStepRecActive = !this.isStepRecActive;
        const btn = document.getElementById('seq-btn-step-rec');
        if (btn) btn.classList.toggle('active', this.isStepRecActive);

        if (this.isStepRecActive && this.recCursor >= this.stepRange) {
            this.recCursor = 0;
        }
        this.updateRecCursorUI();
    }

    setRecCursor(stepIndex) {
        if (stepIndex >= 0 && stepIndex < 32) {
            this.recCursor = stepIndex;
            this.updateRecCursorUI();
        }
    }

    auditionStep(stepIndex) {
        if (stepIndex < 0 || stepIndex >= 32) return;
        const note = this.notes[stepIndex];
        const vel = (this.velocities && this.velocities[stepIndex] > 0) ? this.velocities[stepIndex] : 100;
        if (note > 0 && window.synthMidi && window.synthMidi.activeOutput) {
            window.synthMidi.sendNoteOn(note, vel);
            setTimeout(() => {
                if (window.synthMidi) window.synthMidi.sendNoteOff(note);
            }, 250);
        }
    }

    updateRecCursorUI() {
        const label = document.getElementById('seq-rec-cursor-label');
        if (label) {
            label.textContent = this.isStepRecActive 
                ? `STEP: ${String(this.recCursor + 1).padStart(2, '0')}` 
                : 'STEP: --';
        }

        const cards = document.querySelectorAll('.seq-step-card');
        cards.forEach((card) => {
            const stepIdx = parseInt(card.dataset.step, 10);
            if (this.isStepRecActive && stepIdx === this.recCursor) {
                card.classList.add('rec-cursor');
            } else {
                card.classList.remove('rec-cursor');
            }
        });
    }

    /**
     * Record entered note into the current cursor step and advance cursor silently.
     * SILENT ADVANCE: Do NOT audition or play the note already on the next step!
     */
    handleRecordNote(note) {
        if (!this.isStepRecActive) return;
        if (note < 0 || note > 127) return;

        // Deduplicate rapid identical note-on triggers (e.g. MIDI thru echo or keybed loopback)
        const now = performance.now();
        if (this._lastRecNote === note && (now - (this._lastRecTime || 0)) < 160) {
            return;
        }
        this._lastRecNote = note;
        this._lastRecTime = now;

        // 1. Record note value into active step
        this.notes[this.recCursor] = note;
        if (window.synthMidi) {
            window.synthMidi.sendSeqStepPitch(this.recCursor, note);
        }

        // 2. Update UI select element for this step
        const select = document.querySelector(`.seq-note-select[data-step="${this.recCursor}"]`);
        if (select) {
            select.value = note;
            if (window.glassDropdowns) {
                window.glassDropdowns.syncSelect(select);
            }
        }

        // 3. Silently advance cursor to next step within range
        const maxRange = Math.max(1, Math.min(32, this.stepRange));
        this.recCursor = (this.recCursor + 1) % maxRange;
        this.updateRecCursorUI();
        this.syncToPatch();
    }

    /**
     * Set current cursor step to REST (0) and advance cursor silently.
     * Button click only (no hotkey).
     */
    recordRest() {
        if (!this.isStepRecActive) {
            this.toggleStepRec();
        }

        this.notes[this.recCursor] = 0;
        if (window.synthMidi) {
            window.synthMidi.sendSeqStepPitch(this.recCursor, 0);
        }

        const select = document.querySelector(`.seq-note-select[data-step="${this.recCursor}"]`);
        if (select) {
            select.value = 0;
            if (window.glassDropdowns) {
                window.glassDropdowns.syncSelect(select);
            }
        }

        const maxRange = Math.max(1, Math.min(32, this.stepRange));
        this.recCursor = (this.recCursor + 1) % maxRange;
        this.updateRecCursorUI();
        this.syncToPatch();
    }

    /**
     * Toggle TIE on current cursor step
     */
    toggleRecCursorTie() {
        this.toggleTie(this.recCursor);
    }

    /**
     * Clear all 32 steps to REST (0) and reset ties
     */
    clearAllSteps() {
        for (let i = 0; i < 32; i++) {
            this.notes[i] = 0;
            this.gateLengths[i] = 1; // 50%
            this.velocities[i] = 100;
            if (window.synthMidi) window.synthMidi.sendSeqStepPitch(i, 0);
        }
        this.tieMask = 0;
        if (window.synthMidi) window.synthMidi.sendSeqTieMask(0);
        this.recCursor = 0;

        this.updateStepCards();
        this.updateUI();
        this.updateRecCursorUI();
        this.syncToPatch();
        this.setSyncStatus("Sequencer cleared to REST");
    }

    toggleTie(stepIndex) {
        const bitMask = (1 << stepIndex) >>> 0;
        this.tieMask = (this.tieMask ^ bitMask) >>> 0;
        const isTied = (this.tieMask & bitMask) !== 0;
        this.gateLengths[stepIndex] = isTied ? 3 : 1;
        this.syncToPatch();
        if (window.synthMidi) {
            window.synthMidi.sendSeqTieMask(this.tieMask >>> 0);
            if (typeof window.synthMidi.sendSeqStepGateLength === 'function') {
                window.synthMidi.sendSeqStepGateLength(stepIndex, this.gateLengths[stepIndex]);
            }
        }
        this.updateStepCards();
        this.updateUI();
    }

    syncToPatch() {
        // Disabled auto-mutating active preset in RAM; presets.js serializes stepSequencer on explicit Save.
        return;
    }

    _unusedSyncToPatchDisabled() {
        if (!window.presetManager) return;
        const patch = window.presetManager.getActivePreset();
        if (!patch || !patch.data || patch.data.length < 512) return;

        // Legacy / Embedded Sequencer bytes (131..146: 16 notes)
        for (let i = 0; i < 16; i++) {
            patch.data[131 + i] = (typeof this.notes[i] === 'number') ? (this.notes[i] & 0x7F) : 0;
        }
        const tiesLow = this.tieMask & 0xFFFF;
        patch.data[147] = tiesLow & 0xFF;
        patch.data[148] = (tiesLow >> 8) & 0xFF;
        patch.data[149] = this.noteSize & 0x07;
        patch.data[150] = Math.max(1, Math.min(16, this.stepRange));
        patch.data[151] = this.playMode & 0x03;
        patch.data[152] = this.loopMode & 0x03;
        patch.data[153] = this.scaleIdx & 0x0F;
        patch.data[154] = this.beatLoopMode & 0xFF;

        // 32-Step Extension (250..332)
        for (let s = 0; s < 16; s++) {
            patch.data[250 + s] = (typeof this.notes[16 + s] === 'number') ? (this.notes[16 + s] & 0x7F) : 0;
        }
        for (let s = 0; s < 32; s++) {
            patch.data[266 + s] = (typeof this.velocities[s] === 'number') ? (this.velocities[s] & 0x7F) : 100;
            patch.data[298 + s] = (typeof this.gateLengths[s] === 'number') ? (this.gateLengths[s] & 3) : 1;
        }
        const tiesHigh = (this.tieMask >>> 16) & 0xFFFF;
        patch.data[330] = tiesHigh & 0xFF;
        patch.data[331] = (tiesHigh >> 8) & 0xFF;
        patch.data[332] = Math.max(1, Math.min(32, this.stepRange));

        // Sync to WASM virtual EEPROM
        if (window.wasmSynthAudio && window.wasmSynthAudio.module) {
            const mod = window.wasmSynthAudio.module;
            if (mod._wasm_get_eeprom_pointer) {
                const ptr = mod._wasm_get_eeprom_pointer();
                if (ptr && mod.HEAPU8) {
                    const slotOffset = 0x0100 + (window.presetManager.activeSlot * 512);
                    mod.HEAPU8.set(patch.data, ptr + slotOffset);
                }
            }
        }
    }

    setSyncStatus(text, duration = 3500) {
        const el = document.getElementById('seq-sync-status');
        if (!el) return;
        if (this._syncTimer) clearTimeout(this._syncTimer);
        el.textContent = text;
        if (duration > 0) {
            this._syncTimer = setTimeout(() => {
                el.textContent = '';
            }, duration);
        }
    }

    /**
     * Called by PresetManager when a preset is loaded into the GUI.
     * Loads the 23-byte sequence data directly into RAM & updates UI.
     */
    loadPresetSequence(seqData) {
        if (!seqData) return;
        this.isSyncing = true;

        try {
            if (Array.isArray(seqData.notes)) {
                for (let i = 0; i < 32; i++) {
                    this.notes[i] = (i < seqData.notes.length) ? seqData.notes[i] : (this.notes[i % 16] || 0);
                }
            }
            if (Array.isArray(seqData.velocities)) {
                for (let i = 0; i < 32; i++) {
                    this.velocities[i] = (i < seqData.velocities.length) ? seqData.velocities[i] : 100;
                }
            }
            if (Array.isArray(seqData.gateLengths)) {
                for (let i = 0; i < 32; i++) {
                    this.gateLengths[i] = (i < seqData.gateLengths.length) ? seqData.gateLengths[i] : 2;
                }
            }
            if (seqData.ties !== undefined) {
                this.tieMask = seqData.ties >>> 0;
            }
            if (seqData.noteSize !== undefined) {
                this.noteSize = seqData.noteSize;
                const sizeSel = document.getElementById('seq-notesize-select');
                if (sizeSel) {
                    sizeSel.value = this.noteSize;
                    if (window.glassDropdowns) window.glassDropdowns.syncSelect(sizeSel);
                }
            }
            if (seqData.range !== undefined && seqData.range >= 1 && seqData.range <= 32) {
                this.stepRange = seqData.range;
                this.userRangePreference = seqData.range;
                const stepsKnobEl = document.querySelector('.knob-container[data-cc="122"]');
                if (stepsKnobEl && window.ccToKnobs && window.ccToKnobs.has(122)) {
                    window.ccToKnobs.get(122).forEach(k => k.setValue(this.stepRange, false));
                }
            }
            if (seqData.playMode !== undefined) {
                this.playMode = seqData.playMode;
                const playSel = document.getElementById('seq-playmode-select');
                if (playSel) {
                    playSel.value = this.playMode;
                    if (window.glassDropdowns) window.glassDropdowns.syncSelect(playSel);
                }
            }
            if (seqData.loopMode !== undefined) {
                this.loopMode = seqData.loopMode;
                const loopSel = document.getElementById('seq-loop-select');
                if (loopSel) {
                    loopSel.value = this.loopMode;
                    if (window.glassDropdowns) window.glassDropdowns.syncSelect(loopSel);
                }
            }
            if (seqData.scaleIdx !== undefined) {
                this.scaleIdx = seqData.scaleIdx;
                const scaleSel = document.getElementById('seq-scale-select');
                if (scaleSel) {
                    scaleSel.value = this.scaleIdx;
                    if (window.glassDropdowns) window.glassDropdowns.syncSelect(scaleSel);
                }
            }
            if (seqData.beatLoop !== undefined) {
                this.setBeatLoopMode(seqData.beatLoop, true);
            } else {
                this.setBeatLoopMode(0, true);
            }

            this.updateStepCards();
            this.updateUI();
            this.updateActiveSteps();
            this.updateRecCursorUI();
        } finally {
            this.isSyncing = false;
        }
    }

    /**
     * Legacy SysEx Dump handler (SubCmd 0x2A) from hardware
     */
    loadDump(dump) {
        if (!dump) return;
        this.loadPresetSequence({
            notes: dump.notes,
            ties: dump.ties,
            noteSize: dump.noteSize,
            range: dump.range,
            playMode: dump.playMode,
            loopMode: dump.loopMode,
            scaleIdx: dump.scaleIdx,
            beatLoop: dump.beatLoop !== undefined ? dump.beatLoop : 0
        });
        if (dump.tempo !== undefined && window.ccToKnobs && window.ccToKnobs.has(35)) {
            window.ccToKnobs.get(35).forEach(k => k.setValue(dump.tempo, false));
        }
        this.setSyncStatus("Sequence synced from Hardware");
    }

    attachGlobalEvents() {
        // Step Record Toolbar Buttons (Strictly click-driven; NO hotkey combos)
        const btnStepRec = document.getElementById('seq-btn-step-rec');
        if (btnStepRec) {
            btnStepRec.addEventListener('click', () => this.toggleStepRec());
        }

        const btnRest = document.getElementById('seq-btn-rest');
        if (btnRest) {
            btnRest.addEventListener('click', () => this.recordRest());
        }

        const btnTie = document.getElementById('seq-btn-tie');
        if (btnTie) {
            btnTie.addEventListener('click', () => this.toggleRecCursorTie());
        }

        const btnClear = document.getElementById('seq-btn-clear');
        if (btnClear) {
            btnClear.addEventListener('click', () => this.clearAllSteps());
        }

        // Sync From Patch Button
        const btnSync = document.getElementById('seq-btn-sync');
        if (btnSync) {
            btnSync.addEventListener('click', () => {
                if (window.synthMidi) {
                    this.setSyncStatus("Syncing sequence from synth...", 0);
                    window.synthMidi.requestSeqDump(0);
                }
            });
        }

        // Note Size Select (1/1 to 1/32)
        const noteSizeSel = document.getElementById('seq-notesize-select');
        if (noteSizeSel) {
            noteSizeSel.addEventListener('change', (e) => {
                if (this.isSyncing) return;
                this.noteSize = parseInt(e.target.value, 10);
                this.syncToPatch();
                if (window.synthMidi) window.synthMidi.sendSeqNoteSize(this.noteSize);
            });
        }

        // Loop Mode Select (Fwd, Rev, Bnce, Brwn)
        const loopSel = document.getElementById('seq-loop-select');
        if (loopSel) {
            loopSel.addEventListener('change', (e) => {
                if (this.isSyncing) return;
                this.loopMode = parseInt(e.target.value, 10);
                this.syncToPatch();
                if (window.synthMidi) window.synthMidi.sendSeqLoopMode(this.loopMode);
            });
        }

        // Scale Quantizer Select (OFF, MAJ, MIN, PMJ, PMN, DOR, PHR, LYD, MIX)
        const scaleSel = document.getElementById('seq-scale-select');
        if (scaleSel) {
            scaleSel.addEventListener('change', (e) => {
                if (this.isSyncing) return;
                this.scaleIdx = parseInt(e.target.value, 10);
                const arpScaleSel = document.getElementById('arp-scale-select');
                if (arpScaleSel) arpScaleSel.value = String(this.scaleIdx);
                this.syncToPatch();
                if (window.synthMidi) window.synthMidi.sendSeqScale(this.scaleIdx);
            });
        }

        // Play Mode Select (OFF, KEY, FREE)
        const playSel = document.getElementById('seq-playmode-select');
        if (playSel) {
            playSel.addEventListener('change', (e) => {
                if (this.isSyncing) return;
                this.playMode = parseInt(e.target.value, 10);
                this.syncToPatch();
                if (window.synthMidi) window.synthMidi.sendSeqPlayMode(this.playMode);
                if (this.playMode === 0 && window.virtualKeybed) {
                    window.virtualKeybed.clearSeqHighlight();
                    window.virtualKeybed.seqRunning = false;
                }
            });
        }

        // BeatLoop Mode Toggle (MULTI vs SINGLE)
        const btnMode = document.getElementById('seq-beatloop-mode-btn');
        if (btnMode) {
            btnMode.addEventListener('click', () => {
                this.isSingleMode = !this.isSingleMode;
                this.updateModeUI();

                if (this.isSingleMode) {
                    // Switching to SINGLE (Beat Jump) mode: isolate 1 beat
                    const targetBeat = (this.activeBeats.length > 0 && this.activeBeats[0] >= 1 && this.activeBeats[0] <= 8)
                        ? this.activeBeats[0] : 1;
                    this.applyBeatSelection([targetBeat]);
                } else {
                    // Switching to MULTI (Combinations) mode:
                    // If coming from ALL BEATS, engage Beats 1 & 2 directly
                    if (this.beatLoopMode === 0 || this.activeBeats.length >= 8) {
                        this.userRangePreference = Math.max(8, this.stepRange);
                        this.applyBeatSelection([1, 2]);
                    } else if (this.activeBeats.length === 1) {
                        // If coming from single beat, open range preference so user can combine beats
                        this.userRangePreference = Math.max(8, this.userRangePreference || 8);
                    }
                }
            });
        }

        // BeatLoop "ALL BEATS" master button
        const btnAllBeats = document.getElementById('seq-beatloop-all-btn');
        if (btnAllBeats) {
            btnAllBeats.addEventListener('click', () => {
                const targetRange = Math.max(16, this.userRangePreference || 32);
                this.stepRange = targetRange;
                this.userRangePreference = targetRange;
                this.isSingleMode = true;
                this.updateModeUI();
                const stepsKnobEl = document.querySelector('.knob-container[data-cc="122"]');
                if (stepsKnobEl && window.ccToKnobs && window.ccToKnobs.has(122)) {
                    window.ccToKnobs.get(122).forEach(k => {
                        k.max = 32;
                        stepsKnobEl.dataset.max = 32;
                        k.setValue(targetRange, false);
                    });
                }
                this.applyBeatSelection([1, 2, 3, 4, 5, 6, 7, 8]);
            });
        }

        // BeatLoop 8-beat bars (Single Beat Jump & Pure Multi-Beat Combi with Quantized cueing)
        const beatBars = document.querySelectorAll('.seq-beat-bar');
        beatBars.forEach(bar => {
            bar.addEventListener('click', () => {
                const beatNum = parseInt(bar.dataset.beat, 10);
                if (isNaN(beatNum) || beatNum < 1 || beatNum > 8) return;

                if (this.isSingleMode) {
                    // SINGLE (BEAT JUMP) MODE:
                    // Radio button jump behavior!
                    if (this.activeBeats.length === 1 && this.activeBeats[0] === beatNum) {
                        // Clicking active beat toggles back to ALL
                        this.applyBeatSelection([1, 2, 3, 4, 5, 6, 7, 8]);
                    } else {
                        // Jump directly to this single beat
                        this.applyBeatSelection([beatNum]);
                    }
                } else {
                    // MULTI (COMBI) MODE:
                    const idx = this.activeBeats.indexOf(beatNum);
                    let newBeats = [...this.activeBeats];

                    if (idx !== -1) {
                        // Already active: toggle it off (keep at least 1)
                        if (newBeats.length > 1) {
                            newBeats.splice(idx, 1);
                        }
                    } else {
                        // Inactive beat clicked: add it and expand range preference if needed
                        newBeats.push(beatNum);
                        const neededSteps = Math.min(32, newBeats.length * 4);
                        if ((this.userRangePreference || 0) < neededSteps) {
                            this.userRangePreference = neededSteps;
                        }
                    }
                    this.applyBeatSelection(newBeats);
                }
            });

            // Double click in MULTI mode acts as instant Solo Jump
            bar.addEventListener('dblclick', (e) => {
                e.preventDefault();
                const beatNum = parseInt(bar.dataset.beat, 10);
                if (!isNaN(beatNum) && beatNum >= 1 && beatNum <= 8) {
                    this.applyBeatSelection([beatNum]);
                }
            });
        });
    }

    updateUI() {
        const cards = document.querySelectorAll('.seq-step-card');
        cards.forEach((card) => {
            const stepIdx = parseInt(card.dataset.step, 10);
            if (isNaN(stepIdx)) return;
            const isTied = (this.tieMask & (1 << stepIdx)) !== 0;
            const tieBtn = card.querySelector('.btn-tie');
            if (tieBtn) {
                tieBtn.classList.toggle('active', isTied);
            }
            card.classList.toggle('active-step', stepIdx < this.stepRange);
            card.classList.toggle('inactive-step', stepIdx >= this.stepRange);
        });
    }

    setLivePlayhead(step) {
        if (this._lastPlayheadStep === step) return;
        this._lastPlayheadStep = step;

        if (window.virtualKeybed) {
            if (step >= 0 && step < 32) {
                window.virtualKeybed.seqVirtualStep = step;
                window.virtualKeybed.lastSeqTime = performance.now();
                const rawNote = (this.notes && this.notes[step] !== undefined) ? this.notes[step] : 0;
                let finalNote = rawNote;
                if (rawNote > 0 && (this.playMode === 1 || this.playMode === 2)) {
                    const rootHeld = window.virtualKeybed.getLastHeldNote() || 60;
                    finalNote = rawNote + (rootHeld - 60);
                    finalNote = Math.max(1, Math.min(127, finalNote));
                }
                window.virtualKeybed.setSeqActiveNote(rawNote > 0 ? finalNote : null, step);
            } else {
                window.virtualKeybed.clearSeqHighlight();
            }
        } else {
            document.querySelectorAll('.seq-step-card.playing-step').forEach(c => c.classList.remove('playing-step'));
            if (step >= 0 && step < 32) {
                const curCard = document.querySelector(`.seq-step-card[data-step="${step}"]`);
                if (curCard) curCard.classList.add('playing-step');
            }
        }
    }
}

window.stepSequencer = new StepSequencerModule();

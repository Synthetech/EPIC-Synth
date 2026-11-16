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
        this.notes = [60, 62, 64, 65, 67, 69, 71, 72, 60, 62, 64, 65, 67, 69, 71, 72];
        this.tieMask = 0x0000;
        this.stepRange = 16;
        this.playMode = 0;      // 0=OFF, 1=KEY, 2=FREE
        this.noteSize = 3;      // default 1/8 (index 3)
        this.loopMode = 0;      // 0=Fwd, 1=Rev, 2=Bnce, 3=Brwn
        this.scaleIdx = 0;      // 0=OFF..8=MIX
        this.beatLoopMode = 0;  // 0=ALL, 1..4=B1..B4, 5..10=Pairs, 11..14=Triplets
        this.isSingleMode = true; // true = SINGLE (Beat Jump), false = MULTI (Combi)
        this.pendingBeatLoopTimer = null;
        this.activeBeats = [1, 2, 3, 4];
        this.userRangePreference = 16;
        this.beatLoopNames = [
            "ALL (1-16)",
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
            "1,3,4 (1-4, 9-16)"
        ];
        this.isSyncing = false;

        // Step Record State (Button-click armed only; NO hotkey combos)
        this.isStepRecActive = false;
        this.recCursor = 0;     // 0..15

        this.noteNames = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"];
        this._syncTimer = null;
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

    renderStepCards() {
        const container = document.getElementById('seq-grid-container');
        if (!container) return;
        container.innerHTML = '';

        for (let i = 0; i < 16; i++) {
            const card = document.createElement('div');
            card.className = 'seq-step-card' + (i < this.stepRange ? ' active-step' : ' inactive-step');
            card.dataset.step = i;

            // Step Header (Click to audition step pitch)
            const header = document.createElement('span');
            header.className = 'gater-step-num';
            header.textContent = (i + 1).toString().padStart(2, '0');
            header.title = 'Click to audition this step note';

            header.addEventListener('click', (e) => {
                e.stopPropagation();
                this.setRecCursor(i);
                this.auditionStep(i);
            });

            // Note Select Dropdown
            const select = document.createElement('select');
            select.className = 'seq-note-select';
            select.dataset.step = i;
            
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
            select.value = this.notes[i];

            select.addEventListener('change', (e) => {
                if (this.isSyncing) return;
                const newNote = parseInt(e.target.value, 10);
                this.notes[i] = newNote;
                if (window.synthMidi) window.synthMidi.sendSeqStepPitch(i, newNote);
                if (this.isStepRecActive) {
                    this.setRecCursor(i);
                }
            });

            // Tie / Slide Button
            const tieBtn = document.createElement('button');
            tieBtn.className = 'btn-tie';
            tieBtn.type = 'button';
            tieBtn.textContent = 'TIE';
            tieBtn.dataset.step = i;

            tieBtn.addEventListener('click', (e) => {
                e.stopPropagation();
                this.toggleTie(i);
            });

            // Clicking step card selects it as active record cursor
            card.addEventListener('click', (e) => {
                if (e.target.tagName !== 'SELECT' && 
                    !e.target.closest('.glass-dropdown-wrapper') && 
                    !e.target.classList.contains('btn-tie')) {
                    this.setRecCursor(i);
                }
            });

            card.appendChild(header);
            card.appendChild(select);
            card.appendChild(tieBtn);
            container.appendChild(card);
        }
    }

    updateStepCards() {
        const selects = document.querySelectorAll('.seq-note-select');
        selects.forEach((sel, idx) => {
            if (this.notes[idx] !== undefined) {
                sel.value = this.notes[idx];
                if (window.glassDropdowns) {
                    window.glassDropdowns.syncSelect(sel);
                }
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
            case 0:
            default:
                return [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15];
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
            case 0:
            default:
                return [1, 2, 3, 4];
        }
    }

    beatsToMode(beats) {
        if (!beats || beats.length === 0 || beats.length >= 4) return 0;
        if (beats.length === 1) {
            const b = beats[0];
            if (b >= 1 && b <= 4) return b;
            return 0;
        }
        const sorted = [...beats].sort((a, b) => a - b);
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
        return map[k] !== undefined ? map[k] : 0;
    }

    updateModeUI() {
        const btn = document.getElementById('seq-beatloop-mode-btn');
        const text = document.getElementById('seq-bl-mode-text');
        if (btn) {
            btn.classList.toggle('single-mode', this.isSingleMode);
            btn.classList.toggle('multi-mode', !this.isSingleMode);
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
            targetBeats = [1, 2, 3, 4];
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

        // 1. Immediately reflect ALL BEATS master button state (grey out if single/combi)
        const allBtn = document.getElementById('seq-beatloop-all-btn');
        if (allBtn) {
            allBtn.classList.toggle('active', newMode === 0);
        }

        // 2. Transmit armed mode and appropriate range to STM32 hardware via SysEx
        const targetPool = this.getActiveStepPool(newMode);
        const targetRange = Math.min(this.userRangePreference || targetPool.length, targetPool.length);
        this.stepRange = targetRange;

        if (window.synthMidi) {
            window.synthMidi.sendSeqBeatLoop(newMode);
            window.synthMidi.sendSeqRange(targetRange);
        }

        // 3. Sequencer visual cueing (Quantized downbeat transition):
        // - Badge indicates target queued
        const badge = document.getElementById('seq-beatloop-badge');
        if (badge) {
            badge.textContent = (newMode === 0) ? 'ALL (1-16)' : `QUEUED: ${this.beatLoopNames[newMode] || newMode}`;
        }

        // - Target beats start glowing/pulsing amber (.cued).
        // - Currently active beats stay lit solid cyan (.active) until downbeat.
        const beatBars = document.querySelectorAll('.seq-beat-bar');
        const fromAll = (this.activeBeats.length === 4);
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

        const m = (typeof mode === 'number' && mode >= 0 && mode <= 14) ? mode : 0;
        this.beatLoopMode = m;
        this.activeBeats = this.modeToBeats(m);

        // Clear all cued animations & lock into active
        const beatBars = document.querySelectorAll('.seq-beat-bar');
        beatBars.forEach(bar => {
            bar.classList.remove('cued');
            const b = parseInt(bar.dataset.beat, 10);
            bar.classList.toggle('active', this.activeBeats.includes(b));
        });

        // Update badge & buttons
        const badge = document.getElementById('seq-beatloop-badge');
        if (badge) badge.textContent = this.beatLoopNames[m] || 'ALL (1-16)';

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
                k.max = 16;
                stepsKnobEl.dataset.max = 16;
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
        cards.forEach((card, idx) => {
            if (!pool.includes(idx)) {
                card.classList.add('beat-inactive');
                card.classList.remove('active-step', 'inactive-step');
            } else {
                card.classList.remove('beat-inactive');
                const pos = pool.indexOf(idx);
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
        if (stepIndex >= 0 && stepIndex < 16) {
            this.recCursor = stepIndex;
            this.updateRecCursorUI();
        }
    }

    auditionStep(stepIndex) {
        if (stepIndex < 0 || stepIndex >= 16) return;
        const note = this.notes[stepIndex];
        if (note > 0 && window.synthMidi && window.synthMidi.activeOutput) {
            window.synthMidi.sendNoteOn(note, 100);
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
        cards.forEach((card, idx) => {
            if (this.isStepRecActive && idx === this.recCursor) {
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
        const selects = document.querySelectorAll('.seq-note-select');
        if (selects[this.recCursor]) {
            selects[this.recCursor].value = note;
            if (window.glassDropdowns) {
                window.glassDropdowns.syncSelect(selects[this.recCursor]);
            }
        }

        // 3. Silently advance cursor to next step within range
        const maxRange = Math.max(1, Math.min(16, this.stepRange));
        this.recCursor = (this.recCursor + 1) % maxRange;
        this.updateRecCursorUI();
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

        const selects = document.querySelectorAll('.seq-note-select');
        if (selects[this.recCursor]) {
            selects[this.recCursor].value = 0;
            if (window.glassDropdowns) {
                window.glassDropdowns.syncSelect(selects[this.recCursor]);
            }
        }

        const maxRange = Math.max(1, Math.min(16, this.stepRange));
        this.recCursor = (this.recCursor + 1) % maxRange;
        this.updateRecCursorUI();
    }

    /**
     * Toggle TIE on current cursor step
     */
    toggleRecCursorTie() {
        this.toggleTie(this.recCursor);
    }

    /**
     * Clear all 16 steps to REST (0) and reset ties
     */
    clearAllSteps() {
        for (let i = 0; i < 16; i++) {
            this.notes[i] = 0;
            if (window.synthMidi) window.synthMidi.sendSeqStepPitch(i, 0);
        }
        this.tieMask = 0;
        if (window.synthMidi) window.synthMidi.sendSeqTieMask(0);
        this.recCursor = 0;

        this.updateStepCards();
        this.updateUI();
        this.updateRecCursorUI();
        this.setSyncStatus("Sequencer cleared to REST");
    }

    toggleTie(stepIndex) {
        // Step 0 is bit 0, Step 15 is bit 15 (matches firmware ptn->ties & (1 << i))
        const bitMask = 1 << stepIndex;
        this.tieMask ^= bitMask;
        if (window.synthMidi) window.synthMidi.sendSeqTieMask(this.tieMask);
        this.updateUI();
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
            if (Array.isArray(seqData.notes) && seqData.notes.length === 16) {
                this.notes = [...seqData.notes];
            }
            if (seqData.ties !== undefined) {
                this.tieMask = seqData.ties;
            }
            if (seqData.noteSize !== undefined) {
                this.noteSize = seqData.noteSize;
                const sizeSel = document.getElementById('seq-notesize-select');
                if (sizeSel) {
                    sizeSel.value = this.noteSize;
                    if (window.glassDropdowns) window.glassDropdowns.syncSelect(sizeSel);
                }
            }
            if (seqData.range !== undefined && seqData.range >= 1 && seqData.range <= 16) {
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
                if (window.synthMidi) window.synthMidi.sendSeqNoteSize(this.noteSize);
            });
        }

        // Loop Mode Select (Fwd, Rev, Bnce, Brwn)
        const loopSel = document.getElementById('seq-loop-select');
        if (loopSel) {
            loopSel.addEventListener('change', (e) => {
                if (this.isSyncing) return;
                this.loopMode = parseInt(e.target.value, 10);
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
                if (window.synthMidi) window.synthMidi.sendSeqScale(this.scaleIdx);
            });
        }

        // Play Mode Select (OFF, KEY, FREE)
        const playSel = document.getElementById('seq-playmode-select');
        if (playSel) {
            playSel.addEventListener('change', (e) => {
                if (this.isSyncing) return;
                this.playMode = parseInt(e.target.value, 10);
                if (window.synthMidi) window.synthMidi.sendSeqPlayMode(this.playMode);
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
                    const targetBeat = (this.activeBeats.length > 0 && this.activeBeats[0] >= 1 && this.activeBeats[0] <= 4)
                        ? this.activeBeats[0] : 1;
                    this.applyBeatSelection([targetBeat]);
                } else {
                    // Switching to MULTI (Combinations) mode:
                    // If coming from ALL BEATS, engage Beats 1 & 2 directly
                    if (this.activeBeats.length >= 4) {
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
                this.stepRange = 16;
                this.userRangePreference = 16;
                const stepsKnobEl = document.querySelector('.knob-container[data-cc="122"]');
                if (stepsKnobEl && window.ccToKnobs && window.ccToKnobs.has(122)) {
                    window.ccToKnobs.get(122).forEach(k => {
                        k.max = 16;
                        stepsKnobEl.dataset.max = 16;
                        k.setValue(16, false);
                    });
                }
                this.applyBeatSelection([1, 2, 3, 4]);
            });
        }

        // BeatLoop 4-beat bars (Single Beat Jump & Pure Multi-Beat Combi with Quantized cueing)
        const beatBars = document.querySelectorAll('.seq-beat-bar');
        beatBars.forEach(bar => {
            bar.addEventListener('click', () => {
                const beatNum = parseInt(bar.dataset.beat, 10);
                if (isNaN(beatNum) || beatNum < 1 || beatNum > 4) return;

                if (this.isSingleMode) {
                    // SINGLE (BEAT JUMP) MODE:
                    // Radio button jump behavior!
                    if (this.activeBeats.length === 1 && this.activeBeats[0] === beatNum) {
                        // Clicking active beat toggles back to ALL
                        this.applyBeatSelection([1, 2, 3, 4]);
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
                        // Inactive beat clicked: user wants to add it!
                        const currentPref = this.userRangePreference || this.stepRange;
                        let maxBeats = Math.max(1, Math.min(4, Math.ceil(currentPref / 4)));

                        // If user currently has 1 beat and clicks a 2nd beat,
                        // open range preference to 8 so they aren't trapped at 4 steps!
                        if (newBeats.length === 1 && maxBeats === 1) {
                            maxBeats = 2;
                            this.userRangePreference = 8;
                        }

                        if (newBeats.length >= maxBeats) {
                            newBeats.pop(); // Close old fractured beat
                        }
                        newBeats.push(beatNum); // Open new fractured beat
                    }
                    this.applyBeatSelection(newBeats);
                }
            });

            // Double click in MULTI mode acts as instant Solo Jump
            bar.addEventListener('dblclick', (e) => {
                e.preventDefault();
                const beatNum = parseInt(bar.dataset.beat, 10);
                if (!isNaN(beatNum) && beatNum >= 1 && beatNum <= 4) {
                    this.applyBeatSelection([beatNum]);
                }
            });
        });
    }

    updateUI() {
        const tieBtns = document.querySelectorAll('.btn-tie');
        tieBtns.forEach((btn, idx) => {
            const isTied = (this.tieMask & (1 << idx)) !== 0;
            if (isTied) {
                btn.classList.add('active');
            } else {
                btn.classList.remove('active');
            }
        });
    }
}

window.stepSequencer = new StepSequencerModule();

/**
 * ============================================================================
 * AETHERIUS SYNTH PRO - Interactive Virtual Keybed & Performance Wheels
 * ============================================================================
 */

class VirtualKeybed {
    constructor() {
        this.baseOctave = 3; // C3 default (MIDI note 48 or 60 depending on convention; let's use standard MIDI C3 = 48 or C4 = 60)
        // Standard MIDI: C3 = 48, C4 = 60. Let's use baseOctave = 3 where C3 = 48.
        this.numKeys = 25; // 2 Octaves: C3 to C5 (48 to 72)
        this.activeNotes = new Set();
        this.heldPhysicalKeys = new Map(); // e.code -> midiNote (preserves notes across octave switches)
        this.activePointers = new Map(); // pointerId -> midiNote (supports multi-touch touchscreen play)
        this.isMouseDown = false;
        this.velocity = 127;

        // QWERTY keyboard mapping: key -> semitone offset from base C
        this.keyMap = {
            'KeyA': 0,   // C
            'KeyW': 1,   // C#
            'KeyS': 2,   // D
            'KeyE': 3,   // D#
            'KeyD': 4,   // E
            'KeyF': 5,   // F
            'KeyT': 6,   // F#
            'KeyG': 7,   // G
            'KeyY': 8,   // G#
            'KeyH': 9,   // A
            'KeyU': 10,  // A#
            'KeyJ': 11,  // B
            'KeyK': 12,  // C (+1 oct)
            'KeyO': 13,  // C# (+1 oct)
            'KeyL': 14,  // D (+1 oct)
            'KeyP': 15,  // D# (+1 oct)
            'Semicolon': 16 // E (+1 oct)
        };

        this.keyShortcutLabels = {
            0: 'A', 1: 'W', 2: 'S', 3: 'E', 4: 'D', 5: 'F', 6: 'T',
            7: 'G', 8: 'Y', 9: 'H', 10: 'U', 11: 'J', 12: 'K',
            13: 'O', 14: 'L', 15: 'P', 16: ';'
        };

        this.noteNames = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B'];

        // Arpeggiator & Sequencer visual tracking state
        this.externalNotes = new Set();
        this.latchedArpNotes = [];
        this.currentArpNote = null;
        this.currentSeqNote = null;
        this.currentSeqStep = -1;
        this.lastTriggeredNote = null;
        this._arpSeqRaf = null;

        // Sequencer tracking state
        this.seqRunning = false;
        this.seqVirtualStep = 0;
        this.seqDir = 1;
        this.lastSeqTime = 0;

        // Trance Gater tracking state
        this.currentGaterStep = -1;
        this.gaterRunning = false;
        this.gaterVirtualStep = 0;
        this.lastGaterTime = 0;

        // Arpeggiator tracking state
        this.arpRunning = false;
        this.arpStepIdx = 0;
        this.arpDirectionUp = true;
        this.arpCycleCount = 0;
        this.lastArpTime = 0;

        // Scale LUT matching firmware/WASM arp.c
        this.scaleLut = [
            [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11], // 0: OFF
            [0, 0, 2, 2, 4, 5, 5, 7, 7, 9, 9, 11],  // 1: MAJ
            [0, 0, 2, 3, 3, 5, 5, 7, 8, 8, 10, 10], // 2: MIN
            [0, 0, 2, 3, 3, 5, 5, 7, 7, 9, 10, 10], // 3: DOR
            [0, 0, 2, 2, 4, 4, 6, 7, 7, 9, 9, 11],  // 4: LYD
            [0, 0, 2, 2, 4, 5, 5, 7, 7, 9, 10, 10], // 5: MIX
            [0, 0, 2, 3, 3, 5, 5, 7, 8, 8, 10, 11], // 6: HAR
            [0, 0, 3, 3, 5, 5, 7, 7, 10, 10, 10, 10], // 7: PEN
            [0, 0, 3, 3, 5, 6, 7, 7, 10, 10, 10, 10]  // 8: BLU
        ];
    }

    init() {
        this.renderKeybed();
        this.attachMouseEvents();
        this.attachOctaveControls();
        this.attachKeyboardEvents();
        this.attachWheelEvents();
        this.attachHardwareSync();
        this.attachPanicControls();
        this.startArpSeqVisualizer();
    }

    getBaseMidiNote() {
        return (this.baseOctave + 1) * 12; // Octave 3 -> 48 (C3), Octave 4 -> 60 (C4)
    }

    renderKeybed() {
        const container = document.getElementById('piano-keys-surface');
        if (!container) return;
        container.innerHTML = '';

        const baseMidi = this.getBaseMidiNote();

        // 3 Full Octaves (37 keys total: 22 White keys + 15 Black keys)
        const whiteKeyDefs = [
            // Octave 1
            { whiteOffset: 0,  blackOffset: 1 },
            { whiteOffset: 2,  blackOffset: 3 },
            { whiteOffset: 4,  blackOffset: null },
            { whiteOffset: 5,  blackOffset: 6 },
            { whiteOffset: 7,  blackOffset: 8 },
            { whiteOffset: 9,  blackOffset: 10 },
            { whiteOffset: 11, blackOffset: null },
            // Octave 2
            { whiteOffset: 12, blackOffset: 13 },
            { whiteOffset: 14, blackOffset: 15 },
            { whiteOffset: 16, blackOffset: null },
            { whiteOffset: 17, blackOffset: 18 },
            { whiteOffset: 19, blackOffset: 20 },
            { whiteOffset: 21, blackOffset: 22 },
            { whiteOffset: 23, blackOffset: null },
            // Octave 3
            { whiteOffset: 24, blackOffset: 25 },
            { whiteOffset: 26, blackOffset: 27 },
            { whiteOffset: 28, blackOffset: null },
            { whiteOffset: 29, blackOffset: 30 },
            { whiteOffset: 31, blackOffset: 32 },
            { whiteOffset: 33, blackOffset: 34 },
            { whiteOffset: 35, blackOffset: null },
            // High C
            { whiteOffset: 36, blackOffset: null }
        ];

        whiteKeyDefs.forEach(def => {
            const whiteMidi = baseMidi + def.whiteOffset;
            const noteIndex = def.whiteOffset % 12;
            const octaveNumber = Math.floor((whiteMidi) / 12) - 1;
            const whiteNoteName = this.noteNames[noteIndex] + octaveNumber;
            const whiteShortcut = this.keyShortcutLabels[def.whiteOffset] || '';

            const whiteEl = document.createElement('div');
            whiteEl.className = 'piano-key white-key';
            whiteEl.dataset.note = whiteMidi;

            whiteEl.innerHTML = `
                <div class="key-content">
                    <span class="key-shortcut">${whiteShortcut}</span>
                    <span class="key-name">${whiteNoteName}</span>
                </div>
            `;

            // If this white key has an accompanying sharp/black key
            if (def.blackOffset !== null) {
                const blackMidi = baseMidi + def.blackOffset;
                const bNoteIndex = def.blackOffset % 12;
                const bOctaveNumber = Math.floor((blackMidi) / 12) - 1;
                const blackNoteName = this.noteNames[bNoteIndex] + bOctaveNumber;
                const blackShortcut = this.keyShortcutLabels[def.blackOffset] || '';

                const blackEl = document.createElement('div');
                blackEl.className = 'piano-key black-key';
                blackEl.dataset.note = blackMidi;

                blackEl.innerHTML = `
                    <div class="key-content">
                        <span class="key-shortcut">${blackShortcut}</span>
                        <span class="key-name">${blackNoteName}</span>
                    </div>
                `;

                whiteEl.appendChild(blackEl);
            }

            container.appendChild(whiteEl);
        });

        const octDisplay = document.getElementById('octave-display');
        if (octDisplay) {
            octDisplay.textContent = `OCT: C${this.baseOctave}`;
        }

        // Maintain active key highlight for any notes currently playing that fall in the rendered range
        this.activeNotes.forEach(note => {
            const keyEl = container.querySelector(`.piano-key[data-note="${note}"]`);
            if (keyEl) keyEl.classList.add('active');
        });
        this.externalNotes.forEach(note => {
            const keyEl = container.querySelector(`.piano-key[data-note="${note}"]`);
            if (keyEl) keyEl.classList.add('active');
        });
        if (this.currentArpNote !== null) {
            const keyEl = container.querySelector(`.piano-key[data-note="${this.currentArpNote}"]`);
            if (keyEl) keyEl.classList.add('arp-active', 'active');
        }
        if (this.currentSeqNote !== null) {
            const keyEl = container.querySelector(`.piano-key[data-note="${this.currentSeqNote}"]`);
            if (keyEl) keyEl.classList.add('seq-active', 'active');
        }
    }

    noteOn(midiNote) {
        if (this.activeNotes.has(midiNote)) return;
        this.activeNotes.add(midiNote);
        this.lastTriggeredNote = midiNote;

        if (window.stepSequencer && window.stepSequencer.isStepRecActive) {
            window.stepSequencer.handleRecordNote(midiNote);
        }

        if (window.synthMidi) {
            window.synthMidi.sendNoteOn(midiNote, this.velocity);
        }

        // Visual feedback
        const keyEl = document.querySelector(`.piano-key[data-note="${midiNote}"]`);
        if (keyEl) {
            keyEl.classList.add('active');
        }

        // Immediately align sequencer on cold-start in KEY mode
        if (window.stepSequencer && (window.stepSequencer.playMode === 1 || window.stepSequencer.playMode === 2) && !this.seqRunning) {
            this.seqRunning = true;
            this.triggerSeqStep(true);
            this.lastSeqTime = performance.now();
        }
        if (window.tranceGater && window.tranceGater.isEnabled === 1) {
            this.gaterVirtualStep = 0;
            this.lastGaterTime = performance.now();
            this.setGaterActiveStep(0);
        }
    }

    noteOff(midiNote) {
        if (!this.activeNotes.has(midiNote)) return;
        this.activeNotes.delete(midiNote);

        if (window.synthMidi) {
            window.synthMidi.sendNoteOff(midiNote);
        }

        // Visual feedback (keep lit if external note or arp/seq is currently playing it)
        const keyEl = document.querySelector(`.piano-key[data-note="${midiNote}"]`);
        if (keyEl && !this.externalNotes.has(midiNote) && this.currentArpNote !== midiNote && this.currentSeqNote !== midiNote) {
            keyEl.classList.remove('active');
        }

        // In KEY mode, stop immediately when all keys released
        if (window.stepSequencer && window.stepSequencer.playMode === 1) {
            if (this.getAllHeldNotes().length === 0) {
                this.seqRunning = false;
                this.clearSeqHighlight();
            }
        }
    }

    attachMouseEvents() {
        const keybed = document.getElementById('piano-keys-surface');
        const keybedPanel = document.querySelector('.keybed-panel');
        if (!keybed) return;

        // Prevent browser right-click context menu (which triggers on touchscreen tap-and-hold/release)
        const suppressContextMenu = (e) => {
            e.preventDefault();
            e.stopPropagation();
            return false;
        };

        keybed.addEventListener('contextmenu', suppressContextMenu);
        if (keybedPanel) {
            keybedPanel.addEventListener('contextmenu', suppressContextMenu);
        }

        // Global capture listener ensuring right-click context menu never pops up over piano keys or wheels
        document.addEventListener('contextmenu', (e) => {
            if (e.target && e.target.closest && e.target.closest('.keybed-panel, .piano-keys-surface, .piano-key, .wheels-container, .wheel-track')) {
                e.preventDefault();
                e.stopPropagation();
                return false;
            }
        }, true);

        // Robust multi-touch and mouse pointer handlers
        const onPointerDown = (e) => {
            const keyEl = e.target.closest('.piano-key');
            if (!keyEl) return;
            e.preventDefault();
            if (e.pointerType === 'mouse') {
                this.isMouseDown = true;
            }
            const note = parseInt(keyEl.dataset.note, 10);
            if (!isNaN(note)) {
                this.activePointers.set(e.pointerId, note);
                this.noteOn(note);
            }
        };

        const onPointerMove = (e) => {
            if (!this.activePointers.has(e.pointerId) && !(e.pointerType === 'mouse' && this.isMouseDown)) {
                return;
            }
            const elem = document.elementFromPoint(e.clientX, e.clientY);
            const keyEl = elem ? elem.closest('.piano-key') : null;
            const newNote = keyEl ? parseInt(keyEl.dataset.note, 10) : null;
            const currentNote = this.activePointers.get(e.pointerId);

            if (newNote !== currentNote) {
                if (currentNote !== undefined && currentNote !== null) {
                    this.noteOff(currentNote);
                }
                if (newNote !== null && !isNaN(newNote)) {
                    this.activePointers.set(e.pointerId, newNote);
                    this.noteOn(newNote);
                } else {
                    this.activePointers.delete(e.pointerId);
                }
            }
        };

        const onPointerUp = (e) => {
            if (this.activePointers.has(e.pointerId)) {
                const note = this.activePointers.get(e.pointerId);
                if (note !== undefined && note !== null) {
                    this.noteOff(note);
                }
                this.activePointers.delete(e.pointerId);
            }
            if (e.pointerType === 'mouse') {
                this.isMouseDown = false;
            }
        };

        keybed.addEventListener('pointerdown', onPointerDown);
        window.addEventListener('pointermove', onPointerMove);
        window.addEventListener('pointerup', onPointerUp);
        window.addEventListener('pointercancel', onPointerUp);
    }

    attachOctaveControls() {
        const octDown = document.getElementById('btn-oct-down');
        const octUp = document.getElementById('btn-oct-up');

        if (octDown) {
            octDown.addEventListener('click', () => {
                if (this.baseOctave > 1) {
                    this.baseOctave--;
                    this.renderKeybed();
                }
            });
        }

        if (octUp) {
            octUp.addEventListener('click', () => {
                if (this.baseOctave < 6) {
                    this.baseOctave++;
                    this.renderKeybed();
                }
            });
        }
    }

    attachKeyboardEvents() {
        // Auto-release notes only if user switches away from the browser window (Alt-Tab)
        window.addEventListener('blur', (e) => {
            // Never cut notes off for in-page clicks
            if (e.target instanceof Window) {
                this.allNotesOff();
            }
        });

        document.addEventListener('visibilitychange', () => {
            if (document.hidden) this.allNotesOff();
        });

        // Helper: only actual text entry fields should block musical keys
        const isTextTyping = (el) => {
            if (!el) return false;
            if (el.isContentEditable) return true;
            const tag = el.tagName;
            if (tag === 'TEXTAREA') return true;
            if (tag === 'INPUT') {
                const type = (el.type || 'text').toLowerCase();
                // Checkboxes, radios, buttons, and range sliders do NOT block musical play
                return (type === 'text' || type === 'password' || type === 'search' || type === 'number' || type === 'email' || type === 'url' || type === 'tel');
            }
            return false;
        };

        // Auto-unfocus (blur) toggle switches, buttons, and sliders on click so they never steal keyboard focus
        document.addEventListener('pointerup', (e) => {
            const el = e.target;
            if (!el) return;
            if (el.tagName === 'BUTTON' || (el.tagName === 'INPUT' && !isTextTyping(el))) {
                el.blur();
            }
        }, true);

        // Use Capture Phase (true) so musical keys are handled directly when playing
        const handleKeyDown = (e) => {
            const activeEl = document.activeElement;
            const targetEl = e.target;
            if (isTextTyping(activeEl) || isTextTyping(targetEl)) {
                return;
            }

            // Escape: close any open dropdowns and kill stuck notes
            if (e.code === 'Escape') {
                document.querySelectorAll('.glass-dropdown.open').forEach(d => d.classList.remove('open'));
                this.allNotesOff();
                return;
            }

            // If a music key or octave key is pressed, handle it with top priority
            if (this.keyMap.hasOwnProperty(e.code) || e.code === 'KeyZ' || e.code === 'KeyX') {
                e.preventDefault();
                e.stopPropagation();

                if (e.code === 'KeyZ') {
                    if (this.baseOctave > 1) {
                        this.baseOctave--;
                        this.renderKeybed();
                    }
                    return;
                }
                if (e.code === 'KeyX') {
                    if (this.baseOctave < 6) {
                        this.baseOctave++;
                        this.renderKeybed();
                    }
                    return;
                }

                if (e.repeat) return;

                const offset = this.keyMap[e.code];
                const midiNote = this.getBaseMidiNote() + offset;
                this.heldPhysicalKeys.set(e.code, midiNote);
                this.noteOn(midiNote);
                return;
            }
        };

        const handleKeyUp = (e) => {
            const activeEl = document.activeElement;
            const targetEl = e.target;
            if (isTextTyping(activeEl) || isTextTyping(targetEl)) {
                return;
            }

            if (this.heldPhysicalKeys.has(e.code)) {
                const midiNote = this.heldPhysicalKeys.get(e.code);
                this.heldPhysicalKeys.delete(e.code);
                this.noteOff(midiNote);
                e.preventDefault();
                e.stopPropagation();
            } else if (this.keyMap.hasOwnProperty(e.code)) {
                const offset = this.keyMap[e.code];
                const midiNote = this.getBaseMidiNote() + offset;
                this.noteOff(midiNote);
                e.preventDefault();
                e.stopPropagation();
            }
        };

        window.addEventListener('keydown', handleKeyDown, true);
        window.addEventListener('keyup', handleKeyUp, true);
    }

    getTrackBounds(track) {
        const h = (track && track.clientHeight) ? track.clientHeight : 140;
        const minY = 14;
        const maxY = Math.max(minY + 20, h - 14);
        const range = maxY - minY;
        return { h, minY, maxY, range };
    }

    attachWheelEvents() {
        // 1. Pitch Bend Wheel (Spring-back, Knurled Rubber Cylinder)
        const pitchWheel = document.getElementById('pitch-wheel-handle');
        const pitchTrack = document.getElementById('pitch-wheel-track');

        let curPitchNorm = 0.5;
        let curModNorm = 0.0;

        const renderPitch = (norm) => {
            if (!pitchWheel || !pitchTrack) return;
            curPitchNorm = norm;
            const pitchRoller = pitchTrack.querySelector('.wheel-roller');
            const { maxY, range } = this.getTrackBounds(pitchTrack);
            const needleY = maxY - (norm * range);
            pitchWheel.style.top = `${needleY}px`;
            pitchWheel.style.transform = 'none';
            if (pitchRoller) pitchRoller.style.backgroundPosition = `0px ${needleY - 8}px`;

            // Map 0..1 to 0..16383 (center 8192)
            const bendVal = Math.round(norm * 16383);
            if (this._lastPitchBendVal !== bendVal) {
                this._lastPitchBendVal = bendVal;
                const lsb = bendVal & 0x7F;
                const msb = (bendVal >> 7) & 0x7F;
                if (window.synthMidi && typeof window.synthMidi.sendPitchBend === 'function') {
                    window.synthMidi.sendPitchBend(lsb, msb);
                } else if (window.synthMidi && window.synthMidi.activeOutput) {
                    window.synthMidi.activeOutput.send([0xE0, lsb, msb]);
                }
            }
        };

        if (pitchWheel && pitchTrack) {
            const pitchRoller = pitchTrack.querySelector('.wheel-roller');
            let isDragging = false;
            let startY = 0;
            let startNorm = 0.5;
            let springAnimId = null;

            pitchTrack.addEventListener('pointerdown', (e) => {
                if (springAnimId) {
                    cancelAnimationFrame(springAnimId);
                    springAnimId = null;
                }
                isDragging = true;
                startY = e.clientY;
                startNorm = curPitchNorm;
                pitchWheel.style.transition = 'none';
                if (pitchRoller) pitchRoller.style.transition = 'none';
                pitchTrack.setPointerCapture(e.pointerId);
                e.preventDefault();
            });

            pitchTrack.addEventListener('pointermove', (e) => {
                if (!isDragging) return;
                const { range } = this.getTrackBounds(pitchTrack);
                const dy = startY - e.clientY;
                const norm = Math.max(0, Math.min(1, startNorm + (dy / (range * 0.75))));
                renderPitch(norm);
            });

            const stopPitch = (e) => {
                if (isDragging) {
                    isDragging = false;
                    try { pitchTrack.releasePointerCapture(e.pointerId); } catch(err){}
                    
                    // Smooth 180ms cubic spring-back animation returning to center
                    if (springAnimId) cancelAnimationFrame(springAnimId);
                    const releaseStartNorm = curPitchNorm;
                    const startTime = performance.now();
                    const duration = 180;

                    const step = (now) => {
                        const elapsed = now - startTime;
                        const t = Math.min(1, elapsed / duration);
                        const ease = 1 - Math.pow(1 - t, 3);
                        const nextNorm = releaseStartNorm + (0.5 - releaseStartNorm) * ease;
                        renderPitch(nextNorm);

                        if (t < 1) {
                            springAnimId = requestAnimationFrame(step);
                        } else {
                            renderPitch(0.5);
                            springAnimId = null;
                        }
                    };
                    springAnimId = requestAnimationFrame(step);
                }
            };

            pitchTrack.addEventListener('pointerup', stopPitch);
            pitchTrack.addEventListener('pointercancel', stopPitch);
            pitchTrack.addEventListener('contextmenu', (e) => { e.preventDefault(); e.stopPropagation(); });
        }

        // 2. Mod Wheel (Free position CC 1, Knurled Rubber Cylinder)
        const modWheel = document.getElementById('mod-wheel-handle');
        const modTrack = document.getElementById('mod-wheel-track');

        const renderMod = (norm) => {
            if (!modWheel || !modTrack) return;
            curModNorm = norm;
            const modRoller = modTrack.querySelector('.wheel-roller');
            const { maxY, range } = this.getTrackBounds(modTrack);
            const needleY = maxY - (norm * range);
            modWheel.style.top = `${needleY}px`;
            modWheel.style.transform = 'none';
            if (modRoller) modRoller.style.backgroundPosition = `0px ${needleY - 8}px`;

            const ccVal = Math.round(norm * 127);
            if (window.synthMidi && typeof window.synthMidi.sendCC === 'function') {
                window.synthMidi.sendCC(1, ccVal);
            }
        };

        if (modWheel && modTrack) {
            let isDragging = false;

            const updateModFromY = (clientY) => {
                const rect = modTrack.getBoundingClientRect();
                const { minY, maxY, range } = this.getTrackBounds(modTrack);
                const clickY = clientY - rect.top;
                const clampedY = Math.max(minY, Math.min(maxY, clickY));
                const norm = (maxY - clampedY) / range;
                renderMod(norm);
            };

            modTrack.addEventListener('pointerdown', (e) => {
                isDragging = true;
                modTrack.setPointerCapture(e.pointerId);
                updateModFromY(e.clientY);
                e.preventDefault();
            });

            modTrack.addEventListener('pointermove', (e) => {
                if (!isDragging) return;
                updateModFromY(e.clientY);
            });

            const stopMod = (e) => {
                if (isDragging) {
                    isDragging = false;
                    try { modTrack.releasePointerCapture(e.pointerId); } catch(err){}
                }
            };

            modTrack.addEventListener('pointerup', stopMod);
            modTrack.addEventListener('pointercancel', stopMod);
            modTrack.addEventListener('contextmenu', (e) => { e.preventDefault(); e.stopPropagation(); });
        }

        // Immediate and post-layout rendering to guarantee proper centering & placement
        renderPitch(0.5);
        renderMod(0.0);
        requestAnimationFrame(() => {
            renderPitch(0.5);
            renderMod(0.0);
        });
        setTimeout(() => {
            renderPitch(0.5);
            renderMod(0.0);
        }, 120);

        window.addEventListener('resize', () => {
            renderPitch(curPitchNorm);
            renderMod(curModNorm);
        });
    }

    attachHardwareSync() {
        // If hardware plays notes, highlight keys
        window.synthMidi.registerNoteListener((event) => {
            const note = event.note;
            const keyEl = document.querySelector(`.piano-key[data-note="${note}"]`);
            if (event.type === 'noteon' && event.velocity > 0) {
                this.externalNotes.add(note);
                this.lastTriggeredNote = note;
                if (keyEl) {
                    keyEl.classList.add('active');
                }
                // Immediately align sequencer on cold-start in KEY mode
                if (window.stepSequencer && (window.stepSequencer.playMode === 1 || window.stepSequencer.playMode === 2) && !this.seqRunning) {
                    this.seqRunning = true;
                    this.triggerSeqStep(true);
                    this.lastSeqTime = performance.now();
                }
                if (window.tranceGater && window.tranceGater.isEnabled === 1) {
                    this.gaterVirtualStep = 0;
                    this.lastGaterTime = performance.now();
                    this.setGaterActiveStep(0);
                }
            } else if (event.type === 'noteoff' || (event.type === 'noteon' && event.velocity === 0)) {
                this.externalNotes.delete(note);
                if (keyEl && !this.activeNotes.has(note) && this.currentArpNote !== note && this.currentSeqNote !== note) {
                    keyEl.classList.remove('active');
                }
                // In KEY mode, stop immediately when all keys released
                if (window.stepSequencer && window.stepSequencer.playMode === 1) {
                    if (this.getAllHeldNotes().length === 0) {
                        this.seqRunning = false;
                        this.clearSeqHighlight();
                    }
                }
            }
        });
    }

    attachPanicControls() {
        const panicButtons = [
            document.getElementById('btn-panic-header'),
            document.getElementById('btn-panic-keybed')
        ];
        panicButtons.forEach(btn => {
            if (btn) {
                btn.addEventListener('click', (e) => {
                    e.preventDefault();
                    e.stopPropagation();
                    this.allNotesOff();
                });
            }
        });
    }

    allNotesOff() {
        this.heldPhysicalKeys.clear();
        this.activePointers.clear();
        this.externalNotes.clear();
        this.lastTriggeredNote = null;
        this.isMouseDown = false;
        this.resetArpSeqVisualizer();
        if (window.synthMidi && typeof window.synthMidi.stopAllNotes === 'function') {
            window.synthMidi.stopAllNotes();
        } else {
            this.activeNotes.forEach(note => {
                if (window.synthMidi) window.synthMidi.sendNoteOff(note);
            });
            this.activeNotes.clear();
            document.querySelectorAll('.piano-key.active, .piano-key.arp-active, .piano-key.seq-active').forEach(el => {
                el.classList.remove('active', 'arp-active', 'seq-active');
            });
        }
    }

    getAllHeldNotes() {
        const set = new Set([...this.activeNotes, ...this.externalNotes]);
        return Array.from(set).sort((a, b) => a - b);
    }

    getLastHeldNote() {
        const held = this.getAllHeldNotes();
        if (held.length > 0) {
            return (this.lastTriggeredNote && held.includes(this.lastTriggeredNote))
                ? this.lastTriggeredNote
                : held[held.length - 1];
        }
        return this.lastTriggeredNote || 60;
    }

    setArpActiveNote(note) {
        if (this.currentArpNote === note) return;
        this.clearArpHighlight();
        this.currentArpNote = note;
        if (note !== null) {
            const keyEl = document.querySelector(`.piano-key[data-note="${note}"]`);
            if (keyEl) {
                keyEl.classList.add('arp-active', 'active');
            }
        }
    }

    clearArpHighlight() {
        if (this.currentArpNote !== null) {
            const keyEl = document.querySelector(`.piano-key[data-note="${this.currentArpNote}"]`);
            if (keyEl) {
                keyEl.classList.remove('arp-active');
                if (!this.activeNotes.has(this.currentArpNote) && !this.externalNotes.has(this.currentArpNote)) {
                    keyEl.classList.remove('active');
                }
            }
            this.currentArpNote = null;
        }
    }

    clearSeqNoteHighlight() {
        if (this.currentSeqNote !== null) {
            const keyEl = document.querySelector(`.piano-key[data-note="${this.currentSeqNote}"]`);
            if (keyEl) {
                keyEl.classList.remove('seq-active');
                if (!this.activeNotes.has(this.currentSeqNote) && !this.externalNotes.has(this.currentSeqNote)) {
                    keyEl.classList.remove('active');
                }
            }
            this.currentSeqNote = null;
        }
    }

    clearSeqStepHighlight() {
        if (this.currentSeqStep !== -1) {
            document.querySelectorAll('.seq-step-card.playing-step').forEach(c => c.classList.remove('playing-step'));
            this.currentSeqStep = -1;
        }
    }

    clearSeqHighlight() {
        this.clearSeqNoteHighlight();
        this.clearSeqStepHighlight();
    }

    setSeqActiveNote(note, stepIdx) {
        if (this.currentSeqNote !== note) {
            this.clearSeqNoteHighlight();
            this.currentSeqNote = note;
            if (note !== null) {
                const keyEl = document.querySelector(`.piano-key[data-note="${note}"]`);
                if (keyEl) {
                    keyEl.classList.add('seq-active', 'active');
                }
            }
        }
        if (this.currentSeqStep !== stepIdx) {
            this.clearSeqStepHighlight();
            this.currentSeqStep = stepIdx;
            if (stepIdx !== -1) {
                const curCard = document.querySelector(`.seq-step-card[data-step="${stepIdx}"]`);
                if (curCard) curCard.classList.add('playing-step');
            }
        }
    }

    setGaterActiveStep(stepIdx) {
        if (this.currentGaterStep !== stepIdx) {
            this.clearGaterHighlight();
            this.currentGaterStep = stepIdx;
            if (stepIdx !== -1) {
                const curCol = document.querySelector(`.gater-step-col[data-step="${stepIdx}"]`);
                if (curCol) curCol.classList.add('playing-step');
            }
        }
    }

    clearGaterHighlight() {
        if (this.currentGaterStep !== -1) {
            document.querySelectorAll('.gater-step-col.playing-step').forEach(c => c.classList.remove('playing-step'));
            this.currentGaterStep = -1;
        }
    }

    resetArpSeqVisualizer() {
        this.clearArpHighlight();
        this.clearSeqHighlight();
        this.clearGaterHighlight();
        this.seqRunning = false;
        this.seqVirtualStep = 0;
        this.seqDir = 1;
        this.gaterRunning = false;
        this.gaterVirtualStep = 0;
        this.arpRunning = false;
        this.arpStepIdx = 0;
        this.arpDirectionUp = true;
        this.arpCycleCount = 0;
        this.latchedArpNotes = [];
        this.activeNotes.clear();
        this.externalNotes.clear();
        document.querySelectorAll('.piano-key.active, .piano-key.arp-active, .piano-key.seq-active').forEach(el => {
            el.classList.remove('active', 'arp-active', 'seq-active');
        });
        document.querySelectorAll('.seq-step-card.playing-step').forEach(card => {
            card.classList.remove('playing-step');
        });
        document.querySelectorAll('.gater-step-col.playing-step').forEach(col => {
            col.classList.remove('playing-step');
        });
    }

    triggerSeqStep(isFirstStep = false) {
        const seq = window.stepSequencer;
        if (!seq || seq.playMode === 0) {
            this.clearSeqHighlight();
            this.seqRunning = false;
            return;
        }

        const pool = (typeof seq.getActiveStepPool === 'function')
            ? seq.getActiveStepPool()
            : [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15];

        const range = (seq.stepRange >= 1 && seq.stepRange <= 32) ? seq.stepRange : 16;
        const currentRange = Math.max(1, Math.min(pool.length, range));
        const loopMode = (seq.loopMode !== undefined) ? (seq.loopMode & 3) : 0;

        if (isFirstStep) {
            if (loopMode === 1) { // Rev: starts at currentRange - 1
                this.seqVirtualStep = currentRange - 1;
            } else { // Fwd, Bnce, Brwn: start at step 0
                this.seqVirtualStep = 0;
            }
            this.seqDir = 1;
        } else {
            if (loopMode === 0) { // Fwd
                this.seqVirtualStep = (this.seqVirtualStep + 1) % currentRange;
            } else if (loopMode === 1) { // Rev
                this.seqVirtualStep = (this.seqVirtualStep <= 0) ? (currentRange - 1) : (this.seqVirtualStep - 1);
            } else if (loopMode === 2) { // Bnce
                if (currentRange <= 1) {
                    this.seqVirtualStep = 0;
                } else if (this.seqDir === 1) {
                    const next = this.seqVirtualStep + 1;
                    if (next >= currentRange) {
                        this.seqDir = -1;
                        this.seqVirtualStep = (currentRange >= 2) ? (currentRange - 2) : 0;
                    } else {
                        this.seqVirtualStep = next;
                    }
                } else {
                    const next = this.seqVirtualStep - 1;
                    if (next < 0) {
                        this.seqDir = 1;
                        this.seqVirtualStep = (currentRange >= 2) ? 1 : 0;
                    } else {
                        this.seqVirtualStep = next;
                    }
                }
            } else if (loopMode === 3) { // Brwn (Brownian Walk: 50% Fwd, 25% Back, 25% Repeat)
                const r = Math.random();
                let delta = 0;
                if (r < 0.5) {
                    delta = 1;
                } else if (r < 0.75) {
                    delta = -1;
                } else {
                    delta = 0;
                }
                let next = this.seqVirtualStep + delta;
                if (next >= currentRange) {
                    next = (currentRange >= 2) ? (currentRange - 2) : 0;
                } else if (next < 0) {
                    next = (currentRange >= 2) ? 1 : 0;
                }
                this.seqVirtualStep = next;
            }
        }

        if (this.seqVirtualStep >= currentRange) {
            this.seqVirtualStep = 0;
        }

        const realStep = pool[this.seqVirtualStep % pool.length];
        const rawNote = (seq.notes && seq.notes[realStep] !== undefined) ? seq.notes[realStep] : 0;

        if (rawNote > 0) {
            let finalNote = rawNote;
            if (seq.playMode === 1) {
                // KEY mode: Transpose relative to C4 (60)
                const rootHeld = this.getLastHeldNote() || 60;
                finalNote = rawNote + (rootHeld - 60);
                finalNote = Math.max(1, Math.min(127, finalNote));
            }
            this.setSeqActiveNote(finalNote, realStep);
        } else {
            // REST step
            this.setSeqActiveNote(null, realStep);
        }
    }

    triggerArpStep(isFirstStep = false) {
        const arpSwitch = document.getElementById('arp-switch');
        if (!arpSwitch || !arpSwitch.checked) {
            this.clearArpHighlight();
            this.arpRunning = false;
            return;
        }

        const heldNotes = this.getAllHeldNotes();
        const arpHold = document.getElementById('arp-hold-switch')?.checked;

        if (heldNotes.length > 0) {
            this.latchedArpNotes = [...heldNotes];
        } else if (!arpHold) {
            this.latchedArpNotes = [];
        }

        const activePool = this.latchedArpNotes;
        if (activePool.length === 0) {
            this.clearArpHighlight();
            this.arpRunning = false;
            this.arpStepIdx = 0;
            return;
        }

        const arpMode = parseInt(document.getElementById('arp-mode-select')?.value || '0', 10);
        const isOctPlus = document.getElementById('arp-octplus-switch')?.checked;
        const isWalkMode = (arpMode >= 6 && arpMode <= 8);

        let notesToPlay = [...activePool];

        // Walk modes
        if (isWalkMode) {
            const minNote = activePool[0];
            let maxNote = activePool[activePool.length - 1];
            if (activePool.length === 1) maxNote = minNote + 12;
            if (isOctPlus) maxNote += 12;
            maxNote = Math.min(127, maxNote);

            const walk = [];
            const sc = (window.stepSequencer && window.stepSequencer.scaleIdx <= 8) ? window.stepSequencer.scaleIdx : 0;
            const root = minNote % 12;
            for (let n = minNote; n <= maxNote && walk.length < 64; n++) {
                const rel = ((n % 12) - root + 12) % 12;
                if (sc === 0 || this.scaleLut[sc][rel] === rel) {
                    walk.push(n);
                }
            }
            if (walk.length > 0) notesToPlay = walk;
        }

        const totalSteps = notesToPlay.length;
        if (totalSteps === 0) return;

        if (isFirstStep) {
            if (arpMode === 1 || arpMode === 4 || arpMode === 7) { // DOWN modes
                this.arpStepIdx = totalSteps - 1;
            } else {
                this.arpStepIdx = 0;
            }
            this.arpDirectionUp = true;
            this.arpCycleCount = 0;
        } else {
            // Advance step based on direction
            if (arpMode === 0 || arpMode === 3 || arpMode === 6) { // UP
                this.arpStepIdx++;
                if (this.arpStepIdx >= totalSteps) {
                    this.arpStepIdx = 0;
                    this.arpCycleCount++;
                }
            } else if (arpMode === 1 || arpMode === 4 || arpMode === 7) { // DOWN
                if (this.arpStepIdx <= 0) {
                    this.arpStepIdx = totalSteps - 1;
                    this.arpCycleCount++;
                } else {
                    this.arpStepIdx--;
                }
            } else { // BOUNCE
                if (totalSteps <= 1) {
                    this.arpStepIdx = 0;
                    this.arpCycleCount++;
                } else if (this.arpDirectionUp) {
                    this.arpStepIdx++;
                    if (this.arpStepIdx >= totalSteps - 1) {
                        this.arpStepIdx = totalSteps - 1;
                        this.arpDirectionUp = false;
                        this.arpCycleCount++;
                    }
                } else {
                    if (this.arpStepIdx <= 0) {
                        this.arpStepIdx = 1;
                        this.arpDirectionUp = true;
                    } else {
                        this.arpStepIdx--;
                    }
                }
            }
        }

        if (this.arpStepIdx >= totalSteps) this.arpStepIdx = 0;

        let baseNote = notesToPlay[this.arpStepIdx];
        let soundNote = baseNote;

        if (!isWalkMode && isOctPlus && (this.arpCycleCount % 2 === 1)) {
            soundNote = Math.min(127, baseNote + 12);
        }

        this.setArpActiveNote(soundNote);
    }

    startArpSeqVisualizer() {
        if (this._arpSeqRaf) cancelAnimationFrame(this._arpSeqRaf);

        const noteSizeBeats = [4.0, 2.0, 1.0, 0.5, 0.25, 0.125];

        const tick = (now) => {
            this._arpSeqRaf = requestAnimationFrame(tick);

            // 1. ARPEGGIATOR REAL-TIME KEYBED LIGHTING
            const arpSwitch = document.getElementById('arp-switch');
            const isArpOn = arpSwitch ? arpSwitch.checked : false;

            if (!isArpOn) {
                if (this.arpRunning || this.currentArpNote !== null) {
                    this.clearArpHighlight();
                    this.arpRunning = false;
                    this.arpStepIdx = 0;
                    this.arpCycleCount = 0;
                    this.arpDirectionUp = true;
                }
            } else {
                const heldNotes = this.getAllHeldNotes();
                const arpHold = document.getElementById('arp-hold-switch')?.checked;

                if (heldNotes.length === 0 && !arpHold && this.latchedArpNotes.length === 0) {
                    if (this.arpRunning || this.currentArpNote !== null) {
                        this.clearArpHighlight();
                        this.arpRunning = false;
                        this.arpStepIdx = 0;
                        this.arpCycleCount = 0;
                    }
                } else {
                    const bpm = (window.stepSequencer && typeof window.stepSequencer.getBpm === 'function') 
                        ? window.stepSequencer.getBpm() 
                        : 120;
                    const nsz = parseInt(document.getElementById('arp-notesize-select')?.value || '3', 10);
                    const divBeat = noteSizeBeats[Math.min(5, Math.max(0, nsz))] || 0.5;
                    const stepMs = Math.max(30, (60000 / bpm) * divBeat);

                    if (!this.arpRunning) {
                        this.arpRunning = true;
                        this.triggerArpStep(true);
                        this.lastArpTime = now;
                    } else {
                        const elapsed = now - this.lastArpTime;
                        if (elapsed >= stepMs) {
                            const steps = Math.floor(elapsed / stepMs);
                            this.lastArpTime += steps * stepMs;
                            if (now - this.lastArpTime > stepMs * 2) {
                                this.lastArpTime = now;
                            }
                            this.triggerArpStep(false);
                        }
                    }
                }
            }

            // 2. SEQUENCER REAL-TIME KEYBED & STEP LIGHTING
            const seq = window.stepSequencer;
            const seqPlayMode = seq ? seq.playMode : 0; // 0=OFF, 1=KEY, 2=HOLD, 3=FREE

            if (!seq || seqPlayMode === 0) {
                if (this.seqRunning || this.currentSeqNote !== null || this.currentSeqStep !== -1) {
                    this.clearSeqHighlight();
                    this.seqRunning = false;
                    this.seqVirtualStep = 0;
                }
            } else if (seqPlayMode === 2 || seqPlayMode === 3) { // 2=HOLD, 3=FREE mode
                const bpm = (typeof seq.getBpm === 'function') ? seq.getBpm() : 120;
                const nsz = (seq.noteSize !== undefined) ? seq.noteSize : 3;
                const divBeat = noteSizeBeats[Math.min(5, Math.max(0, nsz))] || 0.5;
                const stepMs = Math.max(30, (60000 / bpm) * divBeat);

                if (!this.seqRunning) {
                    this.seqRunning = true;
                    this.triggerSeqStep(true);
                    this.lastSeqTime = now;
                } else {
                    const elapsed = now - this.lastSeqTime;
                    if (elapsed >= stepMs) {
                        const steps = Math.floor(elapsed / stepMs);
                        this.lastSeqTime += steps * stepMs;
                        if (now - this.lastSeqTime > stepMs * 2) {
                            this.lastSeqTime = now;
                        }
                        for (let s = 0; s < Math.min(steps, 4); s++) {
                            this.triggerSeqStep(false);
                        }
                    }
                }
            } else if (seqPlayMode === 1) { // 1=KEY mode
                const heldNotes = this.getAllHeldNotes();
                if (heldNotes.length === 0) {
                    if (this.seqRunning || this.currentSeqNote !== null || this.currentSeqStep !== -1) {
                        this.clearSeqHighlight();
                        this.seqRunning = false;
                        this.seqVirtualStep = 0;
                    }
                } else {
                    const bpm = (typeof seq.getBpm === 'function') ? seq.getBpm() : 120;
                    const nsz = (seq.noteSize !== undefined) ? seq.noteSize : 3;
                    const divBeat = noteSizeBeats[Math.min(5, Math.max(0, nsz))] || 0.5;
                    const stepMs = Math.max(30, (60000 / bpm) * divBeat);

                    if (!this.seqRunning) {
                        this.seqRunning = true;
                        this.triggerSeqStep(true);
                        this.lastSeqTime = now;
                    } else {
                        const elapsed = now - this.lastSeqTime;
                        if (elapsed >= stepMs) {
                            const steps = Math.floor(elapsed / stepMs);
                            this.lastSeqTime += steps * stepMs;
                            if (now - this.lastSeqTime > stepMs * 2) {
                                this.lastSeqTime = now;
                            }
                            for (let s = 0; s < Math.min(steps, 4); s++) {
                                this.triggerSeqStep(false);
                            }
                        }
                    }
                }
            }

            // 3. TRANCE GATER REAL-TIME STEP LIGHTING
            const gater = window.tranceGater;
            const isGaterOn = gater && (gater.isEnabled === 1);

            if (!isGaterOn) {
                if (this.gaterRunning || this.currentGaterStep !== -1) {
                    this.clearGaterHighlight();
                    this.gaterRunning = false;
                    this.gaterVirtualStep = 0;
                }
            } else {
                const bpm = (window.stepSequencer && typeof window.stepSequencer.getBpm === 'function')
                    ? window.stepSequencer.getBpm()
                    : 120;
                const nsz = (gater.noteSize !== undefined) ? gater.noteSize : 4;
                const divBeat = noteSizeBeats[Math.min(5, Math.max(0, nsz))] || 0.25;
                const stepMs = Math.max(20, (60000 / bpm) * divBeat);
                const activeSteps = Math.max(1, Math.min(32, gater.activeSteps || 16));

                if (!this.gaterRunning) {
                    this.gaterRunning = true;
                    this.gaterVirtualStep = 0;
                    this.lastGaterTime = now;
                    this.setGaterActiveStep(0);
                } else {
                    const elapsed = now - this.lastGaterTime;
                    if (elapsed >= stepMs) {
                        const steps = Math.floor(elapsed / stepMs);
                        this.lastGaterTime += steps * stepMs;
                        if (now - this.lastGaterTime > stepMs * 2) {
                            this.lastGaterTime = now;
                        }
                        this.gaterVirtualStep = (this.gaterVirtualStep + steps) % activeSteps;
                        this.setGaterActiveStep(this.gaterVirtualStep);
                    }
                }
            }
        };

        this._arpSeqRaf = requestAnimationFrame(tick);
    }

    setPitchWheelFromMidi(lsb, msb) {
        const pitchWheel = document.getElementById('pitch-wheel-handle');
        const pitchTrack = document.getElementById('pitch-wheel-track');
        if (!pitchWheel || !pitchTrack) return;
        const pitchRoller = pitchTrack.querySelector('.wheel-roller');
        const bendVal = (msb << 7) | lsb; // 0..16383, center 8192
        const norm = Math.max(0, Math.min(1, bendVal / 16383));
        const { maxY, range } = this.getTrackBounds(pitchTrack);
        const needleY = maxY - (norm * range);
        pitchWheel.style.top = `${needleY}px`;
        pitchWheel.style.transform = 'none';
        if (pitchRoller) pitchRoller.style.backgroundPosition = `0px ${needleY - 8}px`;
    }

    setModWheelFromMidi(val) {
        const modWheel = document.getElementById('mod-wheel-handle');
        const modTrack = document.getElementById('mod-wheel-track');
        if (!modWheel || !modTrack) return;
        const modRoller = modTrack.querySelector('.wheel-roller');
        const norm = Math.max(0, Math.min(127, val)) / 127; // 0..1
        const { maxY, range } = this.getTrackBounds(modTrack);
        const needleY = maxY - (norm * range);
        modWheel.style.top = `${needleY}px`;
        modWheel.style.transform = 'none';
        if (modRoller) modRoller.style.backgroundPosition = `0px ${needleY - 8}px`;
    }
}

window.virtualKeybed = new VirtualKeybed();

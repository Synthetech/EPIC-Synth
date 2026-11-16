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
    }

    init() {
        this.renderKeybed();
        this.attachMouseEvents();
        this.attachOctaveControls();
        this.attachKeyboardEvents();
        this.attachWheelEvents();
        this.attachHardwareSync();
        this.attachPanicControls();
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
    }

    noteOn(midiNote) {
        if (this.activeNotes.has(midiNote)) return;
        this.activeNotes.add(midiNote);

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
    }

    noteOff(midiNote) {
        if (!this.activeNotes.has(midiNote)) return;
        this.activeNotes.delete(midiNote);

        if (window.synthMidi) {
            window.synthMidi.sendNoteOff(midiNote);
        }

        // Visual feedback
        const keyEl = document.querySelector(`.piano-key[data-note="${midiNote}"]`);
        if (keyEl) {
            keyEl.classList.remove('active');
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
            const lsb = bendVal & 0x7F;
            const msb = (bendVal >> 7) & 0x7F;
            if (window.synthMidi && typeof window.synthMidi.sendPitchBend === 'function') {
                window.synthMidi.sendPitchBend(lsb, msb);
            } else if (window.synthMidi && window.synthMidi.activeOutput) {
                window.synthMidi.activeOutput.send([0xE0, lsb, msb]);
            }
        };

        if (pitchWheel && pitchTrack) {
            const pitchRoller = pitchTrack.querySelector('.wheel-roller');
            let isDragging = false;
            let startY = 0;
            let startNorm = 0.5;

            pitchTrack.addEventListener('pointerdown', (e) => {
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
                    const springEasing = '0.28s cubic-bezier(0.175, 0.885, 0.32, 1.275)';
                    pitchWheel.style.transition = `top ${springEasing}`;
                    if (pitchRoller) pitchRoller.style.transition = `background-position ${springEasing}`;
                    renderPitch(0.5);
                    setTimeout(() => {
                        pitchWheel.style.transition = 'none';
                        if (pitchRoller) pitchRoller.style.transition = 'none';
                    }, 290);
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
            const keyEl = document.querySelector(`.piano-key[data-note="${event.note}"]`);
            if (keyEl) {
                if (event.type === 'noteon') {
                    keyEl.classList.add('active');
                } else if (event.type === 'noteoff') {
                    keyEl.classList.remove('active');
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
        this.isMouseDown = false;
        if (window.synthMidi && typeof window.synthMidi.stopAllNotes === 'function') {
            window.synthMidi.stopAllNotes();
        } else {
            this.activeNotes.forEach(note => {
                if (window.synthMidi) window.synthMidi.sendNoteOff(note);
            });
            this.activeNotes.clear();
            document.querySelectorAll('.piano-key.active').forEach(el => el.classList.remove('active'));
        }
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

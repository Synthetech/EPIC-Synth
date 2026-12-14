/**
 * ============================================================================
 * AETHERIUS SYNTH PRO - Web MIDI & BP5 SysEx Communication Driver
 * Target Hardware: STM32H523 Synthesizer
 * ============================================================================
 */

class MidiManager {
    constructor() {
        this.midiAccess = null;
        this.activeOutput = null;
        this.activeInput = null;
        this.isConnected = false;
        this.ccListeners = new Map();
        
        // SysEx Constants for BP_SynthProH523
        this.SYSEX_START = 0xF0;
        this.SYSEX_END   = 0xF7;
        this.MFR_ID      = 0x7D; // Non-commercial experimental
        this.MODEL_B0    = 0x42; // 'B'
        this.MODEL_B1    = 0x50; // 'P'
        this.MODEL_B2    = 0x35; // '5'
        this.DEVICE_ID   = 0x01;
        
        this.CMD_LIVE_TWEAK = 0x01;
        this.CMD_SEQUENCER  = 0x02;
        this.CMD_PATCH_DUMP = 0x03;
        this.midiChannel    = 0; // 0 = OMNI, 1..16
        this.noteListeners  = [];

        // Per-CC throttle and deduplication
        this.lastCcValues = new Map();
        this.lastCcTimes  = new Map();
        this.ccTimers     = new Map();
        this.ccDimTimer   = null;

        // SysEx stream accumulator for WinMM chunked packets
        this.sysexBuffer      = [];
        this.isReceivingSysex = false;
        this.sysexTimeout     = null;
        this.monitorListeners = [];
    }

    onMonitorMessage(cb) {
        if (typeof cb === 'function') this.monitorListeners.push(cb);
    }

    notifyMonitor(event) {
        this.monitorListeners.forEach(cb => {
            try { cb(event); } catch (e) { console.error("Monitor listener err:", e); }
        });
    }

    async init() {
        if (window.location.protocol === 'file:') {
            console.warn("[MidiManager] Running from file:// protocol. Browsers restrict Web MIDI & WebAssembly on file URLs.");
            this.setDropdownMessage("Blocked by file:// - Run START_SYNTH");
            const banner = document.getElementById('file-protocol-warning');
            if (banner) banner.style.display = 'block';
            return false;
        }

        if (window.wasmSynthAudio) {
            try {
                await window.wasmSynthAudio.init();
            } catch (wErr) {
                console.warn("[MidiManager] WASM init deferred:", wErr);
            }
        }

        if (!navigator.requestMIDIAccess) {
            console.warn("Web MIDI API is not supported in this browser; running in pure WASM Emulator mode.");
            this.scanPorts();
            return true;
        }

        try {
            this.midiAccess = await navigator.requestMIDIAccess({ sysex: true });
        } catch (err) {
            console.warn("requestMIDIAccess with sysex: true failed/denied, trying standard MIDI:", err);
            try {
                this.midiAccess = await navigator.requestMIDIAccess({ sysex: false });
            } catch (err2) {
                console.error("Failed to acquire Web MIDI Access, falling back to WASM Emulator:", err2);
            }
        }

        if (this.midiAccess) {
            this.midiAccess.onstatechange = (e) => this.handleStateChange(e);
        }
        this.scanPorts();
        return true;
    }

    setDropdownMessage(msg) {
        const inSelect = document.getElementById('midi-in-select');
        const outSelect = document.getElementById('midi-out-select');
        if (inSelect) inSelect.innerHTML = `<option value="" disabled selected>${msg}</option>`;
        if (outSelect) outSelect.innerHTML = `<option value="" disabled selected>${msg}</option>`;
    }

    async scanPorts() {
        const inSelect = document.getElementById('midi-in-select');
        const outSelect = document.getElementById('midi-out-select');
        
        if (!inSelect || !outSelect) return;

        inSelect.innerHTML = '';
        outSelect.innerHTML = '';

        const inputs = this.midiAccess ? Array.from(this.midiAccess.inputs.values()).filter(i => i.state === 'connected') : [];
        const outputs = this.midiAccess ? Array.from(this.midiAccess.outputs.values()).filter(o => o.state === 'connected') : [];

        if (inputs.length === 0) {
            const opt = document.createElement('option');
            opt.value = "";
            opt.textContent = "No MIDI Inputs (Virtual Keybed Active)";
            opt.disabled = true;
            opt.selected = true;
            inSelect.appendChild(opt);
        } else {
            inputs.forEach(input => {
                const opt = document.createElement('option');
                opt.value = input.id;
                let rawName = input.name || `Input (${input.id})`;
                let isHwSynth = /fm-1|beepy|epic|usb\s*midi|usb-midi/i.test(rawName);
                let displayName = isHwSynth ? `🎛️ ${rawName} (EPIC Hardware Synth)` : rawName;
                opt.textContent = displayName;
                inSelect.appendChild(opt);
            });
        }

        // Always add the Internal WASM Synth output option
        const wasmOpt = document.createElement('option');
        wasmOpt.value = "wasm-internal";
        wasmOpt.textContent = "🔊 [Internal Emulated BP Synth]";
        outSelect.appendChild(wasmOpt);

        outputs.forEach(output => {
            const opt = document.createElement('option');
            opt.value = output.id;
            let rawName = output.name || `Output (${output.id})`;
            let isHwSynth = /fm-1|beepy|epic|usb\s*midi|usb-midi/i.test(rawName);
            let displayName = isHwSynth ? `🎛️ ${rawName} (EPIC Hardware Synth)` : rawName;
            opt.textContent = displayName;
            outSelect.appendChild(opt);
        });

        // Default to hardware synth if present, otherwise WASM internal emulator or re-selected output
        let chosenOutput = null;
        if (this.activeOutput && outputs.some(o => o.id === this.activeOutput.id)) {
            chosenOutput = outputs.find(o => o.id === this.activeOutput.id);
        } else if (this.activeOutput && this.activeOutput.id === 'wasm-internal') {
            chosenOutput = { id: 'wasm-internal' };
        } else {
            const hwOutput = outputs.find(o => /fm-1|beepy|epic|usb\s*midi|usb-midi/i.test(o.name || ''));
            chosenOutput = hwOutput || { id: 'wasm-internal' };
        }

        let chosenInput = null;
        if (this.activeInput && inputs.some(i => i.id === this.activeInput.id)) {
            chosenInput = inputs.find(i => i.id === this.activeInput.id);
        } else if (inputs.length > 0) {
            chosenInput = inputs.find(i => /fm-1|beepy|epic|usb\s*midi|usb-midi/i.test(i.name || ''))
                       || inputs.find(i => /minilab|arturia|keyboard|controller|key/i.test(i.name))
                       || inputs[0];
        }

        if (chosenOutput) {
            outSelect.value = chosenOutput.id;
            this.setOutput(chosenOutput.id);
        } else {
            this.activeOutput = null;
        }

        if (chosenInput) {
            inSelect.value = chosenInput.id;
            this.setInput(chosenInput.id);
        } else {
            this.activeInput = null;
        }

        this.attachAllInputs();
        this.updateStatus();
    }

    setOutput(id) {
        if (id === 'wasm-internal') {
            this.activeOutput = {
                id: 'wasm-internal',
                name: 'Internal Emulated BP Synth',
                state: 'connected',
                send: (data) => {
                    if (window.wasmSynthAudio) {
                        window.wasmSynthAudio.startAudio();
                        window.wasmSynthAudio.sendMidi(data);
                    }
                }
            };
            this.updateStatus();
            setTimeout(() => this.requestGaterDump(), 300);
            if (window.presetManager && typeof window.presetManager.onMidiConnected === 'function') {
                setTimeout(() => window.presetManager.onMidiConnected(), 400);
            }
            return;
        }
        if (!this.midiAccess) return;
        this.activeOutput = this.midiAccess.outputs.get(id) || null;
        this.updateStatus();
        if (this.activeOutput && this.activeOutput.state === 'connected') {
            setTimeout(() => this.requestGaterDump(), 300);
            if (window.presetManager && typeof window.presetManager.onMidiConnected === 'function') {
                setTimeout(() => window.presetManager.onMidiConnected(), 400);
            }
        }
    }

    attachAllInputs() {
        if (!this.midiAccess) return;
        this.midiAccess.inputs.forEach(input => {
            input.onmidimessage = (msg) => this.handleIncomingMidi(msg, input);
        });
    }

    setInput(id) {
        if (!this.midiAccess) return;
        this.activeInput = this.midiAccess.inputs.get(id) || null;
        this.attachAllInputs();
        this.updateStatus();
    }

    handleStateChange(event) {
        console.log(`MIDI State Change: ${event.port.name} (${event.port.type}) is now ${event.port.state}`);
        if (event.port.state === 'disconnected') {
            if (this.activeOutput && this.activeOutput.id === event.port.id) {
                this.activeOutput = null;
            }
            if (this.activeInput && this.activeInput.id === event.port.id) {
                this.activeInput = null;
            }
            this.updateStatus();
        }
        // Small delay to allow USB connection handshake to stabilize
        if (this._scanDebounce) clearTimeout(this._scanDebounce);
        this._scanDebounce = setTimeout(() => this.scanPorts(), 200);
    }

    updateStatus() {
        const dot = document.getElementById('midi-status-dot');
        const trafficLed = document.getElementById('traffic-led');
        const isOutConnected = this.activeOutput && this.activeOutput.state === 'connected';
        const isInConnected = this.activeInput && this.activeInput.state === 'connected';
        this.isConnected = !!(isOutConnected || isInConnected);
        
        if (dot) {
            if (this.isConnected) {
                dot.classList.add('connected');
                dot.title = "Connected to MIDI Device";
            } else {
                dot.classList.remove('connected');
                dot.title = "Disconnected - No MIDI Device selected";
            }
        }
    }

    triggerTrafficLed() {
        if (this._trafficTimer) return;
        const led = document.getElementById('traffic-led');
        if (led) {
            led.classList.add('tx-blink');
            this._trafficTimer = setTimeout(() => {
                led.classList.remove('tx-blink');
                this._trafficTimer = null;
            }, 50);
        }
    }

    updateCcDisplay(cc, val) {
        const display = document.getElementById('midi-cc-display');
        const numEl = document.getElementById('midi-cc-num');
        const valEl = document.getElementById('midi-cc-val');

        if (numEl) numEl.textContent = cc;
        if (valEl) valEl.textContent = Math.round(val);

        if (display) {
            display.classList.remove('dimmed');
            display.classList.add('active');

            if (this.ccDimTimer) {
                clearTimeout(this.ccDimTimer);
            }
            this.ccDimTimer = setTimeout(() => {
                display.classList.remove('active');
                display.classList.add('dimmed');
            }, 2000);
        }
    }

    /**
     * Centralized transmission method for sending raw MIDI packets to activeOutput.
     * Automatically triggers traffic LED and notifies registered live monitor listeners with dir: 'out'.
     */
    sendRawMidi(data, source = 'GUI OUT') {
        if (!this.activeOutput) return;
        try {
            const arr = (data instanceof Uint8Array) ? data : new Uint8Array(data);
            this.activeOutput.send(arr);
            this.triggerTrafficLed();
            this.notifyMonitor({
                data: arr,
                source: source,
                dir: 'out',
                time: performance.now()
            });
        } catch (err) {
            console.error(`[MIDI TX] Error sending from ${source}:`, err);
        }
    }

    /**
     * Send standard Channel 1 MIDI Note On (0x90, note, velocity)
     */
    sendNoteOn(note, velocity = 127) {
        if (!this.activeOutput) return;
        const clampedNote = Math.max(0, Math.min(127, Math.round(note)));
        const clampedVel  = Math.max(1, Math.min(127, Math.round(velocity)));
        this.sendRawMidi([0x90, clampedNote, clampedVel], 'GUI KEYBED');
    }

    /**
     * Send standard Channel 1 MIDI Note Off (0x80, note, 0)
     */
    sendNoteOff(note) {
        if (!this.activeOutput) return;
        const clampedNote = Math.max(0, Math.min(127, Math.round(note)));
        this.sendRawMidi([0x80, clampedNote, 0], 'GUI KEYBED');
    }

    /**
     * Send Pitch Bend (0xE0, LSB, MSB)
     */
    sendPitchBend(lsb, msb) {
        if (!this.activeOutput) return;
        const ch = (this.midiChannel > 0 && this.midiChannel <= 16) ? (this.midiChannel - 1) : 0;
        this.sendRawMidi([0xE0 | (ch & 0x0F), lsb & 0x7F, msb & 0x7F], 'GUI PITCH WHEEL');
    }

    /**
     * Stop All Notes / Panic: sends CC 120 (All Sound Off), CC 123 (All Notes Off),
     * and sweeps Note Off for all 128 notes.
     */
    stopAllNotes() {
        if (this.activeOutput) {
            this.sendRawMidi([0xB0, 120, 0], 'GUI PANIC');
            this.sendRawMidi([0xB0, 123, 0], 'GUI PANIC');

            // Sweep Note Off (0x80) across all 128 notes
            for (let n = 0; n < 128; n++) {
                try {
                    this.activeOutput.send([0x80, n, 0]);
                } catch (e) {}
            }
            this.triggerTrafficLed();
        }

        if (window.wasmSynthAudio) {
            window.wasmSynthAudio.clearAudioBuffer();
        }

        // Clear virtual keybed active notes & visual highlights
        if (window.virtualKeybed) {
            window.virtualKeybed.activeNotes.clear();
            document.querySelectorAll('.piano-key.active').forEach(el => el.classList.remove('active'));
        }
    }

    clearCcCache() {
        this.lastCcValues.clear();
        this.lastCcTimes.clear();
        for (const timer of this.ccTimers.values()) {
            clearTimeout(timer);
        }
        this.ccTimers.clear();
    }

    /**
     * Send standard 3-byte Channel 1 MIDI CC (0xB0, cc, val)
     * Throttled to prevent flooding STM32 USB FIFO while guaranteeing final value delivery.
     * @param {number} cc - MIDI CC number (0..127)
     * @param {number} val - MIDI CC value (0..127)
     * @param {boolean} force - If true, bypasses deduplication to guarantee delivery on discrete switch/button events.
     */
    sendCC(cc, val, force = false) {
        this.updateCcDisplay(cc, val);
        if (!this.activeOutput) return;
        const clampedVal = Math.max(0, Math.min(127, Math.round(val)));
        if (!force && this.lastCcValues.get(cc) === clampedVal) return;

        const now = performance.now();
        const lastTime = this.lastCcTimes.get(cc) || 0;
        const interval = 25; // max ~40 msgs/sec per CC

        const doSend = (v) => {
            this.lastCcValues.set(cc, v);
            this.lastCcTimes.set(cc, performance.now());
            this.sendRawMidi([0xB0, cc & 0x7F, v], 'GUI KNOB/SLIDER');
            this.updateCcDisplay(cc, v);
        };

        if (force || now - lastTime >= interval) {
            if (this.ccTimers.has(cc)) {
                clearTimeout(this.ccTimers.get(cc));
                this.ccTimers.delete(cc);
            }
            doSend(clampedVal);
        } else {
            // Trailing edge debounce: guarantee the final knob position is sent
            if (this.ccTimers.has(cc)) {
                clearTimeout(this.ccTimers.get(cc));
            }
            const timer = setTimeout(() => {
                this.ccTimers.delete(cc);
                doSend(clampedVal);
            }, interval - (now - lastTime));
            this.ccTimers.set(cc, timer);
        }
    }

    /**
     * Helper to encode byte array to 4-bit nibbles (safe for 7-bit MIDI SysEx payload)
     */
    toNibbles(byteArray) {
        const nibbles = [];
        for (const byte of byteArray) {
            nibbles.push((byte >> 4) & 0x0F);
            nibbles.push(byte & 0x0F);
        }
        return nibbles;
    }

    /**
     * Helper to decode 4-bit nibbles back to 8-bit byte array
     */
    fromNibbles(nibbleArray) {
        const bytes = [];
        for (let i = 0; i < nibbleArray.length; i += 2) {
            bytes.push(((nibbleArray[i] & 0x0F) << 4) | (nibbleArray[i + 1] & 0x0F));
        }
        return bytes;
    }

    /**
     * Construct and transmit formatted BP5 SysEx message:
     * [0xF0, 0x7D, 0x42, 0x50, 0x35, 0x01, cmd, subCmd, ...nibblePayload, 0xF7]
     */
    sendBP5SysEx(commandId, subCmd, rawBytes) {
        if (!this.activeOutput) return;
        
        const nibblePayload = this.toNibbles(rawBytes);
        const sysexMessage = [
            this.SYSEX_START,
            this.MFR_ID,
            this.MODEL_B0,
            this.MODEL_B1,
            this.MODEL_B2,
            this.DEVICE_ID,
            commandId & 0x7F,
            subCmd & 0x7F,
            ...nibblePayload,
            this.SYSEX_END
        ];

        this.sendRawMidi(sysexMessage, 'GUI SYSEX');
    }

    // --- TRANCE GATER SYSEX API ---

    /**
     * Update active 16-step pattern bitmask (Cmd 0x01, SubCmd 0x10)
     * @param {number} pattern16 16-bit integer (e.g. 0b1010101010101010)
     */
    sendGaterPattern(pattern16) {
        const hi = (pattern16 >> 8) & 0xFF;
        const lo = pattern16 & 0xFF;
        this.sendBP5SysEx(this.CMD_LIVE_TWEAK, 0x10, [hi, lo]);
    }

    /**
     * Update Gater note division (Cmd 0x01, SubCmd 0x11)
     * @param {number} size 0=1000ms, 1=500ms, 2=250ms, 3=125ms, 4=62ms, 5=31ms
     */
    sendGaterNoteSize(size) {
        this.sendBP5SysEx(this.CMD_LIVE_TWEAK, 0x11, [size & 0x07]);
    }

    /**
     * Change Gater active preset slot 0-7 (Cmd 0x01, SubCmd 0x12)
     */
    sendGaterSlotIndex(slotIdx) {
        this.sendBP5SysEx(this.CMD_LIVE_TWEAK, 0x12, [slotIdx & 0x07]);
    }

    /**
     * Toggle Gater effect bypass (Cmd 0x01, SubCmd 0x13)
     */
    sendGaterSwitch(enabled) {
        this.sendBP5SysEx(this.CMD_LIVE_TWEAK, 0x13, [enabled ? 1 : 0]);
    }

    /**
     * Set Gater slew smoothing 0-127 (Cmd 0x01, SubCmd 0x14, CC 114)
     */
    sendGaterSlew(slewVal) {
        this.sendCC(114, slewVal & 0x7F);
        this.sendBP5SysEx(this.CMD_LIVE_TWEAK, 0x14, [slewVal & 0x7F]);
    }

    /**
     * Set Gater active steps 1-32 (Cmd 0x01, SubCmd 0x17)
     */
    sendGaterActiveSteps(steps) {
        const s = Math.max(1, Math.min(32, parseInt(steps, 10) || 16));
        this.sendBP5SysEx(this.CMD_LIVE_TWEAK, 0x17, [s]);
    }

    /**
     * Single step volume and length for Trance Gater (Cmd 0x01, SubCmd 0x18)
     * @param {number} stepIndex 0-31
     * @param {number} vol 0=OFF, 1=Ghost, 2=Norm, 3=Accent
     * @param {number} len 0=25%, 1=50%, 2=75%, 3=TIE
     */
    sendGaterStep(stepIndex, vol, len) {
        this.sendBP5SysEx(this.CMD_LIVE_TWEAK, 0x18, [stepIndex & 0x1F, vol & 0x03, len & 0x03]);
    }

    /**
     * Bulk sync full 32-step volume and length arrays (Cmd 0x01, SubCmd 0x19)
     */
    sendGaterFullSteps(stepVols, stepLens) {
        const payload = [];
        for (let i = 0; i < 32; i++) {
            const v = (stepVols && i < stepVols.length) ? (stepVols[i] & 0x03) : 0;
            const l = (stepLens && i < stepLens.length) ? (stepLens[i] & 0x03) : 1;
            payload.push(v, l);
        }
        this.sendBP5SysEx(this.CMD_LIVE_TWEAK, 0x19, payload);
    }

    // --- STEP SEQUENCER SYSEX API ---

    /**
     * Single step note pitch (Cmd 0x01, SubCmd 0x20)
     */
    sendSeqStepPitch(stepIndex, midiNote) {
        this.sendBP5SysEx(this.CMD_LIVE_TWEAK, 0x20, [stepIndex & 0x1F, midiNote & 0x7F]);
    }

    /**
     * Single step note velocity (Cmd 0x01, SubCmd 0x40)
     */
    sendSeqStepVelocity(stepIndex, velocity) {
        this.sendBP5SysEx(this.CMD_LIVE_TWEAK, 0x40, [stepIndex & 0x1F, velocity & 0x7F]);
    }

    /**
     * Single step note gate length (Cmd 0x01, SubCmd 0x41)
     */
    sendSeqStepGateLength(stepIndex, gateLen) {
        this.sendBP5SysEx(this.CMD_LIVE_TWEAK, 0x41, [stepIndex & 0x1F, gateLen & 0x03]);
    }

    /**
     * Legato slide tie bitmask 32-bit (Cmd 0x01, SubCmd 0x21)
     */
    sendSeqTieMask(mask32) {
        const m = (mask32 >>> 0);
        const b3 = (m >>> 24) & 0xFF;
        const b2 = (m >>> 16) & 0xFF;
        const b1 = (m >>> 8) & 0xFF;
        const b0 = m & 0xFF;
        this.sendBP5SysEx(this.CMD_LIVE_TWEAK, 0x21, [b3, b2, b1, b0]);
    }

    /**
     * Sequence step range 1-32 (Cmd 0x01, SubCmd 0x22, CC 122)
     */
    sendSeqRange(range) {
        const r = Math.max(1, Math.min(32, parseInt(range, 10) || 16));
        this.sendCC(122, r);
        this.sendBP5SysEx(this.CMD_LIVE_TWEAK, 0x22, [r]);
    }

    /**
     * Sequencer play mode (Cmd 0x01, SubCmd 0x23, CC 124)
     */
    sendSeqPlayMode(mode) {
        this.sendCC(124, mode & 0x07);
        this.sendBP5SysEx(this.CMD_LIVE_TWEAK, 0x23, [mode & 0x07]);
    }

    /**
     * Sequencer loop playback direction (Cmd 0x01, SubCmd 0x24, CC 126)
     */
    sendSeqLoopMode(loop) {
        this.sendCC(126, loop & 0x07);
        this.sendBP5SysEx(this.CMD_LIVE_TWEAK, 0x24, [loop & 0x07]);
    }

    /**
     * Scale quantizer (Cmd 0x01, SubCmd 0x25, CC 127)
     */
    sendSeqScale(scaleIdx) {
        this.sendCC(127, scaleIdx & 0x0F);
        this.sendBP5SysEx(this.CMD_LIVE_TWEAK, 0x25, [scaleIdx & 0x0F]);
    }

    /**
     * Sequencer enable switch (Cmd 0x01, SubCmd 0x26)
     */
    sendSeqEnable(enabled) {
        this.sendBP5SysEx(this.CMD_LIVE_TWEAK, 0x26, [enabled ? 1 : 0]);
    }

    /**
     * Sequencer default step velocity (Cmd 0x01, SubCmd 0x27)
     */
    sendSeqVelocity(vel) {
        this.sendBP5SysEx(this.CMD_LIVE_TWEAK, 0x27, [vel & 0x7F]);
    }

    /**
     * Sequencer root note transposition (Cmd 0x01, SubCmd 0x28)
     */
    sendSeqRootNote(root) {
        this.sendBP5SysEx(this.CMD_LIVE_TWEAK, 0x28, [root & 0x7F]);
    }

    /**
     * Sequencer split mode (Cmd 0x01, SubCmd 0x2A: 0=SpltDn, 1=SpltUp)
     */
    sendSeqSplitMode(mode) {
        this.sendBP5SysEx(this.CMD_LIVE_TWEAK, 0x2A, [mode & 0x01]);
    }

    /**
     * Sequencer split point note (Cmd 0x01, SubCmd 0x2B: 0..127)
     */
    sendSeqSplitPoint(splitPoint) {
        this.sendBP5SysEx(this.CMD_LIVE_TWEAK, 0x2B, [splitPoint & 0x7F]);
    }

    /**
     * Sequencer note size division (Cmd 0x01, SubCmd 0x2C: 0=1/1, 1=1/2, 2=1/4, 3=1/8, 4=1/16, 5=1/32, CC 125)
     */
    sendSeqNoteSize(size) {
        this.sendCC(125, size & 0x07);
        this.sendBP5SysEx(this.CMD_LIVE_TWEAK, 0x2C, [size & 0x07]);
    }

    /**
     * BeatLoop mode 0..10 (Cmd 0x01, SubCmd 0x2F)
     * 0=ALL, 1=B1, 2=B2, 3=B3, 4=B4, 5=1-2, 6=2-3, 7=3-4, 8=1,3, 9=2,4, 10=1,4
     */
    sendSeqBeatLoop(blMode) {
        this.sendBP5SysEx(this.CMD_LIVE_TWEAK, 0x2F, [blMode & 0xFF]);
    }

    /**
     * Request Step Sequencer pattern dump from H5 EEPROM
     * @param {number} [slotIdx] Optional slot 0-7. If omitted, active slot is requested.
     */
    requestSeqDump(slotIdx = 0xFF) {
        if (!this.activeOutput) return;
        const s = (slotIdx >= 0 && slotIdx < 8) ? slotIdx : 0xFF;
        const msg = [
            this.SYSEX_START,
            this.MFR_ID,
            this.MODEL_B0,
            this.MODEL_B1,
            this.MODEL_B2,
            this.DEVICE_ID,
            this.CMD_LIVE_TWEAK,
            0x2D, // Sequencer Dump Request
            (s >> 4) & 0x0F,
            s & 0x0F,
            this.SYSEX_END
        ];
        this.sendRawMidi(msg, 'GUI SEQ REQ');
    }

    /**
     * Change Sequencer active preset slot 0-7 (Cmd 0x01, SubCmd 0x2E, CC 121)
     */
    sendSeqSlotIndex(slotIdx) {
        this.sendCC(121, slotIdx & 0x07);
        this.sendBP5SysEx(this.CMD_LIVE_TWEAK, 0x2E, [slotIdx & 0x07]);
    }

    /**
     * Save active Sequencer pattern to H5 EEPROM (Cmd 0x01, SubCmd 0x29)
     */
    sendSeqSaveEEPROM(slotIdx) {
        this.sendBP5SysEx(this.CMD_LIVE_TWEAK, 0x29, [slotIdx & 0x07]);
    }

    /**
     * Request full Trance Gater pattern dump from H5 EEPROM
     */
    requestGaterDump() {
        if (!this.activeOutput) return;
        const msg = [
            this.SYSEX_START,
            this.MFR_ID,
            this.MODEL_B0,
            this.MODEL_B1,
            this.MODEL_B2,
            this.DEVICE_ID,
            this.CMD_LIVE_TWEAK,
            0x15, // Gater Dump Request
            this.SYSEX_END
        ];
        this.sendRawMidi(msg, 'GUI GATER REQ');
    }

    /**
     * Save active or all Gater pattern(s) to H5 EEPROM
     */
    sendGaterSaveEEPROM(slot = 0xFF) {
        if (!this.activeOutput) return;
        const msg = [
            this.SYSEX_START,
            this.MFR_ID,
            this.MODEL_B0,
            this.MODEL_B1,
            this.MODEL_B2,
            this.DEVICE_ID,
            this.CMD_LIVE_TWEAK,
            0x16, // Save to EEPROM
            (slot >> 4) & 0x0F,
            slot & 0x0F,
            this.SYSEX_END
        ];
        this.sendRawMidi(msg, 'GUI GATER SAVE');
    }

    // --- DUAL FILTERS & PRE-DRIVE SYSEX / CC API (CMD 0x01, SubCmd 0x30..0x3B) ---

    sendDriveAmt(val) {
        const v = Math.max(0, Math.min(127, val));
        this.sendCC(77, v);
        this.sendBP5SysEx(this.CMD_LIVE_TWEAK, 0x30, [v]);
    }

    sendDriveCurve(val) {
        const v = Math.max(0, Math.min(4, val));
        this.sendCC(79, v);
        this.sendBP5SysEx(this.CMD_LIVE_TWEAK, 0x31, [v]);
    }

    sendFltRouting(val) {
        const v = val > 0 ? 1 : 0;
        this.sendBP5SysEx(this.CMD_LIVE_TWEAK, 0x32, [v]);
    }

    sendFltLink(val) {
        const v = val ? 1 : 0;
        this.sendBP5SysEx(this.CMD_LIVE_TWEAK, 0x33, [v]);
    }

    sendFlt2Type(val) {
        const v = Math.max(0, Math.min(4, val));
        this.sendBP5SysEx(this.CMD_LIVE_TWEAK, 0x34, [v]);
    }

    sendFlt2Cutoff(val) {
        const v = Math.max(0, Math.min(127, val));
        this.sendCC(75, v);
        this.sendBP5SysEx(this.CMD_LIVE_TWEAK, 0x35, [v]);
    }

    sendFlt2Reso(val) {
        const v = Math.max(0, Math.min(127, val));
        this.sendCC(76, v);
        this.sendBP5SysEx(this.CMD_LIVE_TWEAK, 0x36, [v]);
    }

    sendFltFmAmt(val) {
        const v = Math.max(0, Math.min(127, val));
        this.sendCC(78, v);
        this.sendBP5SysEx(this.CMD_LIVE_TWEAK, 0x37, [v]);
    }

    sendFltFmSrc(val) {
        const v = Math.max(0, Math.min(3, val));
        this.sendBP5SysEx(this.CMD_LIVE_TWEAK, 0x38, [v]);
    }

    sendModWheelDest(slot, dest) {
        const s = Math.max(0, Math.min(2, slot));
        const d = Math.max(0, Math.min(12, dest));
        this.sendBP5SysEx(this.CMD_LIVE_TWEAK, 0x39 + s, [d]);
    }

    // --- PER-VOICE PANNING FX SYSEX API (CMD 0x01, SubCmd 0x50..0x55) ---
    sendPanMode(val) {
        const v = Math.max(0, Math.min(15, parseInt(val, 10) || 0));
        this.sendBP5SysEx(this.CMD_LIVE_TWEAK, 0x50, [v]);
    }

    sendPanDepth(val) {
        const v = Math.max(0, Math.min(127, parseInt(val, 10) || 0));
        this.sendBP5SysEx(this.CMD_LIVE_TWEAK, 0x51, [v]);
    }

    sendPanRate(val) {
        const v = Math.max(0, Math.min(127, parseInt(val, 10) || 0));
        this.sendBP5SysEx(this.CMD_LIVE_TWEAK, 0x52, [v]);
    }

    sendPanCenter(val) {
        const v = Math.max(0, Math.min(127, parseInt(val, 10) || 64));
        this.sendBP5SysEx(this.CMD_LIVE_TWEAK, 0x53, [v]);
    }

    sendPanEnvMod(val) {
        const v = Math.max(0, Math.min(3, parseInt(val, 10) || 0));
        this.sendBP5SysEx(this.CMD_LIVE_TWEAK, 0x54, [v]);
    }

    sendPanPolarity(val) {
        const v = Math.max(0, Math.min(2, parseInt(val, 10) || 0));
        this.sendBP5SysEx(this.CMD_LIVE_TWEAK, 0x55, [v]);
    }

    // --- PATCH MANAGEMENT SYSEX API (CMD 0x03) ---

    sendBankSelect(bank) {
        if (!this.activeOutput) return;
        const ch = (this.midiChannel > 0 && this.midiChannel <= 16) ? (this.midiChannel - 1) : 0;
        const b = (bank === 0) ? 0 : 1;
        this.sendRawMidi([0xB0 | (ch & 0x0F), 0x00, b], 'GUI BANK SELECT');
    }

    sendProgramChange(slot, bank = null) {
        if (!this.activeOutput) return;
        const ch = (this.midiChannel > 0 && this.midiChannel <= 16) ? (this.midiChannel - 1) : 0;
        if (bank !== null && bank !== undefined) {
            const b = (bank === 0) ? 0 : 1;
            this.sendRawMidi([0xB0 | (ch & 0x0F), 0x00, b], 'GUI BANK SELECT');
        }
        this.sendRawMidi([0xC0 | (ch & 0x0F), slot & 0x7F], 'GUI PROG CHANGE');
    }

    requestPatchDump(bank, slot) {
        this.sendBP5SysEx(this.CMD_PATCH_DUMP, 0x10, [bank & 1, slot & 0x7F]);
    }

    requestActivePreset() {
        this.sendBP5SysEx(this.CMD_PATCH_DUMP, 0x16, []);
    }

    pack7to8(byteArray) {
        const out = [];
        for (let i = 0; i < byteArray.length; i += 7) {
            const chunk = (byteArray.subarray) ? byteArray.subarray(i, i + 7) : byteArray.slice(i, i + 7);
            let msb = 0;
            for (let j = 0; j < chunk.length; j++) {
                if (chunk[j] & 0x80) msb |= (1 << j);
            }
            out.push(msb);
            for (let j = 0; j < chunk.length; j++) {
                out.push(chunk[j] & 0x7F);
            }
        }
        return out;
    }

    sendPatchDump(bank, slot, raw160Bytes) {
        if (!raw160Bytes || !this.activeOutput) return;
        let b = (raw160Bytes instanceof Uint8Array) ? raw160Bytes : new Uint8Array(raw160Bytes);
        if (b.length < 512) {
            const exp = new Uint8Array(512);
            exp.set(b);
            exp[186] = 127; // flt2_cutoff
            exp[268] = 16;  // gater_active_steps
            exp[332] = 16;  // seq_active_steps
            b = exp;
        }
        const packed = this.pack7to8(b);
        const sysexMessage = [
            this.SYSEX_START,
            this.MFR_ID,
            this.MODEL_B0,
            this.MODEL_B1,
            this.MODEL_B2,
            this.DEVICE_ID,
            this.CMD_PATCH_DUMP,
            0x12,
            bank & 1,
            slot & 0x7F,
            ...packed,
            this.SYSEX_END
        ];
        this.sendRawMidi(sysexMessage, 'GUI PATCH DUMP (7-to-8)');
    }

    sendAuditionPatch(raw160Bytes) {
        if (!raw160Bytes || !this.activeOutput) return;
        let b = (raw160Bytes instanceof Uint8Array) ? raw160Bytes : new Uint8Array(raw160Bytes);
        if (b.length < 512) {
            const exp = new Uint8Array(512);
            exp.set(b);
            exp[186] = 127; // flt2_cutoff
            exp[268] = 16;  // gater_active_steps
            exp[332] = 16;  // seq_active_steps
            b = exp;
        }
        const packed = this.pack7to8(b);
        const sysexMessage = [
            this.SYSEX_START,
            this.MFR_ID,
            this.MODEL_B0,
            this.MODEL_B1,
            this.MODEL_B2,
            this.DEVICE_ID,
            this.CMD_PATCH_DUMP,
            0x13,
            ...packed,
            this.SYSEX_END
        ];
        this.sendRawMidi(sysexMessage, 'GUI AUDITION (7-to-8)');
    }

    sendSaveActiveEngine(slot, category, nameStr) {
        const nameBytes = [];
        for (let i = 0; i < 10; i++) {
            nameBytes.push(i < nameStr.length ? nameStr.charCodeAt(i) : 32);
        }
        this.sendBP5SysEx(this.CMD_PATCH_DUMP, 0x15, [slot & 0x7F, (category || 0) & 0x0F, ...nameBytes]);
    }

    requestPatchNamesChunk(bank, chunk) {
        this.sendBP5SysEx(this.CMD_PATCH_DUMP, 0x14, [bank & 1, chunk & 0x0F]);
    }

    requestBulkDump(bank) {
        this.sendBP5SysEx(this.CMD_PATCH_DUMP, 0x20, [bank & 1]);
    }

    sendPatchRename(bank, slot, nameStr) {
        const nameBytes = [];
        for (let i = 0; i < 10; i++) {
            nameBytes.push(i < nameStr.length ? nameStr.charCodeAt(i) : 32);
        }
        this.sendBP5SysEx(this.CMD_PATCH_DUMP, 0x30, [bank & 1, slot & 0x7F, ...nameBytes]);
    }

    registerNoteListener(callback) {
        this.noteListeners.push(callback);
    }

    processSysexMessage(data) {
        if (!data || data.length < 9) return;
        if (data[1] !== this.MFR_ID ||
            data[2] !== this.MODEL_B0 ||
            data[3] !== this.MODEL_B1 ||
            data[4] !== this.MODEL_B2 ||
            data[5] !== this.DEVICE_ID) {
            return;
        }

        const cmd = data[6];
        const subCmd = data[7];

        if (cmd === this.CMD_LIVE_TWEAK && subCmd === 0x15) {
            // Gater Dump Response: 8 patterns (32 nibbles) + 8 sizes (16 nibbles) + slot (2) + sw (2) + slew (2)
            if (data.length >= 8 + 54 + 1) {
                const patterns = [];
                for (let p = 0; p < 8; p++) {
                    const offset = 8 + (p * 4);
                    const hi = ((data[offset] & 0x0F) << 4) | (data[offset + 1] & 0x0F);
                    const lo = ((data[offset + 2] & 0x0F) << 4) | (data[offset + 3] & 0x0F);
                    patterns.push((hi << 8) | lo);
                }

                const noteSizes = [];
                const sizeOffset = 8 + 32; // 40
                for (let s = 0; s < 8; s++) {
                    const offset = sizeOffset + (s * 2);
                    const sz = ((data[offset] & 0x0F) << 4) | (data[offset + 1] & 0x0F);
                    noteSizes.push(sz);
                }

                const slotOffset = sizeOffset + 16; // 56
                const slot = ((data[slotOffset] & 0x0F) << 4) | (data[slotOffset + 1] & 0x0F);
                const sw = ((data[slotOffset + 2] & 0x0F) << 4) | (data[slotOffset + 3] & 0x0F);
                const slew = ((data[slotOffset + 4] & 0x0F) << 4) | (data[slotOffset + 5] & 0x0F);

                if (window.tranceGater && typeof window.tranceGater.loadDump === 'function') {
                    window.tranceGater.loadDump(patterns, noteSizes, slot, sw, slew);
                }
            }
        } else if (cmd === this.CMD_LIVE_TWEAK && subCmd === 0x2D) {
            // Sequencer Dump Response: 54 nibbles
            if (data.length >= 8 + 54 + 1) {
                const slot = ((data[8] & 0x0F) << 4) | (data[9] & 0x0F);
                const notes = [];
                for (let s = 0; s < 16; s++) {
                    const offset = 10 + (s * 2);
                    const n = ((data[offset] & 0x0F) << 4) | (data[offset + 1] & 0x0F);
                    notes.push(n);
                }
                const tiesOffset = 10 + 32; // 42
                const hi = ((data[tiesOffset] & 0x0F) << 4) | (data[tiesOffset + 1] & 0x0F);
                const lo = ((data[tiesOffset + 2] & 0x0F) << 4) | (data[tiesOffset + 3] & 0x0F);
                const ties = (hi << 8) | lo;

                const noteSize = ((data[46] & 0x0F) << 4) | (data[47] & 0x0F);
                const range = ((data[48] & 0x0F) << 4) | (data[49] & 0x0F);
                const playMode = ((data[50] & 0x0F) << 4) | (data[51] & 0x0F);
                const loopMode = ((data[52] & 0x0F) << 4) | (data[53] & 0x0F);
                const scaleIdx = ((data[54] & 0x0F) << 4) | (data[55] & 0x0F);
                const splitMode = ((data[56] & 0x0F) << 4) | (data[57] & 0x0F);
                const splitPoint = ((data[58] & 0x0F) << 4) | (data[59] & 0x0F);
                const tempo = ((data[60] & 0x0F) << 4) | (data[61] & 0x0F);
                let beatLoop = 0;
                if (data.length >= 65) {
                    beatLoop = ((data[62] & 0x0F) << 4) | (data[63] & 0x0F);
                }

                if (window.stepSequencer && typeof window.stepSequencer.loadDump === 'function') {
                    window.stepSequencer.loadDump({ slot, notes, ties, noteSize, range, playMode, loopMode, scaleIdx, splitMode, splitPoint, tempo, beatLoop });
                }
            }
        } else if (cmd === this.CMD_LIVE_TWEAK && subCmd === 0x2F) {
            // BeatLoop live change from hardware (2 nibbles)
            if (data.length >= 10) {
                const blMode = ((data[8] & 0x0F) << 4) | (data[9] & 0x0F);
                console.log(`[MIDI RX] BeatLoop update from Hardware: ${blMode}`);
                if (window.stepSequencer && typeof window.stepSequencer.setBeatLoopMode === 'function') {
                    window.stepSequencer.setBeatLoopMode(blMode, true);
                }
            }
        } else if (cmd === this.CMD_LIVE_TWEAK && subCmd === 0x22) {
            // Seq Range live change from hardware (2 nibbles)
            if (data.length >= 10) {
                const range = ((data[8] & 0x0F) << 4) | (data[9] & 0x0F);
                console.log(`[MIDI RX] Seq Range update from Hardware: ${range}`);
                if (window.stepSequencer) {
                    window.stepSequencer.stepRange = range;
                    const stepsKnobEl = document.querySelector('.knob-container[data-cc="122"]');
                    if (stepsKnobEl && window.ccToKnobs && window.ccToKnobs.has(122)) {
                        window.ccToKnobs.get(122).forEach(k => k.setValue(range, false));
                    }
                    window.stepSequencer.updateActiveSteps();
                }
            }
        } else if (cmd === this.CMD_PATCH_DUMP) {
            if (subCmd === 0x11) {
                // Chunked Single Patch Dump: 12 header + 64 nibbles + 0xF7 = 77 bytes
                if (data.length === 77 || (data.length >= 12 && data[11] > 1)) {
                    const bank = data[8];
                    const slot = data[9];
                    const chunkIdx = data[10];
                    const totalChunks = data[11];
                    const chunkNibbles = Array.from(data.slice(12, 12 + 64));
                    const chunkBytes = this.fromNibbles(chunkNibbles);

                    if (!this.patchChunkAssembler) {
                        this.patchChunkAssembler = {};
                    }
                    const key = `${bank}_${slot}`;
                    if (!this.patchChunkAssembler[key] || this.patchChunkAssembler[key].total !== totalChunks) {
                        this.patchChunkAssembler[key] = {
                            total: totalChunks,
                            received: new Set(),
                            buffer: new Uint8Array(totalChunks * 32)
                        };
                    }
                    const assembler = this.patchChunkAssembler[key];
                    assembler.buffer.set(chunkBytes, chunkIdx * 32);
                    assembler.received.add(chunkIdx);

                    if (assembler.received.size === totalChunks) {
                        const fullPatch = assembler.buffer;
                        delete this.patchChunkAssembler[key];
                        console.log(`[MIDI RX] Single Patch Dump fully assembled - Bank: ${bank}, Slot: ${slot}, Bytes: ${fullPatch.length}`);
                        if (window.presetManager && typeof window.presetManager.handlePatchDump === 'function') {
                            window.presetManager.handlePatchDump(bank, slot, fullPatch);
                        }
                    }
                } else if (data.length >= 8 + 4 + 320) {
                    const bank = ((data[8] & 0x0F) << 4) | (data[9] & 0x0F);
                    const slot = ((data[10] & 0x0F) << 4) | (data[11] & 0x0F);
                    const nibbles = Array.from(data.slice(12, 12 + 320));
                    const rawBytes = this.fromNibbles(nibbles);
                    console.log(`[MIDI RX] Single Patch Dump received (legacy) - Bank: ${bank}, Slot: ${slot}, Bytes: ${rawBytes.length}`);
                    if (window.presetManager && typeof window.presetManager.handlePatchDump === 'function') {
                        window.presetManager.handlePatchDump(bank, slot, rawBytes);
                    }
                } else {
                    console.warn(`[MIDI RX] SysEx 0x11 unexpected length: ${data.length}`);
                }
            } else if (subCmd === 0x14 || subCmd === 0x15) { // Patch Names Chunk Response
                const minNibbles = 192; // 8 presets minimum (192 nibbles)
                if (data.length >= 8 + 4 + minNibbles) {
                    const bank = ((data[8] & 0x0F) << 4) | (data[9] & 0x0F);
                    const chunk = ((data[10] & 0x0F) << 4) | (data[11] & 0x0F);
                    const nibbleCount = (data.length >= 8 + 4 + 384) ? 384 : 192;
                    const nibbles = Array.from(data.slice(12, 12 + nibbleCount));
                    const rawBytes = this.fromNibbles(nibbles);
                    console.log(`[MIDI RX] Names Chunk - Bank: ${bank}, Chunk: ${chunk}, Presets: ${rawBytes.length / 12}`);
                    if (window.presetManager && typeof window.presetManager.handleNamesChunk === 'function') {
                        window.presetManager.handleNamesChunk(bank, chunk, rawBytes);
                    }
                } else {
                    console.warn("[MIDI RX] SysEx 0x14 chunk payload too short:", data.length);
                }
            }
        }
        this.triggerTrafficLed();
    }

    // --- INCOMING MIDI HANDLER (MIDI Thru & Screen Sync) ---
    handleIncomingMidi(msg, sourcePort) {
        if (!msg || !msg.data || msg.data.length === 0) return;

        const firstByte = msg.data[0];
        const lastByte  = msg.data[msg.data.length - 1];

        // 1. SysEx Multi-Packet Stream Accumulation (Handles Windows WinMM chunking)
        if (this.isReceivingSysex) {
            for (let i = 0; i < msg.data.length; i++) {
                this.sysexBuffer.push(msg.data[i]);
            }
            if (lastByte === 0xF7 || msg.data.includes(0xF7)) {
                this.isReceivingSysex = false;
                clearTimeout(this.sysexTimeout);
                const fullSysex = new Uint8Array(this.sysexBuffer);
                this.sysexBuffer = [];
                this.notifyMonitor({
                    data: fullSysex,
                    source: (sourcePort && sourcePort.name) ? sourcePort.name : 'USB MIDI',
                    dir: 'in',
                    time: performance.now()
                });
                this.processSysexMessage(fullSysex);
            }
            return;
        }

        if (firstByte === 0xF0) {
            if (lastByte === 0xF7) {
                // Complete single-packet SysEx
                this.notifyMonitor({
                    data: msg.data,
                    source: (sourcePort && sourcePort.name) ? sourcePort.name : 'USB MIDI',
                    dir: 'in',
                    time: performance.now()
                });
                this.processSysexMessage(msg.data);
            } else {
                // Fragmented SysEx starting
                this.isReceivingSysex = true;
                this.sysexBuffer = Array.from(msg.data);
                clearTimeout(this.sysexTimeout);
                this.sysexTimeout = setTimeout(() => {
                    this.isReceivingSysex = false;
                    this.sysexBuffer = [];
                }, 1000);
            }
            return;
        }

        // Realtime Clock Tick (0xF8)
        if (firstByte === 0xF8) {
            const dot = document.getElementById('midi-clock-pulse-dot');
            if (dot) {
                dot.classList.add('pulse');
                setTimeout(() => dot.classList.remove('pulse'), 45);
            }
            return;
        }

        // Broadcast to Live MIDI Monitors
        this.notifyMonitor({
            data: msg.data,
            source: (sourcePort && sourcePort.name) ? sourcePort.name : 'USB MIDI',
            dir: 'in',
            time: performance.now()
        });

        const [status, data1, data2] = msg.data;
        const msgType = status & 0xF0;
        const isDifferentPort = !this.activeOutput || !sourcePort || (sourcePort.id !== this.activeOutput.id);

        if (msgType === 0x90) {
            // Note On
            const note = data1;
            const vel = data2;

            // Forward to active MIDI output (H5 Synthesizer)
            if (this.activeOutput) {
                try {
                    this.activeOutput.send(msg.data);
                } catch (err) {
                    console.error("[MIDI THRU] Note On error:", err);
                }
            }

            this.noteListeners.forEach(cb => cb({ type: vel > 0 ? 'noteon' : 'noteoff', note, velocity: vel }));
            this.triggerTrafficLed();

        } else if (msgType === 0x80) {
            // Note Off
            const note = data1;

            // Forward to active MIDI output (H5 Synthesizer)
            if (this.activeOutput) {
                try {
                    this.activeOutput.send(msg.data);
                } catch (err) {
                    console.error("[MIDI THRU] Note Off error:", err);
                }
            }

            this.noteListeners.forEach(cb => cb({ type: 'noteoff', note, velocity: 0 }));
            this.triggerTrafficLed();

        } else if (msgType === 0xE0) {
            // Pitch Bend
            if (this.activeOutput) {
                try {
                    this.activeOutput.send(msg.data);
                } catch (err) {
                    console.error("[MIDI THRU] Pitch Bend error:", err);
                }
            }

            if (window.virtualKeybed && typeof window.virtualKeybed.setPitchWheelFromMidi === 'function') {
                window.virtualKeybed.setPitchWheelFromMidi(data1, data2);
            }
            this.triggerTrafficLed();

        } else if (msgType === 0xB0) {
            // Control Change
            const cc = data1;
            const val = data2;
            this.updateCcDisplay(cc, val);

            // Forward CC to active output if input is an external controller (e.g. Minilab 3)
            if (this.activeOutput && isDifferentPort) {
                try {
                    this.activeOutput.send(msg.data);
                } catch (err) {
                    console.error("[MIDI THRU] CC error:", err);
                }
            }

            // Sync visual mod wheel if CC 1 (Modulation Wheel)
            if (cc === 1 && window.virtualKeybed && typeof window.virtualKeybed.setModWheelFromMidi === 'function') {
                window.virtualKeybed.setModWheelFromMidi(val);
            }

            // Sync active bank if CC 0 (Bank Select)
            if (cc === 0 && window.presetManager) {
                window.presetManager.activeBank = (val === 0) ? 0 : 1;
                window.presetManager.renderHeaderBezel();
            }

            // Run registered CC listeners to update knobs on screen
            const callbacks = this.ccListeners.get(cc);
            if (callbacks) {
                callbacks.forEach(cb => cb(val));
            }
            this.triggerTrafficLed();

        } else if (msgType === 0xD0 || msgType === 0xA0) {
            // Channel Pressure / Polyphonic Aftertouch
            if (this.activeOutput) {
                try {
                    this.activeOutput.send(msg.data);
                } catch (err) {
                    console.error("[MIDI THRU] Aftertouch error:", err);
                }
            }
            this.triggerTrafficLed();

        } else if (msgType === 0xC0) {
            // Program Change
            const slot = data1 & 0x7F;
            if (window.presetManager && typeof window.presetManager.handleProgramChange === 'function') {
                window.presetManager.handleProgramChange(slot);
            }
            if (this.activeOutput && isDifferentPort) {
                try {
                    this.activeOutput.send(msg.data);
                } catch (err) {
                    console.error("[MIDI THRU] Program Change error:", err);
                }
            }
            this.triggerTrafficLed();

        } else if (status >= 0xF8 && status <= 0xFC) {
            // Realtime Clock / Transport (0xF8=Clock, 0xFA=Start, 0xFB=Continue, 0xFC=Stop)
            if (this.activeOutput && isDifferentPort) {
                try {
                    this.activeOutput.send(msg.data);
                } catch (err) {
                    // Ignore realtime clock send errors
                }
            }
        }
    }

    registerCCListener(cc, callback) {
        if (!this.ccListeners.has(cc)) {
            this.ccListeners.set(cc, []);
        }
        this.ccListeners.get(cc).push(callback);
    }
}

// Global MidiManager instance
window.synthMidi = new MidiManager();
window.midi = window.synthMidi;
window.midiManager = window.synthMidi;

/**
 * ============================================================================
 * BP Synth Pro - WebAssembly Audio Bridge & Virtual MIDI Interface
 * Supports Real-Time AudioWorklet (Immune to UI/GC pauses) with ScriptProcessor fallback.
 * ============================================================================
 */

class WasmSynthAudio {
    constructor() {
        this.audioCtx = null;
        this.workletNode = null;
        this.processor = null;
        this.isWorklet = false;
        this.isAudioStarted = false;
        this.isInitialized = false;
        this.module = null;
        this.compiledModule = null;
        this.sampleRate = 44100;
        this.readyPromise = null;

        this.leftOffset = 0;
        this.rightOffset = 0;
        this.sysexInPtr = 0;
        this.eepromPtr = 0;

        // Virtual 128KB EEPROM storage (holds up to 128 512-byte User presets)
        this.virtualEeprom = new Uint8Array(131072);
        this._eepromSaveTimer = null;
    }

    async init() {
        if (this.isInitialized) return true;
        if (window.location.protocol === 'file:') {
            console.warn("[WASM Synth] Cannot load WebAssembly over file:// protocol due to browser CORS security. Please run START_SYNTH.bat.");
            this.readyPromise = Promise.resolve(false);
            return false;
        }

        if (!this.readyPromise) {
            this.readyPromise = new Promise(async (resolve) => {
                // 1. Fetch & precompile WASM module for AudioWorklet
                try {
                    const wasmResp = await fetch('epic_synth.wasm?v=' + Date.now());
                    const wasmBytes = await wasmResp.arrayBuffer();
                    this.compiledModule = await WebAssembly.compile(wasmBytes);
                    console.log("[WASM Synth] WebAssembly binary precompiled successfully.");
                } catch (e) {
                    console.warn("[WASM Synth] Could not precompile epic_synth.wasm:", e);
                }

                // 2. Wait for Emscripten Module on main thread (used for metadata/fallback)
                const startTime = Date.now();
                const check = () => {
                    const mod = window.Module;
                    if (mod && mod.HEAPF32 && mod._wasm_synth_init) {
                        this.module = mod;
                        this.eepromPtr = this.module._wasm_get_eeprom_pointer ? this.module._wasm_get_eeprom_pointer() : 0;

                        // Restore persistent Virtual EEPROM from localStorage before synth initialization
                        try {
                            let savedEeprom = localStorage.getItem('epic_synth_eeprom');
                            let validSaved = false;
                            if (savedEeprom) {
                                const raw = Uint8Array.from(atob(savedEeprom), c => c.charCodeAt(0));
                                // Validate that EEPROM length is exact (128 KB)
                                if (raw.length === 131072) {
                                    this.virtualEeprom.set(raw);
                                    if (this.eepromPtr && this.module.HEAPU8) {
                                        this.module.HEAPU8.set(raw, this.eepromPtr);
                                    }
                                    validSaved = true;
                                    console.log("[WASM Synth] Loaded Valid Virtual EEPROM from localStorage!");
                                } else {
                                    console.warn("[WASM Synth] Discarding outdated/corrupted Virtual EEPROM from localStorage.");
                                    localStorage.removeItem('epic_synth_eeprom');
                                }
                            }
                            if (!validSaved && window.DEFAULT_EEPROM_B64) {
                                const raw = Uint8Array.from(atob(window.DEFAULT_EEPROM_B64), c => c.charCodeAt(0));
                                if (raw.length === 131072) {
                                    this.virtualEeprom.set(raw);
                                    if (this.eepromPtr && this.module.HEAPU8) {
                                        this.module.HEAPU8.set(raw, this.eepromPtr);
                                    }
                                    validSaved = true;
                                    console.log("[WASM Synth] Loaded 128KB Default Virtual EEPROM from DEFAULT_EEPROM_B64!");
                                }
                            }
                            if (!validSaved && this.eepromPtr && this.module.HEAPU8) {
                                const initial = this.module.HEAPU8.subarray(this.eepromPtr, this.eepromPtr + 131072);
                                this.virtualEeprom.set(initial);
                                console.log("[WASM Synth] Seeded Virtual EEPROM from initial WASM memory.");
                            }
                        } catch (e) {
                            console.warn("[WASM Synth] Failed restoring virtual EEPROM:", e);
                        }

                        this.module._wasm_synth_init();
                        this.leftOffset = this.module._wasm_get_left_buffer() >> 2;
                        this.rightOffset = this.module._wasm_get_right_buffer() >> 2;
                        this.sysexInPtr = this.module._wasm_get_sysex_input_buffer();

                        // Save virtual EEPROM to localStorage with efficient chunked base64 (zero garbage pressure)
                        window.saveWasmEeprom = () => this.saveWasmEeprom();
                        window.addEventListener('beforeunload', () => {
                            if (window.saveWasmEeprom) window.saveWasmEeprom();
                        });

                        // Hook up virtual SysEx output back to UI
                        window.onWasmSysExOutput = (sysexBytes) => {
                            if (window.midiManager && typeof window.midiManager.handleIncomingMidi === 'function') {
                                window.midiManager.handleIncomingMidi(sysexBytes, 'INTERNAL SYNTH');
                            }
                            this.saveWasmEeprom();
                        };

                        this.isInitialized = true;
                        console.log("[WASM Synth] Core C DSP Engine initialized and ready!");
                        resolve(true);
                    } else if (Date.now() - startTime > 15000) {
                        console.warn("[WASM Synth] Module load timed out after 15s. Running without internal DSP engine.");
                        resolve(false);
                    } else {
                        setTimeout(check, 30);
                    }
                };
                check();
            });
        }
        return this.readyPromise;
    }

    saveWasmEeprom() {
        if (this._eepromSaveTimer) clearTimeout(this._eepromSaveTimer);
        this._eepromSaveTimer = setTimeout(() => {
            try {
                if (this.module && this.eepromPtr && this.module.HEAPU8) {
                    const raw = this.module.HEAPU8.subarray(this.eepromPtr, this.eepromPtr + 131072);
                    this.virtualEeprom.set(raw);
                }
                const b64 = this.getEepromBase64();
                if (b64) {
                    localStorage.setItem('epic_synth_eeprom', b64);
                }
            } catch (e) {
                console.warn("[WASM Synth] Failed to persist EEPROM to localStorage:", e);
            }
        }, 300);
    }

    writeEeprom(addr, data) {
        if (!data || data.length === 0) return;
        const bytes = (data instanceof Uint8Array) ? data : new Uint8Array(data);

        // 1. Maintain local virtualEeprom mirror (128 KB)
        if (addr + bytes.length <= this.virtualEeprom.length) {
            this.virtualEeprom.set(bytes, addr);
        }

        // 2. Main thread module HEAP if present
        if (this.module && this.eepromPtr && this.module.HEAPU8) {
            this.module.HEAPU8.set(bytes, this.eepromPtr + addr);
        }

        // 3. Post to AudioWorklet thread
        if (this.isWorklet && this.workletNode) {
            this.workletNode.port.postMessage({
                type: 'write_eeprom',
                addr: addr,
                data: bytes
            });
        }

        // 4. Trigger persistent save to localStorage
        this.saveWasmEeprom();
    }

    loadFullEeprom(fullEepromData) {
        if (!fullEepromData || fullEepromData.length === 0) return;
        const bytes = (fullEepromData instanceof Uint8Array) ? fullEepromData : new Uint8Array(fullEepromData);
        if (bytes.length === 131072) {
            this.virtualEeprom.set(bytes);
            if (this.module && this.eepromPtr && this.module.HEAPU8) {
                this.module.HEAPU8.set(bytes, this.eepromPtr);
            }
            if (this.isWorklet && this.workletNode) {
                this.workletNode.port.postMessage({
                    type: 'load_full_eeprom',
                    data: bytes
                });
            }
            this.saveWasmEeprom();
        }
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

    loadPreset(presetBytes) {
        if (!presetBytes || presetBytes.length === 0) return;
        const bytes = (presetBytes instanceof Uint8Array) ? presetBytes : new Uint8Array(presetBytes);
        let raw = bytes;
        if (raw.length < 512 && window.presetManager && typeof window.presetManager.expand160To512 === 'function') {
            raw = window.presetManager.expand160To512(raw);
        }
        const packed = this.pack7to8(raw);
        const sysex = [0xF0, 0x7D, 0x42, 0x50, 0x35, 0x01, 0x03, 0x13, ...packed, 0xF7];
        this.sendMidi(sysex);
    }

    getEepromBase64() {
        if (!this.virtualEeprom || this.virtualEeprom.length === 0) return '';
        let binary = '';
        const chunkSize = 8192;
        for (let i = 0; i < this.virtualEeprom.length; i += chunkSize) {
            binary += String.fromCharCode.apply(null, this.virtualEeprom.subarray(i, i + chunkSize));
        }
        return btoa(binary);
    }

    async startAudio() {
        // Create/resume AudioContext immediately to preserve user gesture activation in Chrome
        if (!this.audioCtx) {
            const AudioContextClass = window.AudioContext || window.webkitAudioContext;
            try {
                this.audioCtx = new AudioContextClass({ sampleRate: 44100 });
            } catch (e) {
                console.warn("[WASM Synth] Explicit 44.1kHz rate not supported by audio output; falling back to default:", e);
                this.audioCtx = new AudioContextClass();
            }
        }

        if (this.audioCtx && this.audioCtx.state === 'suspended') {
            try {
                await this.audioCtx.resume();
            } catch (e) {
                console.warn("[WASM Synth] AudioContext resume failed:", e);
            }
        }

        await this.init();

        if (this.isAudioStarted) return;

        let workletSuccess = false;

        // 1. Try Real-Time AudioWorklet first (runs on dedicated audio thread, completely immune to GC pauses & DOM reflows)
        if (this.audioCtx.audioWorklet && this.compiledModule) {
            try {
                await this.audioCtx.audioWorklet.addModule('js/synth_worklet.js?v=' + Date.now());

                this.workletNode = new AudioWorkletNode(this.audioCtx, 'bpsynth-worklet-processor', {
                    processorOptions: { wasmModule: this.compiledModule },
                    outputChannelCount: [2]
                });

                this.workletNode.onprocessorerror = (e) => {
                    console.error("[WASM Synth] AudioWorklet processor error:", e);
                };

                this.workletNode.port.onmessage = (e) => {
                    const msg = e.data;
                    if (msg.type === 'ready') {
                        console.log("[WASM Synth] AudioWorklet DSP engine successfully initialized on audio thread!");
                    } else if (msg.type === 'error') {
                        console.error("[WASM Synth] AudioWorklet internal error:", msg.error);
                    } else if (msg.type === 'sysex_out') {
                        if (window.onWasmSysExOutput) {
                            window.onWasmSysExOutput(new Uint8Array(msg.data));
                        }
                    } else if (msg.type === 'eeprom_data') {
                        if (msg.data) {
                            this.virtualEeprom.set(new Uint8Array(msg.data));
                            if (this.module && this.module.HEAPU8 && this.eepromPtr) {
                                this.module.HEAPU8.set(new Uint8Array(msg.data), this.eepromPtr);
                            }
                        }
                    } else if (msg.type === 'playhead') {
                        if (window.stepSequencer && typeof window.stepSequencer.setLivePlayhead === 'function') {
                            window.stepSequencer.setLivePlayhead(msg.seqStep);
                        }
                        if (window.tranceGater && typeof window.tranceGater.setLivePlayhead === 'function') {
                            window.tranceGater.setLivePlayhead(msg.gaterStep);
                        }
                    }
                };

                // Initialize worklet with virtual EEPROM data
                this.workletNode.port.postMessage({
                    type: 'load_full_eeprom',
                    data: this.virtualEeprom
                });

                this.workletNode.connect(this.audioCtx.destination);
                this.isWorklet = true;
                this.isAudioStarted = true;
                workletSuccess = true;
                console.log("[WASM Synth] Real-Time AudioWorklet active (Immune to Garbage Collection & DOM reflows)!");
            } catch (wErr) {
                console.warn("[WASM Synth] AudioWorklet setup failed, using ScriptProcessor fallback:", wErr);
            }
        }

        // 2. Fallback to ScriptProcessorNode (bufferSize 4096)
        if (!workletSuccess) {
            const bufferSize = 4096;
            this.processor = this.audioCtx.createScriptProcessor(bufferSize, 0, 2);

            this.processor.onaudioprocess = (e) => {
                if (!this.isInitialized || !this.module || !this.module.HEAPF32) return;
                const outL = e.outputBuffer.getChannelData(0);
                const outR = e.outputBuffer.getChannelData(1);
                const frames = outL.length;

                this.module._wasm_render_audio(frames);

                if (this.module) {
                    const curSeq = this.module._wasm_get_seq_step ? this.module._wasm_get_seq_step() : -1;
                    const curGater = this.module._wasm_get_gater_step ? this.module._wasm_get_gater_step() : -1;
                    if (window.stepSequencer && typeof window.stepSequencer.setLivePlayhead === 'function') {
                        window.stepSequencer.setLivePlayhead(curSeq);
                    }
                    if (window.tranceGater && typeof window.tranceGater.setLivePlayhead === 'function') {
                        window.tranceGater.setLivePlayhead(curGater);
                    }
                }

                const heapF32 = this.module.HEAPF32;
                const lStart = this.leftOffset;
                const rStart = this.rightOffset;

                outL.set(heapF32.subarray(lStart, lStart + frames));
                outR.set(heapF32.subarray(rStart, rStart + frames));
            };

            this.processor.connect(this.audioCtx.destination);
            this.isAudioStarted = true;
            console.log("[WASM Synth] ScriptProcessorNode running at 44.1 kHz (bufferSize 4096).");
        }
    }

    sendMidi(data) {
        if (!this.isInitialized) return;
        const bytes = (data instanceof Uint8Array) ? data : new Uint8Array(data);
        if (bytes.length === 0) return;

        // If AudioWorklet is active, dispatch directly to real-time audio thread
        if (this.isWorklet && this.workletNode) {
            if (bytes[0] === 0xF0) {
                this.workletNode.port.postMessage({ type: 'sysex', data: Array.from(bytes) });
            } else {
                this.workletNode.port.postMessage({
                    type: 'midi',
                    status: bytes[0],
                    note: bytes.length > 1 ? bytes[1] : 0,
                    vel: bytes.length > 2 ? bytes[2] : 0
                });
            }
            return;
        }

        // ScriptProcessor Fallback
        if (!this.module) return;
        if (bytes[0] === 0xF0) {
            if (this.sysexInPtr && this.module.HEAPU8) {
                this.module.HEAPU8.set(bytes, this.sysexInPtr);
                this.module._wasm_sysex_receive(this.sysexInPtr, bytes.length);
            }
            return;
        }

        const status = bytes[0];
        const b1 = bytes.length > 1 ? bytes[1] : 0;
        const b2 = bytes.length > 2 ? bytes[2] : 0;
        this.module._wasm_midi_receive(status, b1, b2);
    }

    clearAudioBuffer() {
        if (this.isWorklet && this.workletNode) {
            this.workletNode.port.postMessage({ type: 'clear_buffer' });
            return;
        }
        if (this.module && this.module._wasm_clear_audio_buffer) {
            this.module._wasm_clear_audio_buffer();
        }
    }
}

// Global instance
window.wasmSynthAudio = new WasmSynthAudio();
window.wasmSynth = window.wasmSynthAudio;

// Global user gesture unlocker for browsers with strict Web Audio autoplay policies (macOS / Chrome / Safari)
const autoUnlockAudio = () => {
    if (window.wasmSynthAudio) {
        if (!window.wasmSynthAudio.audioCtx) {
            window.wasmSynthAudio.startAudio();
        } else if (window.wasmSynthAudio.audioCtx.state === 'suspended') {
            window.wasmSynthAudio.audioCtx.resume();
        }
    }
};
['click', 'keydown', 'mousedown', 'pointerdown', 'touchstart'].forEach(evt => {
    window.addEventListener(evt, autoUnlockAudio, { passive: true });
});

/**
 * ============================================================================
 * Beepy Synth Pro - Real-Time AudioWorklet Processor (DSP Thread Engine)
 * Runs directly on the browser's dedicated high-priority audio rendering thread.
 * Completely immune to main-thread DOM reflows, UI updates, and V8 Garbage Collection pauses.
 * ============================================================================
 */

class BpSynthWorkletProcessor extends AudioWorkletProcessor {
    constructor(options) {
        super();
        this.moduleInstance = null;
        this.memory = null;
        this.leftOffset = 0;
        this.rightOffset = 0;
        this.sysexInPtr = 0;
        this.eepromPtr = 0;
        this.isReady = false;

        // Function pointers bound to WASM exports
        this.fnInitRuntime = null;
        this.fnSynthInit = null;
        this.fnClearBuf = null;
        this.fnMidiRecv = null;
        this.fnSysexRecv = null;
        this.fnGetLeft = null;
        this.fnGetRight = null;
        this.fnGetSysexIn = null;
        this.fnGetEeprom = null;
        this.fnRenderAudio = null;
        this.fnGetSeqStep = null;
        this.fnGetGaterStep = null;
        this.lastSeqStep = -1;
        this.lastGaterStep = -1;

        this.port.onmessage = (e) => this.handleMessage(e.data);

        // Check if pre-compiled WebAssembly.Module was passed in processorOptions
        const wasmModule = options?.processorOptions?.wasmModule;
        if (wasmModule) {
            this.initWasm(wasmModule);
        }
    }

    initWasm(wasmModule) {
        try {
            const importObject = {
                a: {
                    a: (dataPtr, len) => {
                        if (this.moduleInstance && this.memory) {
                            const heapU8 = new Uint8Array(this.memory.buffer);
                            const sysexBytes = Array.from(heapU8.subarray(dataPtr, dataPtr + len));
                            this.port.postMessage({ type: 'sysex_out', data: sysexBytes });
                        }
                    }
                }
            };

            this.moduleInstance = new WebAssembly.Instance(wasmModule, importObject);
            const exports = this.moduleInstance.exports;

            // Map exports (supports unminified C names and Emscripten minified letters)
            this.memory        = exports.memory || exports.b;
            this.fnInitRuntime = exports._initRuntime || exports.initRuntime || exports.c;
            this.fnClearBuf    = exports._wasm_clear_audio_buffer || exports.wasm_clear_audio_buffer || exports.d;
            this.fnSynthInit   = exports._wasm_synth_init || exports.wasm_synth_init || exports.e;
            this.fnMidiRecv    = exports._wasm_midi_receive || exports.wasm_midi_receive || exports.f;
            this.fnSysexRecv   = exports._wasm_sysex_receive || exports.wasm_sysex_receive || exports.g;
            this.fnGetLeft     = exports._wasm_get_left_buffer || exports.wasm_get_left_buffer || exports.h;
            this.fnGetRight    = exports._wasm_get_right_buffer || exports.wasm_get_right_buffer || exports.i;
            this.fnGetSysexIn  = exports._wasm_get_sysex_input_buffer || exports.wasm_get_sysex_input_buffer || exports.j;
            this.fnGetEeprom   = exports._wasm_get_eeprom_pointer || exports.wasm_get_eeprom_pointer || exports.k;
            this.fnRenderAudio = exports._wasm_render_audio || exports.wasm_render_audio || exports.l;
            this.fnGetSeqStep  = exports._wasm_get_seq_step || exports.wasm_get_seq_step || exports.m;
            this.fnGetGaterStep = exports._wasm_get_gater_step || exports.wasm_get_gater_step || exports.n;

            // 1. Initialize C runtime data segments
            if (typeof this.fnInitRuntime === 'function') {
                this.fnInitRuntime();
            }

            // 2. Initialize Synth DSP engine
            if (typeof this.fnSynthInit === 'function') {
                this.fnSynthInit();
            }

            // 3. Cache buffer offsets
            if (typeof this.fnGetLeft === 'function') {
                this.leftOffset = this.fnGetLeft() >> 2;
            }
            if (typeof this.fnGetRight === 'function') {
                this.rightOffset = this.fnGetRight() >> 2;
            }
            if (typeof this.fnGetSysexIn === 'function') {
                this.sysexInPtr = this.fnGetSysexIn();
            }
            if (typeof this.fnGetEeprom === 'function') {
                this.eepromPtr = this.fnGetEeprom();
            }

            this.isReady = true;
            this.port.postMessage({ type: 'ready' });
        } catch (err) {
            console.error("[AudioWorklet] WASM initialization failed:", err);
            this.port.postMessage({ type: 'error', error: err.message });
        }
    }

    handleMessage(msg) {
        if (!msg) return;

        if (msg.type === 'init' && msg.wasmModule) {
            this.initWasm(msg.wasmModule);
            return;
        }

        if (!this.isReady || !this.moduleInstance) return;

        switch (msg.type) {
            case 'midi':
                if (typeof this.fnMidiRecv === 'function') {
                    this.fnMidiRecv(msg.status & 0xFF, msg.note & 0x7F, msg.vel & 0x7F);
                }
                break;

            case 'sysex':
                if (msg.data && msg.data.length > 0 && this.sysexInPtr && typeof this.fnSysexRecv === 'function') {
                    const heapU8 = new Uint8Array(this.memory.buffer);
                    heapU8.set(msg.data, this.sysexInPtr);
                    this.fnSysexRecv(this.sysexInPtr, msg.data.length);
                }
                break;

            case 'clear_buffer':
                if (typeof this.fnClearBuf === 'function') {
                    this.fnClearBuf();
                }
                break;

            case 'write_eeprom':
                if (this.eepromPtr && msg.data) {
                    const heapU8 = new Uint8Array(this.memory.buffer);
                    heapU8.set(msg.data, this.eepromPtr + (msg.addr || 0));
                }
                break;

            case 'load_full_eeprom':
                if (this.eepromPtr && msg.data) {
                    let hasData = false;
                    for (let i = 0; i < msg.data.length; i++) {
                        if (msg.data[i] !== 0) { hasData = true; break; }
                    }
                    if (hasData) {
                        const heapU8 = new Uint8Array(this.memory.buffer);
                        heapU8.set(msg.data, this.eepromPtr);
                    }
                }
                break;

            case 'request_eeprom':
                if (this.eepromPtr) {
                    const heapU8 = new Uint8Array(this.memory.buffer);
                    const slice = heapU8.slice(this.eepromPtr, this.eepromPtr + 131072);
                    this.port.postMessage({ type: 'eeprom_data', data: slice }, [slice.buffer]);
                }
                break;
        }
    }

    process(inputs, outputs, parameters) {
        if (!this.isReady || !this.moduleInstance || !this.fnRenderAudio) {
            return true;
        }

        const outL = outputs[0][0];
        const outR = outputs[0][1];
        if (!outL) return true;

        const frames = outL.length; // 128 frames (2.9ms)

        this.fnRenderAudio(frames);

        if (typeof this.fnGetSeqStep === 'function' || typeof this.fnGetGaterStep === 'function') {
            const curSeq = (typeof this.fnGetSeqStep === 'function') ? this.fnGetSeqStep() : -1;
            const curGater = (typeof this.fnGetGaterStep === 'function') ? this.fnGetGaterStep() : -1;
            if (curSeq !== this.lastSeqStep || curGater !== this.lastGaterStep) {
                this.lastSeqStep = curSeq;
                this.lastGaterStep = curGater;
                this.port.postMessage({
                    type: 'playhead',
                    seqStep: curSeq,
                    gaterStep: curGater
                });
            }
        }

        const heapF32 = new Float32Array(this.memory.buffer);
        outL.set(heapF32.subarray(this.leftOffset, this.leftOffset + frames));
        if (outR) {
            outR.set(heapF32.subarray(this.rightOffset, this.rightOffset + frames));
        }

        return true;
    }
}

registerProcessor('bpsynth-worklet-processor', BpSynthWorkletProcessor);

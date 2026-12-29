/**
 * In-browser WebAssembly Synthesizer Engine for EPIC2 Sound Designer
 * Streams audio directly from compiled C engine (simulator.wasm) via Web Audio AudioWorklet
 * Includes real-time fractional resampler for hardware clock parity (zero underrun clicking)
 * Includes real-time fractional resampler for hardware clock parity (zero clicking)
 */

class WasmSynthEngine {
    constructor() {
        this.audioCtx = null;
        this.workletNode = null;
        this.isReady = false;
        this.initPromise = null;
        this.wasmBytes = null;
        this.pendingMidiQueue = [];
    }

    async init() {
        if (this.initPromise) return this.initPromise;
        this.initPromise = this._doInit();
        return this.initPromise;
    }

    async _doInit() {
        try {
            const AudioCtx = window.AudioContext || window.webkitAudioContext;
            if (!AudioCtx) {
                console.warn("Web Audio not supported in this browser.");
                return false;
            }

            this.audioCtx = new AudioCtx({ latencyHint: 'interactive' });
            await this.audioCtx.resume();
            if (!this.audioCtx) {
                this.audioCtx = new AudioCtx({ latencyHint: 'interactive' });
            }

            console.log(`WebAudio initialized. Hardware sample rate: ${this.audioCtx.sampleRate} Hz`);

            const res = await fetch('simulator.wasm');
            if (!res.ok) throw new Error(`Failed to fetch simulator.wasm: ${res.status}`);
            this.wasmBytes = await res.arrayBuffer();

            const workletCode = `
                class EpicAudioProcessor extends AudioWorkletProcessor {
                    constructor(options) {
                        super();
                        const wasmBytes = options.processorOptions.wasm;
                        const wasiStub = {
                            wasi_snapshot_preview1: { fd_close: () => 0, fd_seek: () => 0, fd_write: () => 0, proc_exit: () => {} },
                            env: {}
                        };
                        const module = new WebAssembly.Module(wasmBytes);
                        this.instance = new WebAssembly.Instance(module, wasiStub);
                        this.c = this.instance.exports;
                        this.c._initialize();
                        this.c.sim_boot(1);
                        this.c.sim_control(3, 0, 1023); // Master volume 100%

                        this.blockFrames = this.c.sim_block_frames(); // 128 frames
                        this.position = this.blockFrames;
                        this.audioAt = 0;
                        this.buffer = null;

                        // Fractional resampler: 44.1k engine -> native hardware sampleRate
                        this.ratio = 44100.0 / sampleRate;
                        this.fraction = 0.0;
                        this.a = new Float32Array(2);
                        this.b = new Float32Array(2);
                        this.next(this.a);
                        this.next(this.b);

                        this.port.onmessage = (e) => this.handleMessage(e.data);
                        this.port.postMessage({ type: 'ready', hardwareRate: sampleRate, ratio: this.ratio });
                    }

                    render() {
                        this.audioAt = this.c.sim_render();
                        this.position = 0;
                        if (!this.buffer || this.buffer.buffer !== this.c.memory.buffer) {
                            this.buffer = new Float32Array(this.c.memory.buffer, this.audioAt, this.blockFrames * 2);
                        }
                    }

                    next(target) {
                        if (this.position >= this.blockFrames) {
                            this.render();
                        }
                        const at = this.position++ * 2;
                        target[0] = this.buffer[at];
                        target[1] = this.buffer[at + 1];
                    }

                    handleMessage(msg) {
                        if (msg.type === 'midi') {
                            const bytes = msg.data;
                            const filePtr = this.c.sim_file();
                            new Uint8Array(this.c.memory.buffer, filePtr, bytes.length).set(bytes);
                            this.c.sim_midi(bytes.length);
                        } else if (msg.type === 'panic') {
                            this.c.sim_panic();
                            this.position = this.blockFrames;
                        }
                    }

                    process(inputs, outputs) {
                        const out = outputs[0];
                        if (!out || !out[0]) return true;
                        const left = out[0];
                        const right = out[1] || out[0];
                        const len = left.length;

                        if (this.buffer && this.buffer.buffer !== this.c.memory.buffer) {
                            this.buffer = new Float32Array(this.c.memory.buffer, this.audioAt, this.blockFrames * 2);
                        }

                        if (Math.abs(this.ratio - 1.0) < 0.0001 && len >= 2) {
                            // Direct 44.1 kHz fast-path
                            left[0] = this.a[0]; left[1] = this.b[0];
                            right[0] = this.a[1]; right[1] = this.b[1];
                            for (let i = 2; i < len;) {
                                if (this.position >= this.blockFrames) this.render();
                                const count = Math.min(this.blockFrames - this.position, len - i);
                                const start = this.position * 2;
                                for (let j = 0; j < count; j++) {
                                    left[i + j] = this.buffer[start + j * 2];
                                    right[i + j] = this.buffer[start + j * 2 + 1];
                                }
                                this.position += count;
                                i += count;
                            }
                            this.next(this.a);
                            this.next(this.b);
                        } else {
                            // High precision linear interpolation fractional resampler
                            for (let i = 0; i < len; i++) {
                                left[i] = this.a[0] + (this.b[0] - this.a[0]) * this.fraction;
                                right[i] = this.a[1] + (this.b[1] - this.a[1]) * this.fraction;
                                this.fraction += this.ratio;
                                while (this.fraction >= 1.0) {
                                    this.fraction -= 1.0;
                                    const spare = this.a;
                                    this.a = this.b;
                                    this.b = spare;
                                    this.next(this.b);
                                }
                            }
                        }
                        return true;
                    }
                }
                registerProcessor('epic-audio-processor', EpicAudioProcessor);
            `;

            const blob = new Blob([workletCode], { type: 'application/javascript' });
            const moduleUrl = URL.createObjectURL(blob);
            await this.audioCtx.audioWorklet.addModule(moduleUrl);
            URL.revokeObjectURL(moduleUrl);

            this.workletNode = new AudioWorkletNode(this.audioCtx, 'epic-audio-processor', {
                numberOfInputs: 0,
                numberOfOutputs: 1,
                outputChannelCount: [2],
                processorOptions: { wasm: this.wasmBytes }
            });

            this.workletNode.port.onmessage = (e) => {
                if (e.data.type === 'ready') {
                    console.log(`AudioWorklet online: rate=${e.data.hardwareRate}Hz, ratio=${e.data.ratio.toFixed(4)}`);
                }
            };

            this.workletNode.connect(this.audioCtx.destination);
            this.isReady = true;

            const dot = document.getElementById('midi-status-dot');
            if (dot) {
                dot.style.background = '#00f0ff';
                dot.title = `EPIC2 Audio Engine Active (${this.audioCtx.sampleRate} Hz)`;
                // Flush pending MIDI messages
                while (this.pendingMidiQueue.length > 0) {
                    const queued = this.pendingMidiQueue.shift();
                    this.workletNode.port.postMessage({ type: 'midi', data: queued });
                }

                this.updateAudioButton(true);

                console.log("EPIC2 AudioWorklet Sound Engine successfully initialized!");
                return true;
            } catch (err) {
                console.error("Failed to initialize AudioWorklet audio engine:", err);
                return false;
            }
        }

    ensureAudioStarted() {
    async ensureAudioStarted() {
                if (!this.audioCtx) {
                    this.init();
                    return;
                    await this.init();
                }
                if (this.audioCtx.state === 'suspended') {
                    this.audioCtx.resume();
                    if (this.audioCtx && this.audioCtx.state === 'suspended') {
                        await this.audioCtx.resume();
                    }
                    this.updateAudioButton(this.audioCtx && this.audioCtx.state === 'running');
                }

                updateAudioButton(isRunning) {
                    const btn = document.getElementById('btn-toggle-audio');
                    if (btn) {
                        if (isRunning) {
                            btn.textContent = '🔊 AUDIO ONLINE';
                            btn.style.background = 'rgba(16, 185, 129, 0.25)';
                            btn.style.borderColor = '#10b981';
                            btn.style.color = '#34d399';
                        } else {
                            btn.textContent = '🔇 CLICK TO START AUDIO';
                            btn.style.background = 'rgba(239, 68, 68, 0.25)';
                            btn.style.borderColor = '#ef4444';
                            btn.style.color = '#f87171';
                        }
                    }
                }

                sendMidi(bytes) {
                    this.ensureAudioStarted();
                    if (!this.isReady || !this.workletNode) return;
                    if (!this.isReady || !this.workletNode) {
                        this.pendingMidiQueue.push(bytes);
                        return;
                    }
                    try {
                        this.workletNode.port.postMessage({ type: 'midi', data: bytes });
                    } catch (err) {
                        console.error("sendMidi error:", err);
                    }
                }

                sendCc(cc, val) {
                    this.sendMidi([0xB0, cc & 0x7F, val & 0x7F]);
                }

                loadPreset(presetBytes) {
                    if (!presetBytes || presetBytes.length === 0) return;
                    // Construct SysEx 0x13 Audition packet:
                    // F0 7D 42 50 35 01 03 13 <data as nibbles> F7
                    const sysex = [0xF0, 0x7D, 0x42, 0x50, 0x35, 0x01, 0x03, 0x13];
                    for (let i = 0; i < presetBytes.length; i++) {
                        const b = presetBytes[i];
                        sysex.push((b >> 4) & 0x0F);
                        sysex.push(b & 0x0F);
                    }
                    sysex.push(0xF7);
                    this.sendMidi(sysex);
                }

                playTestNote(note = 60, durationMs = 600) {
                    this.sendMidi([0x90, note, 110]);
                    setTimeout(() => {
                        this.sendMidi([0x80, note, 0]);
                    }, durationMs);
                }

                panic() {
                    if (!this.isReady || !this.workletNode) return;
                    try {
                        this.workletNode.port.postMessage({ type: 'panic' });
                    } catch (e) { }
                }
            }

            window.wasmSynth = new WasmSynthEngine();

            // Auto-start audio context on first user click or key anywhere on page
            document.addEventListener('pointerdown', () => {
                window.wasmSynth.ensureAudioStarted();
            }, { once: false });
            // Preload the WASM audio engine immediately on page load
            if (document.readyState === 'loading') {
                document.addEventListener('DOMContentLoaded', () => {
                    window.wasmSynth.init();
                });
            } else {
                window.wasmSynth.init();
            }

            document.addEventListener('keydown', () => {
                window.wasmSynth.ensureAudioStarted();
            }, { once: false });
            // User interaction listeners to resume audio
            const resumeAudio = () => {
                if (window.wasmSynth) {
                    window.wasmSynth.ensureAudioStarted();
                }
            };

            document.addEventListener('pointerdown', resumeAudio, { passive: true });
            document.addEventListener('keydown', resumeAudio, { passive: true });

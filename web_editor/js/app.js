/**
 * ============================================================================
 * AETHERIUS SYNTH PRO - Master Application Coordinator
 * Target Hardware: STM32H523 Synthesizer
 * ============================================================================
 */

function initApp() {
    console.log("[APP] initApp starting...");
    // 1. Initialize MIDI Driver in background (non-blocking)
    if (window.synthMidi) {
        window.synthMidi.init().catch(err => console.warn("MIDI init notice:", err));
    }

    // 2. Scan and wire up all Rotary Knobs
    const ccToKnobs = new Map();
    window.ccToKnobs = ccToKnobs;
    let currentPwmWavVal = 0;
    let currentPwmDepthVal = 0;

    function updatePwmModeUI(newWavVal, newDepthVal) {
        if (typeof newWavVal === 'number') currentPwmWavVal = newWavVal;
        if (typeof newDepthVal === 'number') currentPwmDepthVal = newDepthVal;
        const isWavZero = (currentPwmWavVal === 0);
        const isDepthZero = (currentPwmDepthVal === 0);

        const wavKnobs = ccToKnobs.get(99) || [];
        const depthKnobs = ccToKnobs.get(69) || [];
        const rateKnobs = ccToKnobs.get(70) || [];

        // PWM RATE is only active during LFO Mod mode (PW-Shape == 0 and PWM DEPTH > 0).
        // If PW-Shape > 0 OR if both are 0 (EG Mod), grey out PWM RATE.
        rateKnobs.forEach(k => {
            k.container.classList.toggle('pwm-greyed', !(isWavZero && !isDepthZero));
        });

        const isEgMod = isWavZero && isDepthZero;
        document.querySelectorAll('.pwm-pair-group').forEach(grp => {
            grp.classList.toggle('is-eg-mod', isEgMod);
        });

        if (isEgMod) {
            // Both PW-Shape and PWM DEPTH at 0:
            // Grey out both controls; shared .pwm-eg-shared-pill shows "EG MOD" across both.
            wavKnobs.forEach(k => {
                k.container.classList.add('pwm-greyed');
                k.badge.textContent = 'EG Mod';
            });
            depthKnobs.forEach(k => {
                k.container.classList.add('pwm-greyed');
                k.badge.textContent = 'EG Mod';
            });
        } else if (isWavZero && !isDepthZero) {
            // PW-Waveshape at 0, PWM DEPTH > 0:
            // PW-Waveshape control greyed out with "LFO Mod" (text not greyed out)
            // PWM DEPTH control active, un-greyed, displaying depth value
            wavKnobs.forEach(k => {
                k.container.classList.add('pwm-greyed');
                k.badge.textContent = 'LFO Mod';
            });
            depthKnobs.forEach(k => {
                k.container.classList.remove('pwm-greyed');
                k.badge.textContent = k.value;
            });
        } else {
            // PW-Waveshape > 0:
            // PW-Waveshape control active, un-greyed, displaying waveshape value
            // PWM DEPTH control greyed out with "WaveShape" (text not greyed out)
            wavKnobs.forEach(k => {
                k.container.classList.remove('pwm-greyed');
                k.badge.textContent = k.value;
            });
            depthKnobs.forEach(k => {
                k.container.classList.add('pwm-greyed');
                k.badge.textContent = 'WaveShape';
            });
        }
    }
    window.updatePwmModeUI = updatePwmModeUI;

    const knobElements = document.querySelectorAll('.knob-container');
    console.log(`[APP] Found ${knobElements.length} knob containers`);

    knobElements.forEach((el, i) => {
        try {
            const cc = parseInt(el.dataset.cc, 10);
            const panParam = el.dataset.panParam;
            const knobOptions = {
                onChange: (val) => {
                    if (!isNaN(cc) && window.synthMidi) {
                        window.synthMidi.sendCC(cc, val);
                    }
                    if (panParam && window.synthMidi) {
                        if (panParam === 'depth') window.synthMidi.sendPanDepth(val);
                        else if (panParam === 'rate') window.synthMidi.sendPanRate(val);
                        else if (panParam === 'center') window.synthMidi.sendPanCenter(val);
                    }
                    // Keep duplicate knobs with same CC synchronized across engine subpanels
                    if (!isNaN(cc) && ccToKnobs.has(cc)) {
                        ccToKnobs.get(cc).forEach(otherKnob => {
                            if (otherKnob !== knob) {
                                otherKnob.setValue(val, false);
                            }
                        });
                    }
                    handleVisualizerSync(cc, val);

                    if (cc === 99) {
                        currentPwmWavVal = val;
                        updatePwmModeUI();
                    } else if (cc === 69) {
                        currentPwmDepthVal = val;
                        updatePwmModeUI();
                    }
                }
            };

            // Custom display rules for PWM interactive relationship
            if (cc === 99) {
                knobOptions.displayFn = (val) => {
                    if (val === 0) {
                        return (currentPwmDepthVal === 0) ? 'EG Mod' : 'LFO Mod';
                    }
                    return `${val}`;
                };
            } else if (cc === 69) {
                knobOptions.displayFn = (val) => {
                    if (currentPwmWavVal > 0) {
                        return 'WaveShape';
                    }
                    if (val === 0 && currentPwmWavVal === 0) {
                        return 'EG Mod';
                    }
                    return `${val}`;
                };
            } else if (panParam === 'center') {
                knobOptions.displayFn = (val) => {
                    const offset = val - 64;
                    if (offset === 0) return 'CTR';
                    return (offset > 0) ? `R${offset}` : `L${Math.abs(offset)}`;
                };
            }

            const knob = new RotaryKnob(el, knobOptions);

            if (panParam) {
                if (!window.panKnobs) window.panKnobs = {};
                window.panKnobs[panParam] = knob;
            }

            if (!isNaN(cc)) {
                if (!ccToKnobs.has(cc)) {
                    ccToKnobs.set(cc, []);
                    if (window.synthMidi) {
                        window.synthMidi.registerCCListener(cc, (hardwareVal) => {
                            ccToKnobs.get(cc).forEach(k => k.setValue(hardwareVal, false));
                            handleVisualizerSync(cc, hardwareVal);
                            if (cc === 99) {
                                currentPwmWavVal = hardwareVal;
                                updatePwmModeUI();
                            } else if (cc === 69) {
                                currentPwmDepthVal = hardwareVal;
                                updatePwmModeUI();
                            } else if (cc === 122) {
                                if (window.stepSequencer) {
                                    window.stepSequencer.stepRange = hardwareVal;
                                    window.stepSequencer.userRangePreference = hardwareVal;
                                    window.stepSequencer.updateActiveSteps();
                                }
                            }
                        });
                    }
                }
                ccToKnobs.get(cc).push(knob);
            }
        } catch (err) {
            console.error(`[APP] Error initializing knob index ${i}:`, el, err);
        }
    });

    // Initialize PWM visual mode (CC 99 starts at 0, CC 69 starts at 0 -> EG Mod on both)
    updatePwmModeUI();

    // 3. Initialize Visualizers
    try {
        if (window.visualizers) window.visualizers.init();
    } catch (err) {
        console.error("[APP] Error initializing visualizers:", err);
    }

    // 4. Initialize Trance Gater, Step Sequencer & Virtual Keybed
    try {
        if (window.tranceGater) window.tranceGater.init();
    } catch (err) {
        console.error("[APP] Error initializing tranceGater:", err);
    }

    try {
        if (window.stepSequencer) window.stepSequencer.init();
    } catch (err) {
        console.error("[APP] Error initializing stepSequencer:", err);
    }

    try {
        if (window.virtualKeybed) window.virtualKeybed.init();
    } catch (err) {
        console.error("[APP] Error initializing virtualKeybed:", err);
    }

    // 5. Setup Tab Navigation
    try {
        setupTabNavigation();
    } catch (err) {
        console.error("[APP] Error setting up tab navigation:", err);
    }

    // 6. Setup Theme Switcher
    try {
        setupThemeSwitcher();
    } catch (err) {
        console.error("[APP] Error setting up theme switcher:", err);
    }

    // 7. Setup Waveform & Filter Mode Selectors
    try {
        setupDropdownCCs();
    } catch (err) {
        console.error("[APP] Error setting up dropdown CCs:", err);
    }

    // 8. Setup Arpeggiator Controls
    try {
        setupArpeggiatorControls();
    } catch (err) {
        console.error("[APP] Error setting up Arpeggiator controls:", err);
    }

    // 9. Setup Utility Tab (Global Sync, Routing, Live Monitors, SysEx Tools)
    try {
        setupUtilityTab();
    } catch (err) {
        console.error("[APP] Error setting up Utility tab:", err);
    }

    try {
        evaluateFxAndFilterLimits();
    } catch (err) {
        console.error("[APP] Error evaluating initial FX/filter limits:", err);
    }

    console.log("[APP] Aetherius Web MIDI Controller initialized successfully.");
}

if (document.readyState === 'loading') {
    document.addEventListener('DOMContentLoaded', initApp);
} else {
    initApp();
}

/**
 * Real-time sync between CC knobs and SVG graphical visualizers
 */
function handleVisualizerSync(cc, val) {
    switch (cc) {
        // Amp ADSR
        case 41: window.visualizers.updateAmpADSR('a', val); break;
        case 42: window.visualizers.updateAmpADSR('d', val); break;
        case 43: window.visualizers.updateAmpADSR('s', val); break;
        case 44: window.visualizers.updateAmpADSR('r', val); break;

        // Filter ADSR
        case 45: window.visualizers.updateFltADSR('a', val); break;
        case 46: window.visualizers.updateFltADSR('d', val); break;
        case 47: window.visualizers.updateFltADSR('s', val); break;
        case 48: window.visualizers.updateFltADSR('r', val); break;

        // Filter Cutoff & Resonance & Env Depth Flip
        case 74: window.visualizers.updateFilter('cutoff', val); break;
        case 71: window.visualizers.updateFilter('reso', val); break;
        case 75: window.visualizers.updateFilter2('cutoff', val); break;
        case 76: window.visualizers.updateFilter2('reso', val); break;
        case 49: {
            const fltSvg = document.getElementById('flt-env-svg');
            if (fltSvg) {
                // When Resonant Filter Env Depth < 0 (CC 0-62), flip Filter ADSR graphic upside down
                fltSvg.classList.toggle('graph-flipped', val < 63);
            }
            break;
        }

        // Pitch EG
        case 30:
            window.visualizers.updatePitchEG('depth', val - 63);
            updatePitchEGGreyout(val);
            break;
        case 31:
            window.visualizers.updatePitchEG('a', val);
            break;
        case 32:
            window.visualizers.updatePitchEG('d', val);
            break;
        case 33:
            window.visualizers.updatePitchEG('s', val);
            break;

        // Tremolo ASR
        case 82:
            window.visualizers.updateTremASR('a', val);
            updateTremGreyout(val);
            break;
        case 83:
            window.visualizers.updateTremASR('s', val);
            break;
        case 84:
            window.visualizers.updateTremASR('r', val);
            break;

        // Vibrato ASR
        case 2:
            window.visualizers.updateVibrASR('a', val);
            updateVibrGreyout(val);
            break;
        case 3:
            window.visualizers.updateVibrASR('s', val);
            break;
        case 4:
            window.visualizers.updateVibrASR('r', val);
            break;
        case 10:
            window.visualizers.setInvert('vibr', val > 63);
            break;

        // VCF LFO ASR
        case 115:
            window.visualizers.updateVcfASR('a', val);
            updateVcfGreyout(val);
            break;
        case 116:
            window.visualizers.updateVcfASR('s', val);
            break;
        case 117:
            window.visualizers.updateVcfASR('r', val);
            break;

        // Special SysEx-linked knobs
        case 114: // Gater Slew custom virtual CC
            window.synthMidi.sendGaterSlew(val);
            break;
        case 122: // Seq Range custom virtual CC
            window.synthMidi.sendSeqRange(val);
            if (window.stepSequencer) {
                window.stepSequencer.stepRange = val;
                window.stepSequencer.userRangePreference = val;
                window.stepSequencer.updateActiveSteps();
                window.stepSequencer.syncToPatch();
            }
            break;
        case 127: // Seq Velocity custom virtual CC
            window.synthMidi.sendSeqVelocity(val);
            break;
        case 128: // Seq Root Note custom virtual CC
            window.synthMidi.sendSeqRootNote(val);
            break;
    }
}
window.handleVisualizerSync = handleVisualizerSync;

/**
 * Tab Navigation Switcher
 */
function setupTabNavigation() {
    const tabButtons = document.querySelectorAll('.tab-btn');
    const tabContents = document.querySelectorAll('.tab-content');

    tabButtons.forEach(btn => {
        btn.addEventListener('click', () => {
            const targetTab = btn.dataset.tab;

            tabButtons.forEach(b => b.classList.remove('active'));
            tabContents.forEach(c => c.classList.remove('active'));

            btn.classList.add('active');
            const targetContent = document.getElementById(targetTab);
            if (targetContent) {
                targetContent.classList.add('active');
            }
        });
    });
}

/**
 * Real-time Theme Switcher
 */
function setupThemeSwitcher() {
    const themeSelect = document.getElementById('theme-select');
    if (!themeSelect) return;

    let savedTheme = localStorage.getItem('bp_synth_theme');
    if (!savedTheme || !localStorage.getItem('bp_synth_theme_default_v2')) {
        savedTheme = 'amber';
        localStorage.setItem('bp_synth_theme', 'amber');
        localStorage.setItem('bp_synth_theme_default_v2', 'true');
    }

    themeSelect.value = savedTheme;
    document.body.className = '';
    if (savedTheme !== 'default') {
        document.body.classList.add(`theme-${savedTheme}`);
    }

    themeSelect.addEventListener('change', (e) => {
        document.body.className = '';
        if (e.target.value !== 'default') {
            document.body.classList.add(`theme-${e.target.value}`);
        }
        localStorage.setItem('bp_synth_theme', e.target.value);
    });
}

/**
 * ============================================================================
 * Polyphony & FX Logic Limitation System
 * Enforces dynamic limits across Engines, Filters, Oscillators, Sequencer, and FX
 * ============================================================================
 */

function isFxCombinationAllowed(em, swWave, ft, delay, chorus, phaser, reverb) {
    // All FX combinations are unlocked in EPIC2. The DSP engine dynamically budgets voices.
    return true;
}

function legacy_isFxCombinationAllowed(em, swWave, ft, delay, chorus, phaser, reverb) {
    const count = (delay ? 1 : 0) + (chorus ? 1 : 0) + (phaser ? 1 : 0) + (reverb ? 1 : 0);
    if (count === 0) return true;

    // Mono 3-Osc can use any combination of FX or Filters
    if (em === 3) {
        return true;
    }

    const isLtOrOff = (ft === 0 || ft === 3 || ft === 4);

    // Poly-1 (1)
    if (em === 1) {
        // Any Filter: Delay+Chorus+Phaser, Chorus+Reverb, any 2 or 1.
        // CANT DO REVERB+CHORUS+(Delay or Phaser), cannot do all 4!
        if (count <= 2) return true;
        if (count === 3) {
            return (delay && chorus && phaser);
        }
        return false;
    }

    // Poly-2 (2)
    if (em === 2) {
        if (isLtOrOff) {
            // LowPassLT / HighPassLT / OFF:
            // FX Combo's allowed: Reverb+ Any One FX. Delay+Chorus+Phaser. Any one or two FX.
            if (count <= 2) return true;
            if (count === 3) {
                return (delay && chorus && phaser);
            }
            return false;
        } else {
            // LowPass or HighPass 4-pole: leave FX as is in the Poly-2 LOWPASS FILTER combo
            // Max 3 FX: Delay+(Chorus or Reverb)+Phaser, Chorus+Reverb+Phaser
            // Any single or two FX can be used
            if (count <= 2) return true;
            if (count === 3) {
                return ((delay && chorus && phaser) ||
                        (delay && reverb && phaser) ||
                        (chorus && reverb && phaser));
            }
            return false;
        }
    }

    // 4-OP FM: max 3 FX in any combination
    if (em === 4) {
        return (count <= 3);
    }

    // Super Osc
    if (em === 0) {
        if (!isLtOrOff) {
            // With LowPass or HighPass (4-pole):
            if (swWave === 0) { // SAW
                // Saw can work with Delay+Chorus+Phaser & Reverb+Chorus+Phaser. Reverb+Delay can't be used together.
                if (delay && reverb) return false;
                if (count <= 2) return true;
                if (count === 3) {
                    return ((delay && chorus && phaser) || (reverb && chorus && phaser));
                }
                return false;
            } else if (swWave === 1) { // PULSE (4osc)
                // Pulse (4osc): Chorus+Phaser, Delay+Phaser, or Reverb solo.
                if (count === 1) return true;
                if (count === 2) {
                    return ((chorus && phaser) || (delay && phaser));
                }
                return false;
            } else if (swWave === 2) { // WAVESHAPER
                // Waveshaper: Chorus+Phaser, Reverb+Phaser, Delay+Phaser. Any single FX.
                if (count === 1) return true;
                if (count === 2) {
                    return ((chorus && phaser) || (reverb && phaser) || (delay && phaser));
                }
                return false;
            }
            return false;
        } else {
            // With LowPassLT or HighPassLT (or OFF):
            if (swWave === 0) { // SAW
                // Delay+(Reverb or Chorus)+Phaser, Reverb+Chorus+Phaser, any two or one. Cant do all 4!
                if (count <= 2) return true;
                if (count === 3) {
                    return ((delay && chorus && phaser) ||
                            (delay && reverb && phaser) ||
                            (chorus && reverb && phaser));
                }
                return false;
            } else if (swWave === 1) { // PULSE
                // Delay+(Chorus or Reverb)+Phaser, Chorus+Reverb+Phaser. Max 3 FX. Any 1 or 2 FX.
                if (count <= 2) return true;
                if (count === 3) {
                    return ((delay && chorus && phaser) ||
                            (delay && reverb && phaser) ||
                            (chorus && reverb && phaser));
                }
                return false;
            } else if (swWave === 2) { // WAVESHAPER
                // Delay+(Reverb or Chorus)+Phaser, Chorus+Reverb, any 2 or 1.
                // CANT DO REVERB+CHORUS+(Delay or Phaser)! Cant do all 4!
                if (count <= 2) return true;
                if (count === 3) {
                    return ((delay && chorus && phaser) ||
                            (delay && reverb && phaser));
                }
                return false;
            }
            return false;
        }
    }

    return true;
}

function canEnableFx(targetFx, em, swWave, ft, d, c, p, r) {
    let testD = d, testC = c, testP = p, testR = r;
    if (targetFx === 'delay') testD = true;
    else if (targetFx === 'chorus') testC = true;
    else if (targetFx === 'phaser') testP = true;
    else if (targetFx === 'reverb') testR = true;

    return isFxCombinationAllowed(em, swWave, ft, testD, testC, testP, testR);
}

let isEvaluatingLimits = false;

function evaluateFxAndFilterLimits() {
    if (isEvaluatingLimits) return;
    isEvaluatingLimits = true;

    try {
        const activeTab = document.querySelector('.engine-tab-btn.active');
        const em = activeTab ? parseInt(activeTab.dataset.engine, 10) : 0;

        const superWaveEl = document.getElementById('super-wave-select');
        const swWave = superWaveEl ? parseInt(superWaveEl.value, 10) : 0;

        const filterSelect = document.getElementById('filter-mode-select');
        let ft = filterSelect ? parseInt(filterSelect.value, 10) : 1;

        // 1. 4-OP FM Filter Rules: Only allow LowPassLT, HighPassLT, or OFF
        if (filterSelect) {
            const lpOpt = filterSelect.querySelector('option[value="1"]');
            const hpOpt = filterSelect.querySelector('option[value="2"]');
            if (em === 4) {
                if (lpOpt) lpOpt.disabled = true;
                if (hpOpt) hpOpt.disabled = true;
                if (ft === 1 || ft === 2) {
                    filterSelect.value = "3"; // Switch to LowPassLT
                    ft = 3;
                    if (window.synthMidi) window.synthMidi.sendCC(73, 3);
                    if (window.visualizers) window.visualizers.updateFilter('type', 3);
                }
            } else {
                if (lpOpt) lpOpt.disabled = false;
                if (hpOpt) hpOpt.disabled = false;
            }
            if (window.glassDropdowns && typeof window.glassDropdowns.refreshSelect === 'function') {
                window.glassDropdowns.refreshSelect(filterSelect);
            }
        }

        // 2. Sequencer Play Mode availability (available across all engines)
        const seqPlaySelect = document.getElementById('seq-playmode-select');
        const seqSuperOscBadge = document.getElementById('seq-super-osc-badge');
        const seqTab = document.getElementById('tab-sequencer');

        if (seqPlaySelect) seqPlaySelect.disabled = false;
        if (seqSuperOscBadge) seqSuperOscBadge.style.display = 'none';
        if (seqTab) seqTab.classList.remove('seq-super-osc-disabled');

        // 3. FX switch elements & sanitization
        const delaySw = document.getElementById('delay-switch');
        const chorusSw = document.getElementById('chorus-switch');
        const phaserSw = document.getElementById('phaser-switch');
        const reverbSw = document.getElementById('reverb-switch');

        let d = delaySw ? delaySw.checked : false;
        let c = chorusSw ? chorusSw.checked : false;
        let p = phaserSw ? phaserSw.checked : false;
        let r = reverbSw ? reverbSw.checked : false;

        // Auto-sanitize currently active combinations if illegal
        while (!isFxCombinationAllowed(em, swWave, ft, d, c, p, r)) {
            if (r) {
                r = false;
                if (reverbSw) {
                    reverbSw.checked = false;
                    updateReverbGreyout(false);
                    if (window.synthMidi) window.synthMidi.sendCC(86, 0);
                }
            } else if (d) {
                d = false;
                if (delaySw) {
                    delaySw.checked = false;
                    updateDelayGreyout(false);
                    if (window.synthMidi) window.synthMidi.sendCC(13, 0);
                }
            } else if (c) {
                c = false;
                if (chorusSw) {
                    chorusSw.checked = false;
                    updateChorusGreyout(false);
                    if (window.synthMidi) window.synthMidi.sendCC(90, 0);
                }
            } else if (p) {
                p = false;
                if (phaserSw) {
                    phaserSw.checked = false;
                    updatePhaserGreyout(false);
                    if (window.synthMidi) window.synthMidi.sendCC(26, 0);
                }
            } else {
                break;
            }
        }

        // 4. Update UI availability (greying out & disabling switch) for each FX
        // DELAY
        if (delaySw) {
            const canD = d || canEnableFx('delay', em, swWave, ft, d, c, p, r);
            delaySw.disabled = !canD;
            const container = document.getElementById('delay-switch-container');
            const title = document.getElementById('title-delay');
            if (container) container.classList.toggle('switch-blocked', !canD);
            if (title) title.classList.toggle('fx-title-blocked', !canD);
        }

        // CHORUS
        if (chorusSw) {
            const canC = c || canEnableFx('chorus', em, swWave, ft, d, c, p, r);
            chorusSw.disabled = !canC;
            const container = document.getElementById('chorus-switch-container');
            const title = document.getElementById('title-chorus');
            if (container) container.classList.toggle('switch-blocked', !canC);
            if (title) title.classList.toggle('fx-title-blocked', !canC);
        }

        // REVERB
        if (reverbSw) {
            const canR = r || canEnableFx('reverb', em, swWave, ft, d, c, p, r);
            reverbSw.disabled = !canR;
            const container = document.getElementById('reverb-switch-container');
            const title = document.getElementById('title-reverb');
            if (container) container.classList.toggle('switch-blocked', !canR);
            if (title) title.classList.toggle('fx-title-blocked', !canR);
        }

        // PHASER
        if (phaserSw) {
            const canP = p || canEnableFx('phaser', em, swWave, ft, d, c, p, r);
            phaserSw.disabled = !canP;
            const container = document.getElementById('phaser-switch-container');
            const title = document.getElementById('title-phaser');
            if (container) container.classList.toggle('switch-blocked', !canP);
            if (title) title.classList.toggle('fx-title-blocked', !canP);
        }
    } finally {
        isEvaluatingLimits = false;
    }
}
window.evaluateFxAndFilterLimits = evaluateFxAndFilterLimits;

/**
 * Setup Voice Engine Tabs (CC 20)
 */
function setupEngineSwitcher() {
    const engineTabs = document.querySelectorAll('.engine-tab-btn');
    const subpanels = document.querySelectorAll('.engine-subpanel');

    const switchEngine = (engineIdx, notifyMidi = true) => {
        const idx = parseInt(engineIdx, 10);
        console.log(`[Engine] Switched to engine ${idx}`);
        if (notifyMidi && window.synthMidi) {
            window.synthMidi.sendCC(20, idx);
        }

        // Update tab buttons active state
        engineTabs.forEach(tab => {
            if (parseInt(tab.dataset.engine, 10) === idx) {
                tab.classList.add('active');
            } else {
                tab.classList.remove('active');
            }
        });

        // Update subpanels visibility
        subpanels.forEach(panel => {
            if (panel.id === `subpanel-engine-${idx}`) {
                panel.classList.add('active');
            } else {
                panel.classList.remove('active');
            }
        });

        // Dynamic header switches: Hard Sync applies only in Classic Poly (1) / Classic Mono (3)
        const syncHeaderGroup = document.getElementById('osc-sync-header-group');
        if (syncHeaderGroup) {
            syncHeaderGroup.style.display = (idx === 1 || idx === 3) ? 'flex' : 'none';
        }

        // Paraphonic applies across Super Osc (0), Classic Poly (1), 4-OP FM (4)
        const paraHeaderGroup = document.getElementById('osc-para-header-group');
        if (paraHeaderGroup) {
            if (idx === 3) { // Classic Mono: dim since mono is 1-voice
                paraHeaderGroup.style.opacity = '0.35';
                paraHeaderGroup.style.pointerEvents = 'none';
            } else {
                paraHeaderGroup.style.opacity = '1';
                paraHeaderGroup.style.pointerEvents = 'auto';
            }
        }

        evaluateFxAndFilterLimits();
    };
    window.switchEngine = switchEngine;

    engineTabs.forEach(btn => {
        btn.addEventListener('click', () => {
            switchEngine(btn.dataset.engine, true);
        });
    });

    if (window.synthMidi) {
        window.synthMidi.registerCCListener(20, (val) => {
            const idx = (val <= 4) ? val : Math.min(4, Math.floor((val * 5) / 128));
            switchEngine(idx, false);
        });
    }
}

/**
 * Dropdown Selectors mapped to MIDI CCs
 */
function setupDropdownCCs() {
    setupEngineSwitcher();

    // Osc 1 Waveforms (CC 6) - Poly-1, Poly-2, and Mono share CC 6
    const osc1Selects = [
        document.getElementById('poly1-wave1-select'),
        document.getElementById('poly2-wave1-select'),
        document.getElementById('mono-wave1-select')
    ].filter(Boolean);

    let isSyncingOsc1 = false;
    const syncOsc1Selects = (sourceEl, val, notifyMidi = true) => {
        if (isSyncingOsc1) return;
        isSyncingOsc1 = true;
        try {
            const w = parseInt(val, 10);
            osc1Selects.forEach(sel => {
                if (sel !== sourceEl) {
                    sel.value = String(w);
                    if (window.glassDropdowns) {
                        window.glassDropdowns.syncSelect(sel);
                    }
                }
            });
            if (notifyMidi && window.synthMidi) {
                window.synthMidi.sendCC(6, w);
            }
        } finally {
            isSyncingOsc1 = false;
        }
    };

    osc1Selects.forEach(sel => {
        sel.addEventListener('change', (e) => {
            syncOsc1Selects(e.target, e.target.value, true);
        });
    });

    if (window.synthMidi) {
        window.synthMidi.registerCCListener(6, (val) => {
            const wave = (val <= 4) ? val : Math.min(4, Math.floor((val * 5) / 128));
            syncOsc1Selects(null, wave, false);
        });
    }

    // Osc 2 Waveforms (CC 21) - Poly-2 and Mono share CC 21
    const osc2Selects = [
        document.getElementById('poly2-wave2-select'),
        document.getElementById('mono-wave2-select')
    ].filter(Boolean);

    let isSyncingOsc2 = false;
    const syncOsc2Selects = (sourceEl, val, notifyMidi = true) => {
        if (isSyncingOsc2) return;
        isSyncingOsc2 = true;
        try {
            const w = parseInt(val, 10);
            osc2Selects.forEach(sel => {
                if (sel !== sourceEl) {
                    sel.value = String(w);
                    if (window.glassDropdowns) {
                        window.glassDropdowns.syncSelect(sel);
                    }
                }
            });
            if (notifyMidi && window.synthMidi) {
                window.synthMidi.sendCC(21, w);
            }
        } finally {
            isSyncingOsc2 = false;
        }
    };

    osc2Selects.forEach(sel => {
        sel.addEventListener('change', (e) => {
            syncOsc2Selects(e.target, e.target.value, true);
        });
    });

    if (window.synthMidi) {
        window.synthMidi.registerCCListener(21, (val) => {
            const wave = (val <= 4) ? val : Math.min(4, Math.floor((val * 5) / 128));
            syncOsc2Selects(null, wave, false);
        });
    }

    // Osc 3 Waveform (CC 22) - Mono
    const monoWave3 = document.getElementById('mono-wave3-select');
    if (monoWave3) {
        monoWave3.addEventListener('change', (e) => {
            const w = parseInt(e.target.value, 10);
            if (window.synthMidi) window.synthMidi.sendCC(22, w);
        });
        if (window.synthMidi) {
            window.synthMidi.registerCCListener(22, (val) => {
                const wave = (val <= 4) ? val : Math.min(4, Math.floor((val * 5) / 128));
                monoWave3.value = String(wave);
                if (window.glassDropdowns) window.glassDropdowns.syncSelect(monoWave3);
            });
        }
    }

    // Super Osc Waveform (CC 24)
    const superWave = document.getElementById('super-wave-select');
    if (superWave) {
        superWave.addEventListener('change', (e) => {
            if (window.synthMidi) window.synthMidi.sendCC(24, parseInt(e.target.value, 10));
            evaluateFxAndFilterLimits();
        });
        if (window.synthMidi) {
            window.synthMidi.registerCCListener(24, (val) => {
                const sw = val <= 2 ? val : Math.min(2, Math.floor((val * 3) / 128));
                superWave.value = String(sw);
                superWave.dispatchEvent(new Event('change', { bubbles: true }));
            });
        }
    }

    // FM Template (CC 52)
    const fmTemplate = document.getElementById('fm-template-select');
    if (fmTemplate) {
        fmTemplate.addEventListener('change', (e) => {
            if (window.synthMidi) window.synthMidi.sendCC(52, parseInt(e.target.value, 10));
        });
    }

    // Sub Wave (CC 110: 0=Square, 1=Triangle)
    const subWave = document.getElementById('sub-wave-select');
    if (subWave) {
        subWave.addEventListener('change', (e) => {
            const v = parseInt(e.target.value, 10);
            if (window.synthMidi) window.synthMidi.sendCC(110, v === 1 ? 127 : 0, true);
        });
        if (window.synthMidi) {
            window.synthMidi.registerCCListener(110, (val) => {
                subWave.value = (val > 0) ? "1" : "0";
                if (window.glassDropdowns) window.glassDropdowns.syncSelect(subWave);
            });
        }
    }

    // Sub Octave (CC 111: 0=-1 Oct, 1=-2 Oct)
    const subOct = document.getElementById('sub-oct-select');
    if (subOct) {
        subOct.addEventListener('change', (e) => {
            const v = parseInt(e.target.value, 10);
            if (window.synthMidi) window.synthMidi.sendCC(111, v === 1 ? 127 : 0, true);
        });
        if (window.synthMidi) {
            window.synthMidi.registerCCListener(111, (val) => {
                subOct.value = (val > 0) ? "1" : "0";
                if (window.glassDropdowns) window.glassDropdowns.syncSelect(subOct);
            });
        }
    }

    // Paraphonic Header Switch (CC 121)
    const paraSwitch = document.getElementById('paraphonic-switch');
    const paraHeaderGroup = document.getElementById('osc-para-header-group');

    const updateParaphonicUI = (isPara, notifyMidi = false) => {
        if (paraHeaderGroup) {
            paraHeaderGroup.classList.toggle('active', isPara);
        }
        if (paraSwitch && paraSwitch.checked !== isPara) {
            paraSwitch.checked = isPara;
        }
        if (notifyMidi && window.synthMidi) {
            window.synthMidi.sendCC(121, isPara ? 127 : 0);
        }
    };
    window.updateParaphonicUI = updateParaphonicUI;

    if (paraSwitch) {
        paraSwitch.addEventListener('change', (e) => {
            const isPara = e.target.checked;
            updateParaphonicUI(isPara, true);
        });

        if (window.synthMidi) {
            window.synthMidi.registerCCListener(121, (val) => {
                const isPara = val > 63;
                updateParaphonicUI(isPara, false);
            });
        }
    }

    // HardSync Header Switch (CC 23)
    const syncSwitches = [
        document.getElementById('poly-sync-switch')
    ].filter(Boolean);
    const syncHeaderGroup = document.getElementById('osc-sync-header-group');

    const updateHardSyncUI = (isSync) => {
        if (syncHeaderGroup) {
            syncHeaderGroup.classList.toggle('active', isSync);
        }
        ['poly', 'mono'].forEach(prefix => {
            const tune1Knob = document.getElementById(`${prefix}-tune1-knob`);
            const tune2Knob = document.getElementById(`${prefix}-tune2-knob`);
            const detuneKnob = document.getElementById(`${prefix}-detune-knob`);
            const xpitchKnob = document.getElementById(`${prefix}-xpitch-knob`);
            const syncEgKnob = document.getElementById(`${prefix}-sync-eg-knob`);
            const wave1Label = document.getElementById(`${prefix}-wave1-label`);
            const wave2Label = document.getElementById(`${prefix}-wave2-label`);
            const wave3Group = document.getElementById(`${prefix}-wave3-group`);
            const syncState = document.getElementById(`${prefix}-sync-state`);

            if (syncState) {
                syncState.textContent = isSync ? 'ON' : 'OFF';
                syncState.classList.toggle('active', isSync);
            }
            if (tune1Knob) {
                const lbl = tune1Knob.querySelector('.knob-label');
                if (lbl) lbl.textContent = isSync ? 'MASTER' : 'OSC 1 TUNE';
            }
            if (tune2Knob) {
                const lbl = tune2Knob.querySelector('.knob-label');
                if (lbl) lbl.textContent = isSync ? 'SLAVE' : 'OSC 2 TUNE';
            }
            if (wave1Label) wave1Label.textContent = isSync ? 'MASTER:' : 'OSC 1:';
            if (wave2Label) wave2Label.textContent = isSync ? 'SLAVE:' : 'OSC 2:';

            if (wave3Group) {
                wave3Group.style.opacity = isSync ? '0.3' : '1';
                wave3Group.style.pointerEvents = isSync ? 'none' : 'auto';
            }
            if (detuneKnob) {
                detuneKnob.style.opacity = isSync ? '0.3' : '1';
                detuneKnob.style.pointerEvents = isSync ? 'none' : 'auto';
            }
            if (xpitchKnob) {
                xpitchKnob.style.opacity = isSync ? '1' : '0.4';
                xpitchKnob.style.pointerEvents = isSync ? 'auto' : 'none';
            }
            if (syncEgKnob) {
                syncEgKnob.style.opacity = isSync ? '1' : '0.4';
                syncEgKnob.style.pointerEvents = isSync ? 'auto' : 'none';
            }
        });
    };
    window.updateHardSyncUI = updateHardSyncUI;

    if (syncSwitches.length > 0) {
        updateHardSyncUI(syncSwitches[0].checked);
        syncSwitches.forEach(sw => {
            sw.addEventListener('change', (e) => {
                const isSync = e.target.checked;
                syncSwitches.forEach(s => { s.checked = isSync; });
                updateHardSyncUI(isSync);
                if (window.synthMidi) window.synthMidi.sendCC(23, isSync ? 127 : 0);
            });
        });

        if (window.synthMidi) {
            window.synthMidi.registerCCListener(23, (val) => {
                const isSync = (val > 63);
                syncSwitches.forEach(s => { s.checked = isSync; });
                updateHardSyncUI(isSync);
            });
        }
    }

    // Filter Mode Select (CC 73: 0=OFF, 1=LowPass, 2=HighPass, 3=LowPassLT, 4=HighPassLT)
    const filterSelect = document.getElementById('filter-mode-select');
    if (filterSelect) {
        filterSelect.addEventListener('change', (e) => {
            const mode = parseInt(e.target.value, 10);
            if (window.synthMidi) {
                window.synthMidi.sendCC(73, mode);
            }
            if (window.visualizers) {
                window.visualizers.updateFilter('type', mode);
            }
            evaluateFxAndFilterLimits();
        });

        // Sync incoming CC 73 from H5 (FILTER 1 Category Page -> FilterType)
        if (window.synthMidi) {
            window.synthMidi.registerCCListener(73, (val) => {
                const mode = (val <= 4) ? val : Math.min(4, Math.floor((val * 5) / 128));
                if (parseInt(filterSelect.value, 10) !== mode) {
                    filterSelect.value = mode;
                    filterSelect.dispatchEvent(new Event('change'));
                }
            });
        }
    }

    // VCF LFO WaveShape Select (CC 68: 0=TRIANGLE, 1=SINE, 2=SAW UP, 3=SAW DOWN, 4=SQUARE, 5=RANDOM)
    const vcfLfoWave = document.getElementById('vcf-lfo-wave-select') || document.getElementById('filter-lfo-wave-select');
    if (vcfLfoWave) {
        vcfLfoWave.addEventListener('change', (e) => {
            const w = parseInt(e.target.value, 10);
            if (window.synthMidi) {
                window.synthMidi.sendCC(68, w);
            }
        });

        // Sync incoming CC 68 from H5 (FILTER 1 Category Page -> LFOwavShape)
        if (window.synthMidi) {
            window.synthMidi.registerCCListener(68, (val) => {
                const w = (val <= 5) ? val : Math.min(5, Math.floor((val * 6) / 128));
                if (parseInt(vcfLfoWave.value, 10) !== w) {
                    vcfLfoWave.value = w;
                    vcfLfoWave.dispatchEvent(new Event('change'));
                }
            });
        }
    }

    // VCF LFO Destination Select (CC 119: 0-2 -> Speed, Depth, Speed+Dpth)
    const vcfDestSelect = document.getElementById('vcf-lfo-dest-select');
    if (vcfDestSelect) {
        vcfDestSelect.addEventListener('change', (e) => {
            if (window.synthMidi) {
                window.synthMidi.sendCC(119, parseInt(e.target.value, 10));
            }
        });
        if (window.synthMidi) {
            window.synthMidi.registerCCListener(119, (val) => {
                const idx = val <= 2 ? val : Math.min(2, Math.floor((val * 3) / 128));
                vcfDestSelect.value = String(idx);
            });
        }
    }

    // VCF LFO Invert Switch (CC 118: 0=OFF, 127=ON)
    const vcfInvertSwitch = document.getElementById('vcf-invert-switch');
    const vcfInvertVal = document.getElementById('vcf-invert-val');
    const vcfInvContainer = document.getElementById('vcf-inv-container');
    if (vcfInvertSwitch) {
        vcfInvertSwitch.addEventListener('change', (e) => {
            const isChecked = e.target.checked;
            if (vcfInvertVal) vcfInvertVal.textContent = isChecked ? 'ON' : 'OFF';
            if (vcfInvContainer) vcfInvContainer.classList.toggle('active', isChecked);
            if (window.visualizers) window.visualizers.setInvert('vcf', isChecked);
            if (window.synthMidi) window.synthMidi.sendCC(118, isChecked ? 127 : 0);
        });
        if (window.synthMidi) {
            window.synthMidi.registerCCListener(118, (val) => {
                const isOn = val > 63;
                vcfInvertSwitch.checked = isOn;
                if (vcfInvertVal) vcfInvertVal.textContent = isOn ? 'ON' : 'OFF';
                if (vcfInvContainer) vcfInvContainer.classList.toggle('active', isOn);
                if (window.visualizers) window.visualizers.setInvert('vcf', isOn);
            });
        }
    }

    // Filter KeyTrack Switch (CC 61: 0=OFF, 127=ON)
    const keyTrackSwitch = document.getElementById('filter-keytrack-switch');
    const keyTrackVal = document.getElementById('filter-keytrack-val');
    const keyTrackContainer = document.getElementById('filter-keytrack-container');

    function updateKeytrackUI(isOn) {
        const ktKnobs = document.querySelectorAll('.knob-container[data-cc="62"], .knob-container[data-cc="63"]');
        ktKnobs.forEach(k => {
            if (isOn) {
                k.classList.remove('keytrk-greyed');
            } else {
                k.classList.add('keytrk-greyed');
            }
        });
    }
    window.updateKeytrackUI = updateKeytrackUI;

    if (keyTrackSwitch) {
        updateKeytrackUI(keyTrackSwitch.checked);

        keyTrackSwitch.addEventListener('change', (e) => {
            const isChecked = e.target.checked;
            if (keyTrackVal) {
                keyTrackVal.textContent = isChecked ? 'ON' : 'OFF';
            }
            if (keyTrackContainer) {
                keyTrackContainer.classList.toggle('active', isChecked);
            }
            updateKeytrackUI(isChecked);
            if (window.synthMidi) {
                window.synthMidi.sendCC(61, isChecked ? 127 : 0);
            }
        });

        // Sync incoming CC 61 from H5 (FILTER 3 Category Page -> KeyTracking)
        if (window.synthMidi) {
            window.synthMidi.registerCCListener(61, (val) => {
                const isOn = val > 63;
                keyTrackSwitch.checked = isOn;
                if (keyTrackVal) {
                    keyTrackVal.textContent = isOn ? 'ON' : 'OFF';
                }
                if (keyTrackContainer) {
                    keyTrackContainer.classList.toggle('active', isOn);
                }
                updateKeytrackUI(isOn);
            });
        }
    }

    // Amp Legato Switch (CC 8: 0=OFF, 127=ON)
    const ampLegatoSwitch = document.getElementById('amp-legato-switch');
    const ampLegatoContainer = document.getElementById('amp-legato-container');

    if (ampLegatoSwitch) {
        if (ampLegatoContainer) {
            ampLegatoContainer.classList.toggle('active', ampLegatoSwitch.checked);
        }

        ampLegatoSwitch.addEventListener('change', (e) => {
            const isChecked = e.target.checked;
            if (ampLegatoContainer) {
                ampLegatoContainer.classList.toggle('active', isChecked);
            }
            if (window.synthMidi) {
                window.synthMidi.sendCC(8, isChecked ? 127 : 0);
            }
        });

        // Sync incoming CC 8 from H5
        if (window.synthMidi) {
            window.synthMidi.registerCCListener(8, (val) => {
                const isOn = val > 63;
                ampLegatoSwitch.checked = isOn;
                if (ampLegatoContainer) {
                    ampLegatoContainer.classList.toggle('active', isOn);
                }
            });
        }
    }

    // Delay Mode Select (CC 17)
    const delaySelect = document.getElementById('delay-mode-select');
    if (delaySelect) {
        delaySelect.addEventListener('change', (e) => {
            window.synthMidi.sendCC(17, parseInt(e.target.value, 10));
        });
        if (window.synthMidi) {
            window.synthMidi.registerCCListener(17, (val) => {
                const idx = val <= 5 ? val : Math.min(5, Math.floor((val * 6) / 128));
                delaySelect.value = String(idx);
            });
        }
    }

    function updateDelayGreyout(isOn) {
        const delayKnobs = document.getElementById('delay-knobs');
        if (delayKnobs) {
            delayKnobs.classList.toggle('delay-disabled', !isOn);
        }
    }
    window.updateDelayGreyout = updateDelayGreyout;

    // Delay Switch (CC 13)
    const delaySw = document.getElementById('delay-switch');
    if (delaySw) {
        delaySw.addEventListener('change', (e) => {
            const isChecked = e.target.checked;
            updateDelayGreyout(isChecked);
            window.synthMidi.sendCC(13, isChecked ? 127 : 0);
            evaluateFxAndFilterLimits();
        });
        if (window.synthMidi) {
            window.synthMidi.registerCCListener(13, (val) => {
                const isOn = val > 63;
                delaySw.checked = isOn;
                updateDelayGreyout(isOn);
                evaluateFxAndFilterLimits();
            });
        }
        updateDelayGreyout(delaySw.checked);
    }

    function updateReverbGreyout(isOn) {
        const rvbKnobs = document.getElementById('reverb-knobs');
        if (rvbKnobs) {
            rvbKnobs.classList.toggle('reverb-disabled', !isOn);
        }
        const rvbMode = document.getElementById('reverb-mode-select');
        if (rvbMode) {
            rvbMode.classList.toggle('reverb-disabled', !isOn);
            rvbMode.disabled = !isOn;
        }
    }
    window.updateReverbGreyout = updateReverbGreyout;

    // Reverb Mode Select (CC 85)
    const reverbSelect = document.getElementById('reverb-mode-select');
    if (reverbSelect) {
        reverbSelect.addEventListener('change', (e) => {
            if (window.synthMidi) {
                window.synthMidi.sendCC(85, parseInt(e.target.value, 10));
            }
        });
        if (window.synthMidi) {
            window.synthMidi.registerCCListener(85, (val) => {
                const idx = val <= 5 ? val : Math.min(5, Math.floor((val * 6) / 128));
                reverbSelect.value = String(idx);
            });
        }
    }

    function updateChorusGreyout(isOn) {
        const choKnobs = document.getElementById('chorus-knobs');
        if (choKnobs) {
            choKnobs.classList.toggle('chorus-disabled', !isOn);
        }
    }
    window.updateChorusGreyout = updateChorusGreyout;

    // Reverb Switch (CC 86)
    const reverbSw = document.getElementById('reverb-switch');
    if (reverbSw) {
        reverbSw.addEventListener('change', (e) => {
            const isChecked = e.target.checked;
            updateReverbGreyout(isChecked);
            window.synthMidi.sendCC(86, isChecked ? 127 : 0);
            evaluateFxAndFilterLimits();
        });
        if (window.synthMidi) {
            window.synthMidi.registerCCListener(86, (val) => {
                const isOn = val > 63;
                reverbSw.checked = isOn;
                updateReverbGreyout(isOn);
                evaluateFxAndFilterLimits();
            });
        }
        updateReverbGreyout(reverbSw.checked);
    }

    // Chorus Switch (CC 90)
    const chorusSw = document.getElementById('chorus-switch');
    if (chorusSw) {
        chorusSw.addEventListener('change', (e) => {
            const isChecked = e.target.checked;
            updateChorusGreyout(isChecked);
            window.synthMidi.sendCC(90, isChecked ? 127 : 0);
            evaluateFxAndFilterLimits();
        });
        if (window.synthMidi) {
            window.synthMidi.registerCCListener(90, (val) => {
                const isOn = val > 63;
                chorusSw.checked = isOn;
                updateChorusGreyout(isOn);
                evaluateFxAndFilterLimits();
            });
        }
        updateChorusGreyout(chorusSw.checked);
    }

    function updatePhaserGreyout(isOn) {
        const phaserKnobs = document.getElementById('phaser-knobs');
        if (phaserKnobs) {
            phaserKnobs.classList.toggle('phaser-disabled', !isOn);
        }
    }
    window.updatePhaserGreyout = updatePhaserGreyout;

    // Phaser Switch (CC 26)
    const phaserSw = document.getElementById('phaser-switch');
    if (phaserSw) {
        phaserSw.addEventListener('change', (e) => {
            const isChecked = e.target.checked;
            updatePhaserGreyout(isChecked);
            if (window.synthMidi) window.synthMidi.sendCC(26, isChecked ? 127 : 0);
            evaluateFxAndFilterLimits();
        });
        if (window.synthMidi) {
            window.synthMidi.registerCCListener(26, (val) => {
                const isOn = val > 63;
                phaserSw.checked = isOn;
                updatePhaserGreyout(isOn);
                evaluateFxAndFilterLimits();
            });
        }
        updatePhaserGreyout(phaserSw.checked);
    }

    // Phaser Stages Select (CC 25: 0=4 STAGE, 1=8 STAGE, 2=12 STAGE)
    const phaserStagesSelect = document.getElementById('phaser-stages-select');
    if (phaserStagesSelect) {
        phaserStagesSelect.addEventListener('change', (e) => {
            if (window.synthMidi) {
                window.synthMidi.sendCC(25, parseInt(e.target.value, 10));
            }
        });
        if (window.synthMidi) {
            window.synthMidi.registerCCListener(25, (val) => {
                const idx = val <= 2 ? val : Math.min(2, Math.floor((val * 3) / 128));
                phaserStagesSelect.value = String(idx);
            });
        }
    }

    function updateRingModGreyout(isOn) {
        const ringKnobs = document.getElementById('ringmod-knobs');
        if (ringKnobs) {
            ringKnobs.classList.toggle('ringmod-disabled', !isOn);
        }
    }
    window.updateRingModGreyout = updateRingModGreyout;

    // Ring Mod Switch (CC 102)
    const ringSw = document.getElementById('ringmod-switch');
    if (ringSw) {
        ringSw.addEventListener('change', (e) => {
            const isChecked = e.target.checked;
            updateRingModGreyout(isChecked);
            if (window.synthMidi) window.synthMidi.sendCC(102, isChecked ? 127 : 0);
        });
        if (window.synthMidi) {
            window.synthMidi.registerCCListener(102, (val) => {
                const isOn = val > 63;
                ringSw.checked = isOn;
                updateRingModGreyout(isOn);
            });
        }
        // Initial state sync
        updateRingModGreyout(ringSw.checked);
    }

    // Ring Mod Key Tracking (CC 107)
    const ringTrk = document.getElementById('ringmod-trk');
    if (ringTrk) {
        ringTrk.addEventListener('change', (e) => {
            window.synthMidi.sendCC(107, e.target.checked ? 127 : 0);
        });
        if (window.synthMidi) {
            window.synthMidi.registerCCListener(107, (val) => {
                ringTrk.checked = val > 63;
            });
        }
    }

    // Auto-Pan / Panning Controls
    const panSw = document.getElementById('pan-switch');
    const panModeSel = document.getElementById('pan-mode-select');
    const panEnvSel = document.getElementById('pan-env-select');
    const panPolSel = document.getElementById('pan-pol-select');
    let lastActivePanMode = 1; // default to STATIC if turned on from 0

    function updatePanGreyout(enabled) {
        const body = document.getElementById('pan-body');
        if (body) {
            body.style.opacity = enabled ? '1' : '0.4';
            body.style.pointerEvents = enabled ? 'all' : 'none';
        }
    }

    if (panSw) {
        panSw.addEventListener('change', (e) => {
            const isChecked = e.target.checked;
            updatePanGreyout(isChecked);
            if (isChecked) {
                const mode = (panModeSel && parseInt(panModeSel.value, 10) > 0) ? parseInt(panModeSel.value, 10) : (lastActivePanMode || 1);
                if (panModeSel) {
                    panModeSel.value = String(mode);
                    if (window.glassDropdowns && typeof window.glassDropdowns.syncSelect === 'function') {
                        window.glassDropdowns.syncSelect(panModeSel);
                    }
                }
                if (window.synthMidi) window.synthMidi.sendPanMode(mode);
            } else {
                if (panModeSel && parseInt(panModeSel.value, 10) > 0) {
                    lastActivePanMode = parseInt(panModeSel.value, 10);
                }
                if (panModeSel) {
                    panModeSel.value = '0';
                    if (window.glassDropdowns && typeof window.glassDropdowns.syncSelect === 'function') {
                        window.glassDropdowns.syncSelect(panModeSel);
                    }
                }
                if (window.synthMidi) window.synthMidi.sendPanMode(0);
            }
        });
    }

    if (panModeSel) {
        panModeSel.addEventListener('change', (e) => {
            const mode = parseInt(e.target.value, 10);
            if (mode > 0) lastActivePanMode = mode;
            if (panSw) panSw.checked = (mode > 0);
            updatePanGreyout(mode > 0);
            if (window.glassDropdowns && typeof window.glassDropdowns.syncSelect === 'function') {
                window.glassDropdowns.syncSelect(panModeSel);
            }
            if (window.synthMidi) window.synthMidi.sendPanMode(mode);
        });
    }

    if (panEnvSel) {
        panEnvSel.addEventListener('change', (e) => {
            const env = parseInt(e.target.value, 10);
            if (window.glassDropdowns && typeof window.glassDropdowns.syncSelect === 'function') {
                window.glassDropdowns.syncSelect(panEnvSel);
            }
            if (window.synthMidi) window.synthMidi.sendPanEnvMod(env);
        });
    }

    if (panPolSel) {
        panPolSel.addEventListener('change', (e) => {
            const pol = parseInt(e.target.value, 10);
            if (window.glassDropdowns && typeof window.glassDropdowns.syncSelect === 'function') {
                window.glassDropdowns.syncSelect(panPolSel);
            }
            if (window.synthMidi) window.synthMidi.sendPanPolarity(pol);
        });
    }

    // Initial state sync
    if (panSw && panModeSel) {
        const initOn = parseInt(panModeSel.value, 10) > 0;
        panSw.checked = initOn;
        updatePanGreyout(initOn);
    }

    window.updatePanUI = function(mode, depth, rate, center, envMod, pol, notify = false) {
        if (panModeSel) {
            panModeSel.value = String(mode);
            if (window.glassDropdowns && typeof window.glassDropdowns.syncSelect === 'function') {
                window.glassDropdowns.syncSelect(panModeSel);
            }
        }
        if (panSw) panSw.checked = (mode > 0);
        updatePanGreyout(mode > 0);
        if (panEnvSel) {
            panEnvSel.value = String(envMod);
            if (window.glassDropdowns && typeof window.glassDropdowns.syncSelect === 'function') {
                window.glassDropdowns.syncSelect(panEnvSel);
            }
        }
        if (panPolSel) {
            panPolSel.value = String(pol);
            if (window.glassDropdowns && typeof window.glassDropdowns.syncSelect === 'function') {
                window.glassDropdowns.syncSelect(panPolSel);
            }
        }
        if (window.panKnobs) {
            if (window.panKnobs.depth) window.panKnobs.depth.setValue(depth, false);
            if (window.panKnobs.rate) window.panKnobs.rate.setValue(rate, false);
            if (window.panKnobs.center) window.panKnobs.center.setValue(center, false);
        }
        if (notify && window.synthMidi) {
            window.synthMidi.sendPanMode(mode);
            window.synthMidi.sendPanDepth(depth);
            window.synthMidi.sendPanRate(rate);
            window.synthMidi.sendPanCenter(center);
            window.synthMidi.sendPanEnvMod(envMod);
            window.synthMidi.sendPanPolarity(pol);
        }
    };

    // Dual Filters & Pre-Drive Selects and Switches
    const driveCurveSel = document.getElementById('drive-curve-select');
    if (driveCurveSel) {
        driveCurveSel.addEventListener('change', (e) => {
            if (window.synthMidi) {
                window.synthMidi.sendDriveCurve(parseInt(e.target.value, 10));
            }
        });
        if (window.synthMidi) {
            window.synthMidi.registerCCListener(79, (val) => {
                const idx = (val <= 4) ? val : Math.min(4, Math.floor((val * 5) / 128));
                driveCurveSel.value = String(idx);
                if (window.glassDropdowns && typeof window.glassDropdowns.syncSelect === 'function') {
                    window.glassDropdowns.syncSelect(driveCurveSel);
                }
            });
        }
    }

    const fltRoutingSel = document.getElementById('flt-routing-select');
    if (fltRoutingSel) {
        fltRoutingSel.addEventListener('change', (e) => {
            if (window.synthMidi) {
                window.synthMidi.sendFltRouting(parseInt(e.target.value, 10));
            }
        });
    }

    const fltLinkSw = document.getElementById('flt-link-switch');
    if (fltLinkSw) {
        fltLinkSw.addEventListener('change', (e) => {
            if (window.visualizers) {
                window.visualizers.updateFilterLink(e.target.checked);
            }
            if (window.synthMidi) {
                window.synthMidi.sendFltLink(e.target.checked);
            }
        });
    }

    const flt2TypeSel = document.getElementById('flt2-type-select');
    if (flt2TypeSel) {
        flt2TypeSel.addEventListener('change', (e) => {
            const mode2 = parseInt(e.target.value, 10);
            if (window.visualizers) {
                window.visualizers.updateFilter2('type', mode2);
            }
            if (window.synthMidi) {
                window.synthMidi.sendFlt2Type(mode2);
            }
        });
    }

    const fltFmSrcSel = document.getElementById('flt-fm-src-select');
    if (fltFmSrcSel) {
        fltFmSrcSel.addEventListener('change', (e) => {
            if (window.synthMidi) {
                window.synthMidi.sendFltFmSrc(parseInt(e.target.value, 10));
            }
        });
    }

    // ModWheel Destination Selects (SysEx 0x39..0x3B)
    [
        { id: 'modwheel-1-select', slot: 0 },
        { id: 'modwheel-2-select', slot: 1 },
        { id: 'modwheel-3-select', slot: 2 }
    ].forEach(({ id, slot }) => {
        const selectEl = document.getElementById(id);
        if (selectEl) {
            selectEl.addEventListener('change', (e) => {
                if (window.synthMidi) {
                    window.synthMidi.sendModWheelDest(slot, parseInt(e.target.value, 10));
                }
            });
        }
    });

    // Scan Ports Button
    const scanBtn = document.getElementById('btn-scan-midi');
    if (scanBtn) {
        scanBtn.addEventListener('click', async () => {
            if (window.synthMidi) {
                await window.synthMidi.scanPorts();
            }
        });
    }

    // MIDI In/Out Selectors
    const inSelect = document.getElementById('midi-in-select');
    if (inSelect) {
        inSelect.addEventListener('change', (e) => {
            window.synthMidi.setInput(e.target.value);
        });
    }

    const outSelect = document.getElementById('midi-out-select');
    if (outSelect) {
        outSelect.addEventListener('change', (e) => {
            window.synthMidi.setOutput(e.target.value);
        });
    }

    // Tremolo WaveShape Select (CC 80: 0-5)
    const tremWaveSelect = document.getElementById('trem-wave-select');
    if (tremWaveSelect) {
        tremWaveSelect.addEventListener('change', (e) => {
            if (window.synthMidi) {
                window.synthMidi.sendCC(80, parseInt(e.target.value, 10));
            }
        });
        if (window.synthMidi) {
            window.synthMidi.registerCCListener(80, (val) => {
                const idx = val <= 5 ? val : Math.min(5, Math.floor((val * 6) / 128));
                tremWaveSelect.value = String(idx);
            });
        }
    }

    // Tremolo Destination Select (CC 81: 0-2 -> Speed, Depth, Speed+Dpth)
    const tremDestSelect = document.getElementById('trem-dest-select');
    if (tremDestSelect) {
        tremDestSelect.addEventListener('change', (e) => {
            if (window.synthMidi) {
                window.synthMidi.sendCC(81, parseInt(e.target.value, 10));
            }
        });
        if (window.synthMidi) {
            window.synthMidi.registerCCListener(81, (val) => {
                const idx = val <= 2 ? val : Math.min(2, Math.floor((val * 3) / 128));
                tremDestSelect.value = String(idx);
            });
        }
    }

    // Tremolo Invert Switch (CC 95: 0=OFF, 127=ON)
    const tremInvertSwitch = document.getElementById('trem-invert-switch');
    const tremInvertVal = document.getElementById('trem-invert-val');
    const tremInvContainer = document.getElementById('trem-inv-container');
    if (tremInvertSwitch) {
        tremInvertSwitch.addEventListener('change', (e) => {
            const isChecked = e.target.checked;
            if (tremInvertVal) tremInvertVal.textContent = isChecked ? 'ON' : 'OFF';
            if (tremInvContainer) tremInvContainer.classList.toggle('active', isChecked);
            if (window.visualizers) window.visualizers.setInvert('trem', isChecked);
            if (window.synthMidi) window.synthMidi.sendCC(64, isChecked ? 127 : 0);
        });
        if (window.synthMidi) {
            window.synthMidi.registerCCListener(64, (val) => {
                const isOn = val > 63;
                tremInvertSwitch.checked = isOn;
                if (tremInvertVal) tremInvertVal.textContent = isOn ? 'ON' : 'OFF';
                if (tremInvContainer) tremInvContainer.classList.toggle('active', isOn);
                if (window.visualizers) window.visualizers.setInvert('trem', isOn);
            });
        }
    }

    // Vibrato WaveShape Select (CC 67: 0-5)
    const vibrWaveSelect = document.getElementById('vibr-wave-select');
    if (vibrWaveSelect) {
        vibrWaveSelect.addEventListener('change', (e) => {
            if (window.synthMidi) {
                window.synthMidi.sendCC(67, parseInt(e.target.value, 10));
            }
        });
        if (window.synthMidi) {
            window.synthMidi.registerCCListener(67, (val) => {
                const idx = val <= 5 ? val : Math.min(5, Math.floor((val * 6) / 128));
                vibrWaveSelect.value = String(idx);
            });
        }
    }

    // Vibrato Destination Select (CC 65: 0-2 -> Speed, Depth, Speed+Dpth)
    const vibrDestSelect = document.getElementById('vibr-dest-select');
    if (vibrDestSelect) {
        vibrDestSelect.addEventListener('change', (e) => {
            if (window.synthMidi) {
                window.synthMidi.sendCC(65, parseInt(e.target.value, 10), true);
            }
        });
        if (window.synthMidi) {
            window.synthMidi.registerCCListener(65, (val) => {
                const idx = val <= 2 ? val : Math.min(2, Math.floor((val * 3) / 128));
                vibrDestSelect.value = String(idx);
            });
        }
    }

    // Vibrato Invert Switch (CC 10: 0=OFF, 127=ON)
    const vibrInvertSwitch = document.getElementById('vibr-invert-switch');
    const vibrInvertVal = document.getElementById('vibr-invert-val');
    const vibrInvContainer = document.getElementById('vibr-inv-container');
    if (vibrInvertSwitch) {
        vibrInvertSwitch.addEventListener('change', (e) => {
            const isChecked = e.target.checked;
            if (vibrInvertVal) vibrInvertVal.textContent = isChecked ? 'ON' : 'OFF';
            if (vibrInvContainer) vibrInvContainer.classList.toggle('active', isChecked);
            if (window.visualizers) window.visualizers.setInvert('vibr', isChecked);
            if (window.synthMidi) window.synthMidi.sendCC(10, isChecked ? 127 : 0, true);
        });
        if (window.synthMidi) {
            window.synthMidi.registerCCListener(10, (val) => {
                const isOn = val > 63;
                vibrInvertSwitch.checked = isOn;
                if (vibrInvertVal) vibrInvertVal.textContent = isOn ? 'ON' : 'OFF';
                if (vibrInvContainer) vibrInvContainer.classList.toggle('active', isOn);
                if (window.visualizers) window.visualizers.setInvert('vibr', isOn);
            });
        }
    }

    // Initial check for Attack < 1 greyout
    updateTremGreyout(10);
    updateVcfGreyout(10);
    updateVibrGreyout(10);
    updatePitchEGGreyout(63);
}

function updateVcfGreyout(atkVal) {
    const isGrey = atkVal < 1;
    const asrSvg = document.getElementById('vcf-asr-svg');
    const susKnob = document.getElementById('vcf-sus-knob');
    const relKnob = document.getElementById('vcf-rel-knob');
    const invContainer = document.getElementById('vcf-inv-container');
    [asrSvg, susKnob, relKnob, invContainer].forEach(el => {
        if (el) el.classList.toggle('asr-disabled', isGrey);
    });
}

function updateTremGreyout(atkVal) {
    const isGrey = atkVal < 1;
    const asrSvg = document.getElementById('trem-asr-svg');
    const susKnob = document.getElementById('trem-sus-knob');
    const relKnob = document.getElementById('trem-rel-knob');
    const invContainer = document.getElementById('trem-inv-container');
    [asrSvg, susKnob, relKnob, invContainer].forEach(el => {
        if (el) el.classList.toggle('asr-disabled', isGrey);
    });
}

function updateVibrGreyout(atkVal) {
    const isGrey = atkVal < 1;
    const asrSvg = document.getElementById('vibr-asr-svg');
    const susKnob = document.getElementById('vibr-sus-knob');
    const relKnob = document.getElementById('vibr-rel-knob');
    const invContainer = document.getElementById('vibr-inv-container');
    [asrSvg, susKnob, relKnob, invContainer].forEach(el => {
        if (el) el.classList.toggle('asr-disabled', isGrey);
    });
}

function updatePitchEGGreyout(depthRawVal) {
    const isGrey = depthRawVal === 63;
    const graphBox = document.querySelector('.pitch-eg-graph-box');
    const atkKnob = document.getElementById('pitch-atk-knob');
    const dcyKnob = document.getElementById('pitch-dcy-knob');
    const sustKnob = document.getElementById('pitch-sust-knob');
    [graphBox, atkKnob, dcyKnob, sustKnob].forEach(el => {
        if (el) el.classList.toggle('pitch-eg-disabled', isGrey);
    });
}
window.updateVcfGreyout = updateVcfGreyout;
window.updateTremGreyout = updateTremGreyout;
window.updateVibrGreyout = updateVibrGreyout;
window.updatePitchEGGreyout = updatePitchEGGreyout;

/**
 * Arpeggiator Master & Control Logic
 */
function setupArpeggiatorControls() {
    const arpSwitch = document.getElementById('arp-switch');
    const arpSwitchLabel = document.getElementById('arp-switch-label');
    const arpContainer = document.getElementById('arp-controls-container');
    const arpHoldSwitch = document.getElementById('arp-hold-switch');
    const arpOctPlusSwitch = document.getElementById('arp-octplus-switch');
    const arpNoteSize = document.getElementById('arp-notesize-select');
    const arpMode = document.getElementById('arp-mode-select');

    function updateArpGreyout(isOn) {
        if (arpSwitch) arpSwitch.checked = isOn;
        if (arpSwitchLabel) arpSwitchLabel.textContent = isOn ? 'ON' : 'OFF';
        if (arpContainer) arpContainer.classList.toggle('arp-disabled', !isOn);
    }
    window.updateArpGreyout = updateArpGreyout;

    // Arpeggiator Master Switch (CC 34)
    if (arpSwitch) {
        arpSwitch.addEventListener('change', (e) => {
            const isChecked = e.target.checked;
            updateArpGreyout(isChecked);
            if (window.synthMidi) window.synthMidi.sendCC(34, isChecked ? 127 : 0, true);
        });

        if (window.synthMidi) {
            window.synthMidi.registerCCListener(34, (val) => {
                const isOn = val > 63;
                updateArpGreyout(isOn);
            });
        }
        updateArpGreyout(arpSwitch.checked);
    }

    // Arp Hold Switch (CC 39)
    if (arpHoldSwitch) {
        arpHoldSwitch.addEventListener('change', (e) => {
            if (window.synthMidi) window.synthMidi.sendCC(39, e.target.checked ? 127 : 0, true);
        });

        if (window.synthMidi) {
            window.synthMidi.registerCCListener(39, (val) => {
                arpHoldSwitch.checked = val > 63;
            });
        }
    }

    // Octave Plus Switch (CC 40)
    if (arpOctPlusSwitch) {
        arpOctPlusSwitch.addEventListener('change', (e) => {
            if (window.synthMidi) window.synthMidi.sendCC(40, e.target.checked ? 127 : 0, true);
        });

        if (window.synthMidi) {
            window.synthMidi.registerCCListener(40, (val) => {
                arpOctPlusSwitch.checked = val > 63;
            });
        }
    }

    // Arp Note Size Select (CC 37: 0=1/1, 1=1/2, 2=1/4, 3=1/8, 4=1/16, 5=1/32)
    if (arpNoteSize) {
        arpNoteSize.addEventListener('change', (e) => {
            if (window.synthMidi) window.synthMidi.sendCC(37, parseInt(e.target.value, 10), true);
        });

        if (window.synthMidi) {
            window.synthMidi.registerCCListener(37, (val) => {
                const nsz = val <= 5 ? val : Math.min(5, Math.floor((val * 6) / 128));
                arpNoteSize.value = String(nsz);
                arpNoteSize.dispatchEvent(new Event('change', { bubbles: true }));
            });
        }
    }

    // Arp Mode Select (CC 38: 0=UP, 1=DOWN, 2=BOUNCE, 3=UP-QNT, 4=DN-QNT, 5=BNC-QNT, 6=UP-WLK, 7=DN-WLK, 8=BNC-WLK)
    if (arpMode) {
        arpMode.addEventListener('change', (e) => {
            if (window.synthMidi) window.synthMidi.sendCC(38, parseInt(e.target.value, 10), true);
        });

        if (window.synthMidi) {
            window.synthMidi.registerCCListener(38, (val) => {
                const mde = val <= 8 ? val : Math.min(8, Math.floor((val * 9) / 128));
                arpMode.value = String(mde);
                arpMode.dispatchEvent(new Event('change', { bubbles: true }));
            });
        }
    }

    // Arp Scale Select (CC 127: Synced bidirectionally with Sequencer Scale)
    const arpScale = document.getElementById('arp-scale-select');
    const seqScale = document.getElementById('seq-scale-select');
    if (arpScale) {
        arpScale.addEventListener('change', (e) => {
            const sc = parseInt(e.target.value, 10);
            if (seqScale) seqScale.value = String(sc);
            if (window.stepSequencer) window.stepSequencer.scaleIdx = sc;
            if (window.synthMidi) {
                if (typeof window.synthMidi.sendSeqScale === 'function') {
                    window.synthMidi.sendSeqScale(sc);
                } else {
                    window.synthMidi.sendCC(127, sc, true);
                }
            }
        });

        if (window.synthMidi) {
            window.synthMidi.registerCCListener(127, (val) => {
                const sc = val <= 8 ? val : Math.min(8, Math.floor((val * 9) / 128));
                arpScale.value = String(sc);
                if (seqScale) seqScale.value = String(sc);
                if (window.stepSequencer) window.stepSequencer.scaleIdx = sc;
            });
        }
    }
}

/**
 * ============================================================================
 * Utility & SysEx Tab Controller (Global Sync, Channels, Bridge & Live Monitors)
 * ============================================================================
 */
function setupUtilityTab() {
    console.log("[APP] setupUtilityTab initializing...");

    // 1. External MIDI Clock Sync (CC 36)
    const btnSyncToggle = document.getElementById('btn-midi-sync-toggle');
    const syncModeText = document.getElementById('sync-mode-text');
    let isExtSync = false;

    if (btnSyncToggle) {
        btnSyncToggle.addEventListener('click', () => {
            isExtSync = !isExtSync;
            btnSyncToggle.classList.toggle('active', isExtSync);
            if (syncModeText) {
                syncModeText.textContent = isExtSync ? 'EXTERNAL SYNC (CC 36)' : 'INTERNAL CLOCK';
            }
            if (window.synthMidi) {
                window.synthMidi.sendCC(36, isExtSync ? 127 : 0, true);
            }
        });
    }

    if (window.synthMidi) {
        window.synthMidi.registerCCListener(36, (val) => {
            isExtSync = (val > 63);
            if (btnSyncToggle) btnSyncToggle.classList.toggle('active', isExtSync);
            if (syncModeText) {
                syncModeText.textContent = isExtSync ? 'EXTERNAL SYNC (CC 36)' : 'INTERNAL CLOCK';
            }
        });
    }

    // 2. Hardware RX MIDI Channel (CC 113) & Header CH Selector Sync
    const rxChanSelect = document.getElementById('utility-rx-channel-select');
    const headerChanSelect = document.getElementById('global-midi-ch-select');

    if (rxChanSelect) {
        rxChanSelect.addEventListener('change', (e) => {
            const ch = parseInt(e.target.value, 10);
            if (headerChanSelect) headerChanSelect.value = ch;
            if (window.synthMidi) {
                window.synthMidi.midiChannel = ch;
            }
        });
    }

    if (headerChanSelect) {
        headerChanSelect.addEventListener('change', (e) => {
            const ch = parseInt(e.target.value, 10);
            if (rxChanSelect) rxChanSelect.value = ch;
            if (window.synthMidi) {
                window.synthMidi.midiChannel = ch;
            }
        });
    }

    // 3. MIDI Routing / Interface Mode (CC 9)
    const routingSelect = document.getElementById('utility-routing-select');
    if (routingSelect) {
        routingSelect.addEventListener('change', (e) => {
            const mode = parseInt(e.target.value, 10);
            if (window.synthMidi) {
                window.synthMidi.sendCC(9, mode, true);
            }
        });
    }

    if (window.synthMidi) {
        window.synthMidi.registerCCListener(9, (val) => {
            const mode = (val <= 3) ? val : Math.min(3, Math.floor((val * 4) / 128));
            if (routingSelect) routingSelect.value = mode;
        });
    }

    // 4. SysEx & Tools Action Buttons
    const btnBackup = document.getElementById('util-btn-backup-syx');
    if (btnBackup) {
        btnBackup.addEventListener('click', () => {
            if (window.presetManager && typeof window.presetManager.exportSyxBackup === 'function') {
                window.presetManager.exportSyxBackup();
            }
        });
    }

    const btnRestore = document.getElementById('util-btn-restore-syx');
    if (btnRestore) {
        btnRestore.addEventListener('click', () => {
            const fileInput = document.getElementById('input-syx-file');
            if (fileInput) fileInput.click();
        });
    }

    const btnLibrarian = document.getElementById('util-btn-open-librarian');
    if (btnLibrarian) {
        btnLibrarian.addEventListener('click', () => {
            const openBtn = document.getElementById('btn-open-preset-manager');
            if (openBtn) openBtn.click();
        });
    }

    const btnPanic = document.getElementById('util-btn-panic');
    if (btnPanic) {
        btnPanic.addEventListener('click', () => {
            if (window.synthMidi) window.synthMidi.stopAllNotes();
        });
    }

    // 5. Dual Live MIDI Monitors (USB & DIN)
    const monUsbStatus = document.getElementById('mon-usb-status');
    const monUsbNote   = document.getElementById('mon-usb-note');
    const monUsbVel    = document.getElementById('mon-usb-vel');
    const monUsbHex    = document.getElementById('mon-usb-hex');
    const monUsbLog    = document.getElementById('mon-usb-log');
    const btnClearLogs = document.getElementById('btn-monitor-clear');

    if (btnClearLogs) {
        btnClearLogs.addEventListener('click', () => {
            if (monUsbLog) monUsbLog.innerHTML = '<div class="mon-log-empty">Listening for USB MIDI events...</div>';
            const monDinLog = document.getElementById('mon-din-log');
            if (monDinLog) monDinLog.innerHTML = '<div class="mon-log-empty">Mirroring hardware 5-pin DIN UART stream...</div>';
        });
    }

    const noteNames = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B'];
    function getNoteString(num) {
        const oct = Math.floor(num / 12) - 1;
        return `${noteNames[num % 12]}${oct} (${num})`;
    }

    const knownCCs = {
        1: 'MOD WHEEL', 7: 'VOLUME', 9: 'MIDI ROUTE', 20: 'ENGINE MODE',
        24: 'SUPER WAVE', 27: 'PHASER RATE', 28: 'PHASER DEPTH', 34: 'ARP SW',
        35: 'TEMPO', 36: 'EXT SYNC', 71: 'RESONANCE', 74: 'CUTOFF',
        110: 'GATER SW', 112: 'GATER SIZE', 113: 'RX CHAN', 120: 'ALL SND OFF', 123: 'ALL NOT OFF'
    };

    const monUsbDirToggle = document.getElementById('mon-usb-dir-toggle');
    if (monUsbDirToggle) {
        monUsbDirToggle.querySelectorAll('.btn-mon-dir').forEach(btn => {
            btn.addEventListener('click', () => {
                monUsbDirToggle.querySelectorAll('.btn-mon-dir').forEach(b => b.classList.remove('active'));
                btn.classList.add('active');
                const filter = btn.getAttribute('data-dir') || 'all';
                if (monUsbLog) {
                    monUsbLog.setAttribute('data-filter', filter);
                }
            });
        });
    }

    if (window.synthMidi && typeof window.synthMidi.onMonitorMessage === 'function') {
        const pendingLogQueue = [];
        let latestMonStatus = null;
        let monRafPending = false;

        function flushMonQueue() {
            monRafPending = false;
            if (latestMonStatus) {
                if (monUsbStatus) monUsbStatus.textContent = latestMonStatus.statusStr;
                if (monUsbNote) monUsbNote.textContent = latestMonStatus.noteStr;
                if (monUsbVel) monUsbVel.textContent = latestMonStatus.velStr;
                if (monUsbHex) {
                    monUsbHex.textContent = latestMonStatus.hexStr;
                    monUsbHex.title = latestMonStatus.fullHex;
                }
                latestMonStatus = null;
            }

            if (monUsbLog && pendingLogQueue.length > 0) {
                const emptyEl = monUsbLog.querySelector('.mon-log-empty');
                if (emptyEl) emptyEl.remove();

                const frag = document.createDocumentFragment();
                const batch = pendingLogQueue.splice(0, pendingLogQueue.length);
                const count = batch.length;
                for (let i = count - 1; i >= 0; i--) {
                    const item = batch[i];
                    const row = document.createElement('div');
                    row.className = 'mon-log-line';
                    row.setAttribute('data-dir', item.dir);
                    row.innerHTML = `<span class="log-time">${item.timeStr}</span><span class="log-dir ${item.dir}">[${item.dir.toUpperCase()}]</span><span class="log-msg">${item.logMsg}</span><span class="log-hex" title="${item.fullHex}">${item.hexStr}</span>`;
                    frag.appendChild(row);
                }
                monUsbLog.insertBefore(frag, monUsbLog.firstChild);

                while (monUsbLog.children.length > 60) {
                    monUsbLog.lastChild.remove();
                }
            }
        }

        window.synthMidi.onMonitorMessage(event => {
            const data = event.data;
            if (!data || data.length === 0) return;

            const dir = event.dir || 'in'; // 'in' or 'out'
            const dirPrefix = dir === 'out' ? 'TX' : 'RX';

            const status = data[0];
            const d1 = data.length > 1 ? data[1] : 0;
            const d2 = data.length > 2 ? data[2] : 0;
            let statusStr = 'UNKNOWN';
            let noteStr = '--';
            let velStr = '--';
            let logMsg = '';

            const msgType = status & 0xF0;
            const ch = (status & 0x0F) + 1;

            if (msgType === 0x90) {
                statusStr = d2 > 0 ? `${dirPrefix}: NOTE ON (CH ${ch})` : `${dirPrefix}: NOTE OFF (CH ${ch})`;
                noteStr = getNoteString(d1);
                velStr = `${d2}`;
                logMsg = `${statusStr}: ${noteStr} vel=${d2}`;
            } else if (msgType === 0x80) {
                statusStr = `${dirPrefix}: NOTE OFF (CH ${ch})`;
                noteStr = getNoteString(d1);
                velStr = `${d2}`;
                logMsg = `${statusStr}: ${noteStr}`;
            } else if (msgType === 0xB0) {
                statusStr = `${dirPrefix}: CC (CH ${ch})`;
                noteStr = knownCCs[d1] ? `${knownCCs[d1]} (${d1})` : `CC ${d1}`;
                velStr = `${d2}`;
                logMsg = `${statusStr} #${d1} = ${d2}`;
            } else if (msgType === 0xE0) {
                statusStr = `${dirPrefix}: PITCH BEND (CH ${ch})`;
                const bendVal = (d2 << 7) | d1;
                noteStr = 'BEND';
                velStr = `${bendVal}`;
                logMsg = `${statusStr}: ${bendVal}`;
            } else if (msgType === 0xC0) {
                statusStr = `${dirPrefix}: PROG CHG (CH ${ch})`;
                noteStr = `PROG ${d1}`;
                velStr = '--';
                logMsg = `${statusStr}: ${d1}`;
            } else if (status === 0xF0) {
                const isBP5 = (data.length >= 6 && data[1] === 0x7D && data[2] === 0x42 && data[3] === 0x50 && data[4] === 0x35);
                if (isBP5) {
                    const cmd = data[6];
                    const subCmd = data.length > 7 ? data[7] : 0;
                    if (cmd === 0x03) { // CMD_PATCH_DUMP
                        if (subCmd === 0x11 && data.length >= 12) {
                            if (data.length === 77 || data[11] > 1) {
                                const bank = data[8];
                                const slot = data[9];
                                const chunk = data[10];
                                const total = data[11];
                                const bankLetter = (bank === 0) ? 'P' : 'U';
                                statusStr = `${dirPrefix}: PATCH CHUNK`;
                                noteStr = `${bankLetter}${slot + 1} (${chunk + 1}/${total})`;
                                velStr = `${data.length} B`;
                                logMsg = `${dirPrefix}: PATCH CHUNK [${bankLetter}${slot + 1}] (${chunk + 1}/${total})`;
                            } else {
                                const bank = ((data[8] & 0x0F) << 4) | (data[9] & 0x0F);
                                const slot = ((data[10] & 0x0F) << 4) | (data[11] & 0x0F);
                                const bankLetter = (bank === 0) ? 'P' : 'U';
                                let patchName = '';
                                if (data.length >= 12 + 18) {
                                    for (let i = 0; i < 9; i++) {
                                        const hi = data[12 + (i * 2)] & 0x0F;
                                        const lo = data[12 + (i * 2) + 1] & 0x0F;
                                        const b = (hi << 4) | lo;
                                        if (b >= 32 && b <= 126) patchName += String.fromCharCode(b);
                                    }
                                    patchName = patchName.trim();
                                }
                                statusStr = `${dirPrefix}: SYSEX PATCH`;
                                noteStr = `${bankLetter}${slot + 1}: ${patchName || 'PATCH'}`;
                                velStr = `${data.length} B`;
                                logMsg = `${dirPrefix}: PATCH DUMP [${bankLetter}${slot + 1}] "${patchName || 'PRESET'}" (${data.length} bytes)`;
                            }
                        } else if (subCmd === 0x14 || subCmd === 0x15) {
                            statusStr = `${dirPrefix}: SYSEX NAMES`;
                            noteStr = 'CHUNK';
                            velStr = `${data.length} B`;
                            logMsg = `${dirPrefix}: PATCH NAMES CHUNK (${data.length} bytes)`;
                        } else {
                            statusStr = `${dirPrefix}: SYSEX PATCH`;
                            noteStr = `0x${cmd.toString(16)}`;
                            velStr = `${data.length} B`;
                            logMsg = `${dirPrefix}: PATCH SYSEX (${data.length} bytes)`;
                        }
                    } else if (cmd === 0x01) { // CMD_LIVE_TWEAK
                        if (subCmd === 0x15) {
                            statusStr = `${dirPrefix}: SYSEX GATER`;
                            noteStr = 'DUMP';
                            velStr = `${data.length} B`;
                            logMsg = `${dirPrefix}: GATER PATTERN DUMP (${data.length} bytes)`;
                        } else if (subCmd === 0x2D) {
                            statusStr = `${dirPrefix}: SYSEX SEQ`;
                            noteStr = 'DUMP';
                            velStr = `${data.length} B`;
                            logMsg = `${dirPrefix}: SEQUENCER DUMP (${data.length} bytes)`;
                        } else {
                            statusStr = `${dirPrefix}: SYSEX TWEAK`;
                            noteStr = `0x${subCmd.toString(16)}`;
                            velStr = `${data.length} B`;
                            logMsg = `${dirPrefix}: LIVE TWEAK SYSEX (${data.length} bytes)`;
                        }
                    } else {
                        statusStr = `${dirPrefix}: SYSEX BP5`;
                        noteStr = `0x${cmd.toString(16)}`;
                        velStr = `${data.length} B`;
                        logMsg = `${dirPrefix}: BP5 SYSEX (${data.length} bytes)`;
                    }
                } else {
                    statusStr = `${dirPrefix}: SYSEX`;
                    noteStr = `${data.length} BYTES`;
                    velStr = '--';
                    logMsg = `${dirPrefix}: SYSEX STREAM (${data.length} bytes)`;
                }
            }

            // Format hex display (clean summary if large SysEx stream)
            const fullHex = Array.from(data).map(b => '0x' + b.toString(16).toUpperCase().padStart(2, '0')).join(' ');
            let hexStr = fullHex;
            if (data.length > 8) {
                const head = Array.from(data.slice(0, 4)).map(b => '0x' + b.toString(16).toUpperCase().padStart(2, '0')).join(' ');
                const tail = Array.from(data.slice(-2)).map(b => '0x' + b.toString(16).toUpperCase().padStart(2, '0')).join(' ');
                hexStr = `${head} ... ${tail} (${data.length}B)`;
            }

            latestMonStatus = { statusStr, noteStr, velStr, hexStr, fullHex };

            const now = new Date();
            const timeStr = `${now.toTimeString().split(' ')[0]}.${String(now.getMilliseconds()).padStart(3, '0')}`;
            pendingLogQueue.push({ dir, timeStr, logMsg, fullHex, hexStr });
            if (pendingLogQueue.length > 80) pendingLogQueue.shift();

            if (!monRafPending) {
                monRafPending = true;
                requestAnimationFrame(flushMonQueue);
            }
        });
    }
}



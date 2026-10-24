/**
 ******************************************************************************
 * @file    ringmod.c
 * @brief   Ring Modulator DSP Effect implementation for STM32H523.
 ******************************************************************************
 */

#include "ringmod.h"
#include "synth_params.h"

uint8_t ringmodON = 0;
float rm_carrier_phase = 0.0f;
float rm_carrier_phase_inc = 0.0f;
float rm_base_freq = 440.0f;
float rm_mix = 0.0f;
float rm_mod_depth = 0.0f;
float rm_lfo_depth = 0.0f;
uint8_t rm_raw_freq = 50;
bool rm_keytrack = false;

static uint8_t last_RingModSw = 255;
static uint8_t last_RingModFreq = 255;
static uint8_t last_RingModDepth = 255;
static uint8_t last_RingModMix = 255;
static uint8_t last_RingModLfo = 255;
static uint8_t last_RingModTrk = 255;

void RingMod_Init(void) {
    ringmodON = 0;
    rm_carrier_phase = 0.0f;
    rm_carrier_phase_inc = 0.0f;
    rm_base_freq = 440.0f;
    rm_mix = 0.0f;
    rm_mod_depth = 0.0f;
    rm_lfo_depth = 0.0f;
    rm_raw_freq = 50;
    rm_keytrack = false;

    RingMod_switch(RingModSw_LCD);
    RingMod_Freq_set(RingModFreq_LCD);
    RingMod_Mod_set(RingModDepth_LCD);
    RingMod_Mix_set(RingModMix_LCD);
    RingMod_Lfo_set(RingModLfo_LCD);
    RingMod_Trk_set(RingModTrk_LCD);

    last_RingModSw = 255;
    last_RingModFreq = 255;
    last_RingModDepth = 255;
    last_RingModMix = 255;
    last_RingModLfo = 255;
    last_RingModTrk = 255;
}

void RingMod_clean(void) {
    rm_carrier_phase = 0.0f;
}

void RingMod_switch(uint8_t val) {
    ringmodON = (val > 0) ? 1 : 0;
    if (!ringmodON) {
        RingMod_clean();
    }
}

void RingMod_Freq_set(uint8_t val) {
    rm_raw_freq = val;
    // Map 0..127 exponentially from 0.5Hz to 2000Hz (matching F4 reference)
    float normalized = (float)val / 127.0f;
    rm_base_freq = 0.5f * powf(4000.0f, normalized);
}

void RingMod_Mix_set(uint8_t val) {
    rm_mix = (float)val / 127.0f;
}

void RingMod_Mod_set(uint8_t val) {
    // Map 0..127 to -48 to +48 semitones, 64 is center (0)
    int8_t semitones = (int8_t)(((int)val - 64) * 48) / 64;
    rm_mod_depth = (float)semitones;
}

void RingMod_Lfo_set(uint8_t val) {
    rm_lfo_depth = (float)val / 127.0f;
}

void RingMod_Trk_set(uint8_t val) {
    rm_keytrack = (val > 0);
}

void RingMod_sync_params(float pitchEG_val, float note_freq, float lfo_val) {
    if (RingModSw_LCD != last_RingModSw) {
        RingMod_switch(RingModSw_LCD);
        last_RingModSw = RingModSw_LCD;
    }
    if (RingModFreq_LCD != last_RingModFreq) {
        RingMod_Freq_set(RingModFreq_LCD);
        last_RingModFreq = RingModFreq_LCD;
    }
    if (RingModDepth_LCD != last_RingModDepth) {
        RingMod_Mod_set(RingModDepth_LCD);
        last_RingModDepth = RingModDepth_LCD;
    }
    if (RingModMix_LCD != last_RingModMix) {
        RingMod_Mix_set(RingModMix_LCD);
        last_RingModMix = RingModMix_LCD;
    }
    if (RingModLfo_LCD != last_RingModLfo) {
        RingMod_Lfo_set(RingModLfo_LCD);
        last_RingModLfo = RingModLfo_LCD;
    }
    if (RingModTrk_LCD != last_RingModTrk) {
        RingMod_Trk_set(RingModTrk_LCD);
        last_RingModTrk = RingModTrk_LCD;
    }

    if (!ringmodON || rm_mix <= 0.001f) {
        return;
    }

    float freq = rm_base_freq;
    if (rm_keytrack && note_freq > 1.0f) {
        float semitones = (float)((int)rm_raw_freq - 64) * 36.0f / 64.0f;
        freq = note_freq * powf(2.0f, semitones / 12.0f);
    }

    // Apply Pitch EG modulation
    if (fabsf(rm_mod_depth) > 0.01f && pitchEG_val > 0.0001f) {
        float semitones = pitchEG_val * rm_mod_depth;
        freq *= powf(2.0f, semitones / 12.0f);
    }

    // Apply Filter LFO modulation
    if (rm_lfo_depth > 0.001f) {
        float semitones = lfo_val * rm_lfo_depth * 36.0f;
        freq *= powf(2.0f, semitones / 12.0f);
    }

    // Clamp to safe frequency bounds
    if (freq < 0.1f) freq = 0.1f;
    if (freq > 20000.0f) freq = 20000.0f;

    // Precompute phase increment for block rate
    rm_carrier_phase_inc = _2PI * freq * (1.0f / 44100.0f);
}

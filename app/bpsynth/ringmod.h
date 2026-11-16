/**
 ******************************************************************************
 * @file    ringmod.h
 * @brief   Ring Modulator DSP Effect for STM32H523.
 *          All inner-loop sample-rate math functions are defined static inline
 *          adhering to DSP Rule #1.
 ******************************************************************************
 */

#ifndef __RINGMOD_H__
#define __RINGMOD_H__

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include <stdbool.h>
#include <math.h>
#include "sinetable.h"

// Exported Globals & Precomputed DSP State
extern uint8_t ringmodON;
extern float rm_carrier_phase;
extern float rm_carrier_phase_inc;
extern float rm_base_freq;
extern float rm_mix;
extern float rm_mod_depth;
extern float rm_lfo_depth;
extern uint8_t rm_raw_freq;
extern bool rm_keytrack;

// Control Functions
void RingMod_Init(void);
void RingMod_clean(void);
void RingMod_switch(uint8_t val);
void RingMod_Freq_set(uint8_t val);
void RingMod_Mix_set(uint8_t val);
void RingMod_Mod_set(uint8_t val);
void RingMod_Lfo_set(uint8_t val);
void RingMod_Trk_set(uint8_t val);
void RingMod_sync_params(float pitchEG_val, float note_freq, float lfo_val);

// --- Fast Static Inline Ring Modulator DSP Loop (DSP Rule #1) ---
static inline __attribute__((always_inline)) float RingMod_compute(float xin) {
    if (!ringmodON || rm_mix <= 0.001f) {
        return xin;
    }

    // Accumulate phase
    rm_carrier_phase += rm_carrier_phase_inc;
    if (rm_carrier_phase >= _2PI) {
        rm_carrier_phase -= _2PI;
    } else if (rm_carrier_phase < 0.0f) {
        rm_carrier_phase += _2PI;
    }

    // Lookup sine table value
    int idx = (int)(ALPHA * rm_carrier_phase) & 1023;
    float carrier = sinetable[idx];

    // Multiply and dry/wet mix
    float wet = xin * carrier;
    return (1.0f - rm_mix) * xin + rm_mix * wet;
}

static inline __attribute__((always_inline)) void RingMod_compute_stereo(float *sigL, float *sigR) {
    if (!ringmodON || rm_mix <= 0.001f) {
        return;
    }

    rm_carrier_phase += rm_carrier_phase_inc;
    if (rm_carrier_phase >= _2PI) {
        rm_carrier_phase -= _2PI;
    } else if (rm_carrier_phase < 0.0f) {
        rm_carrier_phase += _2PI;
    }

    int idx = (int)(ALPHA * rm_carrier_phase) & 1023;
    float carrier = sinetable[idx];
    float dry_gain = 1.0f - rm_mix;
    float wet_gain = rm_mix * carrier;
    float total_gain = dry_gain + wet_gain;

    *sigL *= total_gain;
    *sigR *= total_gain;
}

#ifdef __cplusplus
}
#endif

#endif /* __RINGMOD_H__ */

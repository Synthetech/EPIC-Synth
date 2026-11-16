/**
 ******************************************************************************
 * @file    phaser.h
 * @brief   Multi-stage Allpass Phaser DSP Effect for STM32H523.
 *          All inner-loop sample-rate math functions are defined static inline
 *          adhering to DSP Rule #1.
 ******************************************************************************
 */

#ifndef __PHASER_H__
#define __PHASER_H__

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include <stdbool.h>
#include <math.h>
#include "sinetable.h"

#define PHASER_SAMPLERATE 44100.0f
#define PH_MAX_STAGES     12

// Exported Globals
extern uint8_t phaserON;
extern uint8_t phaser_stages;
extern float phaser_swrate;
extern float phaser_fb;
extern float phaser_wet;
extern float phaser_depth;
extern float phaser_dmin;
extern float phaser_dmax;
extern float phaser_lfoPhase;
extern float phaser_lfoInc;
extern float phaser_zm1;

// History buffer placed in SRAM2
extern float phaser_old[PH_MAX_STAGES];

// Control Functions
void PhaserInit(void);
void Phaser_clean(void);
void Phaser_switch(uint8_t val);
void Phaser_Rate_set(uint8_t val);
void Phaser_Depth_set(uint8_t val);
void Phaser_Feedback_set(uint8_t val);
void Phaser_Wet_set(uint8_t val);
void Phaser_Stages_set(uint8_t val);
void Phaser_sync_params(void);

// --- Fast Static Inline Phaser DSP Loop (DSP Rule #1) ---

static inline __attribute__((always_inline)) float phaser_allpass(float yin, int ind, float a1) {
    float yout = -yin * a1 + phaser_old[ind];
    phaser_old[ind] = yout * a1 + yin;
    return yout;
}

static inline __attribute__((always_inline)) float Phaser_compute(float xin) {
    if (!phaserON) return xin;

    // Fast table-lookup LFO (0 calls to sinf!)
    int idx = (int)(ALPHA * phaser_lfoPhase) & 1023;
    float lfo = (sinetable[idx] + 1.0f) * 0.5f; // Normalized 0.0 .. 1.0

    // Sweep range modulated by depth
    float d_range = (phaser_dmax - phaser_dmin) * phaser_depth;
    float d = phaser_dmin + d_range * lfo;

    phaser_lfoPhase += phaser_lfoInc;
    if (phaser_lfoPhase >= _2PI) phaser_lfoPhase -= _2PI;

    // Filter coefficient
    float a1 = (1.0f - d) / (1.0f + d);

    // Cascaded allpass filter stages
    float yout = phaser_allpass(xin + phaser_zm1 * phaser_fb, 0, a1);
    for (int i = 1; i < phaser_stages; i++) {
        yout = phaser_allpass(yout, i, a1);
    }
    phaser_zm1 = yout;

    // Mix dry and phase-shifted signal (matching F411 full wet/dry mix)
    return (1.0f - phaser_wet) * xin + phaser_wet * yout;
}

static inline __attribute__((always_inline)) void Phaser_compute_stereo(float *sigL, float *sigR) {
    if (!phaserON) return;

    // Fast table-lookup LFO (0 calls to sinf!)
    int idx = (int)(ALPHA * phaser_lfoPhase) & 1023;
    float lfo = (sinetable[idx] + 1.0f) * 0.5f;

    float d_range = (phaser_dmax - phaser_dmin) * phaser_depth;
    float d = phaser_dmin + d_range * lfo;

    phaser_lfoPhase += phaser_lfoInc;
    if (phaser_lfoPhase >= _2PI) phaser_lfoPhase -= _2PI;

    // Fast 2nd-order reciprocal for 1/(1+d) where d is in [0.009, 0.127]
    float inv_1pd = 1.0f - d * (1.0f - d);
    float a1 = (1.0f - d) * inv_1pd;

    float xin = 0.5f * (*sigL + *sigR);
    float yout = phaser_allpass(xin + phaser_zm1 * phaser_fb, 0, a1);
    for (int i = 1; i < phaser_stages; i++) {
        yout = phaser_allpass(yout, i, a1);
    }
    phaser_zm1 = yout;

    float dry_gain = 1.0f - phaser_wet;
    float wet_sig = phaser_wet * yout;
    *sigL = dry_gain * (*sigL) + wet_sig;
    *sigR = dry_gain * (*sigR) + wet_sig;
}

#ifdef __cplusplus
}
#endif

#endif /* __PHASER_H__ */

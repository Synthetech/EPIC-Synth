/**
 ******************************************************************************
 * @file    phaser.c
 * @brief   Multi-stage Allpass Phaser DSP Effect implementation for STM32H523.
 *          History buffer is placed in SRAM2.
 ******************************************************************************
 */

#include "phaser.h"
#include "synth_params.h"

uint8_t phaserON = 0;
uint8_t phaser_stages = 8;
float phaser_swrate = 0.78f;  // Speed: 0.02Hz .. 10.22Hz (Smooth quadratic curve)
float phaser_fb = 0.5f;
float phaser_wet = 0.6f;
float phaser_depth = 0.7f;
float phaser_dmin = 0.0f;
float phaser_dmax = 0.0f;
float phaser_lfoPhase = 0.0f;
float phaser_lfoInc = 0.0f;
float phaser_zm1_L = 0.0f;
float phaser_zm1_R = 0.0f;

// History buffers placed in SRAM2
__attribute__((aligned(4))) float phaser_old_L[PH_MAX_STAGES];
__attribute__((aligned(4))) float phaser_old_R[PH_MAX_STAGES];

static uint8_t last_PhaserSw = 255;
static uint8_t last_PhaserRate = 255;
static uint8_t last_PhaserDepth = 255;
static uint8_t last_PhaserFb = 255;
static uint8_t last_PhaserStages = 255;
static uint8_t last_PhaserMix = 255;

void PhaserInit(void) {
    float f_min = 200.0f;
    float f_max = 2800.0f;
    phaser_swrate = 0.78f;
    phaser_fb = 0.5f;
    phaser_wet = 0.6f;
    phaser_depth = 1.0f;
    phaser_stages = 6;

    phaser_dmin = 2.0f * f_min / PHASER_SAMPLERATE;
    phaser_dmax = 2.0f * f_max / PHASER_SAMPLERATE;
    phaser_lfoInc = _2PI * phaser_swrate / PHASER_SAMPLERATE;
    phaser_lfoPhase = 0.0f;
    phaser_zm1_L = 0.0f;
    phaser_zm1_R = 0.0f;

    Phaser_clean();

    last_PhaserSw = 255;
    last_PhaserRate = 255;
    last_PhaserDepth = 255;
    last_PhaserFb = 255;
    last_PhaserStages = 255;
    last_PhaserMix = 255;
}

void Phaser_clean(void) {
    for (int i = 0; i < PH_MAX_STAGES; i++) {
        phaser_old_L[i] = 0.0f;
        phaser_old_R[i] = 0.0f;
    }
    phaser_zm1_L = 0.0f;
    phaser_zm1_R = 0.0f;
    phaser_lfoPhase = 0.0f;
}

void Phaser_switch(uint8_t val) {
    phaserON = (val > 0) ? 1 : 0;
    if (!phaserON) Phaser_clean();
}

void Phaser_Rate_set(uint8_t val) {
    // Smooth quadratic curve from 0 to 127:
    // val = 0: 0.02 Hz (50s sweep)
    // val = 10: ~0.083 Hz (speed 3 now falls at setting 10 for fine control)
    // val = 35 (default): ~0.78 Hz (classic analog sweep)
    // val = 127: ~10.22 Hz (2x faster than previous 5.00 Hz max)
    float t = (float)val / 127.0f;
    phaser_swrate = 0.02f + 10.2f * (t * t);
    phaser_lfoInc = _2PI * phaser_swrate / PHASER_SAMPLERATE;
}

void Phaser_Depth_set(uint8_t val) {
    phaser_depth = (float)val / 127.0f;
}

void Phaser_Wet_set(uint8_t val) {
    phaser_wet = (float)val / 127.0f;
}

void Phaser_Feedback_set(uint8_t val) {
    phaser_fb = 0.999f * ((float)val / 127.0f);
}

void Phaser_Stages_set(uint8_t val) {
    // Discrete stereo allpass paths (per-channel stages):
    // 0: 4 STAGE (4 L + 4 R = 8 total)
    // 1: 6 STAGE (6 L + 6 R = 12 total)
    // 2: 8 STAGE (8 L + 8 R = 16 total)
    if (val == 0) phaser_stages = 4;
    else if (val == 1) phaser_stages = 6;
    else phaser_stages = 8;
}

void Phaser_sync_params(void) {
    if (PhaserSw_LCD != last_PhaserSw) {
        Phaser_switch(PhaserSw_LCD);
        last_PhaserSw = PhaserSw_LCD;
    }
    if (PhaserRate_LCD != last_PhaserRate) {
        Phaser_Rate_set(PhaserRate_LCD);
        last_PhaserRate = PhaserRate_LCD;
    }
    if (PhaserDepth_LCD != last_PhaserDepth) {
        Phaser_Depth_set(PhaserDepth_LCD);
        last_PhaserDepth = PhaserDepth_LCD;
    }
    if (PhaserFb_LCD != last_PhaserFb) {
        Phaser_Feedback_set(PhaserFb_LCD);
        last_PhaserFb = PhaserFb_LCD;
    }
    if (PhaserStages_LCD != last_PhaserStages) {
        Phaser_Stages_set(PhaserStages_LCD);
        last_PhaserStages = PhaserStages_LCD;
    }
    if (PhaserMix_LCD != last_PhaserMix) {
        Phaser_Wet_set(PhaserMix_LCD);
        last_PhaserMix = PhaserMix_LCD;
    }
}

/**
 ******************************************************************************
 * @file    chorus.c
 * @brief   Roland Dimension/Super Chorus DSP Effect implementation for STM32H523.
 *          Delay buffers are placed in SRAM2.
 ******************************************************************************
 */

#include "chorus.h"
#include "synth_params.h"

uint8_t chorusON = 0;
float chorus_rate = 0.67f;    // Speed: 0.03Hz .. 5.70Hz (Fine-control curve)
float chorus_depth = 0.50f;  // Depth: 0.0 .. 1.0
float chorus_wet = 0.50f;    // Wet mix: 0.0 .. 1.0

// Buffers placed in SRAM2 (64KB at 0x20030000)
__attribute__((section(".sram2"), aligned(4))) int16_t chorus_bufL[CHORUS_BUF_LEN];
__attribute__((section(".sram2"), aligned(4))) int16_t chorus_bufR[CHORUS_BUF_LEN];

uint16_t chorus_write_ptr = 0;
float chorus_lfo_phase = 0.0f;

static uint8_t last_ChorusSw = 255;
static uint8_t last_ChorusRate = 255;
static uint8_t last_ChorusDepth = 255;
static uint8_t last_ChorusMix = 255;

void Chorus_init(void) {
    chorusON = 0;
    chorus_rate = 0.67f;
    chorus_depth = 0.50f;
    chorus_wet = 0.50f;
    Chorus_clean();
    last_ChorusSw = 255;
    last_ChorusRate = 255;
    last_ChorusDepth = 255;
    last_ChorusMix = 255;
}

void Chorus_clean(void) {
    for (int i = 0; i < CHORUS_BUF_LEN; i++) {
        chorus_bufL[i] = 0;
        chorus_bufR[i] = 0;
    }
    chorus_write_ptr = 0;
    chorus_lfo_phase = 0.0f;
}

void Chorus_switch(uint8_t val) {
    chorusON = (val > 0) ? 1 : 0;
    if (!chorusON) Chorus_clean();
}

void Chorus_rate_set(uint8_t val) {
    // Fine control curve for lush, slow, wide chorus:
    // 0..64 expands 0.03Hz..1.40Hz (setting 1 = ~0.051Hz, ~3x slower than previous 0.162Hz)
    // 65..127 expands 1.40Hz..5.70Hz (tops out at previous setting 90 maximum speed)
    if (val <= 64) {
        chorus_rate = 0.03f + ((float)val / 64.0f) * 1.37f;
    } else {
        chorus_rate = 1.40f + ((float)(val - 64) / 63.0f) * 4.30f;
    }
}

void Chorus_depth_set(uint8_t val) {
    chorus_depth = (float)val / 127.0f;
}

void Chorus_wet_set(uint8_t val) {
    chorus_wet = (float)val / 127.0f;
}

void Chorus_sync_params(void) {
    if (ChorusSw_LCD != last_ChorusSw) {
        Chorus_switch(ChorusSw_LCD);
        last_ChorusSw = ChorusSw_LCD;
    }
    if (ChorusRate_LCD != last_ChorusRate) {
        Chorus_rate_set(ChorusRate_LCD);
        last_ChorusRate = ChorusRate_LCD;
    }
    if (ChorusDepth_LCD != last_ChorusDepth) {
        Chorus_depth_set(ChorusDepth_LCD);
        last_ChorusDepth = ChorusDepth_LCD;
    }
    if (ChorusMix_LCD != last_ChorusMix) {
        Chorus_wet_set(ChorusMix_LCD);
        last_ChorusMix = ChorusMix_LCD;
    }
}

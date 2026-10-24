/**
 ******************************************************************************
 * @file    reverb.c
 * @brief   Single-Tank Dattorro Reverb DSP Effect implementation for STM32H523.
 *          All 9 delay buffers are placed in SRAM2.
 ******************************************************************************
 */

#include "reverb.h"
#include "synth_params.h"

uint8_t reverbON = 0;
uint8_t reverb_mode = 1;
float reverb_decay = 0.75f;
float reverb_damp = 0.15f;
float reverb_wet = 0.50f;
float reverb_diff_coeff1 = 0.70f;
float reverb_diff_coeff2 = 0.60f;
uint16_t reverb_predelay_active_len = 220;

// Dynamic Mode Acoustic Parameters
uint16_t reverb_tank_dly1_len = REVERB_TANK_DLY1_LEN;
uint16_t reverb_tank_dly2_len = REVERB_TANK_DLY2_LEN;
uint16_t reverb_tank_ap1_len = REVERB_TANK_AP1_LEN;
uint16_t reverb_tank_ap2_len = REVERB_TANK_AP2_LEN;
float reverb_tank_ap1_coeff = 0.70f;
float reverb_tank_ap2_coeff = 0.50f;
uint16_t reverb_tap1_offset = REVERB_TAP1_OFFSET;
uint16_t reverb_tap2_offset = REVERB_TAP2_OFFSET;
uint16_t reverb_tap3_offset = REVERB_TAP3_OFFSET;
uint16_t reverb_tap4_offset = REVERB_TAP4_OFFSET;
float reverb_decay_max = 0.95f;
float reverb_damp_mult = 1.0f;
uint8_t reverb_is_spring = 0;
uint8_t reverb_is_shimmer = 0;
uint16_t reverb_spring_count = 0;
float reverb_hp_coeff = 0.017f;
float reverb_mod_depth = 3.2f;
float reverb_mod_phase = 0.0f;
float tank_hp_filter = 0.0f;
float reverb_er_gain = 0.08f;

// Buffers allocated in SRAM2 (64KB at 0x20030000)
__attribute__((section(".sram2"), aligned(4))) int16_t predelay_buf[REVERB_PREDELAY_LEN + 2];
uint16_t predelay_ptr = 0;

__attribute__((section(".sram2"), aligned(4))) int16_t ap1_buf[REVERB_AP1_LEN + 2]; uint16_t ap1_ptr = 0;
__attribute__((section(".sram2"), aligned(4))) int16_t ap2_buf[REVERB_AP2_LEN + 2]; uint16_t ap2_ptr = 0;
__attribute__((section(".sram2"), aligned(4))) int16_t ap3_buf[REVERB_AP3_LEN + 2]; uint16_t ap3_ptr = 0;
__attribute__((section(".sram2"), aligned(4))) int16_t ap4_buf[REVERB_AP4_LEN + 2]; uint16_t ap4_ptr = 0;

__attribute__((section(".sram2"), aligned(4))) int16_t tank_ap1_buf[REVERB_TANK_AP1_LEN + 2]; uint16_t tank_ap1_ptr = 0;
__attribute__((section(".sram2"), aligned(4))) int16_t tank_dly1_buf[REVERB_TANK_DLY1_LEN + 2]; uint16_t tank_dly1_ptr = 0;
__attribute__((section(".sram2"), aligned(4))) int16_t tank_ap2_buf[REVERB_TANK_AP2_LEN + 2]; uint16_t tank_ap2_ptr = 0;
__attribute__((section(".sram2"), aligned(4))) int16_t tank_dly2_buf[REVERB_TANK_DLY2_LEN + 2]; uint16_t tank_dly2_ptr = 0;

float tank_damp_filter = 0.0f;
float tank_fb_out = 0.0f;

static uint8_t last_ReverbSw = 255;
static uint8_t last_ReverbMode = 255;
static uint8_t last_ReverbDecay = 255;
static uint8_t last_ReverbDamp = 255;
static uint8_t last_ReverbMix = 255;

void Reverb_init(void) {
    reverbON = 0;
    reverb_mode = 1;
    reverb_decay = 0.75f;
    reverb_damp = 0.15f;
    reverb_wet = 0.50f;
    reverb_spring_count = 0;
    tank_hp_filter = 0.0f;
    reverb_mod_phase = 0.0f;

    Reverb_clean();
    Reverb_mode_set(1);

    last_ReverbSw = 255;
    last_ReverbMode = 255;
    last_ReverbDecay = 255;
    last_ReverbDamp = 255;
    last_ReverbMix = 255;
}

void Reverb_clean(void) {
    for (int i = 0; i < REVERB_PREDELAY_LEN + 2; i++) predelay_buf[i] = 0;
    for (int i = 0; i < REVERB_AP1_LEN + 2; i++) ap1_buf[i] = 0;
    for (int i = 0; i < REVERB_AP2_LEN + 2; i++) ap2_buf[i] = 0;
    for (int i = 0; i < REVERB_AP3_LEN + 2; i++) ap3_buf[i] = 0;
    for (int i = 0; i < REVERB_AP4_LEN + 2; i++) ap4_buf[i] = 0;

    for (int i = 0; i < REVERB_TANK_AP1_LEN + 2; i++) tank_ap1_buf[i] = 0;
    for (int i = 0; i < REVERB_TANK_DLY1_LEN + 2; i++) tank_dly1_buf[i] = 0;
    for (int i = 0; i < REVERB_TANK_AP2_LEN + 2; i++) tank_ap2_buf[i] = 0;
    for (int i = 0; i < REVERB_TANK_DLY2_LEN + 2; i++) tank_dly2_buf[i] = 0;

    predelay_ptr = ap1_ptr = ap2_ptr = ap3_ptr = ap4_ptr = 0;
    tank_ap1_ptr = tank_dly1_ptr = tank_ap2_ptr = tank_dly2_ptr = 0;

    tank_damp_filter = 0.0f;
    tank_fb_out = 0.0f;
    tank_hp_filter = 0.0f;
    reverb_mod_phase = 0.0f;
    reverb_spring_count = 0;
}

void Reverb_switch(uint8_t val) {
    reverbON = (val > 0) ? 1 : 0;
    if (!reverbON) Reverb_clean();
}

void Reverb_decay_set(uint8_t val) {
    reverb_decay = ((float)val / 127.0f) * reverb_decay_max;
}

void Reverb_damp_set(uint8_t val) {
    // Damp scale: lower val = darker, higher val = brighter
    reverb_damp = 0.05f + ((float)val / 127.0f) * 0.80f;
}

void Reverb_wet_set(uint8_t val) {
    reverb_wet = (float)val / 127.0f;
}

void Reverb_mode_set(uint8_t mode) {
    reverb_mode = mode % 6;
    switch (reverb_mode) {
        case 0: // ROOM - tight intimate space, fast early reflections, warm absorption, short decay
            reverb_predelay_active_len = 45;
            reverb_diff_coeff1 = 0.62f;
            reverb_diff_coeff2 = 0.52f;
            reverb_tank_ap1_len = 480;
            reverb_tank_dly1_len = 1650;
            reverb_tank_ap2_len = 1250;
            reverb_tank_dly2_len = 1380;
            reverb_tank_ap1_coeff = 0.60f;
            reverb_tank_ap2_coeff = 0.45f;
            reverb_tap1_offset = 180;
            reverb_tap2_offset = 720;
            reverb_tap3_offset = 840;
            reverb_tap4_offset = 110;
            reverb_decay_max = 0.80f;
            reverb_damp_mult = 1.30f;
            reverb_hp_coeff = 0.022f; // ~150 Hz tight room low-cut
            reverb_mod_depth = 0.0f;  // Rigid static acoustic room (no chorus)
            reverb_er_gain = 0.35f;   // Prominent early wall reflections
            reverb_is_spring = 0;
            reverb_is_shimmer = 0;
            break;

        case 1: // HALL - deep majestic concert hall, balanced air damping, lush stereo tail
            reverb_predelay_active_len = 220;
            reverb_diff_coeff1 = 0.70f;
            reverb_diff_coeff2 = 0.60f;
            reverb_tank_ap1_len = REVERB_TANK_AP1_LEN;
            reverb_tank_dly1_len = REVERB_TANK_DLY1_LEN;
            reverb_tank_ap2_len = REVERB_TANK_AP2_LEN;
            reverb_tank_dly2_len = REVERB_TANK_DLY2_LEN;
            reverb_tank_ap1_coeff = 0.70f;
            reverb_tank_ap2_coeff = 0.50f;
            reverb_tap1_offset = REVERB_TAP1_OFFSET;
            reverb_tap2_offset = REVERB_TAP2_OFFSET;
            reverb_tap3_offset = REVERB_TAP3_OFFSET;
            reverb_tap4_offset = REVERB_TAP4_OFFSET;
            reverb_decay_max = 0.95f;
            reverb_damp_mult = 1.0f;
            reverb_hp_coeff = 0.017f; // ~120 Hz concert hall de-mud
            reverb_mod_depth = 3.2f;  // Lexicon concert hall cloud chorus
            reverb_er_gain = 0.08f;   // Natural concert hall early reflections
            reverb_is_spring = 0;
            reverb_is_shimmer = 0;
            break;

        case 2: // PLATE - classic dense sheet metal, immediate attack, crisp high end, dense diffusion
            reverb_predelay_active_len = 20;
            reverb_diff_coeff1 = 0.82f;
            reverb_diff_coeff2 = 0.74f;
            reverb_tank_ap1_len = 860;
            reverb_tank_dly1_len = 4820;
            reverb_tank_ap2_len = 2150;
            reverb_tank_dly2_len = 3980;
            reverb_tank_ap1_coeff = 0.76f;
            reverb_tank_ap2_coeff = 0.62f;
            reverb_tap1_offset = 260;
            reverb_tap2_offset = 1950;
            reverb_tap3_offset = 2100;
            reverb_tap4_offset = 130;
            reverb_decay_max = 0.93f;
            reverb_damp_mult = 0.65f;
            reverb_hp_coeff = 0.025f; // ~180 Hz EMT plate crisp bass roll-off
            reverb_mod_depth = 2.0f;  // Subtle plate density flutter
            reverb_er_gain = 0.25f;   // Sharp metallic impact transient
            reverb_is_spring = 0;
            reverb_is_shimmer = 0;
            break;

        case 3: // SPRING - vintage amp spring tank, resonant "boing", metallic dispersion & flutter
            reverb_predelay_active_len = 15;
            reverb_diff_coeff1 = 0.78f;
            reverb_diff_coeff2 = 0.68f;
            reverb_tank_ap1_len = 680;
            reverb_tank_dly1_len = 2850;
            reverb_tank_ap2_len = 1620;
            reverb_tank_dly2_len = 2350;
            reverb_tank_ap1_coeff = 0.80f;
            reverb_tank_ap2_coeff = 0.72f;
            reverb_tap1_offset = 240;
            reverb_tap2_offset = 1200;
            reverb_tap3_offset = 1350;
            reverb_tap4_offset = 180;
            reverb_decay_max = 0.91f;
            reverb_damp_mult = 0.85f;
            reverb_hp_coeff = 0.020f; // ~140 Hz guitar combo high-pass
            reverb_mod_depth = 0.0f;  // Dedicated 6.5 Hz mechanical flutter handles perturbation
            reverb_er_gain = 0.15f;   // Transducer attack
            reverb_is_spring = 1;
            reverb_is_shimmer = 0;
            break;

        case 4: // SHIMMER - crystalline ethereal wash, harmonic sparkle in feedback path, wide stereo
            reverb_predelay_active_len = 180;
            reverb_diff_coeff1 = 0.76f;
            reverb_diff_coeff2 = 0.68f;
            reverb_tank_ap1_len = REVERB_TANK_AP1_LEN;
            reverb_tank_dly1_len = 5740;
            reverb_tank_ap2_len = REVERB_TANK_AP2_LEN;
            reverb_tank_dly2_len = 4860;
            reverb_tank_ap1_coeff = 0.72f;
            reverb_tank_ap2_coeff = 0.58f;
            reverb_tap1_offset = 420;
            reverb_tap2_offset = 2450;
            reverb_tap3_offset = 2800;
            reverb_tap4_offset = 210;
            reverb_decay_max = 0.97f;
            reverb_damp_mult = 0.40f;
            reverb_hp_coeff = 0.015f; // ~100 Hz transparent shimmer base
            reverb_mod_depth = 4.0f;  // Lush floating pitch halo
            reverb_er_gain = 0.05f;   // Ethereal smooth bloom
            reverb_is_spring = 0;
            reverb_is_shimmer = 1;
            break;

        case 5: // SPACE - massive celestial expanse, near-infinite pad freeze drone (decay ceiling 0.994)
            reverb_predelay_active_len = REVERB_PREDELAY_LEN;
            reverb_diff_coeff1 = 0.78f;
            reverb_diff_coeff2 = 0.70f;
            reverb_tank_ap1_len = REVERB_TANK_AP1_LEN;
            reverb_tank_dly1_len = REVERB_TANK_DLY1_LEN;
            reverb_tank_ap2_len = REVERB_TANK_AP2_LEN;
            reverb_tank_dly2_len = REVERB_TANK_DLY2_LEN;
            reverb_tank_ap1_coeff = 0.72f;
            reverb_tank_ap2_coeff = 0.52f;
            reverb_tap1_offset = REVERB_TAP1_OFFSET;
            reverb_tap2_offset = REVERB_TAP2_OFFSET;
            reverb_tap3_offset = REVERB_TAP3_OFFSET;
            reverb_tap4_offset = REVERB_TAP4_OFFSET;
            reverb_decay_max = 0.994f;
            reverb_damp_mult = 0.25f;
            reverb_hp_coeff = 0.008f; // ~55 Hz deep cosmic sub-rumble block only
            reverb_mod_depth = 5.5f;  // Expansive undulating cosmic chorus
            reverb_er_gain = 0.0f;    // Pure cavernous void (zero early reflections)
            reverb_is_spring = 0;
            reverb_is_shimmer = 0;
            break;

        default:
            reverb_predelay_active_len = 220;
            reverb_diff_coeff1 = 0.70f;
            reverb_diff_coeff2 = 0.60f;
            reverb_tank_ap1_len = REVERB_TANK_AP1_LEN;
            reverb_tank_dly1_len = REVERB_TANK_DLY1_LEN;
            reverb_tank_ap2_len = REVERB_TANK_AP2_LEN;
            reverb_tank_dly2_len = REVERB_TANK_DLY2_LEN;
            reverb_tank_ap1_coeff = 0.70f;
            reverb_tank_ap2_coeff = 0.50f;
            reverb_tap1_offset = REVERB_TAP1_OFFSET;
            reverb_tap2_offset = REVERB_TAP2_OFFSET;
            reverb_tap3_offset = REVERB_TAP3_OFFSET;
            reverb_tap4_offset = REVERB_TAP4_OFFSET;
            reverb_decay_max = 0.95f;
            reverb_damp_mult = 1.0f;
            reverb_hp_coeff = 0.017f;
            reverb_mod_depth = 3.2f;
            reverb_er_gain = 0.08f;
            reverb_is_spring = 0;
            reverb_is_shimmer = 0;
            break;
    }

    // Protect buffer pointers against active length boundaries on mode change
    if (predelay_ptr >= reverb_predelay_active_len) predelay_ptr = 0;
    if (tank_ap1_ptr >= reverb_tank_ap1_len) tank_ap1_ptr = 0;
    if (tank_dly1_ptr >= reverb_tank_dly1_len) tank_dly1_ptr = 0;
    if (tank_ap2_ptr >= reverb_tank_ap2_len) tank_ap2_ptr = 0;
    if (tank_dly2_ptr >= reverb_tank_dly2_len) tank_dly2_ptr = 0;

    // Reapply decay setting with mode-specific maximum ceiling
    Reverb_decay_set(ReverbDecay_LCD);
}

void Reverb_sync_params(void) {
    if (ReverbSw_LCD != last_ReverbSw) {
        Reverb_switch(ReverbSw_LCD);
        last_ReverbSw = ReverbSw_LCD;
    }
    if (ReverbMode_LCD != last_ReverbMode) {
        Reverb_mode_set(ReverbMode_LCD);
        last_ReverbMode = ReverbMode_LCD;
    }
    if (ReverbDecay_LCD != last_ReverbDecay) {
        Reverb_decay_set(ReverbDecay_LCD);
        last_ReverbDecay = ReverbDecay_LCD;
    }
    if (ReverbDamp_LCD != last_ReverbDamp) {
        Reverb_damp_set(ReverbDamp_LCD);
        last_ReverbDamp = ReverbDamp_LCD;
    }
    if (ReverbMix_LCD != last_ReverbMix) {
        Reverb_wet_set(ReverbMix_LCD);
        last_ReverbMix = ReverbMix_LCD;
    }
}

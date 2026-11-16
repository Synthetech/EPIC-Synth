/**
 ******************************************************************************
 * @file    reverb.h
 * @brief   Single-Tank Dattorro Reverb DSP Effect for STM32H523.
 *          All inner-loop sample-rate math functions are defined static inline
 *          adhering to DSP Rule #1.
 ******************************************************************************
 */

#ifndef __REVERB_H__
#define __REVERB_H__

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include <stdbool.h>
#include <math.h>

#define REVERB_SAMPLERATE 44100.0f

// Delay lengths scaled for 44.1kHz sampling rate (Maximum buffer bounds)
#define REVERB_PREDELAY_LEN   414

// 4 Input Allpass Diffuser Delay Lengths
#define REVERB_AP1_LEN        196
#define REVERB_AP2_LEN        148
#define REVERB_AP3_LEN        522
#define REVERB_AP4_LEN        382

// Tank Loop Delay & Allpass Maximum Buffer Lengths
#define REVERB_TANK_AP1_LEN   926
#define REVERB_TANK_DLY1_LEN  6137
#define REVERB_TANK_AP2_LEN   2480
#define REVERB_TANK_DLY2_LEN  5127

// Default Tap Offsets
#define REVERB_TAP1_OFFSET    367
#define REVERB_TAP2_OFFSET    2751
#define REVERB_TAP3_OFFSET    2909
#define REVERB_TAP4_OFFSET    167

// Exported Globals
extern uint8_t reverbON;
extern uint8_t reverb_mode;
extern float reverb_decay;
extern float reverb_damp;
extern float reverb_wet;
extern float reverb_diff_coeff1;
extern float reverb_diff_coeff2;
extern uint16_t reverb_predelay_active_len;

// Dynamic Mode Acoustic Parameters
extern uint16_t reverb_tank_dly1_len;
extern uint16_t reverb_tank_dly2_len;
extern uint16_t reverb_tank_ap1_len;
extern uint16_t reverb_tank_ap2_len;
extern float reverb_tank_ap1_coeff;
extern float reverb_tank_ap2_coeff;
extern uint16_t reverb_tap1_offset;
extern uint16_t reverb_tap2_offset;
extern uint16_t reverb_tap3_offset;
extern uint16_t reverb_tap4_offset;
extern float reverb_decay_max;
extern float reverb_damp_mult;
extern uint8_t reverb_is_spring;
extern uint8_t reverb_is_shimmer;
extern uint16_t reverb_spring_count;
extern float reverb_hp_coeff;
extern float reverb_mod_depth;
extern float reverb_mod_phase;
extern float tank_hp_filter;
extern float reverb_er_gain;

// Buffers defined in reverb.c (placed in SRAM2)
extern int16_t predelay_buf[REVERB_PREDELAY_LEN + 2];
extern uint16_t predelay_ptr;

extern int16_t ap1_buf[REVERB_AP1_LEN + 2]; extern uint16_t ap1_ptr;
extern int16_t ap2_buf[REVERB_AP2_LEN + 2]; extern uint16_t ap2_ptr;
extern int16_t ap3_buf[REVERB_AP3_LEN + 2]; extern uint16_t ap3_ptr;
extern int16_t ap4_buf[REVERB_AP4_LEN + 2]; extern uint16_t ap4_ptr;

extern int16_t tank_ap1_buf[REVERB_TANK_AP1_LEN + 2]; extern uint16_t tank_ap1_ptr;
extern int16_t tank_dly1_buf[REVERB_TANK_DLY1_LEN + 2]; extern uint16_t tank_dly1_ptr;
extern int16_t tank_ap2_buf[REVERB_TANK_AP2_LEN + 2]; extern uint16_t tank_ap2_ptr;
extern int16_t tank_dly2_buf[REVERB_TANK_DLY2_LEN + 2]; extern uint16_t tank_dly2_ptr;

extern float tank_damp_filter;
extern float tank_fb_out;

// Control Setters
void Reverb_init(void);
void Reverb_clean(void);
void Reverb_switch(uint8_t val);
void Reverb_decay_set(uint8_t val);
void Reverb_damp_set(uint8_t val);
void Reverb_wet_set(uint8_t val);
void Reverb_mode_set(uint8_t val);
void Reverb_sync_params(void);

// --- Fast Static Inline DSP Loop (DSP Rule #1) ---

static inline __attribute__((always_inline)) float rvb_int16_to_float(int16_t val) {
    return (float)val * 0.000030517578125f;
}

static inline __attribute__((always_inline)) int16_t rvb_float_to_int16(float val) {
    if (val > 1.0f) val = 1.0f;
    if (val < -1.0f) val = -1.0f;
    return (int16_t)(val * 32767.0f);
}

static inline __attribute__((always_inline)) float rvb_process_allpass(int16_t *buf, uint16_t *ptr, uint16_t len, float input, float coeff) {
    float buf_out = rvb_int16_to_float(buf[*ptr]);
    float output = -input * coeff + buf_out;
    buf[*ptr] = rvb_float_to_int16(input + output * coeff);
    uint16_t next_ptr = *ptr + 1;
    if (next_ptr >= len) next_ptr = 0;
    *ptr = next_ptr;
    return output;
}

static inline __attribute__((always_inline)) float rvb_process_delay_write_read(int16_t *buf, uint16_t *ptr, uint16_t len, float input) {
    float output = rvb_int16_to_float(buf[*ptr]);
    buf[*ptr] = rvb_float_to_int16(input);
    uint16_t next_ptr = *ptr + 1;
    if (next_ptr >= len) next_ptr = 0;
    *ptr = next_ptr;
    return output;
}

static inline __attribute__((always_inline)) float rvb_read_delay_interp_abs(const int16_t *buf, float read_pos, uint16_t len) {
    if (read_pos < 0.0f) read_pos += (float)len;
    else if (read_pos >= (float)len) read_pos -= (float)len;
    int idx0 = (int)read_pos;
    int idx1 = idx0 + 1;
    if (idx1 >= (int)len) idx1 = 0;
    float frac = read_pos - (float)idx0;
    float s0 = rvb_int16_to_float(buf[idx0]);
    float s1 = rvb_int16_to_float(buf[idx1]);
    return s0 + frac * (s1 - s0);
}

static inline __attribute__((always_inline)) float rvb_read_delay_tap(const int16_t *buf, uint16_t ptr, uint16_t len, uint16_t tap_offset) {
    int tap_index = (int)ptr - (int)tap_offset;
    if (tap_index < 0) tap_index += len;
    return rvb_int16_to_float(buf[tap_index]);
}

static inline __attribute__((always_inline)) void Reverb_compute(float inL, float inR, float *outL, float *outR) {
    if (!reverbON) {
        *outL = inL;
        *outR = inR;
        return;
    }

    // 1. Sum stereo inputs to mono
    float input = 0.5f * (inL + inR);

    // 2. Input Pre-delay
    float predelay_out = rvb_process_delay_write_read(predelay_buf, &predelay_ptr, reverb_predelay_active_len, input);

    // 3. 4-Stage Input All-Pass Diffusers (Smear transients into smooth wash)
    float diff = rvb_process_allpass(ap1_buf, &ap1_ptr, REVERB_AP1_LEN, predelay_out, reverb_diff_coeff1);
    diff = rvb_process_allpass(ap2_buf, &ap2_ptr, REVERB_AP2_LEN, diff, reverb_diff_coeff1);
    diff = rvb_process_allpass(ap3_buf, &ap3_ptr, REVERB_AP3_LEN, diff, reverb_diff_coeff2);
    diff = rvb_process_allpass(ap4_buf, &ap4_ptr, REVERB_AP4_LEN, diff, reverb_diff_coeff2);

    // 4. Single Tank Processing
    float fb = tank_fb_out;
    if (reverb_is_shimmer) {
        // Soft harmonic excitation in shimmer feedback: generates sweet crystalline overtone sparkle
        float sat = fb * 1.35f;
        if (sat > 1.0f) sat = 1.0f;
        else if (sat < -1.0f) sat = -1.0f;
        fb = sat - 0.25f * (sat * sat * sat);
    }

    float tank_in = diff + fb * reverb_decay;
    float t_ap1 = rvb_process_allpass(tank_ap1_buf, &tank_ap1_ptr, reverb_tank_ap1_len, tank_in, reverb_tank_ap1_coeff);

    // Lexicon-style slow tank delay modulation (defeats room modes, adds lush cloud chorus)
    float t_dly1;
    if (reverb_mod_depth > 0.01f) {
        reverb_mod_phase += 0.000015f; // ~0.66 Hz at 44.1kHz
        if (reverb_mod_phase >= 1.0f) reverb_mod_phase -= 1.0f;
        float mod_tri = (reverb_mod_phase < 0.5f) ? (4.0f * reverb_mod_phase - 1.0f) : (3.0f - 4.0f * reverb_mod_phase);
        float read_pos = (float)tank_dly1_ptr + (16.0f + mod_tri * reverb_mod_depth);
        t_dly1 = rvb_read_delay_interp_abs(tank_dly1_buf, read_pos, reverb_tank_dly1_len);
        tank_dly1_buf[tank_dly1_ptr] = rvb_float_to_int16(t_ap1);
        uint16_t next_dly1 = tank_dly1_ptr + 1;
        if (next_dly1 >= reverb_tank_dly1_len) next_dly1 = 0;
        tank_dly1_ptr = next_dly1;
    } else {
        t_dly1 = rvb_process_delay_write_read(tank_dly1_buf, &tank_dly1_ptr, reverb_tank_dly1_len, t_ap1);
    }

    // Damping IIR filter (scaled per mode)
    float eff_damp = reverb_damp * reverb_damp_mult;
    if (eff_damp > 0.95f) eff_damp = 0.95f;
    if (eff_damp < 0.01f) eff_damp = 0.01f;
    tank_damp_filter = (1.0f - eff_damp) * t_dly1 + eff_damp * tank_damp_filter;

    float t_ap2 = rvb_process_allpass(tank_ap2_buf, &tank_ap2_ptr, reverb_tank_ap2_len, tank_damp_filter, reverb_tank_ap2_coeff);
    float t_dly2 = rvb_process_delay_write_read(tank_dly2_buf, &tank_dly2_ptr, reverb_tank_dly2_len, t_ap2);

    // High-Pass De-Mud Filter & DC Blocker in Tank Feedback Path
    tank_hp_filter += reverb_hp_coeff * (t_dly2 - tank_hp_filter);
    tank_fb_out = t_dly2 - tank_hp_filter;

    // 5. Stereo Taps with Mode-Specific Offsets & Spring Flutter (Properly gain-balanced at 0.5x)
    uint16_t tap1_off = reverb_tap1_offset;
    uint16_t tap2_off = reverb_tap2_offset;
    if (reverb_is_spring) {
        // Periodic flutter perturbation (~6.5 Hz) simulating mechanical spring dispersion/boing
        reverb_spring_count++;
        if (reverb_spring_count >= 6784) reverb_spring_count = 0;
        int16_t flutter = (reverb_spring_count < 3392) ? (reverb_spring_count >> 8) : ((6784 - reverb_spring_count) >> 8);
        tap1_off += flutter;
        tap2_off += (13 - flutter);
    }

    float wetL = 0.5f * (rvb_read_delay_tap(tank_dly1_buf, tank_dly1_ptr, reverb_tank_dly1_len, tap1_off) +
                         rvb_read_delay_tap(tank_dly2_buf, tank_dly2_ptr, reverb_tank_dly2_len, tap2_off));

    float wetR = 0.5f * (rvb_read_delay_tap(tank_dly1_buf, tank_dly1_ptr, reverb_tank_dly1_len, reverb_tap3_offset) -
                         rvb_read_delay_tap(tank_dly2_buf, tank_dly2_ptr, reverb_tank_dly2_len, reverb_tap4_offset));

    *outL = (1.0f - reverb_wet) * inL + reverb_wet * wetL;
    *outR = (1.0f - reverb_wet) * inR + reverb_wet * wetR;
}

#ifdef __cplusplus
}
#endif

#endif /* __REVERB_H__ */

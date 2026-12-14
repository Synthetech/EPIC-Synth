/**
 ******************************************************************************
 * File Name          : delay.h
 * Description        : Multi-mode Delay FX header for BeepySynth Pro H523.
 *                      Includes Single, Ping-Pong, Dual Tap, and Space Echo modes.
 *                      All inner-loop sample-rate math functions are defined static inline
 *                      adhering to DSP Rule #1.
 ******************************************************************************
 */

#ifndef __DELAY_H
#define __DELAY_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include <stdbool.h>
#include <math.h>
#include "main.h"

/*--------------------- Global Defines ------------------------ */
#define DELAYLINE_LEN           66150   // 1.5s buffer at 44.1kHz (66150 samples * 2 bytes = ~132KB, leaves 60KB heap on hardware)
#define DELAY                   16537   // default 375ms
#define MIN_DELAY               250     // min delay in samples (~5.6ms)
#define PP_HALF                 33075   // half buffer for Ping-Pong stereo channels (750ms max per channel)
#define INIT_FEEDB              0.3f
#define INIT_WET                0.7f

typedef enum {
    STATE_NORMAL,
    STATE_FADING_OUT,
    STATE_FADING_IN
} DelayFadeState_t;

/* State variables exported for static inline sample loop access */
extern int16_t   delayline[DELAYLINE_LEN + 2];
extern int16_t*  readpos;
extern int16_t*  writepos;
extern int16_t*  writepos_L;
extern int16_t*  writepos_R;
extern uint32_t  delay_shift;
extern float     delay_coeff_a1;
extern float     old_dy;
extern float     old_dy_L;
extern float     old_dy_R;
extern float     delay_hp_x;
extern float     delay_hp_y;
extern float     delay_hp_x_L;
extern float     delay_hp_y_L;
extern float     delay_hp_x_R;
extern float     delay_hp_y_R;
extern float     delay_fdb;
extern float     delay_wet;
extern float     Ldelay;
extern float     Rdelay;
extern uint16_t  delOffset;
extern uint16_t  pending_delOffset;
extern uint32_t  last_delOffset_change_time;
extern uint8_t   delayON;
extern uint8_t   delay_mode;
extern float     flutter_depth;
extern float     flutter_phase;
extern float     smoothed_shift;
extern float     current_wet_R;
extern uint16_t  active_offset;
extern uint16_t  last_delOffset;
extern DelayFadeState_t del_fade_state;

/* Control-rate function prototypes */
void Delay_init(void);
void Delay_clean(void);
void Delay_switch(uint8_t val);
void Delay_time_set(uint8_t val);
void DelayFeedback_set(uint8_t val);
void DelayWet_set(uint8_t val);
void delOffset_set(uint16_t val);
void Delay_Mode_set(uint8_t val);
void Delay_Flutter_set(uint8_t val);
void Delay_sync_params(void);

/*-------------------------------------------------------------------------------------------*/
/* Static inline DSP functions (Rule #1: zero function calls in inner loop)                   */
/*-------------------------------------------------------------------------------------------*/

static inline float get_delay_sample(int offset)
{
    int wp = (int)(writepos - delayline);
    if (wp < 0 || wp >= DELAYLINE_LEN) wp = 0;
    int read_idx = (wp - offset) % DELAYLINE_LEN;
    if (read_idx < 0) read_idx += DELAYLINE_LEN;
    return (float)delayline[read_idx] * 0.000030517578125f; // 1.0f / 32767.0f
}

static inline float get_interpolated_sample(float offset)
{
    if (offset < 0.0f) offset = 0.0f;
    int int_d = (int)offset;
    float frac_d = offset - (float)int_d;
    float s1 = get_delay_sample(int_d);
    float s2 = get_delay_sample(int_d + 1);
    return s1 + frac_d * (s2 - s1);
}

static inline float get_delay_sample_PP_L(int offset)
{
    int wp = (int)(writepos_L - delayline);
    if (wp < 0 || wp >= PP_HALF) wp = 0;
    int read_idx = (wp - offset) % PP_HALF;
    if (read_idx < 0) read_idx += PP_HALF;
    return (float)delayline[read_idx] * 0.000030517578125f;
}

static inline float get_interpolated_sample_PP_L(float offset)
{
    if (offset < 0.0f) offset = 0.0f;
    int int_d = (int)offset;
    float frac_d = offset - (float)int_d;
    float s1 = get_delay_sample_PP_L(int_d);
    float s2 = get_delay_sample_PP_L(int_d + 1);
    return s1 + frac_d * (s2 - s1);
}

static inline float get_delay_sample_PP_R(int offset)
{
    int wp = (int)(writepos_R - (delayline + PP_HALF));
    if (wp < 0 || wp >= PP_HALF) wp = 0;
    int read_idx = (wp - offset) % PP_HALF;
    if (read_idx < 0) read_idx += PP_HALF;
    return (float)delayline[PP_HALF + read_idx] * 0.000030517578125f;
}

static inline float get_interpolated_sample_PP_R(float offset)
{
    if (offset < 0.0f) offset = 0.0f;
    int int_d = (int)offset;
    float frac_d = offset - (float)int_d;
    float s1 = get_delay_sample_PP_R(int_d);
    float s2 = get_delay_sample_PP_R(int_d + 1);
    return s1 + frac_d * (s2 - s1);
}

static inline float tape_saturate(float in)
{
    return in / (1.0f + fabsf(in));
}

static inline void Delay_compute(float dry_L, float dry_R)
{
    float x = 0.5f * (dry_L + dry_R);
    float flutter = 0.0f;
    if (delay_mode >= 3) { // Process Wow & Flutter LFO ONLY for Space Echo modes
        flutter_phase += 0.000079365f; // ~3.5 Hz / 44100.0f
        if (flutter_phase >= 1.0f) {
            flutter_phase -= 1.0f;
        }
        flutter = sinf(flutter_phase * 6.2831853f) * flutter_depth;
    }

    float out_L = 0.0f;
    float out_R = 0.0f;

    if (delay_mode == 0) { // MODE 0: SINGLE MODE with stereo widening tap
        float read_sample = (float)(*readpos) * 0.000030517578125f;

        float dy = (1.0f - delay_coeff_a1) * read_sample + delay_coeff_a1 * old_dy;
        old_dy = dy;

        // 120Hz high-pass filter (subsonic/DC block)
        float hp_in = dy;
        float hp_out = 0.983f * (delay_hp_y + hp_in - delay_hp_x);
        delay_hp_x = hp_in;
        delay_hp_y = hp_out;

        float y = tape_saturate(x + delay_fdb * hp_out);

        *writepos = (int16_t)(y * 32767.0f);

        writepos++;
        readpos++;

        if ((writepos - delayline) >= DELAYLINE_LEN) writepos = delayline;
        if ((readpos - delayline) >= DELAYLINE_LEN)  readpos = delayline;

        out_L = y;

        if (delOffset != last_delOffset) {
            last_delOffset = delOffset;
            del_fade_state = STATE_FADING_OUT;
        }

        if (del_fade_state == STATE_FADING_OUT) {
            current_wet_R -= 0.01f;
            if (current_wet_R <= 0.0f) {
                current_wet_R = 0.0f;
                active_offset = delOffset;
                del_fade_state = STATE_FADING_IN;
            }
        } else if (del_fade_state == STATE_FADING_IN) {
            current_wet_R += 0.01f;
            if (current_wet_R >= delay_wet) {
                current_wet_R = delay_wet;
                del_fade_state = STATE_NORMAL;
            }
        } else {
            current_wet_R = delay_wet;
        }

        float write2_sample = get_delay_sample(active_offset);
        out_R = write2_sample;

        Ldelay = tape_saturate(dry_L + delay_wet * (out_L - x));
        Rdelay = tape_saturate(dry_R + current_wet_R * out_R);

    } else if (delay_mode == 1) { // MODE 1: ROLAND PING PONG (PNG)
        smoothed_shift += ((float)delay_shift - smoothed_shift) * 0.0005f;

        float sample_L = get_interpolated_sample_PP_L(smoothed_shift);
        float sample_R = get_interpolated_sample_PP_R(smoothed_shift);

        float dy_L = (1.0f - delay_coeff_a1) * sample_L + delay_coeff_a1 * old_dy_L;
        old_dy_L = dy_L;
        float dy_R = (1.0f - delay_coeff_a1) * sample_R + delay_coeff_a1 * old_dy_R;
        old_dy_R = dy_R;

        // 120Hz high-pass filter per channel (keeps low-end tight, prevents bass mud)
        float hp_in_L = dy_L;
        float hp_out_L = 0.983f * (delay_hp_y_L + hp_in_L - delay_hp_x_L);
        delay_hp_x_L = hp_in_L;
        delay_hp_y_L = hp_out_L;

        float hp_in_R = dy_R;
        float hp_out_R = 0.983f * (delay_hp_y_R + hp_in_R - delay_hp_x_R);
        delay_hp_x_R = hp_in_R;
        delay_hp_y_R = hp_out_R;

        float in_L = tape_saturate(x + delay_fdb * hp_out_R);
        float in_R = tape_saturate(delay_fdb * hp_out_L);

        *writepos_L = (int16_t)(in_L * 32767.0f);
        *writepos_R = (int16_t)(in_R * 32767.0f);

        writepos_L++;
        writepos_R++;
        if ((writepos_L - delayline) >= PP_HALF || writepos_L < delayline)              writepos_L = delayline;
        if ((writepos_R - (delayline + PP_HALF)) >= PP_HALF || writepos_R < (delayline + PP_HALF)) writepos_R = delayline + PP_HALF;

        float pan_width = 1.0f; // Default 100% hard stereo ping pong
        if (delOffset > 4) {
            pan_width = ((float)delOffset - 4.0f) / 6600.0f;
            if (pan_width > 1.0f) pan_width = 1.0f;
        }

        out_L = dy_L * (0.5f + 0.5f * pan_width) + dy_R * (0.5f - 0.5f * pan_width);
        out_R = dy_R * (0.5f + 0.5f * pan_width) + dy_L * (0.5f - 0.5f * pan_width);

        Ldelay = tape_saturate(dry_L + delay_wet * out_L);
        Rdelay = tape_saturate(dry_R + delay_wet * out_R);

    } else if (delay_mode == 2) { // MODE 2: ROLAND RHYTHMIC DUAL TAP (TAP)
        smoothed_shift += ((float)delay_shift - smoothed_shift) * 0.0005f;

        float sample_L = get_interpolated_sample_PP_L(smoothed_shift);
        float sample_R = get_interpolated_sample_PP_R(smoothed_shift * 0.75f);

        float dy_L = (1.0f - delay_coeff_a1) * sample_L + delay_coeff_a1 * old_dy_L;
        old_dy_L = dy_L;
        float dy_R = (1.0f - delay_coeff_a1) * sample_R + delay_coeff_a1 * old_dy_R;
        old_dy_R = dy_R;

        // 120Hz high-pass filter per channel
        float hp_in_L = dy_L;
        float hp_out_L = 0.983f * (delay_hp_y_L + hp_in_L - delay_hp_x_L);
        delay_hp_x_L = hp_in_L;
        delay_hp_y_L = hp_out_L;

        float hp_in_R = dy_R;
        float hp_out_R = 0.983f * (delay_hp_y_R + hp_in_R - delay_hp_x_R);
        delay_hp_x_R = hp_in_R;
        delay_hp_y_R = hp_out_R;

        float in_L = tape_saturate(x + delay_fdb * hp_out_R);
        float in_R = tape_saturate(x + delay_fdb * hp_out_L);

        *writepos_L = (int16_t)(in_L * 32767.0f);
        *writepos_R = (int16_t)(in_R * 32767.0f);

        writepos_L++;
        writepos_R++;
        if ((writepos_L - delayline) >= PP_HALF || writepos_L < delayline)              writepos_L = delayline;
        if ((writepos_R - (delayline + PP_HALF)) >= PP_HALF || writepos_R < (delayline + PP_HALF)) writepos_R = delayline + PP_HALF;

        float pan_width = 1.0f;
        if (delOffset > 4) {
            pan_width = ((float)delOffset - 4.0f) / 6600.0f;
            if (pan_width > 1.0f) pan_width = 1.0f;
        }

        out_L = dy_L * (0.5f + 0.5f * pan_width) + dy_R * (0.5f - 0.5f * pan_width);
        out_R = dy_R * (0.5f + 0.5f * pan_width) + dy_L * (0.5f - 0.5f * pan_width);

        Ldelay = tape_saturate(dry_L + delay_wet * out_L);
        Rdelay = tape_saturate(dry_R + delay_wet * out_R);

    } else { // MODES 3, 4, 5: SPACE ECHO (3 = SPACE 1, 4 = SPACE 2, 5 = SPACE 3)
        smoothed_shift += ((float)delay_shift - smoothed_shift) * 0.0005f;
        float base_offset = smoothed_shift;

        float off1 = base_offset + flutter;
        float off2 = base_offset * 1.45f + flutter * 1.45f;
        float off3 = base_offset * 2.15f + flutter * 2.15f;

        float h1 = get_interpolated_sample(off1);
        float h2 = get_interpolated_sample(off2);
        float h3 = get_interpolated_sample(off3);

        float head_mix_L = 0.0f;
        float head_mix_R = 0.0f;
        float feedback_tap = 0.0f;

        if (delay_mode == 3) { // SPACE 1 (Heads 1+2)
            head_mix_L = 0.85f * h1 + 0.45f * h2;
            head_mix_R = 0.45f * h1 + 0.85f * h2;
            feedback_tap = (h1 + h2) * 0.65f;
        } else if (delay_mode == 4) { // SPACE 2 (Heads 2+3)
            head_mix_L = 0.85f * h2 + 0.45f * h3;
            head_mix_R = 0.45f * h2 + 0.85f * h3;
            feedback_tap = (h2 + h3) * 0.65f;
        } else { // SPACE 3 (Heads 1+2+3)
            head_mix_L = h1 + 0.5f * h2;
            head_mix_R = 0.5f * h2 + h3;
            feedback_tap = (h1 + h2 + h3) * 0.55f;
        }

        float dy_L = (1.0f - delay_coeff_a1) * feedback_tap + delay_coeff_a1 * old_dy;
        old_dy = dy_L;

        float y_L = tape_saturate(x + delay_fdb * dy_L);

        *writepos = (int16_t)(y_L * 32767.0f);
        writepos++;
        if ((writepos - delayline) >= DELAYLINE_LEN || writepos < delayline) {
            writepos = delayline;
        }

        int roff = (int)delay_shift % DELAYLINE_LEN;
        readpos = writepos - roff;
        if (readpos < delayline) {
            readpos += DELAYLINE_LEN;
        }

        out_L = head_mix_L;
        out_R = head_mix_R;

        Ldelay = tape_saturate(dry_L + delay_wet * out_L);
        Rdelay = tape_saturate(dry_R + delay_wet * out_R);
    }
}

#ifdef __cplusplus
}
#endif

#endif /* __DELAY_H */

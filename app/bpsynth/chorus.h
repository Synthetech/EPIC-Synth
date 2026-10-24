/**
 ******************************************************************************
 * @file    chorus.h
 * @brief   Roland Dimension/Super Chorus DSP Effect for STM32H523.
 *          All inner-loop sample-rate math functions are defined static inline
 *          adhering to DSP Rule #1.
 ******************************************************************************
 */

#ifndef __CHORUS_H__
#define __CHORUS_H__

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include <stdbool.h>
#include <math.h>
#include "sinetable.h"

#define CHORUS_SAMPLERATE 44100.0f

// Power-of-2 delay buffer length for 1-cycle bitwise masking (& 2047)
#define CHORUS_BUF_LEN 2048
#define CHORUS_MASK    2047

// Exported Globals
extern uint8_t chorusON;
extern float chorus_rate;
extern float chorus_depth;
extern float chorus_wet;

extern int16_t chorus_bufL[CHORUS_BUF_LEN];
extern int16_t chorus_bufR[CHORUS_BUF_LEN];
extern uint16_t chorus_write_ptr;
extern float chorus_lfo_phase;

// Control Functions
void Chorus_init(void);
void Chorus_clean(void);
void Chorus_switch(uint8_t val);
void Chorus_rate_set(uint8_t val);
void Chorus_depth_set(uint8_t val);
void Chorus_wet_set(uint8_t val);
void Chorus_sync_params(void);

// --- Fast Static Inline Roland BBD Chorus DSP Loop (DSP Rule #1) ---

static inline float cho_int16_to_float(int16_t val) {
    return (float)val * 0.000030517578125f;
}

static inline int16_t cho_float_to_int16(float val) {
    if (val > 1.0f) val = 1.0f;
    if (val < -1.0f) val = -1.0f;
    return (int16_t)(val * 32767.0f);
}

static inline float cho_read_delay_interp(const int16_t *buf, uint16_t write_ptr, float delay_samples) {
    if (isnan(delay_samples) || isinf(delay_samples) || delay_samples < 1.0f) delay_samples = 1.0f;
    if (delay_samples > (float)(CHORUS_BUF_LEN - 2)) delay_samples = (float)(CHORUS_BUF_LEN - 2);

    float read_pos = (float)write_ptr - delay_samples;
    if (read_pos < 0.0f) read_pos += (float)CHORUS_BUF_LEN;
    if (read_pos >= (float)CHORUS_BUF_LEN) read_pos -= (float)CHORUS_BUF_LEN;
    if (isnan(read_pos) || isinf(read_pos) || read_pos < 0.0f || read_pos >= (float)CHORUS_BUF_LEN) {
        read_pos = 0.0f;
    }

    int i0 = (int)read_pos & CHORUS_MASK;
    int i1 = (i0 + 1) & CHORUS_MASK;
    float frac = read_pos - (float)i0;

    float s0 = cho_int16_to_float(buf[i0]);
    float s1 = cho_int16_to_float(buf[i1]);

    return s0 + frac * (s1 - s0);
}

static inline void Chorus_compute(float inL, float inR, float *outL, float *outR) {
    if (!chorusON) {
        *outL = inL;
        *outR = inR;
        return;
    }

    // 1. Write current input samples to 16-bit delay line buffers in SRAM2
    chorus_bufL[chorus_write_ptr] = cho_float_to_int16(inL);
    chorus_bufR[chorus_write_ptr] = cho_float_to_int16(inR);

    // 2. Advance LFO phase (sine modulation at 44.1kHz sample rate)
    chorus_lfo_phase += _2PI * chorus_rate * (1.0f / CHORUS_SAMPLERATE);
    if (chorus_lfo_phase >= _2PI) chorus_lfo_phase -= _2PI;

    // 3. Fast table-lookup LFOs (0 calls to sinf!)
    int idx = (int)(ALPHA * chorus_lfo_phase);
    float lfoL = sinetable[idx & 1023];
    float lfoR = -lfoL; // 180-deg out of phase for stereo width

    // Center delay = 12ms (529.2 samples at 44.1kHz)
    // Modulation depth = up to 4ms (176.4 samples at 44.1kHz)
    float dly_samplesL = 529.2f + lfoL * chorus_depth * 176.4f;
    float dly_samplesR = 529.2f + lfoR * chorus_depth * 176.4f;

    // 4. Sub-sample linear fractional delay read
    float wetL = cho_read_delay_interp(chorus_bufL, chorus_write_ptr, dly_samplesL);
    float wetR = cho_read_delay_interp(chorus_bufR, chorus_write_ptr, dly_samplesR);

    // Advance buffer write pointer (1-cycle bitwise mask)
    chorus_write_ptr = (chorus_write_ptr + 1) & CHORUS_MASK;

    // 5. Mix wet chorus with dry input signal
    *outL = (1.0f - 0.5f * chorus_wet) * inL + chorus_wet * wetL;
    *outR = (1.0f - 0.5f * chorus_wet) * inR + chorus_wet * wetR;
}

#ifdef __cplusplus
}
#endif

#endif /* __CHORUS_H__ */

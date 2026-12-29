#pragma GCC optimize ("O3")
#include "audio_engine.h"
#include "synth_params.h"
#include "sinetable.h"
#include "delay.h"
#include "chorus.h"
#include "phaser.h"
#include "reverb.h"
#include "ringmod.h"
#include "gater.h"
#include "midi_sysex.h"
#include "arp.h"
#include "seq.h"
#include "i2s.h"
#ifndef FM1_HOST_TEST
#include "fm1.h"
#define EPIC2_DSP_CODE FM1_AUDIO_CODE
#define EPIC2_DSP_DATA FM1_AUDIO_DATA
#else
#define EPIC2_DSP_CODE
#define EPIC2_DSP_DATA
#endif
// #include <stdio.h>
#include <string.h>
#include <math.h>

#define AUDIO_BUFF_SIZE 2000
__attribute__((aligned(32))) static uint16_t audio_buffer[AUDIO_BUFF_SIZE];

// Block-rate PWM LFO state (advances once per half-buffer at ~88 Hz)
static float pwm_lfo_phase = 0.0f;
volatile float ui_live_pwm_duty = 0.5f;
static int ui_glide_voice = -1;
static float ui_glide_start_note = 0.0f;
volatile float ui_live_glide_prog = -1.0f;
volatile int ui_live_glide_dir = 1;
static int ui_env_voice = -1;
volatile float ui_live_amp_pos = -1.0f;
volatile float ui_live_flt_pos = -1.0f;
volatile float ui_live_pan_pos = -2.0f;
volatile int ui_live_pan_dir = 1;
volatile float ui_live_pan_lfo_phase = 0.0f;
volatile float ui_live_flt_lfo_phase = 0.0f;
volatile float ui_live_vibr_lfo_phase = 0.0f;
volatile float ui_live_trem_lfo_phase = 0.0f;
volatile uint32_t ui_live_note_roll_cnt = 0;
volatile float ui_live_pitch_pos = -1.0f;
volatile float ui_live_vibr_asr_pos = -1.0f;
volatile float ui_live_trem_asr_pos = -1.0f;
volatile float ui_live_flt_asr_pos  = -1.0f;
volatile float ui_live_vibr_speed_mod = 1.0f;
volatile float ui_live_trem_speed_mod = 1.0f;
volatile float ui_live_flt_speed_mod  = 1.0f;
volatile float ui_live_vibr_depth_mod = 1.0f;
volatile float ui_live_trem_depth_mod = 1.0f;
volatile float ui_live_flt_depth_mod  = 1.0f;
volatile int ui_live_max_voices = 6;
volatile int ui_live_active_voices = 0;

volatile bool tone_active = false;
volatile uint8_t last_midi_status = 0;
volatile uint8_t last_midi_note = 0;
volatile uint8_t last_midi_vel = 0;
volatile bool midi_rx_event = false;
volatile float pitch_bend_factor = 1.0f;
volatile float pitch_bend_target = 1.0f;
volatile float pitch_wheel_norm = 0.0f;
volatile float pitch_wheel_val = 0.0f;
extern volatile bool screen_dirty;

void audio_pitch_bend(uint8_t lsb, uint8_t msb) {
    uint16_t pBendVal = (((uint16_t)(msb & 0x7F)) << 7) | (lsb & 0x7F);
    float mapPitch = (float)pBendVal - 8192.0f;
    float semiPitch = mapPitch / 8192.0f;
    float adjSemiPitch = semiPitch * (float)pitch_bend_range;
    pitch_bend_target = exp2f(adjSemiPitch / 12.0f);
    pitch_wheel_norm = semiPitch;
}

#define MIDI_QUEUE_SIZE 64
static volatile MidiEvent_t midi_queue[MIDI_QUEUE_SIZE];
static volatile uint8_t midi_q_head = 0;
static volatile uint8_t midi_q_tail = 0;

void midi_queue_push(uint8_t status, uint8_t note, uint8_t vel) {
    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    uint8_t next = (midi_q_head + 1) & (MIDI_QUEUE_SIZE - 1);
    if (next != midi_q_tail) {
        midi_queue[midi_q_head].status = status;
        midi_queue[midi_q_head].note = note;
        midi_queue[midi_q_head].vel = vel;
        midi_q_head = next;
    }
    __set_PRIMASK(primask);
}

bool midi_queue_pop(MidiEvent_t *evt) {
    if (midi_q_head == midi_q_tail) return false;
    *evt = midi_queue[midi_q_tail];
    midi_q_tail = (midi_q_tail + 1) & (MIDI_QUEUE_SIZE - 1);
    return true;
}

extern void process_midi_cc(uint8_t cc, uint8_t val);

void midi_dispatch_message(uint8_t status, uint8_t note, uint8_t vel) {
    if (MidiSync_LCD == 1 && (status == 0xF8 || status == 0xFA || status == 0xFB || status == 0xFC)) {
        midiClock = false;
        return;
    }
    if (status == 0xF8) { /* MIDI Realtime Clock (24 PPQN) */
        midiClock = true;
        last_clock_tick_time = HAL_GetTick();
        extern volatile uint8_t gater_midiTicks;
        gater_midiTicks++;
        arp_midiTicks++;
        seq_midiTicks++;
        return;
    }
    if (status == 0xFA) { /* MIDI Realtime Start */
        midiClock = true;
        last_clock_tick_time = HAL_GetTick();
        gater_step = 0;
        extern volatile uint8_t gater_midiTicks;
        gater_midiTicks = 0;
        arp_reset_clock();
        seq_reset_clock();
        return;
    }
    if (status == 0xFB) { /* MIDI Realtime Continue */
        midiClock = true;
        last_clock_tick_time = HAL_GetTick();
        return;
    }
    if (status == 0xFC) { /* MIDI Realtime Stop */
        midiClock = false;
        return;
    }
    uint8_t msg_type = status & 0xF0;
    uint8_t ch = status & 0x0F;

    // Filter by MIDI RX Channel if set to 1..16 (0 = OMNI)
    if (MidiRxCh_LCD > 0 && ch != (MidiRxCh_LCD - 1)) {
        return;
    }

    if (handle_seq_midi_note(status, note, vel)) {
        return;
    }
    if (msg_type == 0x90) { // Note On
        if (vel > 0) {
            if (ArpSw_LCD > 0) {
                arp_note_on(note, vel);
            } else {
                audio_note_on(note, vel);
            }
        } else {
            if (ArpSw_LCD > 0) {
                arp_note_off(note);
            } else {
                audio_note_off(note);
            }
        }
    } else if (msg_type == 0x80) { // Note Off
        if (ArpSw_LCD > 0) {
            arp_note_off(note);
        } else {
            audio_note_off(note);
        }
    } else if (msg_type == 0xB0) { // Control Change (CC)
        process_midi_cc(note, vel);
    } else if (msg_type == 0xC0) { // Program Change (PC)
        uint8_t slot = note & 0x7F;
        if (slot < TOTAL_PRESETS_PER_BANK) {
            arp_stop();
            audio_all_notes_off();
            pending_preset_dump.bank = activePresetBank;
            pending_preset_dump.slot = slot;
            pending_preset_dump.send_dump = false;
            pending_preset_dump.pending = true;
        }
    } else if (msg_type == 0xE0) { // Pitch Bend
        audio_pitch_bend(note, vel);
    }
}

enum { ENV_ATTACK = 0, ENV_DECAY, ENV_SUSTAIN, ENV_RELEASE, ENV_DONE };

typedef struct {
    float attackRate;
    float decayRate;
    float sustainLevel;
    float releaseRate;
    float value;
    float target;
    int state;
} ADSR_t;

typedef enum {
    ASR_IDLE = 0,
    ASR_ATTACK,
    ASR_SUSTAIN,
    ASR_RELEASE,
    ASR_HOLD_RELEASE
} ASRState_t;

typedef struct {
    ASRState_t state;
    float value;
    float attack_step;
    float release_step;
    float sustain_level;
} ASR_t;

static void ASR_init(ASR_t *env) {
    env->state = ASR_IDLE;
    env->value = 0.0f;
    env->attack_step = 0.1f;
    env->release_step = 0.1f;
    env->sustain_level = 1.0f;
}

static void ASR_keyOn(ASR_t *env, bool invert) {
    env->value = invert ? 1.0f : 0.0f;
    env->state = ASR_ATTACK;
}

static void ASR_keyOff(ASR_t *env, uint8_t release_val) {
    if (release_val == 0) {
        env->state = ASR_HOLD_RELEASE;
    } else {
        env->state = ASR_RELEASE;
    }
}

static inline float ASR_computeSample(ASR_t* eg, bool invert) {
    if (eg->state == ASR_IDLE) {
        eg->value = invert ? 1.0f : 0.0f;
        return eg->value;
    }
    if (eg->state == ASR_HOLD_RELEASE) {
        return eg->value;
    }

    if (eg->state == ASR_ATTACK) {
        if (invert) {
            eg->value -= eg->attack_step;
            if (eg->value <= eg->sustain_level) {
                eg->value = eg->sustain_level;
                eg->state = ASR_SUSTAIN;
            }
        } else {
            eg->value += eg->attack_step;
            if (eg->value >= eg->sustain_level) {
                eg->value = eg->sustain_level;
                eg->state = ASR_SUSTAIN;
            }
        }
    } else if (eg->state == ASR_SUSTAIN) {
        eg->value = eg->sustain_level;
    } else if (eg->state == ASR_RELEASE) {
        if (eg->release_step <= 0.0f) {
            eg->state = ASR_HOLD_RELEASE;
            return eg->value;
        }
        if (invert) {
            eg->value += eg->release_step;
            if (eg->value >= 1.0f) {
                eg->value = 1.0f;
                eg->state = ASR_IDLE;
            }
        } else {
            eg->value -= eg->release_step;
            if (eg->value <= 0.0f) {
                eg->value = 0.0f;
                eg->state = ASR_IDLE;
            }
        }
    }
    return eg->value;
}

// 256-point lookup table for fast LFO sine evaluation with zero latency
EPIC2_DSP_DATA static float lfo_sine_table[256] = {0};
EPIC2_DSP_DATA static float lfo_freq_table[128] = {0};
EPIC2_DSP_DATA static float exp2_lfo_table[256] = {0};
static bool lfo_table_initialized = false;

static inline float fast_exp2_lfo(float x) {
    if (x <= -3.5f) return 0.0883883f;
    if (x >= 3.5f) return 11.3137f;
    float norm = (x + 3.5f) * (255.0f / 7.0f);
    int idx = (int)norm;
    float frac = norm - (float)idx;
    if (idx >= 255) return exp2_lfo_table[255];
    return exp2_lfo_table[idx] + frac * (exp2_lfo_table[idx + 1] - exp2_lfo_table[idx]);
}

static void init_lfo_tables(void) {
    if (lfo_table_initialized) return;
    for (int i = 0; i < 256; i++) {
        lfo_sine_table[i] = sinf(((float)i / 256.0f) * 6.283185307f);
    }
    for (int i = 0; i < 128; i++) {
        float x = (float)i / 127.0f;
        // Quadratic audio taper: 0.05 Hz (20s period) at 0, 12.2 Hz at 64, 48.0 Hz (doubled top speed) at 127
        lfo_freq_table[i] = 0.05f + 47.95f * (x * x);
    }
    for (int i = 0; i < 256; i++) {
        float x = -3.5f + 7.0f * ((float)i / 255.0f);
        exp2_lfo_table[i] = exp2f(x);
    }
    lfo_table_initialized = true;
}

static inline float lfo_speed_to_hz(int speed_val) {
    if (!lfo_table_initialized) init_lfo_tables();
    if (speed_val < 0) speed_val = 0;
    if (speed_val > 127) speed_val = 127;
    return lfo_freq_table[speed_val];
}

static float seq_phase = 0.0f;

void seq_reset_clock_phase(void) {
    seq_phase = 0.0f;
}

void seq_trigger_clock_now(void) {
    seq_phase = 1.0f;
}

// Fast XorShift 32-bit PRNG for S&H Random waveform
static inline float lfo_random_val(uint32_t *seed) {
    *seed ^= *seed << 13;
    *seed ^= *seed >> 17;
    *seed ^= *seed << 5;
    return ((float)(*seed & 0xFFFF) / 32767.5f) - 1.0f;
}

static inline float compute_lfo_sample(int wave, float phase, uint8_t *snh_state, float *snh_val, uint32_t *rng_seed) {
    switch (wave) {
        case 0: // TRIANGLE
            return (phase < 0.5f) ? (4.0f * phase - 1.0f) : (3.0f - 4.0f * phase);
        case 1: // SINE
            return lfo_sine_table[(uint8_t)(phase * 256.0f)];
        case 2: // SAW UP
            return 2.0f * phase - 1.0f;
        case 3: // SAW DOWN
            return 1.0f - 2.0f * phase;
        case 4: // SQUARE
            return (phase < 0.5f) ? 1.0f : -1.0f;
        case 5: // RANDOM (S&H)
            if (phase < 0.5f && !(*snh_state)) {
                *snh_val = lfo_random_val(rng_seed);
                *snh_state = 1;
            } else if (phase >= 0.5f && *snh_state) {
                *snh_val = lfo_random_val(rng_seed);
                *snh_state = 0;
            }
            return *snh_val;
        default:
            return 0.0f;
    }
}

// Global LFO states
static float vibr_lfo_phase = 0.0f;
static uint8_t vibr_snh_state = 0;
static float vibr_snh_val = 0.0f;
static uint32_t vibr_rng_seed = 0x12345678;

static float trem_lfo_phase = 0.0f;
static uint8_t trem_snh_state = 0;
static float trem_snh_val = 0.0f;
static uint32_t trem_rng_seed = 0x87654321;
static float trem_lfo_smoothed = 0.0f;

static float flt_lfo_phase = 0.0f;
static uint8_t flt_snh_state = 0;
static float flt_snh_val = 0.0f;
static uint32_t flt_rng_seed = 0x9ABCDEF0;

static float pan_lfo_phase = 0.0f;
static float pan_pingpong_val = -1.0f;

static float fscale(float originalMin, float originalMax, float newBegin, float newEnd, float inputValue, float curve) {
    if (inputValue < originalMin) inputValue = originalMin;
    if (inputValue > originalMax) inputValue = originalMax;
    if (curve > 10.0f) curve = 10.0f;
    if (curve < -10.0f) curve = -10.0f;
    curve = powf(10.0f, curve * -0.1f);

    float originalRange = originalMax - originalMin;
    float newRange = newEnd - newBegin;
    float normalized = (inputValue - originalMin) / originalRange;
    return (powf(normalized, curve) * newRange) + newBegin;
}

#define SAMPLERATE 44100.0f
#define ENVELOPE_UPDATE_RATE (SAMPLERATE / 500.0f) // 88.2 Hz (once per half-buffer)

// Sample-rate envelope settings (for Amplitude Envelope)
static void ADSR_set_params(ADSR_t* env, int atk, int dec, int sus, int rel) {
    float atkTime = fscale(0.0f, 127.0f, 0.0f, 10.0f, (float)atk, -3.0f) + 0.001f;
    float decTime = fscale(0.0f, 127.0f, 0.0f, 5.0f, (float)dec, -3.0f) + 0.001f;
    float relTime = fscale(0.0f, 127.0f, 0.0f, 6.65f, (float)rel, -3.0f) + 0.001f;
    if (relTime < 0.004f) relTime = 0.004f;

    env->attackRate = 1.386294f / (atkTime * SAMPLERATE);
    env->decayRate = 3.0f / (decTime * SAMPLERATE);
    env->sustainLevel = (float)sus / 127.0f;
    env->releaseRate = 1.0f / (relTime * SAMPLERATE);
}

// Block-rate envelope settings (for Filter Envelope)
static void ADSR_set_block_params(ADSR_t* env, int atk, int dec, int sus, int rel) {
    float atkTime = fscale(0.0f, 127.0f, 0.0f, 10.0f, (float)atk, -3.0f) + 0.001f;
    float decTime = fscale(0.0f, 127.0f, 0.0f, 5.0f, (float)dec, -3.0f) + 0.001f;
    float relTime = fscale(0.0f, 127.0f, 0.0f, 5.0f, (float)rel, -3.0f) + 0.001f;
    if (relTime < 0.004f) relTime = 0.004f;

    env->attackRate = 1.386294f / (atkTime * ENVELOPE_UPDATE_RATE);
    env->decayRate = 3.0f / (decTime * ENVELOPE_UPDATE_RATE);
    env->sustainLevel = (float)sus / 127.0f;
    env->releaseRate = 1.0f / (relTime * ENVELOPE_UPDATE_RATE);
}

// Pre-cached global envelope rates (updated only on parameter change to eliminate powf() bursts in audio ISR)
static float g_amp_attackRate = 0.01f;
static float g_amp_decayRate = 0.01f;
static float g_amp_sustainLevel = 1.0f;
static float g_amp_releaseRate = 0.01f;

static float g_flt_attackRate = 0.01f;
static float g_flt_decayRate = 0.01f;
static float g_flt_sustainLevel = 1.0f;
static float g_flt_releaseRate = 0.01f;

static float g_seq_amp_releaseRate = 0.01f;
static float g_seq_flt_releaseRate = 0.01f;

static float g_pitch_attackRate = 0.01f;
static float g_pitch_decayRate = 0.01f;
static float g_pitch_sustainLevel = 1.0f;

static void update_global_envelope_rates(void) {
    float atkTime = fscale(0.0f, 127.0f, 0.0f, 10.0f, (float)amp_atk, -3.0f) + 0.001f;
    float decTime = fscale(0.0f, 127.0f, 0.0f, 5.0f, (float)amp_dec, -3.0f) + 0.001f;
    float relTime = fscale(0.0f, 127.0f, 0.0f, 6.65f, (float)amp_rel, -3.0f) + 0.001f;
    if (relTime < 0.004f) relTime = 0.004f;

    g_amp_attackRate = 1.386294f / (atkTime * SAMPLERATE);
    g_amp_decayRate = 3.0f / (decTime * SAMPLERATE);
    g_amp_sustainLevel = (float)amp_sus / 127.0f;
    g_amp_releaseRate = 1.0f / (relTime * SAMPLERATE);

    float f_atkTime = fscale(0.0f, 127.0f, 0.0f, 10.0f, (float)flt_atk, -3.0f) + 0.001f;
    float f_decTime = fscale(0.0f, 127.0f, 0.0f, 5.0f, (float)flt_dec, -3.0f) + 0.001f;
    float f_relTime = fscale(0.0f, 127.0f, 0.0f, 5.0f, (float)flt_rel, -3.0f) + 0.001f;
    if (f_relTime < 0.004f) f_relTime = 0.004f;

    g_flt_attackRate = 1.386294f / (f_atkTime * ENVELOPE_UPDATE_RATE);
    g_flt_decayRate = 3.0f / (f_decTime * ENVELOPE_UPDATE_RATE);
    g_flt_sustainLevel = (float)flt_sus / 127.0f;
    g_flt_releaseRate = 1.0f / (f_relTime * ENVELOPE_UPDATE_RATE);

    float seqRelTime = fscale(0.0f, 127.0f, 0.0f, 5.0f, 5.0f, -3.0f) + 0.001f;
    if (seqRelTime < 0.004f) seqRelTime = 0.004f;
    g_seq_amp_releaseRate = 1.0f / (seqRelTime * SAMPLERATE);
    g_seq_flt_releaseRate = 1.0f / (seqRelTime * ENVELOPE_UPDATE_RATE);

    float p_atkTime = fscale(0.0f, 127.0f, 0.0f, 10.0f, (float)pitch_atk, -3.0f) + 0.001f;
    float p_decTime = fscale(0.0f, 127.0f, 0.0f, 5.0f, (float)pitch_dec, -3.0f) + 0.001f;
    g_pitch_attackRate = 1.386294f / (p_atkTime * ENVELOPE_UPDATE_RATE);
    g_pitch_decayRate = 3.0f / (p_decTime * ENVELOPE_UPDATE_RATE);
    g_pitch_sustainLevel = (float)pitch_sus / 127.0f;
}

static inline float ADSR_computeSample(ADSR_t *env) {
    switch (env->state) {
        case ENV_ATTACK:
            env->value += env->attackRate * (1.33333f - env->value);
            if (env->value >= env->target) {
                env->value = env->target;
                env->target = env->sustainLevel;
                env->state = ENV_DECAY;
            }
            break;
        case ENV_DECAY:
            if (env->value > env->sustainLevel) {
                env->value += env->decayRate * (env->sustainLevel - env->value);
                if (env->value <= env->sustainLevel) {
                    env->value = env->sustainLevel;
                    env->state = ENV_SUSTAIN;
                }
            } else {
                env->state = ENV_SUSTAIN;
                env->value += 0.005f * (env->sustainLevel - env->value);
            }
            break;
        case ENV_SUSTAIN:
            env->value += 0.005f * (env->sustainLevel - env->value);
            break;
        case ENV_RELEASE:
            env->value += env->releaseRate * (-0.5873f - env->value);
            if (env->value <= 0.0f) {
                env->value = 0.0f;
                env->state = ENV_DONE;
            }
            break;
        case ENV_DONE:
        default:
            env->value = 0.0f;
            break;
    }
    return env->value;
}

static inline float ui_fast_neg_ln(float x) {
    if (x <= 0.02f) return 3.912f;
    if (x >= 1.0f) return 0.0f;
    union { float f; uint32_t u; } v = { x };
    int e = (int)((v.u >> 23) & 0xFFU) - 127;
    v.u = (v.u & 0x007FFFFFU) | 0x3F800000U;
    float m = v.f - 1.0f;
    float ln_m = m * (1.0f - m * (0.5f - m * 0.3333333f));
    return -((float)e * 0.6931472f + ln_m);
}

static inline float ui_calc_env_pos(const ADSR_t *env, bool has_rel, int *prev_state, float *rel_start) {
    int st = env->state;
    float pos = -1.0f;
    switch (st) {
        case ENV_ATTACK: {
            float u = env->value;
            if (u < 0.0f) u = 0.0f;
            if (u > 1.0f) u = 1.0f;
            pos = u;
            break;
        }
        case ENV_DECAY: {
            float denom = 1.0f - env->sustainLevel;
            float u_exp = (denom > 0.01f) ? ((1.0f - env->value) / denom) : 1.0f;
            if (u_exp >= 0.98f) {
                pos = 2.5f;
            } else {
                if (u_exp < 0.0f) u_exp = 0.0f;
                /* Invert exponential RC decay (1 - u_exp = e^-kt) so visual travel is constant-speed */
                float u = ui_fast_neg_ln(1.0f - u_exp) * (1.0f / 3.912f); /* ln(0.02) = -3.912 */
                if (u > 1.0f) u = 1.0f;
                pos = 1.0f + u;
            }
            break;
        }
        case ENV_SUSTAIN:
            pos = 2.5f;
            break;
        case ENV_RELEASE: {
            if (!has_rel) {
                pos = -1.0f;
                break;
            }
            if (*prev_state != ENV_RELEASE) {
                *rel_start = (env->value > 0.02f) ? env->value : 0.02f;
            }
            float ratio = env->value / (*rel_start);
            if (ratio <= 0.02f) {
                pos = 4.0f;
            } else {
                if (ratio > 1.0f) ratio = 1.0f;
                float u = ui_fast_neg_ln(ratio) * (1.0f / 3.912f);
                if (u > 1.0f) u = 1.0f;
                pos = 3.0f + u;
            }
            break;
        }
        default:
            pos = -1.0f;
            break;
    }
    *prev_state = st;
    return pos;
}

static inline float ui_calc_asr_pos(const ASR_t *eg, bool invert) {
    if (eg->state == ASR_IDLE || eg->state == ASR_HOLD_RELEASE) return -1.0f;
    if (eg->state == ASR_ATTACK) {
        float denom = invert ? (1.0f - eg->sustain_level) : eg->sustain_level;
        float u = (denom > 0.01f) ? ((invert ? (1.0f - eg->value) : eg->value) / denom) : 1.0f;
        if (u < 0.0f) u = 0.0f;
        if (u > 1.0f) u = 1.0f;
        return u;
    }
    if (eg->state == ASR_SUSTAIN) return 2.5f;
    if (eg->state == ASR_RELEASE) {
        float denom = invert ? (1.0f - eg->sustain_level) : eg->sustain_level;
        float u = (denom > 0.01f) ? ((invert ? (eg->value - eg->sustain_level) : (eg->sustain_level - eg->value)) / denom) : 1.0f;
        if (u < 0.0f) u = 0.0f;
        if (u > 1.0f) u = 1.0f;
        return 3.0f + u;
    }
    return -1.0f;
}

static int ui_amp_prev_state = ENV_DONE, ui_flt_prev_state = ENV_DONE, ui_pitch_prev_state = ENV_DONE;
static float ui_amp_rel_start = 1.0f, ui_flt_rel_start = 1.0f, ui_pitch_rel_start = 1.0f;

typedef struct {
    float f;
    float q;
    float drive;
    float g;
    float g_smooth;
    float g_step;
    float r_smooth;
    float r_step;
    float samp1;
    float samp2;
    float qz;
    float last_out;
    float samp1_R;
    float samp2_R;
    float qz_R;
    float last_out_R;
} DSPfilter;

typedef struct {
    float x1;
    float y1;
} DCBlock_t;

static inline float process_DCBlock(DCBlock_t *filter, float x) {
    float y = x - filter->x1 + 0.995f * filter->y1;
    filter->x1 = x;
    filter->y1 = y;
    return y;
}

static inline float fastTanh(float x) {
    if (x <= -3.0f) return -1.0f;
    if (x >= 3.0f) return 1.0f;
    float x2 = x * x;
    if (x2 < 0.36f) return x * (1.0f - 0.33333333f * x2);
    return (x * (27.0f + x2)) / (27.0f + 9.0f * x2);
}

static inline float tanhXdX(float x) {
    float x2 = x * x;
    if (x2 < 0.64f) {
        return 1.0f - 0.33333333f * x2 + 0.13333333f * x2 * x2;
    }
    float ax = (x >= 0.0f) ? x : -x;
    if (ax >= 3.0f) {
        return 1.0f / ax;
    }
    return (27.0f + x2) / (27.0f + 9.0f * x2);
}

static inline float procClip(float in) {
    if (in > 1.4f) return 1.0f;
    if (in < -1.4f) return -1.0f;
    return in * (1.0f - 0.17f * in * in);
}

static inline float Lin2Exp(float val, float min, float max) {
    return min * powf(max / min, val / 127.0f);
}

static inline void SetFilterValue(DSPfilter* filter, float val) {
    if (val > 0.40f) val = 0.40f;
    if (val < 0.00045f) val = 0.00045f;
    filter->f = val;
    filter->g = tanf(3.14159265358979323846f * filter->f);
}

static inline void SetReso(DSPfilter* filter, float feedback) {
    filter->q = 1.0f - feedback;
    if (filter->q < 0.01f) filter->q = 0.01f;
}

static inline void SetFilterRamp(DSPfilter* filter, float val, float feedback, float inv_frames) {
    if (val > 0.40f) val = 0.40f;
    if (val < 0.00045f) val = 0.00045f;
    filter->f = val;
    float target_g = tanf(3.14159265358979323846f * filter->f);
    filter->g = target_g;
    filter->g_step = (target_g - filter->g_smooth) * inv_frames;

    float target_q = 1.0f - feedback;
    if (target_q < 0.01f) target_q = 0.01f;
    filter->q = target_q;
    filter->r_step = (target_q - filter->r_smooth) * inv_frames;
}

static inline void calcFilterSampleMono(DSPfilter* filter, float in, float flt_mod, float* out) {
    if (flt_type == 0) {
        *out = in;
        return;
    }

    filter->g_smooth += filter->g_step;
    filter->r_smooth += filter->r_step;

    if (flt_type >= 3) {
        float g = filter->g_smooth * flt_mod;
        if (g > 3.2f) g = 3.2f;
        else if (g < 0.0005f) g = 0.0005f;
        float r = (filter->f >= 0.4499f) ? 1.0f : filter->r_smooth;
        if (r < 0.015f) r = 0.015f;

        const float k = 2.0f * r;
        const float denom_svf = 1.0f + g * (g + k);
        const float a1 = 1.0f / denom_svf;
        const float a2 = g * a1;

        float v1 = a1 * filter->samp1 + a2 * (in - filter->samp2);
        float v2 = filter->samp2 + g * v1;
        float o = in;
        if (flt_type == 3) {
            v1 = fastTanh(v1);
            v2 = fastTanh(v2);
            o = v2;
        } else if (flt_type == 4) {
            o = in - k * v1 - v2;
        }
        filter->samp1 = 2.0f * v1 - filter->samp1;
        filter->samp2 = 2.0f * v2 - filter->samp2;
        if (!(filter->samp1 >= -4.0f && filter->samp1 <= 4.0f)) filter->samp1 = 0.0f;
        if (!(filter->samp2 >= -4.0f && filter->samp2 <= 4.0f)) filter->samp2 = 0.0f;
        if (!(o >= -1.0f && o <= 1.0f)) o = (o > 1.0f) ? 1.0f : ((o < -1.0f) ? -1.0f : 0.0f);
        filter->samp1_R = filter->samp1;
        filter->samp2_R = filter->samp2;
        filter->last_out = o;
        filter->last_out_R = o;
        *out = o;
        return;
    }

    float f = filter->g_smooth * flt_mod;
    if (f > 3.0f) f = 3.0f;
    else if (f < 0.0005f) f = 0.0005f;
    float r = (filter->f >= 0.4499f) ? 1.0f : filter->r_smooth;
    if (r < 0.015f) r = 0.015f;

    const float two_r = 2.0f * r;
    const float two_f = 2.0f * f;
    const float scale = 0.5f;

    const float x_L = procClip(in * 0.8f);
    float ih_L = 0.5f * (x_L + filter->qz);
    filter->qz = x_L;
    filter->qz_R = x_L;

    const float t0_L = tanhXdX(scale * (ih_L - two_r * filter->samp1 - filter->samp2));
    const float t1_L = tanhXdX(scale * (filter->samp1));

    float denom_L = 1.0f + f * t0_L * two_r;
    if (denom_L < 0.0001f) denom_L = 0.0001f;
    const float d0_L = 1.0f / denom_L;

    const float samp1_L = filter->samp1;
    const float samp2_L = filter->samp2;
    const float f_d0_t1 = f * d0_L * t1_L;
    const float f1_L = f * t0_L * f_d0_t1;
    float denom_y1_L = f1_L + 1.0f;
    if (denom_y1_L < 0.0001f) denom_y1_L = 0.0001f;
    float y1_L = (f1_L * x_L + samp2_L + f_d0_t1 * samp1_L) / denom_y1_L;

    const float xx_L = t0_L * (x_L - y1_L);
    const float y0_L = (samp1_L + f * xx_L) * d0_L;

    float ns1 = samp1_L + two_f * (xx_L - t0_L * two_r * y0_L);
    float ns2 = samp2_L + two_f * t1_L * y0_L;

    if (!(ns1 >= -4.0f && ns1 <= 4.0f)) ns1 = 0.0f;
    else if (ns1 > 2.0f || ns1 < -2.0f) ns1 = fastTanh(ns1 * 0.5f) * 2.0f;

    if (!(ns2 >= -4.0f && ns2 <= 4.0f)) ns2 = 0.0f;
    else if (ns2 > 2.0f || ns2 < -2.0f) ns2 = fastTanh(ns2 * 0.5f) * 2.0f;

    filter->samp1 = ns1;
    filter->samp2 = ns2;
    filter->samp1_R = ns1;
    filter->samp2_R = ns2;

    float o_L = 0.0f;
    if (flt_type == 1) {
        o_L = fastTanh(y1_L);
    } else if (flt_type == 2) {
        const float ugb = two_r * y0_L;
        const float h = x_L - ugb - y1_L;
        o_L = fastTanh(h * 0.95f);
    } else {
        o_L = in;
    }
    if (!(o_L >= -1.0f && o_L <= 1.0f)) o_L = (o_L > 1.0f) ? 1.0f : ((o_L < -1.0f) ? -1.0f : 0.0f);
    filter->last_out = o_L;
    filter->last_out_R = o_L;
    *out = o_L;
}

static inline void calcFilterSampleStereo(DSPfilter* filter, float in_L, float in_R, float flt_mod, float* out_L, float* out_R) {
    if (flt_type == 0) {
        *out_L = in_L;
        *out_R = in_R;
        return;
    }

    filter->g_smooth += filter->g_step;
    filter->r_smooth += filter->r_step;

    if (flt_type >= 3) {
        float g = filter->g_smooth * flt_mod;
        if (g > 3.2f) g = 3.2f;
        else if (g < 0.0005f) g = 0.0005f;
        float r = (filter->f >= 0.4499f) ? 1.0f : filter->r_smooth;
        if (r < 0.015f) r = 0.015f;

        const float k = 2.0f * r;
        const float denom_svf = 1.0f + g * (g + k);
        const float a1 = 1.0f / denom_svf;
        const float a2 = g * a1;

        // Left Channel
        float v1_L = a1 * filter->samp1 + a2 * (in_L - filter->samp2);
        float v2_L = filter->samp2 + g * v1_L;
        float o_L = in_L;
        if (flt_type == 3) {
            v1_L = fastTanh(v1_L);
            v2_L = fastTanh(v2_L);
            o_L = v2_L;
        } else if (flt_type == 4) {
            o_L = in_L - k * v1_L - v2_L;
        }
        filter->samp1 = 2.0f * v1_L - filter->samp1;
        filter->samp2 = 2.0f * v2_L - filter->samp2;
        if (!(filter->samp1 >= -4.0f && filter->samp1 <= 4.0f)) filter->samp1 = 0.0f;
        if (!(filter->samp2 >= -4.0f && filter->samp2 <= 4.0f)) filter->samp2 = 0.0f;
        if (!(o_L >= -1.0f && o_L <= 1.0f)) o_L = (o_L > 1.0f) ? 1.0f : ((o_L < -1.0f) ? -1.0f : 0.0f);
        filter->last_out = o_L;
        *out_L = o_L;

        // Right Channel
        float v1_R = a1 * filter->samp1_R + a2 * (in_R - filter->samp2_R);
        float v2_R = filter->samp2_R + g * v1_R;
        float o_R = in_R;
        if (flt_type == 3) {
            v1_R = fastTanh(v1_R);
            v2_R = fastTanh(v2_R);
            o_R = v2_R;
        } else if (flt_type == 4) {
            o_R = in_R - k * v1_R - v2_R;
        }
        filter->samp1_R = 2.0f * v1_R - filter->samp1_R;
        filter->samp2_R = 2.0f * v2_R - filter->samp2_R;
        if (!(filter->samp1_R >= -4.0f && filter->samp1_R <= 4.0f)) filter->samp1_R = 0.0f;
        if (!(filter->samp2_R >= -4.0f && filter->samp2_R <= 4.0f)) filter->samp2_R = 0.0f;
        if (!(o_R >= -1.0f && o_R <= 1.0f)) o_R = (o_R > 1.0f) ? 1.0f : ((o_R < -1.0f) ? -1.0f : 0.0f);
        filter->last_out_R = o_R;
        *out_R = o_R;
        return;
    }

    // Heavy non-linear analog ladder filter (LowPass = 1, HighPass = 2)
    float f = filter->g_smooth * flt_mod;
    if (f > 3.0f) f = 3.0f;
    else if (f < 0.0005f) f = 0.0005f;
    float r = (filter->f >= 0.4499f) ? 1.0f : filter->r_smooth;
    if (r < 0.015f) r = 0.015f;

    const float two_r = 2.0f * r;
    const float two_f = 2.0f * f;
    const float scale = 0.5f;

    // --- LEFT CHANNEL ---
    const float x_L = procClip(in_L * 0.8f);
    float ih_L = 0.5f * (x_L + filter->qz);
    filter->qz = x_L;

    const float t0_L = tanhXdX(scale * (ih_L - two_r * filter->samp1 - filter->samp2));
    const float t1_L = tanhXdX(scale * (filter->samp1));

    float denom_L = 1.0f + f * t0_L * two_r;
    if (denom_L < 0.0001f) denom_L = 0.0001f;
    const float d0_L = 1.0f / denom_L;

    const float samp1_L = filter->samp1;
    const float samp2_L = filter->samp2;
    const float f_d0_t1_L = f * d0_L * t1_L;
    const float f1_L = f * t0_L * f_d0_t1_L;
    float denom_y1_L = f1_L + 1.0f;
    if (denom_y1_L < 0.0001f) denom_y1_L = 0.0001f;
    float y1_L = (f1_L * x_L + samp2_L + f_d0_t1_L * samp1_L) / denom_y1_L;

    const float xx_L = t0_L * (x_L - y1_L);
    const float y0_L = (samp1_L + f * xx_L) * d0_L;

    float ns1_L = samp1_L + two_f * (xx_L - t0_L * two_r * y0_L);
    float ns2_L = samp2_L + two_f * t1_L * y0_L;

    if (!(ns1_L >= -4.0f && ns1_L <= 4.0f)) ns1_L = 0.0f;
    else if (ns1_L > 2.0f || ns1_L < -2.0f) ns1_L = fastTanh(ns1_L * 0.5f) * 2.0f;

    if (!(ns2_L >= -4.0f && ns2_L <= 4.0f)) ns2_L = 0.0f;
    else if (ns2_L > 2.0f || ns2_L < -2.0f) ns2_L = fastTanh(ns2_L * 0.5f) * 2.0f;

    filter->samp1 = ns1_L;
    filter->samp2 = ns2_L;

    float o_L = 0.0f;
    if (flt_type == 1) {
        o_L = fastTanh(y1_L);
    } else if (flt_type == 2) {
        const float ugb = two_r * y0_L;
        const float h = x_L - ugb - y1_L;
        o_L = fastTanh(h * 0.95f);
    } else {
        o_L = in_L;
    }
    if (!(o_L >= -1.0f && o_L <= 1.0f)) o_L = (o_L > 1.0f) ? 1.0f : ((o_L < -1.0f) ? -1.0f : 0.0f);
    filter->last_out = o_L;
    *out_L = o_L;

    // --- RIGHT CHANNEL ---
    const float x_R = procClip(in_R * 0.8f);
    float ih_R = 0.5f * (x_R + filter->qz_R);
    filter->qz_R = x_R;

    const float t0_R = tanhXdX(scale * (ih_R - two_r * filter->samp1_R - filter->samp2_R));
    const float t1_R = tanhXdX(scale * (filter->samp1_R));

    float denom_R = 1.0f + f * t0_R * two_r;
    if (denom_R < 0.0001f) denom_R = 0.0001f;
    const float d0_R = 1.0f / denom_R;

    const float samp1_R = filter->samp1_R;
    const float samp2_R = filter->samp2_R;
    const float f_d0_t1_R = f * d0_R * t1_R;
    const float f1_R = f * t0_R * f_d0_t1_R;
    float denom_y1_R = f1_R + 1.0f;
    if (denom_y1_R < 0.0001f) denom_y1_R = 0.0001f;
    float y1_R = (f1_R * x_R + samp2_R + f_d0_t1_R * samp1_R) / denom_y1_R;

    const float xx_R = t0_R * (x_R - y1_R);
    const float y0_R = (samp1_R + f * xx_R) * d0_R;

    float ns1_R = samp1_R + two_f * (xx_R - t0_R * two_r * y0_R);
    float ns2_R = samp2_R + two_f * t1_R * y0_R;

    if (!(ns1_R >= -4.0f && ns1_R <= 4.0f)) ns1_R = 0.0f;
    else if (ns1_R > 2.0f || ns1_R < -2.0f) ns1_R = fastTanh(ns1_R * 0.5f) * 2.0f;

    if (!(ns2_R >= -4.0f && ns2_R <= 4.0f)) ns2_R = 0.0f;
    else if (ns2_R > 2.0f || ns2_R < -2.0f) ns2_R = fastTanh(ns2_R * 0.5f) * 2.0f;

    filter->samp1_R = ns1_R;
    filter->samp2_R = ns2_R;

    float o_R = 0.0f;
    if (flt_type == 1) {
        o_R = fastTanh(y1_R);
    } else if (flt_type == 2) {
        const float ugb = two_r * y0_R;
        const float h = x_R - ugb - y1_R;
        o_R = fastTanh(h * 0.95f);
    } else {
        o_R = in_R;
    }
    if (!(o_R >= -1.0f && o_R <= 1.0f)) o_R = (o_R > 1.0f) ? 1.0f : ((o_R < -1.0f) ? -1.0f : 0.0f);
    filter->last_out_R = o_R;
    *out_R = o_R;
}

static inline float calcFilterSample(DSPfilter* filter, float in, float flt_mod) {
    float out_L;
    calcFilterSampleMono(filter, in, flt_mod, &out_L);
    return out_L;
}

/* Phase 2: Pre-Filter Saturation & Dual Multi-Mode Filters */
static inline float apply_pre_filter_drive_fast(float in, int curve, float gain, float makeup) {
    if (curve == 0) {
        return in;
    }
    float x = in * gain;
    switch (curve) {
        case 1: // Soft Tanh
            return fastTanh(x) * makeup;
        case 2: // Diode Crunch (asymmetric saturation without expf overhead)
            if (x > 0.0f) {
                return (x / (1.0f + x)) * (makeup * 1.4f);
            } else {
                return (x / (1.0f - x * 0.5f)) * (makeup * 1.4f);
            }
        case 3: // Sine Wavefolder (fast sinetable lookup instead of sinf)
            return sinetable[(int)(x * 128.0f + 65536.0f) & 1023] * makeup;
        default:
            return in;
    }
}

static inline void calcFilter2SampleMono(DSPfilter* filter, float in, float flt_mod, float* out) {
    if (flt2_type == 0) {
        *out = in;
        return;
    }

    filter->g_smooth += filter->g_step;
    filter->r_smooth += filter->r_step;

    float g = filter->g_smooth * flt_mod;
    if (g > 3.2f) g = 3.2f;
    else if (g < 0.0005f) g = 0.0005f;
    float r = (filter->f >= 0.4499f) ? 1.0f : filter->r_smooth;
    if (r < 0.015f) r = 0.015f;

    const float k = 2.0f * r;
    const float denom_svf = 1.0f + g * (g + k);
    const float a1 = 1.0f / denom_svf;
    const float a2 = g * a1;

    float v1 = a1 * filter->samp1 + a2 * (in - filter->samp2);
    float v2 = filter->samp2 + g * v1;
    float o = in;
    switch (flt2_type) {
        case 1: v1 = fastTanh(v1); v2 = fastTanh(v2); o = v2; break;
        case 2: o = in - k * v1 - v2; break;
        case 3: o = v1; break;
        case 4: o = in - k * v1; break;
        default: o = in; break;
    }
    filter->samp1 = 2.0f * v1 - filter->samp1;
    filter->samp2 = 2.0f * v2 - filter->samp2;
    if (!(filter->samp1 >= -4.0f && filter->samp1 <= 4.0f)) filter->samp1 = 0.0f;
    if (!(filter->samp2 >= -4.0f && filter->samp2 <= 4.0f)) filter->samp2 = 0.0f;
    if (!(o >= -1.0f && o <= 1.0f)) o = (o > 1.0f) ? 1.0f : ((o < -1.0f) ? -1.0f : 0.0f);
    filter->samp1_R = filter->samp1;
    filter->samp2_R = filter->samp2;
    filter->last_out = o;
    filter->last_out_R = o;
    *out = o;
}

static inline void calcFilter2SampleStereo(DSPfilter* filter, float in_L, float in_R, float flt_mod, float* out_L, float* out_R) {
    if (flt2_type == 0) {
        *out_L = in_L;
        *out_R = in_R;
        return;
    }

    filter->g_smooth += filter->g_step;
    filter->r_smooth += filter->r_step;

    float g = filter->g_smooth * flt_mod;
    if (g > 3.2f) g = 3.2f;
    else if (g < 0.0005f) g = 0.0005f;
    float r = (filter->f >= 0.4499f) ? 1.0f : filter->r_smooth;
    if (r < 0.015f) r = 0.015f;

    const float k = 2.0f * r;
    const float denom_svf = 1.0f + g * (g + k);
    const float a1 = 1.0f / denom_svf;
    const float a2 = g * a1;

    // Left Channel
    float v1_L = a1 * filter->samp1 + a2 * (in_L - filter->samp2);
    float v2_L = filter->samp2 + g * v1_L;
    float o_L = in_L;
    switch (flt2_type) {
        case 1: v1_L = fastTanh(v1_L); v2_L = fastTanh(v2_L); o_L = v2_L; break;
        case 2: o_L = in_L - k * v1_L - v2_L; break;
        case 3: o_L = v1_L; break;
        case 4: o_L = in_L - k * v1_L; break;
        default: o_L = in_L; break;
    }
    filter->samp1 = 2.0f * v1_L - filter->samp1;
    filter->samp2 = 2.0f * v2_L - filter->samp2;
    if (!(filter->samp1 >= -4.0f && filter->samp1 <= 4.0f)) filter->samp1 = 0.0f;
    if (!(filter->samp2 >= -4.0f && filter->samp2 <= 4.0f)) filter->samp2 = 0.0f;
    if (!(o_L >= -1.0f && o_L <= 1.0f)) o_L = (o_L > 1.0f) ? 1.0f : ((o_L < -1.0f) ? -1.0f : 0.0f);
    filter->last_out = o_L;
    *out_L = o_L;

    // Right Channel
    float v1_R = a1 * filter->samp1_R + a2 * (in_R - filter->samp2_R);
    float v2_R = filter->samp2_R + g * v1_R;
    float o_R = in_R;
    switch (flt2_type) {
        case 1: v1_R = fastTanh(v1_R); v2_R = fastTanh(v2_R); o_R = v2_R; break;
        case 2: o_R = in_R - k * v1_R - v2_R; break;
        case 3: o_R = v1_R; break;
        case 4: o_R = in_R - k * v1_R; break;
        default: o_R = in_R; break;
    }
    filter->samp1_R = 2.0f * v1_R - filter->samp1_R;
    filter->samp2_R = 2.0f * v2_R - filter->samp2_R;
    if (!(filter->samp1_R >= -4.0f && filter->samp1_R <= 4.0f)) filter->samp1_R = 0.0f;
    if (!(filter->samp2_R >= -4.0f && filter->samp2_R <= 4.0f)) filter->samp2_R = 0.0f;
    if (!(o_R >= -1.0f && o_R <= 1.0f)) o_R = (o_R > 1.0f) ? 1.0f : ((o_R < -1.0f) ? -1.0f : 0.0f);
    filter->last_out_R = o_R;
    *out_R = o_R;
}

static inline float calcFilter2Sample(DSPfilter* filter, float in, float flt_mod) {
    float out_L;
    calcFilter2SampleMono(filter, in, flt_mod, &out_L);
    return out_L;
}

static uint32_t noise_rng_seed = 0x98765432;
static inline float FastNoise(uint32_t *seed) {
    *seed ^= *seed << 13;
    *seed ^= *seed >> 17;
    *seed ^= *seed << 5;
    return (((float)(*seed & 0xFFFF) * 2.4414435e-5f) - 0.8f);
}

// ============================================================================
// FAST 2-POINT OSCILLATORS (0 extra CPU cycles, preserves full Poly-2 / Super headroom)
// ============================================================================
static inline float polyblep_sub(float p, float dt, float inv_dt) {
    if (__builtin_expect(p < dt, 0)) {
        float t = p * inv_dt;
        return t + t - t * t - 1.0f;
    } else if (__builtin_expect(p > (1.0f - dt), 0)) {
        float t = (p - 1.0f) * inv_dt;
        return t * t + t + t + 1.0f;
    }
    return 0.0f;
}

static inline float PolyBlepSaw_Fast(float p, float dt, float inv_dt) {
    float naive = 2.0f * p - 1.0f;
    return naive - polyblep_sub(p, dt, inv_dt);
}

static inline float PolyBlepSawDown_Fast(float p, float dt, float inv_dt) {
    float naive = 1.0f - 2.0f * p;
    return naive + polyblep_sub(p, dt, inv_dt);
}

static inline float PolyBlepPulse_Fast(float p, float dt, float inv_dt, float duty) {
    float eff_duty = duty;
    float min_d = 2.0f * dt;
    if (min_d > 0.45f) min_d = 0.45f;
    if (eff_duty < min_d) eff_duty = min_d;
    if (eff_duty > (1.0f - min_d)) eff_duty = 1.0f - min_d;

    float p2 = p - eff_duty;
    p2 += (p2 < 0.0f) ? 1.0f : 0.0f;

    float corr1 = polyblep_sub(p, dt, inv_dt);
    float corr2 = polyblep_sub(p2, dt, inv_dt);

    float naive = (p < eff_duty) ? 1.0f : -1.0f;

    // Correct signs: +corr1 for upward jump at 0, -corr2 for downward jump at duty
    return naive + corr1 - corr2;
}

static inline float PolyBlepWaveShaper_Fast(float p, float dt, float inv_dt, float duty) {
    float m1 = duty * (-0.5f) + 0.5f;
    float m2 = duty * 0.5f + 0.5f;
    return (p > m1 && p < m2) ? PolyBlepSawDown_Fast(p, dt, inv_dt) : PolyBlepSaw_Fast(p, dt, inv_dt);
}

static inline float render_osc_fast(int wave, float p, float dt, float inv_dt, float duty, uint32_t *noise_seed) {
    switch (wave) {
        case 0: return PolyBlepSaw_Fast(p, dt, inv_dt);
        case 1: return PolyBlepPulse_Fast(p, dt, inv_dt, duty);
        case 2: return PolyBlepWaveShaper_Fast(p, dt, inv_dt, duty);
        case 3: return FastNoise(noise_seed);
        case 4: return (p < 0.5f) ? (4.0f * p - 1.0f) : (3.0f - 4.0f * p);
        default: return PolyBlepSaw_Fast(p, dt, inv_dt);
    }
}

// ============================================================================
// HQ 4-POINT OSCILLATORS (Maximum anti-aliasing for Mono 3-Osc & Poly-1)
// ============================================================================
static inline float polyblep4(float p, float dt, float inv_dt) {
    if (__builtin_expect(p < 2.0f * dt, 0)) {
        if (p < dt) {
            float x = 1.0f - p * inv_dt;
            return -(0.33333333f + x * (1.0f + x * (1.0f - 1.33333333f * x)));
        } else {
            float d = 2.0f - p * inv_dt;
            return -0.33333333f * (d * d * d);
        }
    } else if (__builtin_expect(p > (1.0f - 2.0f * dt), 0)) {
        if (p > (1.0f - dt)) {
            float x = (p - 1.0f) * inv_dt + 1.0f;
            return 0.33333333f + x * (1.0f + x * (1.0f - 1.33333333f * x));
        } else {
            float d = (p - 1.0f) * inv_dt + 2.0f;
            return 0.33333333f * (d * d * d);
        }
    }
    return 0.0f;
}

static inline float PolyBlepSaw_HQ(float p, float dt, float inv_dt) {
    float naive = 2.0f * p - 1.0f;
    return naive - polyblep4(p, dt, inv_dt);
}

static inline float PolyBlepPulse_HQ(float p, float dt, float inv_dt, float duty) {
    float eff_duty = duty;
    float min_d = 2.0f * dt;
    if (min_d > 0.45f) min_d = 0.45f;
    if (eff_duty < min_d) eff_duty = min_d;
    if (eff_duty > (1.0f - min_d)) eff_duty = 1.0f - min_d;

    float p2 = p - eff_duty;
    if (p2 < 0.0f) p2 += 1.0f;
    else if (p2 >= 1.0f) p2 -= 1.0f;

    float corr1 = polyblep4(p, dt, inv_dt);
    float corr2 = polyblep4(p2, dt, inv_dt);

    float naive = (p < eff_duty) ? 1.0f : -1.0f;

    return naive + corr1 - corr2;
}

static inline float PolyBlepWaveShaper_HQ(float p, float dt, float inv_dt, float duty) {
    float m1 = duty * (-0.5f) + 0.5f;
    float m2 = duty * 0.5f + 0.5f;
    float raw = (p > m1 && p < m2) ? (1.0f - 2.0f * p) : (2.0f * p - 1.0f);

    raw -= polyblep4(p, dt, inv_dt);

    float step1 = 2.0f - 4.0f * m1;
    if (fabsf(step1) > 0.01f) {
        float p_m1 = p - m1;
        if (p_m1 < 0.0f) p_m1 += 1.0f;
        else if (p_m1 >= 1.0f) p_m1 -= 1.0f;
        raw += 0.5f * step1 * polyblep4(p_m1, dt, inv_dt);
    }

    float step2 = 4.0f * m2 - 2.0f;
    if (fabsf(step2) > 0.01f) {
        float p_m2 = p - m2;
        if (p_m2 < 0.0f) p_m2 += 1.0f;
        else if (p_m2 >= 1.0f) p_m2 -= 1.0f;
        raw += 0.5f * step2 * polyblep4(p_m2, dt, inv_dt);
    }
    return raw;
}

static inline float render_osc_hq(int wave, float p, float dt, float inv_dt, float duty, uint32_t *noise_seed) {
    float out;
    switch (wave) {
        case 0: out = PolyBlepSaw_HQ(p, dt, inv_dt); break;
        case 1: out = PolyBlepPulse_HQ(p, dt, inv_dt, duty); break;
        case 2: out = PolyBlepWaveShaper_HQ(p, dt, inv_dt, duty); break;
        case 3: return FastNoise(noise_seed);
        case 4: out = (p < 0.5f) ? (4.0f * p - 1.0f) : (3.0f - 4.0f * p); break;
        default: out = PolyBlepSaw_HQ(p, dt, inv_dt); break;
    }

    if (__builtin_expect(dt > 0.01587f, 0)) {
        float blend = (dt - 0.01587f) * 15.0f;
        if (blend > 0.70f) blend = 0.70f;
        float s = sinetable[(int)(p * 1024.0f) & 1023];
        float target = (wave == 1) ? s : -s;
        out = (1.0f - blend) * out + blend * target;
    }
    return out;
}

#define POLY_VOICES 8

typedef struct {
    uint8_t note;
    uint8_t velocity;
    float velocity_scale;
    bool active;
    bool is_seq;
    float current_note; // For portamento slide
    // Oscillator 1
    float phase;
    float phase_inc;
    float dt;
    float inv_dt;
    // Oscillator 2 (Poly-2 and Mono mode)
    float phase2;
    float phase_inc2;
    float dt2;
    float inv_dt2;
    DCBlock_t osc2_dcblock;
    // Sub-Oscillator (Classic Poly mode) & Analog Drift
    float phase_sub;
    float phase_inc_sub;
    float dt_sub;
    float inv_dt_sub;
    float drift_cents;
    // Oscillator 3 (Mono 3-Osc mode)
    float phase3;
    float phase_inc3;
    float dt3;
    float inv_dt3;
    DCBlock_t osc3_dcblock;
    // Super Osc (5 oscillators per voice)
    float super_phase[5];
    float super_phase_inc[5];
    float super_dt[5];
    float super_inv_dt[5];
    DCBlock_t super_dcblock;
    DCBlock_t super_dcblock_R;
    // 4-OP FM (4 operators per voice)
    float fm_phase[4];
    float fm_phase_inc[4];
    float fm_total_index;
    float fm_op4_out;
    DCBlock_t fm_dcblock;
    ADSR_t amp_env;
    ADSR_t flt_env;
    ADSR_t pitch_env;
    ASR_t vibr_asr;
    ASR_t trem_asr;
    ASR_t flt_lfo_asr;
    DSPfilter vcf;
    DSPfilter vcf2;
    DCBlock_t osc_dcblock;
    float duty;
    float pan_pos;
    float pan_rand_val;
    float pan_pol_mult;
    uint32_t timestamp;
} PolyVoice_t;

// Symmetrical JP-8000 style detune offsets for 5-osc Super Osc (Osc 2 is center base osc)
EPIC2_DSP_DATA static float super_offsets[5] = { -0.035f, -0.015f, 0.0f, +0.015f, +0.035f };
// Detune offsets for 4-osc Super Osc (Osc 1 is center base osc)
EPIC2_DSP_DATA static float super_pulse_offsets[4] = { -0.025f, 0.0f, +0.015f, +0.035f };
// Detune offsets for 3-osc Super Osc (Osc 0 is center base osc, 1 is left, 2 is right)
EPIC2_DSP_DATA static float super_offsets3[3] = { 0.0f, -0.035f, +0.035f };

typedef struct {
    float r1, r2, r3, r4; // Ratios for Ops 1-4
    float l1, l2, l3, l4; // Level scaling for Ops 1-4
    uint8_t alg;          // Algorithm index (1..8)
    uint8_t fbd;          // Feedback depth (0..127)
} FmTemplate_t;

EPIC2_DSP_DATA static FmTemplate_t fmTemplatesDb[5] = {
    // E-PIANO
    {1.0f, 1.0f, 1.0f, 14.0f, 1.0f, 0.4f, 0.9f, 0.3f, 7, 0},
    // Lately Bass
    {1.0f, 1.0f, 1.0f, 2.0f,  1.0f, 0.8f, 0.5f, 0.3f, 2, 10},
    // Bells
    {1.0f, 2.0f, 3.5f, 7.0f,  1.0f, 0.6f, 0.4f, 0.2f, 1, 0},
    // Organ: Drawbar ratios (16'/8', 4', 2-2/3', 2') and full harmonic levels
    {1.0f, 2.0f, 3.0f, 4.0f,  1.0f, 0.75f, 0.60f, 0.45f, 8, 0},
    // Brass
    {1.0f, 1.0f, 1.0f, 1.0f,  1.0f, 0.6f, 0.5f, 0.2f, 4, 0}
};

static inline float fmSine(float p) {
    int idx = (int)(ALPHA * p + 65536.0f);
    return sinetable[idx & 1023];
}

static inline int get_engine_max_voices(void) {
    // 1. Monophonic Modes:
    if (engineMode == 3 || (engineMode == 1 && classic_playMode == 1)) {
        return 1;
    }

    // 2. Paraphonic Mode (shared single filter for all voices):
    if (paraphonic_mode) {
        return 6;
    }

    bool rev = (reverbON != 0 || ReverbSw_LCD != 0);
    bool dly = (delayON != 0 || DelaySw_LCD != 0);
    bool cho = (chorusON != 0 || ChorusSw_LCD != 0);
    bool pha = (phaserON != 0 || PhaserSw_LCD != 0);
    bool ring = (ringmodON != 0 || RingModSw_LCD != 0);
    bool pan = (PanMode_LCD > 0);
    bool is_lt_or_off = (flt_type == 0 || flt_type == 3 || flt_type == 4);
    bool dual_flt = (flt2_type != 0);

    // Dynamic CPU Voice & FX Budget Allocator
    // Total Load = (Voices * voice_cost) + master_fx_cost <= 25 (Cortex-M4 DMA Budget)

    // Master FX Fixed Overhead (runs once per stereo sample on master bus)
    int master_fx_cost = 0;
    if (rev)  master_fx_cost += 3;
    if (dly)  master_fx_cost += 2;
    if (pha)  master_fx_cost += 1;
    if (cho)  master_fx_cost += 1;
    if (ring) master_fx_cost += 1;

    // Per-Voice Cost (runs per sample per active voice)
    int voice_cost = 2; // base 2-osc poly
    if (dual_flt) {
        voice_cost = 7; // Dual Filters (Moog Ladder + SVF)
    } else if (!is_lt_or_off) {
        voice_cost = 5; // 4-pole Moog Ladder or 4-pole HP
    } else if (flt_type == 3 || flt_type == 4) {
        voice_cost = 3; // 2-pole SVF (LowpassLT / HighpassLT)
    } else {
        voice_cost = 2; // Filter OFF
    }

    // Per-Voice Dynamic Panner (compute_voice_pan_gains per sample per voice)
    if (pan) {
        voice_cost += 1;
    }

    // SuperOsc extra oscillator burden
    if (engineMode == 0) {
        int oscs = get_super_osc_count();
        if (oscs >= 5) {
            voice_cost += 2;
        } else if (oscs == 4) {
            voice_cost += 1;
        }
    } else if (engineMode == 2 || engineMode == 4) {
        // 4-OP FM carrier/modulator workload
        voice_cost += 1;
    }

    int max_v = (25 - master_fx_cost) / voice_cost;

    // Heavy FX safety clamp:
    // When both Reverb and Delay are active with 2-pole SVF filtering, 6 simultaneous
    // voices exceeds the 128-frame (~2.9ms) DMA deadline on the JieLi DSP core.
    // Cap at 5 voices so playing a 6th note cleanly steals an active voice without watchdog reboot.
    if (rev && dly && (flt_type == 3 || flt_type == 4) && max_v > 5) {
        max_v = 5;
    }

    // Hard ceiling per engine:
    if (engineMode == 0) {
        if (max_v > 4) max_v = 4; // SuperOsc max 4 voices
    } else {
        if (max_v > 6) max_v = 6; // Classic Poly / FM max 6 voices
    }

    // Musical guarantee: always allow at least a 3-note triad
    if (max_v < 3) max_v = 3;

    return max_v;
}

#define MONO_NOTE_STACK_SIZE 16
static uint8_t mono_note_stack[MONO_NOTE_STACK_SIZE];
static uint8_t mono_note_stack_vel[MONO_NOTE_STACK_SIZE];
static uint8_t mono_note_stack_size = 0;

static void mono_note_stack_push(uint8_t note, uint8_t vel) {
    for (int i = 0; i < mono_note_stack_size; i++) {
        if (mono_note_stack[i] == note) {
            for (int j = i; j < mono_note_stack_size - 1; j++) {
                mono_note_stack[j] = mono_note_stack[j + 1];
                mono_note_stack_vel[j] = mono_note_stack_vel[j + 1];
            }
            mono_note_stack_size--;
            break;
        }
    }
    if (mono_note_stack_size < MONO_NOTE_STACK_SIZE) {
        mono_note_stack[mono_note_stack_size] = note;
        mono_note_stack_vel[mono_note_stack_size] = vel;
        mono_note_stack_size++;
    }
}

static void mono_note_stack_pop(uint8_t note) {
    for (int i = 0; i < mono_note_stack_size; i++) {
        if (mono_note_stack[i] == note) {
            for (int j = i; j < mono_note_stack_size - 1; j++) {
                mono_note_stack[j] = mono_note_stack[j + 1];
                mono_note_stack_vel[j] = mono_note_stack_vel[j + 1];
            }
            mono_note_stack_size--;
            break;
        }
    }
}

EPIC2_DSP_DATA static PolyVoice_t voices[POLY_VOICES];
EPIC2_DSP_DATA static DSPfilter global_vcf;
EPIC2_DSP_DATA static DSPfilter global_vcf2;
EPIC2_DSP_DATA static ADSR_t global_flt_env;
EPIC2_DSP_DATA static int paraphonic_held_notes = 0;
static float last_played_note = 0.0f;
EPIC2_DSP_DATA static float midi_note_freq[128] = {0};
static bool midi_freq_table_initialized = false;

static void init_midi_freq_table(void) {
    if (midi_freq_table_initialized) return;
    for (int i = 0; i < 128; i++) {
        midi_note_freq[i] = 440.0f * exp2f(((float)i - 69.0f) / 12.0f);
    }
    midi_freq_table_initialized = true;
}

void audio_set_frequency(float freq) {
    if (freq < 20.0f) freq = 20.0f;
    if (freq > 20000.0f) freq = 20000.0f;
    voices[0].phase_inc = freq / 44100.0f;
    voices[0].dt = voices[0].phase_inc;
    voices[0].inv_dt = (voices[0].dt > 0.00001f) ? (1.0f / voices[0].dt) : 1000.0f;
}

static void audio_note_off_internal(uint8_t note, bool is_seq);

static void audio_note_on_internal(uint8_t note, uint8_t velocity, bool is_seq) {
    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    note &= 0x7F;
    if (note < 1) note = 1;
    if (note > 127) note = 127;
    if (!midi_freq_table_initialized) init_midi_freq_table();

    if (velocity == 0) {
        __set_PRIMASK(primask);
        audio_note_off_internal(note, is_seq);
        return;
    }

    bool is_legato = false;
    if (!is_seq && (engineMode == 3 || (engineMode == 1 && classic_playMode == 1))) {
        if (mono_note_stack_size > 0 && voices[0].active && 
            voices[0].amp_env.state != ENV_DONE && voices[0].amp_env.state != ENV_RELEASE) {
            is_legato = true;
        }
        mono_note_stack_push(note, velocity);
    }

    int max_v = get_engine_max_voices();
    int voice_idx = -1;

    if (is_seq) {
        voice_idx = 0; // Monophonic sequencer always operates on dedicated Voice 0
    } else if (engineMode == 3 || (engineMode == 1 && classic_playMode == 1)) {
        voice_idx = 0; // Strictly monophonic: Voice 0 only
    } else {
        // Polyphonic voice allocation (keyboard notes): skip Voice 0 if running sequencer
        int start_v = (voices[0].active && voices[0].is_seq) ? 1 : 0;
        for (int i = start_v; i < max_v; i++) {
            if (!voices[i].active || voices[i].amp_env.state == ENV_DONE) {
                voice_idx = i;
                break;
            }
        }
        if (voice_idx < 0) {
            for (int i = start_v; i < max_v; i++) {
                if (voices[i].active && voices[i].note == note && voices[i].is_seq == is_seq) {
                    voice_idx = i;
                    break;
                }
            }
        }
        if (voice_idx < 0) {
            uint32_t oldest_rel = 0xFFFFFFFF;
            for (int i = start_v; i < max_v; i++) {
                if (voices[i].amp_env.state == ENV_RELEASE && voices[i].timestamp < oldest_rel) {
                    oldest_rel = voices[i].timestamp;
                    voice_idx = i;
                }
            }
        }
        if (voice_idx < 0) {
            uint32_t oldest_time = 0xFFFFFFFF;
            for (int i = start_v; i < max_v; i++) {
                if (voices[i].timestamp < oldest_time) {
                    oldest_time = voices[i].timestamp;
                    voice_idx = i;
                }
            }
        }
        if (voice_idx < 0) voice_idx = (start_v < max_v) ? start_v : 0;
    }

    PolyVoice_t* v = &voices[voice_idx];
    bool was_playing = (v->active && v->amp_env.state != ENV_DONE && v->amp_env.value > 0.0001f);
    v->note = note;
    v->velocity = velocity;
    v->is_seq = is_seq;
    float amp_vel_depth = 1.0f - ((float)amp_velocity / 127.0f) * 0.999f;
    v->velocity_scale = amp_vel_depth + ((float)velocity / 127.0f) * (1.0f - amp_vel_depth);
    v->timestamp = HAL_GetTick();
    static uint32_t pan_note_rng = 0x12345678;
    pan_note_rng = pan_note_rng * 1664525u + 1013904223u;
    // 7 discrete stereo positions: Hard L, Mid-L, Soft-L, Center, Soft-R, Mid-R, Hard R
    static const float pan_7_pos[7] = { -1.0f, -0.6667f, -0.3333f, 0.0f, 0.3333f, 0.6667f, 1.0f };
    uint32_t pan_slot = (pan_note_rng >> 16) % 7;
    v->pan_rand_val = pan_7_pos[pan_slot];
    static uint8_t pan_alt_note_toggle = 0;
    if (PanPol_LCD == 2) {
        pan_alt_note_toggle ^= 1;
        v->pan_pol_mult = pan_alt_note_toggle ? -1.0f : 1.0f;
    } else {
        v->pan_pol_mult = (PanPol_LCD == 1) ? -1.0f : 1.0f;
    }
    ui_live_note_roll_cnt++;
    if (!was_playing) {
        if (PanMode_LCD == 13) {
            float center = ((float)PanCenter_LCD - 64.0f) / 64.0f;
            float depth = (float)PanDepth_LCD / 127.0f;
            v->pan_pos = center + v->pan_rand_val * depth * v->pan_pol_mult;
        } else {
            v->pan_pos = ((float)PanCenter_LCD - 64.0f) / 64.0f;
        }
    }

    // Untied sequencer notes always hit target pitch immediately; glide only occurs when steps are tied
    if (portamento == 0 || is_seq) {
        v->current_note = (float)note;
        last_played_note = (float)note;
    } else {
        if (poly_glide_mode == 1) {
            /* VOICE: glide from this specific voice's previous pitch */
            if (v->current_note < 1.0f || v->current_note > 127.0f) {
                v->current_note = (float)note;
            }
        } else if (poly_glide_mode == 2) {
            /* LEGATO: only glide if at least one other voice is currently held */
            bool other_held = false;
            for (int i = 0; i < POLY_VOICES; i++) {
                if (i != voice_idx && voices[i].active &&
                    voices[i].amp_env.state != ENV_RELEASE && voices[i].amp_env.state != ENV_DONE) {
                    other_held = true;
                    break;
                }
            }
            if (other_held && last_played_note > 0.0f) {
                v->current_note = last_played_note;
            } else {
                v->current_note = (float)note;
            }
        } else {
            /* LAST: glide from last played note */
            if (last_played_note > 0.0f) {
                v->current_note = last_played_note;
            } else {
                v->current_note = (float)note;
            }
        }
        last_played_note = (float)note;
    }
    if (v->current_note < 1.0f) v->current_note = (float)note;
    if (v->current_note > 127.0f) v->current_note = 127.0f;

    ui_env_voice = voice_idx;
    ui_amp_prev_state = ENV_DONE;
    ui_flt_prev_state = ENV_DONE;
    ui_pitch_prev_state = ENV_DONE;
    if (portamento > 0 && !is_seq && fabsf((float)note - v->current_note) > 0.05f) {
        ui_glide_voice = voice_idx;
        ui_glide_start_note = v->current_note;
        ui_live_glide_dir = ((float)note >= v->current_note) ? 1 : -1;
        ui_live_glide_prog = 0.0f;
    } else {
        ui_glide_voice = -1;
        ui_live_glide_prog = -1.0f;
    }

    // Set initial phase increments from starting glide pitch (current_note)
    float base_start_freq = 440.0f * exp2f((v->current_note - 69.0f) * 0.08333333f);

    // Oscillator 1: base start freq
    float freq1 = base_start_freq;
    if (engineMode == 1 || engineMode == 3) {
        if (classic_playMode == 1 || engineMode == 3) {
            float one2one_1 = (float)mono_tune1 / 63.0f;
            if (mono_sync == 1) {
                freq1 = base_start_freq * exp2f(one2one_1);
            } else {
                float det1 = 1.0f + ((float)mono_detune / 127.0f) * 0.03f;
                freq1 = base_start_freq * exp2f(one2one_1) * det1;
            }
        } else {
            if (mono_sync == 1) {
                freq1 = base_start_freq * exp2f((float)poly2_off1 / 12.0f);
            } else {
                float det_cents = ((float)poly2_detune / 127.0f) * 35.0f;
                float det1 = exp2f(det_cents / 2400.0f);
                freq1 = base_start_freq * exp2f((float)poly2_off1 / 12.0f) * det1;
            }
        }
    }
    if (freq1 < 20.0f) freq1 = 20.0f;
    if (freq1 > 20000.0f) freq1 = 20000.0f;
    v->phase_inc = freq1 / 44100.0f;
    v->dt = v->phase_inc;
    v->inv_dt = (v->dt > 0.00001f) ? (1.0f / v->dt) : 1000.0f;

    // Oscillator 2 & 3 / Sub:
    if (engineMode == 1 || engineMode == 3) {
        if (classic_playMode == 0 && engineMode != 3) {
            // CLASSIC POLY:
            float freq2;
            if (mono_sync == 1) {
                freq2 = base_start_freq * exp2f((float)poly2_off2 / 12.0f);
            } else {
                float det_cents = ((float)poly2_detune / 127.0f) * 35.0f;
                float det2 = exp2f(-det_cents / 2400.0f);
                freq2 = base_start_freq * exp2f((float)poly2_off2 / 12.0f) * det2;
            }
            if (freq2 < 20.0f) freq2 = 20.0f;
            if (freq2 > 20000.0f) freq2 = 20000.0f;
            v->phase_inc2 = freq2 / 44100.0f;
            v->dt2 = v->phase_inc2;
            v->inv_dt2 = (v->dt2 > 0.00001f) ? (1.0f / v->dt2) : 1000.0f;

            float sub_mult = (sub_oct == 0) ? 0.5f : 0.25f;
            float freq_sub = freq1 * sub_mult;
            v->phase_inc_sub = freq_sub / 44100.0f;
            v->dt_sub = v->phase_inc_sub;
            v->inv_dt_sub = (v->dt_sub > 0.00001f) ? (1.0f / v->dt_sub) : 1000.0f;
        } else {
            // CLASSIC MONO:
            float one2one_2 = (float)mono_tune2 / 63.0f;
            float freq2;
            if (mono_sync == 1) {
                freq2 = base_start_freq * exp2f(one2one_2);
            } else {
                float det2 = 1.0f - ((float)mono_detune / 127.0f) * 0.03f;
                freq2 = base_start_freq * exp2f(one2one_2) * det2;
            }
            if (freq2 < 20.0f) freq2 = 20.0f;
            if (freq2 > 20000.0f) freq2 = 20000.0f;
            v->phase_inc2 = freq2 / 44100.0f;
            v->dt2 = v->phase_inc2;
            v->inv_dt2 = (v->dt2 > 0.00001f) ? (1.0f / v->dt2) : 1000.0f;

            // Oscillator 3 (base anchor)
            float freq3 = base_start_freq;
            if (freq3 < 20.0f) freq3 = 20.0f;
            if (freq3 > 20000.0f) freq3 = 20000.0f;
            v->phase_inc3 = freq3 / 44100.0f;
            v->dt3 = v->phase_inc3;
            v->inv_dt3 = (v->dt3 > 0.00001f) ? (1.0f / v->dt3) : 1000.0f;
        }
    }

    // Super Osc: 3, 4, or 5 oscillators
    if (engineMode == 0) {
        float spread_factor = ((float)super_spread / 127.0f) * 0.4f;
        int n_oscs = get_super_osc_count();
        const float *offsets = (n_oscs == 3) ? super_offsets3 : ((n_oscs == 4) ? super_pulse_offsets : super_offsets);
        for (int k = 0; k < n_oscs; k++) {
            float osc_ratio = 1.0f + offsets[k] * spread_factor;
            float freq_k = base_start_freq * osc_ratio;
            if (freq_k < 20.0f) freq_k = 20.0f;
            if (freq_k > 20000.0f) freq_k = 20000.0f;
            v->super_phase_inc[k] = freq_k / 44100.0f;
            v->super_dt[k] = v->super_phase_inc[k];
            v->super_inv_dt[k] = (v->super_dt[k] > 0.00001f) ? (1.0f / v->super_dt[k]) : 1000.0f;
        }
    } else if (engineMode == 2 || engineMode == 4) {
        // 4-OP FM: initial phase increments
        float r1 = 1.0f, r2 = 1.0f, r3 = 1.0f, r4 = 1.0f;
        float ratio_scale = exp2f((float)fm_ratio / 12.0f);
        if (fm_template < 5) {
            r1 = fmTemplatesDb[fm_template].r1;
            r2 = fmTemplatesDb[fm_template].r2 * ((fm_ratio != 0) ? ratio_scale : 1.0f);
            r3 = fmTemplatesDb[fm_template].r3 * ((fm_ratio != 0) ? ratio_scale : 1.0f);
            r4 = fmTemplatesDb[fm_template].r4 * ((fm_ratio != 0) ? ratio_scale : 1.0f);
        } else {
            r1 = 1.0f;
            r2 = ratio_scale;
            r3 = ratio_scale * 1.5f;
            r4 = ratio_scale * 2.0f;
        }
        float r[4] = { r1, r2, r3, r4 };
        for (int k = 0; k < 4; k++) {
            float freq_k = base_start_freq * r[k];
            if (freq_k < 20.0f) freq_k = 20.0f;
            if (freq_k > 20000.0f) freq_k = 20000.0f;
            v->fm_phase_inc[k] = (freq_k * _2PI) / 44100.0f;
        }
    }

    if (!(is_legato && legato)) {
        v->amp_env.attackRate = g_amp_attackRate;
        v->amp_env.decayRate = g_amp_decayRate;
        v->amp_env.sustainLevel = g_amp_sustainLevel;
        v->amp_env.releaseRate = is_seq ? g_seq_amp_releaseRate : g_amp_releaseRate;
        // Catch-and-ramp: Start attack from running envelope level to avoid hard transient clicks
        if (v->amp_env.state == ENV_DONE || v->amp_env.value < 0.0001f) {
            v->amp_env.value = 0.0f;
        }
        v->amp_env.target = 1.0f;
        v->amp_env.state = ENV_ATTACK;

        v->flt_env.attackRate = g_flt_attackRate;
        v->flt_env.decayRate = g_flt_decayRate;
        v->flt_env.sustainLevel = g_flt_sustainLevel;
        v->flt_env.releaseRate = is_seq ? g_seq_flt_releaseRate : g_flt_releaseRate;
        // Smooth catch-and-ramp: Start filter attack from running level to prevent sharp cutoff clicks
        if (v->flt_env.state == ENV_DONE || v->flt_env.value < 0.0001f) {
            v->flt_env.value = 0.0f;
        }
        v->flt_env.target = 1.0f;
        v->flt_env.state = ENV_ATTACK;

        if (paraphonic_mode) {
            paraphonic_held_notes++;
            bool trig = (legato == 0) || (paraphonic_held_notes == 1);
            if (trig) {
                global_flt_env.attackRate = g_flt_attackRate;
                global_flt_env.decayRate = g_flt_decayRate;
                global_flt_env.sustainLevel = g_flt_sustainLevel;
                global_flt_env.releaseRate = is_seq ? g_seq_flt_releaseRate : g_flt_releaseRate;
                if (global_flt_env.state == ENV_DONE || global_flt_env.value < 0.0001f) {
                    global_flt_env.value = 0.0f;
                }
                global_flt_env.target = 1.0f;
                global_flt_env.state = ENV_ATTACK;
            }
        }

        v->pitch_env.attackRate = g_pitch_attackRate;
        v->pitch_env.decayRate = g_pitch_decayRate;
        v->pitch_env.sustainLevel = g_pitch_sustainLevel;
        v->pitch_env.releaseRate = 0.0f;
        v->pitch_env.value = 0.0f;
        v->pitch_env.target = 1.0f;
        v->pitch_env.state = ENV_ATTACK;

        if (vibr_atk > 0) {
            ASR_keyOn(&v->vibr_asr, vibr_inv == 1);
        } else {
            v->vibr_asr.value = 1.0f;
            v->vibr_asr.state = ASR_SUSTAIN;
        }

        if (trem_atk > 0) {
            ASR_keyOn(&v->trem_asr, trem_inv == 1);
        } else {
            v->trem_asr.value = 1.0f;
            v->trem_asr.state = ASR_SUSTAIN;
        }

        if (flt_lfo_atk > 0) {
            ASR_keyOn(&v->flt_lfo_asr, flt_lfo_inv == 1);
        } else {
            v->flt_lfo_asr.value = 1.0f;
            v->flt_lfo_asr.state = ASR_SUSTAIN;
        }
    }

    // Only reinitialize filter values and states if the voice was completely idle/done
    if (!was_playing) {
        float flt_vel_depth = 1.0f - ((float)flt_vel / 127.0f) * 0.999f;
        float v_filtVel = fscale(0.0f, 1.0f, flt_vel_depth, 1.0f, (float)velocity / 127.0f, -3.0f);
        float base_hz = Lin2Exp((float)flt_cutoff, 20.0f, 16000.0f) * v_filtVel;
        if (base_hz < 20.0f) base_hz = 20.0f;
        if (base_hz > 20000.0f) base_hz = 20000.0f;
        SetFilterValue(&v->vcf, base_hz / 44100.0f);
        SetReso(&v->vcf, (float)(flt_reso & 0x7F) / 127.0f);

        float effective_flt2_cutoff = (float)flt2_cutoff;
        if (flt_link == 1) {
            effective_flt2_cutoff = (float)flt_cutoff + ((float)flt2_cutoff - 64.0f);
            if (effective_flt2_cutoff < 0.0f) effective_flt2_cutoff = 0.0f;
            if (effective_flt2_cutoff > 127.0f) effective_flt2_cutoff = 127.0f;
        }
        float base_hz2 = Lin2Exp(effective_flt2_cutoff, 20.0f, 16000.0f) * v_filtVel;
        if (base_hz2 < 20.0f) base_hz2 = 20.0f;
        if (base_hz2 > 20000.0f) base_hz2 = 20000.0f;
        SetFilterValue(&v->vcf2, base_hz2 / 44100.0f);
        SetReso(&v->vcf2, (float)(flt2_reso & 0x7F) / 127.0f);

        v->vcf.g_smooth = v->vcf.g;
        v->vcf.g_step = 0.0f;
        v->vcf.r_smooth = v->vcf.q;
        v->vcf.r_step = 0.0f;
        v->vcf.samp1 = 0.0f;
        v->vcf.samp2 = 0.0f;
        v->vcf.qz = 0.0f;
        v->vcf.last_out = 0.0f;
        v->vcf.samp1_R = 0.0f;
        v->vcf.samp2_R = 0.0f;
        v->vcf.qz_R = 0.0f;
        v->vcf.last_out_R = 0.0f;

        v->vcf2.g_smooth = v->vcf2.g;
        v->vcf2.g_step = 0.0f;
        v->vcf2.r_smooth = v->vcf2.q;
        v->vcf2.r_step = 0.0f;
        v->vcf2.samp1 = 0.0f;
        v->vcf2.samp2 = 0.0f;
        v->vcf2.qz = 0.0f;
        v->vcf2.last_out = 0.0f;
        v->vcf2.samp1_R = 0.0f;
        v->vcf2.samp2_R = 0.0f;
        v->vcf2.qz_R = 0.0f;
        v->vcf2.last_out_R = 0.0f;
        v->phase  = 0.0f;
        v->phase2 = 0.0f;
        v->phase3 = 0.0f;
        v->phase_sub = 0.0f;
        if (pwm_phase_mode > 0) {
            if (pwm_phase_mode == 1) pwm_lfo_phase = 0.0f;
            else if (pwm_phase_mode == 2) pwm_lfo_phase = 0.25f;
            else if (pwm_phase_mode == 3) pwm_lfo_phase = 0.50f;
            else if (pwm_phase_mode == 4) pwm_lfo_phase = 0.75f;
        }
        if (analog_drift > 0) {
            float r = (float)((voice_idx * 37 + 13) % 97 - 48) / 48.0f;
            v->drift_cents = r * (((float)analog_drift / 127.0f) * 0.12f);
        } else {
            v->drift_cents = 0.0f;
        }
        v->osc_dcblock.x1 = 0.0f;
        v->osc_dcblock.y1 = 0.0f;
        v->osc2_dcblock.x1 = 0.0f;
        v->osc2_dcblock.y1 = 0.0f;
        v->osc3_dcblock.x1 = 0.0f;
        v->osc3_dcblock.y1 = 0.0f;
        if (engineMode == 0) {
            int n_oscs = get_super_osc_count();
            float phase_step = 1.0f / (float)n_oscs;
            for (int k = 0; k < n_oscs; k++) {
                v->super_phase[k] = (float)k * phase_step;
                if (v->super_phase[k] >= 1.0f) v->super_phase[k] -= 1.0f;
            }
            v->super_dcblock.x1 = 0.0f;
            v->super_dcblock.y1 = 0.0f;
            v->super_dcblock_R.x1 = 0.0f;
            v->super_dcblock_R.y1 = 0.0f;
        } else if (engineMode == 2 || engineMode == 4) {
            for (int k = 0; k < 4; k++) {
                v->fm_phase[k] = 0.0f;
            }
            v->fm_op4_out = 0.0f;
            v->fm_dcblock.x1 = 0.0f;
            v->fm_dcblock.y1 = 0.0f;
        }
    }

    v->active = true;
    tone_active = true;
    __set_PRIMASK(primask);
}

void audio_note_on(uint8_t note, uint8_t velocity) {
    audio_note_on_internal(note, velocity, false);
}

void audio_seq_note_on(uint8_t note, uint8_t velocity) {
    audio_note_on_internal(note, velocity, true);
}

static void audio_note_off_internal(uint8_t note, bool is_seq) {
    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    note &= 0x7F;

    if (is_seq) {
        // Dedicated monophonic sequencer voice (Voice 0 only)
        if (voices[0].active && voices[0].is_seq && (note == 0 || voices[0].note == note)) {
            voices[0].amp_env.releaseRate = g_seq_amp_releaseRate;
            voices[0].amp_env.target = 0.0f;
            voices[0].amp_env.state = ENV_RELEASE;

            voices[0].flt_env.releaseRate = g_seq_flt_releaseRate;
            voices[0].flt_env.target = 0.0f;
            voices[0].flt_env.state = ENV_RELEASE;

            if (vibr_atk > 0) ASR_keyOff(&voices[0].vibr_asr, (uint8_t)vibr_rel);
            else { voices[0].vibr_asr.value = 1.0f; voices[0].vibr_asr.state = ASR_SUSTAIN; }
            if (trem_atk > 0) ASR_keyOff(&voices[0].trem_asr, (uint8_t)trem_rel);
            else { voices[0].trem_asr.value = 1.0f; voices[0].trem_asr.state = ASR_SUSTAIN; }
            if (flt_lfo_atk > 0) ASR_keyOff(&voices[0].flt_lfo_asr, (uint8_t)flt_lfo_rel);
            else { voices[0].flt_lfo_asr.value = 1.0f; voices[0].flt_lfo_asr.state = ASR_SUSTAIN; }
        }
        __set_PRIMASK(primask);
        return;
    }

    if (engineMode == 3 || (engineMode == 1 && classic_playMode == 1)) {
        mono_note_stack_pop(note);
        if (mono_note_stack_size > 0) {
            uint8_t next_note = mono_note_stack[mono_note_stack_size - 1];
            uint8_t next_vel = mono_note_stack_vel[mono_note_stack_size - 1];
            if (next_note != voices[0].note) {
                audio_note_on_internal(next_note, next_vel, is_seq);
            }
            __set_PRIMASK(primask);
            return;
        } else {
            // Stack is empty - release voice 0
            voices[0].amp_env.releaseRate = voices[0].is_seq ? g_seq_amp_releaseRate : g_amp_releaseRate;
            voices[0].amp_env.target = 0.0f;
            voices[0].amp_env.state = ENV_RELEASE;

            voices[0].flt_env.releaseRate = voices[0].is_seq ? g_seq_flt_releaseRate : g_flt_releaseRate;
            voices[0].flt_env.target = 0.0f;
            voices[0].flt_env.state = ENV_RELEASE;

            // Pitch EG: Do not release pitch envelope; hold pitch at release point
            if (vibr_atk > 0) ASR_keyOff(&voices[0].vibr_asr, (uint8_t)vibr_rel);
            else { voices[0].vibr_asr.value = 1.0f; voices[0].vibr_asr.state = ASR_SUSTAIN; }
            if (trem_atk > 0) ASR_keyOff(&voices[0].trem_asr, (uint8_t)trem_rel);
            else { voices[0].trem_asr.value = 1.0f; voices[0].trem_asr.state = ASR_SUSTAIN; }
            if (flt_lfo_atk > 0) ASR_keyOff(&voices[0].flt_lfo_asr, (uint8_t)flt_lfo_rel);
            else { voices[0].flt_lfo_asr.value = 1.0f; voices[0].flt_lfo_asr.state = ASR_SUSTAIN; }
            __set_PRIMASK(primask);
            return;
        }
    }

    bool matched = false;
    for (int i = 0; i < POLY_VOICES; i++) {
        if (voices[i].active && voices[i].note == note && voices[i].is_seq == is_seq) {
            voices[i].amp_env.releaseRate = voices[i].is_seq ? g_seq_amp_releaseRate : g_amp_releaseRate;
            voices[i].amp_env.target = 0.0f;
            voices[i].amp_env.state = ENV_RELEASE;

            voices[i].flt_env.releaseRate = voices[i].is_seq ? g_seq_flt_releaseRate : g_flt_releaseRate;
            voices[i].flt_env.target = 0.0f;
            voices[i].flt_env.state = ENV_RELEASE;

            // Pitch EG: Do not release pitch envelope; hold pitch at release point
            if (vibr_atk > 0) ASR_keyOff(&voices[i].vibr_asr, (uint8_t)vibr_rel);
            else { voices[i].vibr_asr.value = 1.0f; voices[i].vibr_asr.state = ASR_SUSTAIN; }
            if (trem_atk > 0) ASR_keyOff(&voices[i].trem_asr, (uint8_t)trem_rel);
            else { voices[i].trem_asr.value = 1.0f; voices[i].trem_asr.state = ASR_SUSTAIN; }
            if (flt_lfo_atk > 0) ASR_keyOff(&voices[i].flt_lfo_asr, (uint8_t)flt_lfo_rel);
            else { voices[i].flt_lfo_asr.value = 1.0f; voices[i].flt_lfo_asr.state = ASR_SUSTAIN; }
            matched = true;
        }
    }

    if (!matched) {
        for (int i = 0; i < POLY_VOICES; i++) {
            if (voices[i].active && voices[i].note == note) {
                voices[i].amp_env.releaseRate = voices[i].is_seq ? g_seq_amp_releaseRate : g_amp_releaseRate;
                voices[i].amp_env.target = 0.0f;
                voices[i].amp_env.state = ENV_RELEASE;

                voices[i].flt_env.releaseRate = voices[i].is_seq ? g_seq_flt_releaseRate : g_flt_releaseRate;
                voices[i].flt_env.target = 0.0f;
                voices[i].flt_env.state = ENV_RELEASE;

                if (vibr_atk > 0) ASR_keyOff(&voices[i].vibr_asr, (uint8_t)vibr_rel);
                else { voices[i].vibr_asr.value = 1.0f; voices[i].vibr_asr.state = ASR_SUSTAIN; }
                if (trem_atk > 0) ASR_keyOff(&voices[i].trem_asr, (uint8_t)trem_rel);
                else { voices[i].trem_asr.value = 1.0f; voices[i].trem_asr.state = ASR_SUSTAIN; }
                if (flt_lfo_atk > 0) ASR_keyOff(&voices[i].flt_lfo_asr, (uint8_t)flt_lfo_rel);
                else { voices[i].flt_lfo_asr.value = 1.0f; voices[i].flt_lfo_asr.state = ASR_SUSTAIN; }
            }
        }
    }

    if (paraphonic_mode) {
        if (paraphonic_held_notes > 0) paraphonic_held_notes--;
        bool any_held = false;
        for (int i = 0; i < POLY_VOICES; i++) {
            if (voices[i].active && voices[i].amp_env.state != ENV_RELEASE && voices[i].amp_env.state != ENV_DONE) {
                any_held = true;
                break;
            }
        }
        if (!any_held) {
            paraphonic_held_notes = 0;
            uint8_t eff_flt_rel = is_seq ? 5 : flt_rel;
            ADSR_set_block_params(&global_flt_env, flt_atk, flt_dec, flt_sus, eff_flt_rel);
            global_flt_env.target = 0.0f;
            global_flt_env.state = ENV_RELEASE;
        }
    }
    __set_PRIMASK(primask);
}

void audio_note_off(uint8_t note) {
    audio_note_off_internal(note, false);
}

void audio_seq_note_off(uint8_t note) {
    audio_note_off_internal(note, true);
}

void audio_all_notes_off(void) {
    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    mono_note_stack_size = 0;
    paraphonic_held_notes = 0;
    global_flt_env.state = ENV_DONE;
    global_flt_env.value = 0.0f;
    for (int i = 0; i < POLY_VOICES; i++) {
        voices[i].active = false;
        voices[i].is_seq = false;
        voices[i].amp_env.state = ENV_DONE;
        voices[i].amp_env.value = 0.0f;
        voices[i].amp_env.target = 0.0f;
        voices[i].flt_env.state = ENV_DONE;
        voices[i].flt_env.value = 0.0f;
        voices[i].pitch_env.state = ENV_DONE;
        voices[i].pitch_env.value = 0.0f;
        voices[i].vibr_asr.state = ASR_IDLE;
        voices[i].vibr_asr.value = 0.0f;
        voices[i].trem_asr.state = ASR_IDLE;
        voices[i].trem_asr.value = 0.0f;
        voices[i].flt_lfo_asr.state = ASR_IDLE;
        voices[i].flt_lfo_asr.value = 0.0f;
    }
    __set_PRIMASK(primask);
}

void audio_seq_all_notes_off(void) {
    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    for (int i = 0; i < POLY_VOICES; i++) {
        if (voices[i].is_seq) {
            voices[i].amp_env.releaseRate = g_seq_amp_releaseRate;
            voices[i].amp_env.target = 0.0f;
            voices[i].amp_env.state = ENV_RELEASE;
            voices[i].flt_env.releaseRate = g_seq_flt_releaseRate;
            voices[i].flt_env.target = 0.0f;
            voices[i].flt_env.state = ENV_RELEASE;
            voices[i].is_seq = false;
        }
    }
    __set_PRIMASK(primask);
}

bool audio_note_slide(uint8_t old_note, uint8_t new_note) {
    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    old_note &= 0x7F;
    new_note &= 0x7F;

    // Fast path: dedicated sequencer voice (Voice 0)
    if (voices[0].is_seq) {
        voices[0].active = true;
        voices[0].note = new_note;
        last_played_note = (float)new_note;
        if (portamento == 0) {
            voices[0].current_note = (float)old_note;
        }
        if (voices[0].amp_env.state == ENV_RELEASE || voices[0].amp_env.state == ENV_DONE) {
            voices[0].amp_env.state = ENV_SUSTAIN;
            float sus = (g_amp_sustainLevel > 0.1f) ? g_amp_sustainLevel : 1.0f;
            voices[0].amp_env.target = sus;
            if (voices[0].amp_env.value < 0.1f) {
                voices[0].amp_env.value = sus;
            }
            voices[0].flt_env.state = ENV_SUSTAIN;
            voices[0].flt_env.target = g_flt_sustainLevel;
        }
        __set_PRIMASK(primask);
        return true;
    }

    if (engineMode == 3) {
        if (voices[0].active && voices[0].amp_env.state != ENV_DONE) {
            voices[0].note = new_note;
            last_played_note = (float)new_note;
            if (portamento == 0) {
                voices[0].current_note = (float)new_note;
            }
            __set_PRIMASK(primask);
            return true;
        }
        __set_PRIMASK(primask);
        return false;
    }

    int max_v = get_engine_max_voices();
    for (int i = 0; i < max_v; i++) {
        if (voices[i].active && voices[i].note == old_note && voices[i].amp_env.state != ENV_DONE) {
            voices[i].note = new_note;
            last_played_note = (float)new_note;
            if (portamento == 0) {
                voices[i].current_note = (float)new_note;
            }
            __set_PRIMASK(primask);
            return true;
        }
    }
    __set_PRIMASK(primask);
    return false;
}

EPIC2_DSP_DATA static float cutoff_g_table[128] = {0};
EPIC2_DSP_DATA static float reso_r_table[128] = {0};

static void init_filter_tables(void) {
    for (int i = 0; i < 128; i++) {
        float cutoff_norm = (float)i / 127.0f;
        float cutoff_hz = 40.0f * powf(250.0f, cutoff_norm);
        float val_norm = cutoff_hz / 44100.0f;
        if (val_norm > 0.6375f) val_norm = 0.6375f;
        float f = val_norm * 0.5f;
        cutoff_g_table[i] = tanf(3.14159265f * f);

        float feedback = (float)i / 127.0f;
        float r = (f >= 0.4499f) ? 1.0f : (1.0f - feedback);
        if (r < 0.015f) r = 0.015f;
        reso_r_table[i] = r;
    }
}

static inline void compute_voice_pan_gains(
    uint8_t v,
    float flt_env_val,
    uint8_t flt_env_state,
    float amp_env_val,
    uint8_t amp_env_state,
    float vel_scale,
    uint8_t note,
    float pan_lfo_val,
    float *gain_L,
    float *gain_R,
    float center,
    float depth,
    float slew
) {
    if (PanMode_LCD == 0) {
        *gain_L = 1.0f;
        *gain_R = 1.0f;
        return;
    }

    float pol = (PanPol_LCD == 2) ? voices[v].pan_pol_mult : ((PanPol_LCD == 1) ? -1.0f : 1.0f);

    // Dynamic envelope scaling (0=NONE, 1=FLT EG, 2=AMP EG, 3=VEL)
    float env_mod = 1.0f;
    if (PanEnv_LCD == 1) {
        env_mod = flt_env_val;
    } else if (PanEnv_LCD == 2) {
        env_mod = amp_env_val;
    } else if (PanEnv_LCD == 3) {
        env_mod = vel_scale;
    }

    float offset = 0.0f;
    switch (PanMode_LCD) {
        case 1: // STATIC: fixed stereo placement at PanCenter
            offset = 0.0f;
            break;
        case 2: // FLT CROSS: Attack: Start -> Center; Decay/Rel: Center -> Opposite
            offset = (flt_env_state == ENV_ATTACK) ? -(1.0f - flt_env_val) : (1.0f - flt_env_val);
            break;
        case 3: // FLT BOUNCE: Attack: Edge -> Opposite; Decay/Rel returns back
            offset = flt_env_val * 2.0f - 1.0f;
            break;
        case 4: // AMP CROSS: Attack: Start -> Center; Decay/Rel: Center -> Opposite
            offset = (amp_env_state == ENV_ATTACK) ? -(1.0f - amp_env_val) : (1.0f - amp_env_val);
            break;
        case 5: // AMP BOUNCE: dynamic outward stereo bloom returning on release
            offset = amp_env_val * 2.0f - 1.0f;
            break;
        case 6: // FLT LFO: tracks existing filter LFO
        case 7: // AMP LFO: tracks existing tremolo LFO
        case 8: // VIBR LFO: tracks existing vibrato LFO
        case 9: // LFO TRI: dedicated triangle auto-pan
        case 10: // LFO SINE: dedicated sine auto-pan
        case 11: // LFO RAMP: continuous unidirectional sweep
        case 12: // PING-PONG: square hop L <-> R (smoothed)
            offset = pan_lfo_val;
            break;
        case 13: // RAND NOTE: 7 discrete positions per note-on (keyboard, arp, seq)
            offset = voices[v].pan_rand_val;
            break;
        case 14: // ALT VOICE: alternating L/R per voice index
            offset = (v & 1) ? 1.0f : -1.0f;
            break;
        case 15: // KEYTRACK: low notes Left -> high notes Right
            offset = ((float)note - 60.0f) * 0.04166667f;
            break;
        case 16: // PITCH CROSS: Pitch EG & Wheel Stereo Crossing
            {
                float p_sig = 0.0f;
                if (pitch_pdp != 0) {
                    float p_val = voices[v].pitch_env.value;
                    float cross;
                    if (pitch_atk == 0) {
                        // Instant attack: cross full stereo field from Start to Opposite over decay
                        cross = 1.0f - 2.0f * p_val; // -1.0 (at p_val=1.0) -> +1.0 (at p_val=0.0)
                    } else {
                        // Two-stage cross: Attack: Start -> Center; Decay: Center -> Opposite
                        cross = (voices[v].pitch_env.state == ENV_ATTACK) ? -(1.0f - p_val) : (1.0f - p_val);
                    }
                    p_sig = (pitch_pdp > 0) ? cross : -cross;
                } else {
                    // When Pitch EG depth is 0, respond to pitch wheel (-1.0 .. +1.0)
                    p_sig = pitch_wheel_val;
                }
                offset = p_sig;
            }
            break;
        default:
            offset = 0.0f;
            break;
    }

    float target_pos = center + offset * depth * env_mod * pol;
    if (target_pos < -1.0f) target_pos = -1.0f;
    else if (target_pos > 1.0f) target_pos = 1.0f;

    // Slew smoothing for stepped modes (STATIC, RAND NOTE, ALT VOICE, KEYTRACK)
    if (PanMode_LCD == 1 || PanMode_LCD == 13 || PanMode_LCD == 14 || PanMode_LCD == 15) {
        voices[v].pan_pos += (target_pos - voices[v].pan_pos) * slew;
    } else {
        voices[v].pan_pos = target_pos;
    }

    float norm = (voices[v].pan_pos + 1.0f) * 0.5f; // 0.0 .. 1.0
    if (norm < 0.0f) norm = 0.0f;
    else if (norm > 1.0f) norm = 1.0f;
    int idx = (int)(norm * 256.0f);
    if (idx > 256) idx = 256;

    *gain_L = sinetable[256 - idx];
    *gain_R = sinetable[idx];
}

EPIC2_DSP_CODE void fill_audio_half(uint16_t* ptr, uint16_t samples) {
    Delay_sync_params();
    Chorus_sync_params();
    Phaser_sync_params();
    Reverb_sync_params();

    // 1. Drain and dispatch pending MIDI messages cleanly at audio block boundary
    MidiEvent_t evt;
    while (midi_queue_pop(&evt)) {
        midi_dispatch_message(evt.status, evt.note, evt.vel);
    }

    // 2. Enforce active voice limits immediately if voice budget was reduced
    int current_max_voices = get_engine_max_voices();
    for (int i = current_max_voices; i < POLY_VOICES; i++) {
        if (voices[i].active) {
            voices[i].active = false;
            voices[i].amp_env.state = ENV_DONE;
            voices[i].amp_env.value = 0.0f;
        }
    }
    int active_v = 0;
    for (int i = 0; i < current_max_voices; i++) {
        if (voices[i].active && voices[i].amp_env.state != ENV_DONE) {
            active_v++;
        }
    }
    ui_live_max_voices = current_max_voices;
    ui_live_active_voices = active_v;

    float inv_frames = (samples > 0) ? (2.0f / (float)samples) : (1.0f / 500.0f);
    float block_scale = (float)(samples >> 1) * (1.0f / 500.0f);

    // Precompute block-rate panning constants (eliminates inner-loop divisions)
    float pan_center_pre = ((float)PanCenter_LCD - 64.0f) * 0.015625f;
    float pan_depth_pre = (float)PanDepth_LCD * 0.0078740157f;
    float pan_slew_pre = 0.002f + ((float)PanRate_LCD * 0.0078740157f) * 0.048f;

    // --- INDEPENDENT GATER CLOCK (Sample-rate locked, 0% CPU/SysTick dependency) ---
    float gater_phase_inc = 0.0f;
    float target_gater_vol = 1.0f;
    float gater_slew_coef = 0.1f;
    static float gater_phase = 0.0f;

    /* Watchdog: If no external MIDI clock received for > 800ms, fall back to internal clock */
    if (midiClock && (HAL_GetTick() - last_clock_tick_time > 800)) {
        midiClock = false;
    }

    if (gaterSw_LCD > 0) {

        if (midiClock) {
            static const uint8_t gater_midi_divs[6] = {96, 48, 24, 12, 6, 3};
            uint8_t sz = (gater_noteSize <= 5) ? gater_noteSize : 3;
            uint8_t div = gater_midi_divs[sz];
            if (div < 1) div = 6;
            while (gater_midiTicks >= div) {
                gater_midiTicks -= div;
                gater_step++;
                uint8_t a_steps = (gater_active_steps >= 1 && gater_active_steps <= 32) ? gater_active_steps : 16;
                if (gater_step >= a_steps) gater_step = 0;
            }
            gater_phase = (float)gater_midiTicks / (float)div;
        } else {
            uint16_t bpm = 40 + ((uint16_t)ArpTempo_LCD * 200) / 127;
            if (bpm < 20) bpm = 120;
            static const uint16_t seq_sizes_ms[6] = {1000, 500, 250, 125, 62, 31};
            uint8_t sz = (gater_noteSize <= 5) ? gater_noteSize : 3;
            float samples_per_step = (5292.0f / (float)bpm) * (float)seq_sizes_ms[sz];
            if (samples_per_step < 50.0f) samples_per_step = 50.0f;
            gater_phase_inc = 1.0f / samples_per_step;
        }

        float slew_norm = (float)gaterSlew_LCD / 127.0f;
        gater_slew_coef = 0.025f * powf(0.08f, slew_norm);
    } else {
        gater_current_vol = 1.0f;
        gater_phase = 0.0f;
    }

    // --- INDEPENDENT ARPEGGIATOR CLOCK (Block-rate advance, 0% CPU jitter) ---
    static float arp_phase = 0.0f;

    if (ArpSw_LCD > 0) {
        if (midiClock) {
            static const uint8_t arp_midi_divs[6] = {96, 48, 24, 12, 6, 3};
            uint8_t sz = (ArpNoteSize_LCD > 5) ? 5 : ArpNoteSize_LCD;
            uint8_t div = arp_midi_divs[sz];
            if (arp_midiTicks >= div) {
                arp_midiTicks = 0;
                arp_tick();
            }
        } else {
            uint16_t bpm = 40 + ((uint16_t)ArpTempo_LCD * 200) / 127;
            static const float arp_note_size_beats[6] = {4.0f, 2.0f, 1.0f, 0.5f, 0.25f, 0.125f};
            uint8_t sz = (ArpNoteSize_LCD > 5) ? 5 : ArpNoteSize_LCD;
            float samples_per_step = (2646000.0f / (float)bpm) * arp_note_size_beats[sz];
            if (samples_per_step < 50.0f) samples_per_step = 50.0f;
            arp_phase += ((float)(samples / 2)) / samples_per_step;
            if (arp_phase >= 1.0f) {
                arp_phase -= 1.0f;
                if (arp_phase >= 1.0f) arp_phase = 0.0f;
                arp_tick();
            }
        }
    } else {
        arp_phase = 0.0f;
    }

    // --- INDEPENDENT SEQUENCER CLOCK (Block-rate advance, Rule 1 compliant) ---
    if (seq_play_mode > 0) {
        volatile SeqPattern* ptn = &customSeqPatterns[0];
        uint8_t nsz = (ptn->noteSize > 5) ? 5 : ptn->noteSize;
        if (midiClock) {
            static const uint8_t seq_midi_divs[6] = {96, 48, 24, 12, 6, 3};
            uint8_t div = seq_midi_divs[nsz];
            if (seq_midiTicks >= div) {
                seq_midiTicks = 0;
                seq_tick_playback();
            }
        } else {
            uint16_t bpm = 40 + ((uint16_t)ArpTempo_LCD * 200) / 127;
            if (bpm < 20) bpm = 120;
            static const float seq_note_size_beats[6] = {4.0f, 2.0f, 1.0f, 0.5f, 0.25f, 0.125f};
            float samples_per_step = (2646000.0f / (float)bpm) * seq_note_size_beats[nsz];
            if (samples_per_step < 50.0f) samples_per_step = 50.0f;
            seq_phase += ((float)(samples / 2)) / samples_per_step;
            if (seq_phase >= 1.0f) {
                seq_phase -= 1.0f;
                if (seq_phase >= 1.0f) seq_phase = 0.0f;
                seq_tick_playback();
            }
        }

        // Gate length check: if non-tied note, release when gate fraction reached
        bool cur_step_is_tied = (customSeqPatterns[0].gate_lengths[seq_step & 31] == 3) ||
                                ((customSeqPatterns[0].ties & (1U << (seq_step & 31))) != 0);
        if (!cur_step_is_tied && !seq_gate_released && last_seq_midi_note > 0) {
            uint8_t glen = customSeqPatterns[0].gate_lengths[seq_step & 31];
            float gate_frac = (glen == 0) ? 0.25f : (glen == 1) ? 0.50f : (glen == 2) ? 0.75f : 1.0f;
            if (seq_step_was_tied && gate_frac < 0.85f) {
                gate_frac = 0.85f;
            }
            if (seq_phase >= gate_frac) {
                audio_seq_note_off(last_seq_midi_note);
                seq_gate_released = true;
            }
        }
    } else {
        seq_phase = 0.0f;
    }

    float base_hz = Lin2Exp((float)flt_cutoff, 20.0f, 16000.0f);
    float reso = (float)(flt_reso & 0x7F) / 127.0f;

    // Block rate for LFOs and parameter updates (~88.2 Hz)
    #define PWM_BLOCK_RATE (SAMPLERATE / ((AUDIO_BUFF_SIZE / 2) / 2.0f))

    // Master Volume (quadratic perceptual curve matching F411 reference)
    float master_vol = ((float)amp_volume / 127.0f) * ((float)amp_volume / 127.0f);

    // --- Filter LFO Precomputations (audio rate: 44.1 kHz, alias-free) ---
    int mapped_flt_wave = (flt_lfo_wave >= 0 && flt_lfo_wave < 6) ? flt_lfo_wave : 0;
    float flt_depth_oct = ((float)flt_lfo_depth / 127.0f) * 3.5f;

    // Velocity depth factors
    float amp_vel_depth = 1.0f - ((float)amp_velocity / 127.0f) * 0.999f;
    float flt_vel_depth = 1.0f - ((float)flt_vel / 127.0f) * 0.999f;

    // --- PWM Duty Cycle Computation (block-rate) ---
    // Each call processes (samples/2) stereo frames. samples = AUDIO_BUFF_SIZE/2 = 1000.
    // Frames per call = 1000/2 = 500. Call rate = 44100/500 = 88.2 Hz.
    float current_duty = 0.5f;
    if (pwm_wav > 0) {
        // Manual mode: pwm_wav 1..127 maps smoothly to safe musical range 0.05..0.95
        current_duty = 0.05f + ((float)(pwm_wav - 1) / 126.0f) * 0.90f;
    } else if (pwm_depth > 0) {
        // LFO mode: fscale log curve 0..2 Hz with safe depth preventing pulse collapse
        float lfo_rate = fscale(0.0f, 127.0f, 0.0f, 2.0f, (float)pwm_rate, -3.0f);
        float lfo_inc = (lfo_rate / PWM_BLOCK_RATE) * block_scale;
        pwm_lfo_phase += lfo_inc;
        if (pwm_lfo_phase >= 1.0f) pwm_lfo_phase -= 1.0f;
        float lfo_depth = ((float)pwm_depth / 127.0f) * 0.44f;
        current_duty = 0.5f + sinf(pwm_lfo_phase * 6.28318530f) * lfo_depth;
        if (current_duty < 0.05f) current_duty = 0.05f;
        if (current_duty > 0.95f) current_duty = 0.95f;
    }

    if (pwm_wav > 0 || pwm_depth > 0) {
        ui_live_pwm_duty = current_duty;
    } else {
        float eg_duty = 0.5f;
        for (int v = 0; v < 6; v++) {
            if (voices[v].active) {
                float d = 0.5f + voices[v].flt_env.value * 0.44f;
                if (d < 0.05f) d = 0.05f;
                if (d > 0.95f) d = 0.95f;
                eg_duty = d;
                break;
            }
        }
        ui_live_pwm_duty = eg_duty;
    }

    // --- Precompute Pitch & Detune Ratios (block-rate, ~88 Hz) ---
    float osc1_pitch_ratio = 1.0f;
    float osc2_pitch_ratio = 1.0f;
    float osc3_pitch_ratio = 1.0f;

    // Precompute FM parameters (block-rate, ~88 Hz)
    float fm_r[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
    float fm_l[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
    uint8_t fm_alg = 1;
    float fm_fb = 0.0f;

    if (engineMode == 1) {
        if (classic_playMode == 0) {
            // CLASSIC POLY: Semitone tuning with musical cents detune (35 cents total spread)
            float det_cents = ((float)poly2_detune / 127.0f) * 35.0f;
            float det1 = exp2f(det_cents / 2400.0f);
            float det2 = exp2f(-det_cents / 2400.0f);
            if (mono_sync == 1) {
                osc1_pitch_ratio = exp2f((float)poly2_off1 / 12.0f);
                osc2_pitch_ratio = exp2f((float)poly2_off2 / 12.0f);
            } else {
                osc1_pitch_ratio = exp2f((float)poly2_off1 / 12.0f) * det1;
                osc2_pitch_ratio = exp2f((float)poly2_off2 / 12.0f) * det2;
            }
        } else {
            // CLASSIC MONO: 3-Osc Stack / Sync (authentic 63 divisor & anchor)
            float one2one_1 = (float)mono_tune1 / 63.0f;
            osc1_pitch_ratio = exp2f(one2one_1);

            float one2one_2 = (float)mono_tune2 / 63.0f;
            if (mono_sync == 1) {
                osc2_pitch_ratio = exp2f(one2one_2);
            } else {
                float det1 = 1.0f + ((float)mono_detune / 127.0f) * 0.03f;
                float det2 = 1.0f - ((float)mono_detune / 127.0f) * 0.03f;
                osc1_pitch_ratio *= det1;
                osc2_pitch_ratio = exp2f(one2one_2) * det2;
                osc3_pitch_ratio = 1.0f;
            }
        }
    } else if (engineMode == 2 || engineMode == 4) {
        float ratio_scale = exp2f((float)fm_ratio / 12.0f);
        if (fm_template < 5) {
            fm_r[0] = fmTemplatesDb[fm_template].r1;
            fm_r[1] = fmTemplatesDb[fm_template].r2 * ((fm_ratio != 0) ? ratio_scale : 1.0f);
            fm_r[2] = fmTemplatesDb[fm_template].r3 * ((fm_ratio != 0) ? ratio_scale : 1.0f);
            fm_r[3] = fmTemplatesDb[fm_template].r4 * ((fm_ratio != 0) ? ratio_scale : 1.0f);
            fm_l[0] = fmTemplatesDb[fm_template].l1;
            fm_l[1] = fmTemplatesDb[fm_template].l2;
            fm_l[2] = fmTemplatesDb[fm_template].l3;
            fm_l[3] = fmTemplatesDb[fm_template].l4;
            fm_alg  = fmTemplatesDb[fm_template].alg;
            fm_fb   = (float)fmTemplatesDb[fm_template].fbd * 0.01f;
            if (fm_feedback > 0) {
                fm_fb += (float)fm_feedback * 0.02f;
            }
        } else {
            fm_alg = 1;
            fm_fb = (float)fm_feedback * 0.02f;
            fm_r[0] = 1.0f;
            fm_r[1] = ratio_scale;
            fm_r[2] = ratio_scale * 1.5f;
            fm_r[3] = ratio_scale * 2.0f;
            fm_l[0] = 1.0f;
            fm_l[1] = 0.8f;
            fm_l[2] = 0.6f;
            fm_l[3] = 0.4f;
        }
    }

    // --- Cache global envelope rates (only recompute when values change, avoiding 72 powf calls every 11ms!) ---
    static int last_amp_atk = -1, last_amp_dec = -1, last_amp_sus = -1, last_amp_rel = -1;
    static int last_flt_atk = -1, last_flt_dec = -1, last_flt_sus = -1, last_flt_rel = -1;
    static int last_pitch_atk = -1, last_pitch_dec = -1, last_pitch_sus = -1;

    if (amp_atk != last_amp_atk || amp_dec != last_amp_dec || amp_sus != last_amp_sus || amp_rel != last_amp_rel ||
        flt_atk != last_flt_atk || flt_dec != last_flt_dec || flt_sus != last_flt_sus || flt_rel != last_flt_rel ||
        pitch_atk != last_pitch_atk || pitch_dec != last_pitch_dec || pitch_sus != last_pitch_sus) {
        last_amp_atk = amp_atk; last_amp_dec = amp_dec; last_amp_sus = amp_sus; last_amp_rel = amp_rel;
        last_flt_atk = flt_atk; last_flt_dec = flt_dec; last_flt_sus = flt_sus; last_flt_rel = flt_rel;
        last_pitch_atk = pitch_atk; last_pitch_dec = pitch_dec; last_pitch_sus = pitch_sus;
        update_global_envelope_rates();
    }

    float log2_base_hz = log2f(base_hz);

    float effective_flt2_cutoff = (float)flt2_cutoff;
    if (flt_link == 1) {
        effective_flt2_cutoff = (float)flt_cutoff + ((float)flt2_cutoff - 64.0f);
        if (effective_flt2_cutoff < 0.0f) effective_flt2_cutoff = 0.0f;
        if (effective_flt2_cutoff > 127.0f) effective_flt2_cutoff = 127.0f;
    }
    float base_hz2 = Lin2Exp(effective_flt2_cutoff, 20.0f, 16000.0f);
    float log2_base_hz2 = log2f(base_hz2);
    float reso2 = (float)(flt2_reso & 0x7F) / 127.0f;

    // Compute portamento rate matching original: fscale(0, 127, 0, 150, val, -4.0f)
    float portaRate = 0.0f;
    float portaStep = 1.0f;
    if (portamento > 0) {
        portaRate = fscale(0.0f, 127.0f, 0.0f, 150.0f, (float)portamento, -4.0f);
        if (portaRate > 0.0f) {
            portaStep = 1.0f / portaRate;
            if (portaStep > 1.0f) portaStep = 1.0f;
        }
    }

    // --- Global Vibrato & Tremolo ASR Parameter Step Calculations ---
    static int last_vibr_atk = -1, last_vibr_rel = -1;
    static float g_vibr_atk_step = 0.1f, g_vibr_rel_step = 0.1f;
    if (vibr_atk != last_vibr_atk || vibr_rel != last_vibr_rel) {
        last_vibr_atk = vibr_atk; last_vibr_rel = vibr_rel;
        float v_atkTime = fscale(0.0f, 127.0f, 0.0f, 10.0f, (float)vibr_atk, -3.0f);
        if (v_atkTime < 0.001f) v_atkTime = 0.001f;
        g_vibr_atk_step = 1.0f / (v_atkTime * ENVELOPE_UPDATE_RATE);

        if (vibr_rel == 0) {
            g_vibr_rel_step = 0.0f;
        } else {
            float v_relTime = fscale(1.0f, 127.0f, 0.01f, 5.0f, (float)vibr_rel, -3.0f);
            if (v_relTime < 0.001f) v_relTime = 0.001f;
            g_vibr_rel_step = 1.0f / (v_relTime * ENVELOPE_UPDATE_RATE);
        }
    }
    float g_vibr_sus = (float)vibr_sus / 127.0f;

    static int last_trem_atk = -1, last_trem_rel = -1;
    static float g_trem_atk_step = 0.1f, g_trem_rel_step = 0.1f;
    if (trem_atk != last_trem_atk || trem_rel != last_trem_rel) {
        last_trem_atk = trem_atk; last_trem_rel = trem_rel;
        float t_atkTime = fscale(0.0f, 127.0f, 0.0f, 10.0f, (float)trem_atk, -3.0f);
        if (t_atkTime < 0.001f) t_atkTime = 0.001f;
        g_trem_atk_step = 1.0f / (t_atkTime * ENVELOPE_UPDATE_RATE);

        if (trem_rel == 0) {
            g_trem_rel_step = 0.0f;
        } else {
            float t_relTime = fscale(1.0f, 127.0f, 0.01f, 5.0f, (float)trem_rel, -3.0f);
            if (t_relTime < 0.001f) t_relTime = 0.001f;
            g_trem_rel_step = 1.0f / (t_relTime * ENVELOPE_UPDATE_RATE);
        }
    }
    float g_trem_sus = (float)trem_sus / 127.0f;

    static int last_flt_lfo_atk = -1, last_flt_lfo_rel = -1;
    static float g_flt_lfo_atk_step = 0.1f, g_flt_lfo_rel_step = 0.1f;
    if (flt_lfo_atk != last_flt_lfo_atk || flt_lfo_rel != last_flt_lfo_rel) {
        last_flt_lfo_atk = flt_lfo_atk; last_flt_lfo_rel = flt_lfo_rel;
        float f_atkTime = fscale(0.0f, 127.0f, 0.0f, 10.0f, (float)flt_lfo_atk, -3.0f);
        if (f_atkTime < 0.001f) f_atkTime = 0.001f;
        g_flt_lfo_atk_step = 1.0f / (f_atkTime * ENVELOPE_UPDATE_RATE);

        if (flt_lfo_rel == 0) {
            g_flt_lfo_rel_step = 0.0f;
        } else {
            float f_relTime = fscale(1.0f, 127.0f, 0.01f, 5.0f, (float)flt_lfo_rel, -3.0f);
            if (f_relTime < 0.001f) f_relTime = 0.001f;
            g_flt_lfo_rel_step = 1.0f / (f_relTime * ENVELOPE_UPDATE_RATE);
        }
    }
    float g_flt_lfo_sus = (float)flt_lfo_sus / 127.0f;

    int newest_held_voice = -1;
    uint32_t newest_held_time = 0;
    int newest_rel_voice = -1;
    uint32_t newest_rel_time = 0;

    for (int v = 0; v < POLY_VOICES; v++) {
        if (voices[v].active && voices[v].amp_env.state != ENV_DONE) {
            if (voices[v].amp_env.state != ENV_RELEASE) {
                if (voices[v].timestamp >= newest_held_time) {
                    newest_held_time = voices[v].timestamp;
                    newest_held_voice = v;
                }
            } else {
                if (voices[v].timestamp >= newest_rel_time) {
                    newest_rel_time = voices[v].timestamp;
                    newest_rel_voice = v;
                }
            }

            voices[v].vibr_asr.attack_step = g_vibr_atk_step * block_scale;
            voices[v].vibr_asr.release_step = g_vibr_rel_step * block_scale;
            voices[v].vibr_asr.sustain_level = g_vibr_sus;
            ASR_computeSample(&voices[v].vibr_asr, vibr_inv == 1);

            voices[v].trem_asr.attack_step = g_trem_atk_step * block_scale;
            voices[v].trem_asr.release_step = g_trem_rel_step * block_scale;
            voices[v].trem_asr.sustain_level = g_trem_sus;
            ASR_computeSample(&voices[v].trem_asr, trem_inv == 1);

            voices[v].flt_lfo_asr.attack_step = g_flt_lfo_atk_step * block_scale;
            voices[v].flt_lfo_asr.release_step = g_flt_lfo_rel_step * block_scale;
            voices[v].flt_lfo_asr.sustain_level = g_flt_lfo_sus;
            ASR_computeSample(&voices[v].flt_lfo_asr, flt_lfo_inv == 1);

            // Apply portamento slide per voice ONCE per block
            if (portaRate > 0.0f) {
                voices[v].current_note += ((float)voices[v].note - voices[v].current_note) * (portaStep * block_scale);
            } else if (voices[v].is_seq && fabsf((float)voices[v].note - voices[v].current_note) > 0.01f) {
                voices[v].current_note += ((float)voices[v].note - voices[v].current_note) * (0.15f * block_scale);
            } else {
                voices[v].current_note = (float)voices[v].note;
            }
            if (voices[v].current_note < 1.0f) voices[v].current_note = 1.0f;
            if (voices[v].current_note > 127.0f) voices[v].current_note = 127.0f;

            // Pitch EG: Only advance while key is held down (disabled in Mono HardSync mode)
            // On note release, hold pitch_env.value steady so the sound decays at its release pitch.
            bool is_sync = (mono_sync == 1 && (engineMode == 1 || engineMode == 3));

            // Pitch EG: Only advance while key is held down (disabled when Hard Sync is active)
            if (v == ui_glide_voice) {
                if (portaRate > 0.0f) {
                    float span = fabsf((float)voices[v].note - ui_glide_start_note);
                    float rem  = fabsf((float)voices[v].note - voices[v].current_note);
                    if (span > 0.05f && rem > 0.03f) {
                        float ratio = rem / span;
                        if (ratio <= 0.02f) {
                            ui_glide_voice = -1;
                            ui_live_glide_prog = -1.0f;
                        } else {
                            if (ratio > 1.0f) ratio = 1.0f;
                            float p = ui_fast_neg_ln(ratio) * (1.0f / 3.912f);
                            if (p < 0.0f) p = 0.0f;
                            if (p > 1.0f) p = 1.0f;
                            ui_live_glide_prog = p;
                        }
                    } else {
                        ui_glide_voice = -1;
                        ui_live_glide_prog = -1.0f;
                    }
                } else {
                    ui_glide_voice = -1;
                    ui_live_glide_prog = -1.0f;
                }
            }
            if (!is_sync) {
                if (voices[v].amp_env.state != ENV_RELEASE) {
                    voices[v].pitch_env.attackRate = g_pitch_attackRate * block_scale;
                    voices[v].pitch_env.decayRate = g_pitch_decayRate * block_scale;
                    voices[v].pitch_env.sustainLevel = g_pitch_sustainLevel;
                    ADSR_computeSample(&voices[v].pitch_env);
                }
            }

            voices[v].flt_env.attackRate = g_flt_attackRate * block_scale;
            voices[v].flt_env.decayRate = g_flt_decayRate * block_scale;
            voices[v].flt_env.sustainLevel = g_flt_sustainLevel;
            voices[v].flt_env.releaseRate = (voices[v].is_seq ? g_seq_flt_releaseRate : g_flt_releaseRate) * block_scale;

            ADSR_computeSample(&voices[v].flt_env);

            if (v == ui_env_voice) {
                ui_live_amp_pos = voices[v].active ? ui_calc_env_pos(&voices[v].amp_env, true, &ui_amp_prev_state, &ui_amp_rel_start) : -1.0f;
                ui_live_flt_pos = paraphonic_mode
                    ? ui_calc_env_pos(&global_flt_env, true, &ui_flt_prev_state, &ui_flt_rel_start)
                    : (voices[v].active ? ui_calc_env_pos(&voices[v].flt_env, true, &ui_flt_prev_state, &ui_flt_rel_start) : -1.0f);
                ui_live_pitch_pos = (voices[v].active && voices[v].amp_env.state != ENV_RELEASE && voices[v].amp_env.state != ENV_DONE)
                    ? ui_calc_env_pos(&voices[v].pitch_env, false, &ui_pitch_prev_state, &ui_pitch_rel_start) : -1.0f;
                ui_live_vibr_asr_pos = voices[v].active ? ui_calc_asr_pos(&voices[v].vibr_asr, vibr_inv == 1) : -1.0f;
                ui_live_trem_asr_pos = voices[v].active ? ui_calc_asr_pos(&voices[v].trem_asr, trem_inv == 1) : -1.0f;
                ui_live_flt_asr_pos  = voices[v].active ? ui_calc_asr_pos(&voices[v].flt_lfo_asr, flt_lfo_inv == 1) : -1.0f;
                ui_live_pan_pos = (voices[v].active && PanMode_LCD > 0) ? voices[v].pan_pos : -2.0f;
                ui_live_pan_dir = (PanPol_LCD == 2) ? ((voices[v].pan_pol_mult < 0.0f) ? -1 : 1) : ((PanPol_LCD == 1) ? -1 : 1);
            }

            if (pwm_wav > 0 || pwm_depth > 0) {
                voices[v].duty = current_duty;
            } else {
                // EG Mode: Per-voice envelope modulation following this voice's envelope
                float eg_val = voices[v].flt_env.value;
                float sweep_depth = (flt_eg_depth != 0) ? (((float)flt_eg_depth / 63.0f) * 0.40f) : 0.38f;
                float d = 0.50f + eg_val * sweep_depth;
                if (d < 0.05f) d = 0.05f;
                if (d > 0.95f) d = 0.95f;
                voices[v].duty = d;
            }

            float pitch_mod = 1.0f;
            if (!is_sync) {
                if (pitch_pdp != 0 && voices[v].pitch_env.value > 0.0001f) {
                    float adjPitch = voices[v].pitch_env.value * (float)pitch_pdp;
                    pitch_mod = exp2f(adjPitch / 12.0f);
                }
            }

            // Live update oscillator frequencies & phase increments from current_note (with analog drift)
            float base_freq = 440.0f * exp2f((voices[v].current_note + voices[v].drift_cents - 69.0f) * 0.08333333f);

            float freq1 = base_freq * osc1_pitch_ratio * pitch_mod;
            if (freq1 < 20.0f) freq1 = 20.0f;
            if (freq1 > 20000.0f) freq1 = 20000.0f;
            voices[v].phase_inc = freq1 / SAMPLERATE;
            voices[v].dt = voices[v].phase_inc * pitch_bend_factor;
            voices[v].inv_dt = (voices[v].dt > 0.00001f) ? (1.0f / voices[v].dt) : 1000.0f;

            if (engineMode == 1) {
                float sync_pitch_factor = 1.0f;
                if (mono_sync == 1 && mono_pdp != 0) {
                    float adjPitchSync = voices[v].flt_env.value * ((float)mono_pdp * (48.0f / 63.0f));
                    sync_pitch_factor = exp2f(adjPitchSync / 12.0f);
                }
                float freq2 = base_freq * osc2_pitch_ratio * sync_pitch_factor * pitch_mod;
                if (freq2 < 20.0f) freq2 = 20.0f;
                if (freq2 > 20000.0f) freq2 = 20000.0f;
                voices[v].phase_inc2 = freq2 / SAMPLERATE;
                voices[v].dt2 = voices[v].phase_inc2 * pitch_bend_factor;
                voices[v].inv_dt2 = (voices[v].dt2 > 0.00001f) ? (1.0f / voices[v].dt2) : 1000.0f;

                if (classic_playMode == 0) {
                    float sub_ratio = (sub_oct == 0) ? 0.5f : 0.25f;
                    float freq_sub = freq1 * sub_ratio;
                    voices[v].phase_inc_sub = freq_sub / SAMPLERATE;
                    voices[v].dt_sub = voices[v].phase_inc_sub * pitch_bend_factor;
                    voices[v].inv_dt_sub = (voices[v].dt_sub > 0.00001f) ? (1.0f / voices[v].dt_sub) : 1000.0f;
                } else {
                    float freq3 = base_freq * osc3_pitch_ratio * pitch_mod;
                    if (freq3 < 20.0f) freq3 = 20.0f;
                    if (freq3 > 20000.0f) freq3 = 20000.0f;
                    voices[v].phase_inc3 = freq3 / SAMPLERATE;
                    voices[v].dt3 = voices[v].phase_inc3 * pitch_bend_factor;
                    voices[v].inv_dt3 = (voices[v].dt3 > 0.00001f) ? (1.0f / voices[v].dt3) : 1000.0f;
                }
            } else if (engineMode == 0) {
                float spread_factor = ((float)super_spread / 127.0f) * 0.4f;
                int n_oscs = get_super_osc_count();
                const float *offsets = (n_oscs == 3) ? super_offsets3 : ((n_oscs == 4) ? super_pulse_offsets : super_offsets);
                for (int k = 0; k < n_oscs; k++) {
                    float osc_ratio = 1.0f + offsets[k] * spread_factor;
                    float freq_k = base_freq * osc_ratio * pitch_mod;
                    if (freq_k < 20.0f) freq_k = 20.0f;
                    if (freq_k > 20000.0f) freq_k = 20000.0f;
                    voices[v].super_phase_inc[k] = freq_k / SAMPLERATE;
                    voices[v].super_dt[k] = voices[v].super_phase_inc[k];
                    voices[v].super_inv_dt[k] = (voices[v].super_dt[k] > 0.00001f) ? (1.0f / voices[v].super_dt[k]) : 1000.0f;
                }
            } else if (engineMode == 2 || engineMode == 4) {
                for (int k = 0; k < 4; k++) {
                    float freq_k = base_freq * fm_r[k] * pitch_mod;
                    if (freq_k < 20.0f) freq_k = 20.0f;
                    if (freq_k > 20000.0f) freq_k = 20000.0f;
                    voices[v].fm_phase_inc[k] = (freq_k * _2PI) / SAMPLERATE;
                }
                float base_idx = (float)fm_index * 0.05f;
                float env_sweep = voices[v].flt_env.value * ((float)fm_envdep * 0.1f);
                float tot_idx = base_idx + env_sweep;
                if (tot_idx < 0.0f) tot_idx = 0.0f;
                voices[v].fm_total_index = tot_idx;
            }

            voices[v].amp_env.attackRate = g_amp_attackRate;
            voices[v].amp_env.decayRate = g_amp_decayRate;
            voices[v].amp_env.sustainLevel = g_amp_sustainLevel;
            voices[v].amp_env.releaseRate = voices[v].is_seq ? g_seq_amp_releaseRate : g_amp_releaseRate;

            // Real-time Amp Velocity scale update
            voices[v].velocity_scale = amp_vel_depth + ((float)voices[v].velocity / 127.0f) * (1.0f - amp_vel_depth);

            // Filter Velocity scaling
            float v_filtVel = fscale(0.0f, 1.0f, flt_vel_depth, 1.0f, (float)voices[v].velocity / 127.0f, -3.0f);

            // KeyTrack (1:1 tracking at depth=64, scaled around A4 note 69, with bipolar exponent weighting)
            float key_octaves = 0.0f;
            if (key_trk_sw) {
                float note_offset = (float)voices[v].note - 69.0f;
                float exp_offset = ((float)key_trk_exp - 64.0f) / 64.0f;
                // Bipolar exponent weight: 64 is linear (1.0).
                // >64 increases weight on upper register; <64 increases weight on lower register.
                float exp_weight = exp2f((note_offset * (1.0f / 36.0f)) * exp_offset);
                key_octaves = (note_offset * (1.0f / 12.0f)) * ((float)key_trk_dep / 64.0f) * exp_weight;
            }

            float eg_octaves = voices[v].flt_env.value * (((float)flt_eg_depth / 63.0f) * 6.0f);
            float f_octaves = log2_base_hz + eg_octaves + key_octaves;
            float target_hz = exp2f(f_octaves) * v_filtVel;
            if (target_hz < 20.0f) target_hz = 20.0f;
            if (target_hz > 20000.0f) target_hz = 20000.0f;

            SetFilterRamp(&voices[v].vcf, target_hz / 44100.0f, reso, inv_frames);

            float f2_octaves = log2_base_hz2 + eg_octaves + key_octaves;
            float target_hz2 = exp2f(f2_octaves) * v_filtVel;
            if (target_hz2 < 20.0f) target_hz2 = 20.0f;
            if (target_hz2 > 20000.0f) target_hz2 = 20000.0f;

            SetFilterRamp(&voices[v].vcf2, target_hz2 / 44100.0f, reso2, inv_frames);
        }
    }
    int newest_active_voice = (newest_held_voice >= 0) ? newest_held_voice : newest_rel_voice;

    if (paraphonic_mode) {
        global_flt_env.attackRate = g_flt_attackRate * block_scale;
        global_flt_env.decayRate = g_flt_decayRate * block_scale;
        global_flt_env.sustainLevel = g_flt_sustainLevel;
        global_flt_env.releaseRate = g_flt_releaseRate * block_scale;
        ADSR_computeSample(&global_flt_env);

        float key_octaves = 0.0f;
        if (key_trk_sw && newest_active_voice >= 0) {
            float note_offset = (float)voices[newest_active_voice].note - 69.0f;
            float exp_offset = ((float)key_trk_exp - 64.0f) / 64.0f;
            float exp_weight = exp2f((note_offset * (1.0f / 36.0f)) * exp_offset);
            key_octaves = (note_offset * (1.0f / 12.0f)) * ((float)key_trk_dep / 64.0f) * exp_weight;
        }

        float eg_octaves = global_flt_env.value * (((float)flt_eg_depth / 63.0f) * 6.0f);
        float f_octaves = log2_base_hz + eg_octaves + key_octaves;
        float target_hz = exp2f(f_octaves);
        if (target_hz < 20.0f) target_hz = 20.0f;
        if (target_hz > 20000.0f) target_hz = 20000.0f;
        SetFilterRamp(&global_vcf, target_hz / 44100.0f, reso, inv_frames);

        float f2_octaves = log2_base_hz2 + eg_octaves + key_octaves;
        float target_hz2 = exp2f(f2_octaves);
        if (target_hz2 < 20.0f) target_hz2 = 20.0f;
        if (target_hz2 > 20000.0f) target_hz2 = 20000.0f;
        SetFilterRamp(&global_vcf2, target_hz2 / 44100.0f, reso2, inv_frames);
    }

    // --- Precompute LFO frequencies, phase increments, and depths ---
    static float last_vibr_speed_mod = 1.0f;
    static float last_trem_speed_mod = 1.0f;
    static float last_flt_speed_mod = 1.0f;

    float vibr_speed_mod = 1.0f;
    float trem_speed_mod = 1.0f;
    float flt_speed_mod = 1.0f;

    if (newest_active_voice >= 0) {
        if (vibr_atk > 0 && (vibr_des == 0 || vibr_des == 2)) {
            vibr_speed_mod = voices[newest_active_voice].vibr_asr.value;
            last_vibr_speed_mod = vibr_speed_mod;
        } else {
            vibr_speed_mod = 1.0f;
            last_vibr_speed_mod = 1.0f;
        }

        if (trem_atk > 0 && (trem_des == 0 || trem_des == 2)) {
            trem_speed_mod = voices[newest_active_voice].trem_asr.value;
            last_trem_speed_mod = trem_speed_mod;
        } else {
            trem_speed_mod = 1.0f;
            last_trem_speed_mod = 1.0f;
        }

        if (flt_lfo_atk > 0 && (flt_lfo_des == 0 || flt_lfo_des == 2)) {
            flt_speed_mod = voices[newest_active_voice].flt_lfo_asr.value;
            last_flt_speed_mod = flt_speed_mod;
        } else {
            flt_speed_mod = 1.0f;
            last_flt_speed_mod = 1.0f;
        }
    } else {
        // When no voices are currently active (held or releasing):
        // If Release == 0, keep the speed exactly where it was when the key was released.
        if (vibr_rel == 0 && vibr_atk > 0 && (vibr_des == 0 || vibr_des == 2)) {
            vibr_speed_mod = last_vibr_speed_mod;
        } else {
            vibr_speed_mod = 1.0f;
            last_vibr_speed_mod = 1.0f;
        }

        if (trem_rel == 0 && trem_atk > 0 && (trem_des == 0 || trem_des == 2)) {
            trem_speed_mod = last_trem_speed_mod;
        } else {
            trem_speed_mod = 1.0f;
            last_trem_speed_mod = 1.0f;
        }

        if (flt_lfo_rel == 0 && flt_lfo_atk > 0 && (flt_lfo_des == 0 || flt_lfo_des == 2)) {
            flt_speed_mod = last_flt_speed_mod;
        } else {
            flt_speed_mod = 1.0f;
            last_flt_speed_mod = 1.0f;
        }
    }

    float vibr_freq = lfo_speed_to_hz(vibr_speed) * vibr_speed_mod;
    float vibr_phase_inc = vibr_freq / SAMPLERATE;

    float trem_freq = lfo_speed_to_hz(amp_lfo_rate) * trem_speed_mod;
    float trem_phase_inc = trem_freq / SAMPLERATE;

    float flt_lfo_freq = lfo_speed_to_hz(flt_lfo_speed) * flt_speed_mod;
    float flt_lfo_phase_inc = flt_lfo_freq / SAMPLERATE;

    ui_live_vibr_speed_mod = vibr_speed_mod;
    ui_live_trem_speed_mod = trem_speed_mod;
    ui_live_flt_speed_mod  = flt_speed_mod;
    if (newest_active_voice >= 0 && voices[newest_active_voice].active) {
        ui_live_vibr_depth_mod = (vibr_atk > 0 && (vibr_des == 1 || vibr_des == 2)) ? voices[newest_active_voice].vibr_asr.value : 1.0f;
        ui_live_trem_depth_mod = (trem_atk > 0 && (trem_des == 1 || trem_des == 2)) ? voices[newest_active_voice].trem_asr.value : 1.0f;
        ui_live_flt_depth_mod  = (flt_lfo_atk > 0 && (flt_lfo_des == 1 || flt_lfo_des == 2)) ? voices[newest_active_voice].flt_lfo_asr.value : 1.0f;
    } else {
        ui_live_vibr_depth_mod = 1.0f;
        ui_live_trem_depth_mod = 1.0f;
        ui_live_flt_depth_mod  = 1.0f;
    }

    float norm_vibr_depth = (float)vibr_depth / 127.0f;
    float vibr_base_amp = 0.25f * norm_vibr_depth * norm_vibr_depth;

    float trem_base_amp = (float)amp_lfo_depth / 127.0f;

    float pan_lfo_freq = lfo_speed_to_hz(PanRate_LCD);
    float pan_lfo_phase_inc = pan_lfo_freq / SAMPLERATE;

    // Synchronize Ring Modulator parameters and precompute carrier phase increment
    int lead_v = (newest_active_voice >= 0) ? newest_active_voice : 0;
    float v_rm_freq = 440.0f * exp2f((voices[lead_v].current_note - 69.0f) * 0.08333333f) * pitch_bend_factor;
    float flt_lfo_val = compute_lfo_sample(mapped_flt_wave, flt_lfo_phase, &flt_snh_state, &flt_snh_val, &flt_rng_seed);
    RingMod_sync_params(voices[lead_v].pitch_env.value, v_rm_freq, flt_lfo_val);

    // Precompute block-constant drive and stereo coefficients outside the sample loop
    float drive_gain = 1.0f;
    float drive_makeup = 1.0f;
    if (drive_curve >= 1 && drive_curve <= 3 && drive_amt > 0) {
        drive_gain = 1.0f + ((float)drive_amt * (1.0f / 127.0f)) * 7.0f;
        drive_makeup = 1.0f / sqrtf(sqrtf(drive_gain));
    }
    float fb_amt = (float)drive_amt * (1.0f / 127.0f);
    float fb_gain = 1.0f + fb_amt * 3.5f;
    float out_drive = 1.0f + fb_amt * 0.85f;
    bool is_mono_voice = true;
    bool has_per_voice_flt_lfo = (flt_lfo_depth > 0 && flt_lfo_atk > 0 && (flt_lfo_des == 1 || flt_lfo_des == 2));
    float fm_depth_oct = ((float)flt_fm_amt * (1.0f / 127.0f)) * 3.5f;

    bool any_active = false;

    for (uint16_t i = 0; i < samples; i += 2) {
        float mix_L = 0.0f;
        float mix_R = 0.0f;
        float pre_flt_mix_L = 0.0f;
        float pre_flt_mix_R = 0.0f;

        // Advance global LFOs at audio sample rate
        float vibr_raw = compute_lfo_sample(vibr_wave, vibr_lfo_phase, &vibr_snh_state, &vibr_snh_val, &vibr_rng_seed);
        vibr_lfo_phase += vibr_phase_inc;
        if (vibr_lfo_phase >= 1.0f) vibr_lfo_phase -= 1.0f;
        ui_live_vibr_lfo_phase = vibr_lfo_phase;

        float trem_raw = compute_lfo_sample(amp_lfo_wave, trem_lfo_phase, &trem_snh_state, &trem_snh_val, &trem_rng_seed);
        trem_lfo_phase += trem_phase_inc;
        if (trem_lfo_phase >= 1.0f) trem_lfo_phase -= 1.0f;
        ui_live_trem_lfo_phase = trem_lfo_phase;

        // Advance Filter LFO at audio sample rate (44.1 kHz, zero aliasing)
        float flt_raw = 0.0f;
        float flt_mod = 1.0f;
        if (flt_lfo_depth > 0) {
            flt_raw = compute_lfo_sample(mapped_flt_wave, flt_lfo_phase, &flt_snh_state, &flt_snh_val, &flt_rng_seed);
            flt_lfo_phase += flt_lfo_phase_inc;
            if (flt_lfo_phase >= 1.0f) flt_lfo_phase -= 1.0f;
            ui_live_flt_lfo_phase = flt_lfo_phase;
            flt_mod = fast_exp2_lfo(flt_raw * flt_depth_oct);
        } else {
            flt_lfo_phase += flt_lfo_phase_inc;
            if (flt_lfo_phase >= 1.0f) flt_lfo_phase -= 1.0f;
            ui_live_flt_lfo_phase = flt_lfo_phase;
        }

        // Smooth tremolo LFO transitions to eliminate click/pop noise from sharp jumps (Saw Up, Square, Saw Down, S&H)
        trem_lfo_smoothed += 0.03f * (trem_raw - trem_lfo_smoothed);

        float pan_lfo_val = 0.0f;
        if (PanMode_LCD == 6) {
            pan_lfo_val = flt_raw;
        } else if (PanMode_LCD == 7) {
            pan_lfo_val = trem_lfo_smoothed;
        } else if (PanMode_LCD == 8) {
            pan_lfo_val = vibr_raw;
        } else if (PanMode_LCD == 9) {
            pan_lfo_val = (pan_lfo_phase < 0.5f) ? (pan_lfo_phase * 4.0f - 1.0f) : (3.0f - pan_lfo_phase * 4.0f);
        } else if (PanMode_LCD == 10) {
            pan_lfo_val = sinetable[(int)(pan_lfo_phase * 1024.0f) & 1023];
        } else if (PanMode_LCD == 11) {
            // LFO RAMP: continuous unidirectional sweep with 4% click-free flyback
            if (pan_lfo_phase < 0.96f) {
                pan_lfo_val = -1.0f + (pan_lfo_phase * (2.0f / 0.96f));
            } else {
                pan_lfo_val = 1.0f - ((pan_lfo_phase - 0.96f) * (2.0f / 0.04f));
            }
        } else if (PanMode_LCD == 12) {
            float target_sq = (pan_lfo_phase < 0.5f) ? -1.0f : 1.0f;
            pan_pingpong_val += (target_sq - pan_pingpong_val) * 0.008f;
            pan_lfo_val = pan_pingpong_val;
        }

        if (PanMode_LCD >= 9 && PanMode_LCD <= 12) {
            pan_lfo_phase += pan_lfo_phase_inc;
            if (pan_lfo_phase >= 1.0f) {
                pan_lfo_phase -= 1.0f;
            }
            ui_live_pan_lfo_phase = pan_lfo_phase;
        }

        // Smooth pitch bend continuously at audio sample rate (eliminates all zipper noise & clicks)
        pitch_bend_factor += (pitch_bend_target - pitch_bend_factor) * 0.005f;
        pitch_wheel_val += (pitch_wheel_norm - pitch_wheel_val) * 0.005f;

        float vibr_lfo_out = vibr_raw * vibr_base_amp;
        float trem_lfo_out = trem_lfo_smoothed * trem_base_amp;

        for (int v = 0; v < POLY_VOICES; v++) {
            if (!voices[v].active) continue;

            float env_val = ADSR_computeSample(&voices[v].amp_env);
            if (voices[v].amp_env.state == ENV_DONE) {
                voices[v].active = false;
                continue;
            }

            any_active = true;

            if (env_val > 0.0001f) {
                float osc_out = 0.0f;
                float osc_out_L = 0.0f;
                float osc_out_R = 0.0f;
                float y1 = 0.0f;
                float y2 = 0.0f;
                float y3 = 0.0f;
                float sub_s = 0.0f;
                float total_fm = 0.0f;
                if ((engineMode == 1 || engineMode == 3) && (fm_depth > 0 || fm_env_mod != 0)) {
                    total_fm = (float)fm_depth / 127.0f;
                    if (fm_env_mod != 0) {
                        total_fm += ((float)fm_env_mod / 63.0f) * voices[v].flt_env.value;
                        if (total_fm < 0.0f) total_fm = 0.0f;
                    }
                }

                if (engineMode == 1 || engineMode == 3) {
                    if (classic_playMode == 0 && engineMode != 3) {
                        // --- CLASSIC POLY: Osc 1, Osc 2, HardSync, Sub-Osc ---
                        y2 = render_osc_fast(poly2_wave2, voices[v].phase2, voices[v].dt2, voices[v].inv_dt2, voices[v].duty, &noise_rng_seed);
                        y2 = process_DCBlock(&voices[v].osc2_dcblock, y2);

                        y1 = render_osc_fast(poly2_wave1, voices[v].phase, voices[v].dt, voices[v].inv_dt, voices[v].duty, &noise_rng_seed);
                        y1 = process_DCBlock(&voices[v].osc_dcblock, y1);

                        if (mono_sync == 1) {
                            osc_out = y2;
                        } else if (total_fm > 0.001f) {
                            // Auto-fade ducking: As FM increases, Osc 2 direct audio smoothly fades out
                            // while Osc 1 carrier increases, maintaining rock-solid output loudness and pure FM tone
                            float duck = (total_fm > 1.0f) ? 1.0f : total_fm;
                            float g2 = 0.5f * (1.0f - duck);
                            float g1 = 1.0f - g2;
                            osc_out = g1 * y1 + g2 * y2;
                        } else {
                            osc_out = 0.5f * (y1 + y2);
                        }

                        if (sub_vol > 0) {
                            if (sub_wave == 0) {
                                sub_s = render_osc_fast(1, voices[v].phase_sub, voices[v].dt_sub, voices[v].inv_dt_sub, 0.5f, &noise_rng_seed);
                            } else {
                                sub_s = (voices[v].phase_sub < 0.5f) ? (4.0f * voices[v].phase_sub - 1.0f) : (3.0f - 4.0f * voices[v].phase_sub);
                            }
                            osc_out += sub_s * (((float)sub_vol / 127.0f) * 0.5f);
                        }
                    } else {
                        // --- CLASSIC MONO: 3-OSC Stack / HardSync (HQ 4-point PolyBLEP) ---
                        if (mono_sync == 1) {
                            // HardSync ON: 2-Osc HardSync (Osc 1 is Master trigger, Osc 2 is Slave audio)
                            y2 = render_osc_hq(mono_wave2, voices[v].phase2, voices[v].dt2, voices[v].inv_dt2, voices[v].duty, &noise_rng_seed);
                            y2 = process_DCBlock(&voices[v].osc2_dcblock, y2);
                            y1 = render_osc_hq(mono_wave1, voices[v].phase, voices[v].dt, voices[v].inv_dt, voices[v].duty, &noise_rng_seed);
                            y1 = process_DCBlock(&voices[v].osc_dcblock, y1);
                            osc_out = y2;
                        } else {
                            // HardSync OFF: 3-Osc Stack (Osc 1 + Osc 2 + Osc 3)
                            y1 = render_osc_hq(mono_wave1, voices[v].phase, voices[v].dt, voices[v].inv_dt, voices[v].duty, &noise_rng_seed);
                            y1 = process_DCBlock(&voices[v].osc_dcblock, y1);

                            y2 = render_osc_hq(mono_wave2, voices[v].phase2, voices[v].dt2, voices[v].inv_dt2, voices[v].duty, &noise_rng_seed);
                            y2 = process_DCBlock(&voices[v].osc2_dcblock, y2);

                            y3 = render_osc_hq(mono_wave3, voices[v].phase3, voices[v].dt3, voices[v].inv_dt3, voices[v].duty, &noise_rng_seed);
                            y3 = process_DCBlock(&voices[v].osc3_dcblock, y3);

                            if (total_fm > 0.001f) {
                                float duck = (total_fm > 1.0f) ? 1.0f : total_fm;
                                float g2 = 0.333333f * (1.0f - duck);
                                float g1 = 0.666667f - g2;
                                osc_out = g1 * y1 + g2 * y2 + 0.333333f * y3;
                            } else {
                                osc_out = 0.333333f * (y1 + y2 + y3);
                            }
                        }
                    }
                } else if (engineMode == 0) {
                    // --- SUPER OSC (Mono Filtered) ---
                    int n_oscs = get_super_osc_count();
                    float super_sum = 0.0f;
                    for (int k = 0; k < n_oscs; k++) {
                        float s = render_osc_fast(super_wave, voices[v].super_phase[k], voices[v].super_dt[k], voices[v].super_inv_dt[k], voices[v].duty, &noise_rng_seed);
                        super_sum += s;
                    }
                    float inv_n = (n_oscs == 3) ? (1.0f / 3.0f) : ((n_oscs == 4) ? 0.25f : 0.20f);
                    y1 = super_sum * inv_n;
                    osc_out = process_DCBlock(&voices[v].super_dcblock, y1);
                    osc_out_L = osc_out;
                    osc_out_R = osc_out;

                } else if (engineMode == 2 || engineMode == 4) {
                    // --- 4-OP FM ---
                    float fb_modulation = voices[v].fm_op4_out * fm_fb;
                    float phase4 = voices[v].fm_phase[3] + fb_modulation;
                    voices[v].fm_op4_out = fmSine(phase4);
                    float out4 = voices[v].fm_op4_out * fm_l[3];
                    float tot_idx = voices[v].fm_total_index;

                    float y = 0.0f;
                    switch (fm_alg) {
                        case 1: { // 4 -> 3 -> 2 -> 1
                            float out3 = fmSine(voices[v].fm_phase[2] + out4 * tot_idx) * fm_l[2];
                            float out2 = fmSine(voices[v].fm_phase[1] + out3 * tot_idx) * fm_l[1];
                            float out1 = fmSine(voices[v].fm_phase[0] + out2 * tot_idx) * fm_l[0];
                            y = out1;
                            break;
                        }
                        case 2: { // (4 + 3) -> 2 -> 1
                            float out3 = fmSine(voices[v].fm_phase[2]) * fm_l[2];
                            float out2 = fmSine(voices[v].fm_phase[1] + (out4 + out3) * tot_idx) * fm_l[1];
                            float out1 = fmSine(voices[v].fm_phase[0] + out2 * tot_idx) * fm_l[0];
                            y = out1;
                            break;
                        }
                        case 3: { // (4 -> 3) + 2 -> 1
                            float out3 = fmSine(voices[v].fm_phase[2] + out4 * tot_idx) * fm_l[2];
                            float out2 = fmSine(voices[v].fm_phase[1]) * fm_l[1];
                            float out1 = fmSine(voices[v].fm_phase[0] + (out3 + out2) * tot_idx) * fm_l[0];
                            y = out1;
                            break;
                        }
                        case 4: { // 4 -> (3 + 2) -> 1
                            float out3 = fmSine(voices[v].fm_phase[2] + out4 * tot_idx) * fm_l[2];
                            float out2 = fmSine(voices[v].fm_phase[1] + out4 * tot_idx) * fm_l[1];
                            float out1 = fmSine(voices[v].fm_phase[0] + (out3 + out2) * tot_idx) * fm_l[0];
                            y = out1;
                            break;
                        }
                        case 5: { // (4 -> 3 -> 1) + 2
                            float out3 = fmSine(voices[v].fm_phase[2] + out4 * tot_idx) * fm_l[2];
                            float out2 = fmSine(voices[v].fm_phase[1]) * fm_l[1];
                            float out1 = fmSine(voices[v].fm_phase[0] + out3 * tot_idx) * fm_l[0];
                            y = (out1 + out2) * 0.5f;
                            break;
                        }
                        case 6: { // 4 -> 3, 4 -> 2, 4 -> 1
                            float out3 = fmSine(voices[v].fm_phase[2] + out4 * tot_idx) * fm_l[2];
                            float out2 = fmSine(voices[v].fm_phase[1] + out4 * tot_idx) * fm_l[1];
                            float out1 = fmSine(voices[v].fm_phase[0] + out4 * tot_idx) * fm_l[0];
                            y = (out1 + out2 + out3) * 0.33f;
                            break;
                        }
                        case 7: { // (4 -> 3) + (2 -> 1)
                            float out3 = fmSine(voices[v].fm_phase[2] + out4 * tot_idx) * fm_l[2];
                            float out2 = fmSine(voices[v].fm_phase[1]) * fm_l[1];
                            float out1 = fmSine(voices[v].fm_phase[0] + out2 * tot_idx) * fm_l[0];
                            y = (out3 + out1) * 0.5f;
                            break;
                        }
                        case 8: { // Parallel 4 + 3 + 2 + 1 (Additive Tonewheel Organ)
                            float out3 = fmSine(voices[v].fm_phase[2]) * fm_l[2];
                            float out2 = fmSine(voices[v].fm_phase[1]) * fm_l[1];
                            float out1 = fmSine(voices[v].fm_phase[0]) * fm_l[0];
                            y = (out4 + out3 + out2 + out1) * 0.55f;
                            break;
                        }
                        default:
                            y = fmSine(voices[v].fm_phase[0]);
                            break;
                    }
                    y1 = y; // carrier for filter FM
                    osc_out = 0.40f * y;
                    osc_out = process_DCBlock(&voices[v].fm_dcblock, osc_out);
                }

                // Apply Vibrato pitch modulation and Tremolo amplitude modulation
                float voice_vibr = vibr_lfo_out;
                if (vibr_atk > 0 && (vibr_des == 1 || vibr_des == 2) && vibr_depth > 0) {
                    voice_vibr *= voices[v].vibr_asr.value;
                }
                float vibr_factor = 1.0f + voice_vibr;
                float total_pitch_mod = vibr_factor * pitch_bend_factor;

                float voice_trem = trem_lfo_out;
                if (trem_atk > 0 && (trem_des == 1 || trem_des == 2) && amp_lfo_depth > 0) {
                    voice_trem *= voices[v].trem_asr.value;
                }
                float trem_gain = 1.0f + voice_trem;
                if (trem_gain < 0.0f) trem_gain = 0.0f;

                if (engineMode != 0) {
                    osc_out_L = osc_out;
                    osc_out_R = osc_out;
                }

                // Filter Modulation: combine LFO and audio-rate Filter FM (MiniFreak style)
                float voice_flt_mod = flt_mod;
                if (has_per_voice_flt_lfo || flt_fm_amt > 0) {
                    float lfo_scale = has_per_voice_flt_lfo ? voices[v].flt_lfo_asr.value : 1.0f;
                    if (flt_fm_amt == 0 && lfo_scale >= 0.999f) {
                        voice_flt_mod = flt_mod;
                    } else {
                        float total_flt_oct = 0.0f;
                        if (flt_lfo_depth > 0) {
                            total_flt_oct += flt_raw * flt_depth_oct * lfo_scale;
                        }
                        if (flt_fm_amt > 0) {
                            float fm_src_sig;
                            switch (flt_fm_src) {
                                case 0:  fm_src_sig = y1; break;
                                case 1:  fm_src_sig = (engineMode == 1) ? y2 : ((engineMode == 0) ? render_osc_fast(super_wave, voices[v].super_phase[0], voices[v].super_dt[0], voices[v].super_inv_dt[0], voices[v].duty, &noise_rng_seed) : y1); break;
                                case 2:  fm_src_sig = (engineMode == 1) ? ((classic_playMode == 1) ? y3 : sub_s) : y1; break;
                                case 3:
                                default: fm_src_sig = FastNoise(&noise_rng_seed); break;
                            }
                            total_flt_oct += fm_src_sig * fm_depth_oct;
                        }
                        voice_flt_mod = (total_flt_oct != 0.0f) ? fast_exp2_lfo(total_flt_oct) : 1.0f;
                    }
                }

                if (paraphonic_mode) {
                    float v_gain = env_val * voices[v].velocity_scale * trem_gain;
                    if (PanMode_LCD > 0) {
                        float pan_gain_L = 1.0f, pan_gain_R = 1.0f;
                        compute_voice_pan_gains(v, global_flt_env.value, global_flt_env.state, env_val, voices[v].amp_env.state,
                                                voices[v].velocity_scale, voices[v].note, pan_lfo_val, &pan_gain_L, &pan_gain_R,
                                                pan_center_pre, pan_depth_pre, pan_slew_pre);
                        osc_out_L *= pan_gain_L;
                        osc_out_R *= pan_gain_R;
                    }
                    pre_flt_mix_L += osc_out_L * v_gain;
                    pre_flt_mix_R += osc_out_R * v_gain;
                } else {
                    if (is_mono_voice) {
                        float driven_L;
                        if (drive_curve == 4 && drive_amt > 0) {
                            driven_L = osc_out_L + fastTanh(voices[v].vcf.last_out * fb_gain) * fb_amt * 1.25f;
                        } else if (drive_curve > 0 && drive_amt > 0) {
                            driven_L = apply_pre_filter_drive_fast(osc_out_L, drive_curve, drive_gain, drive_makeup);
                        } else {
                            driven_L = osc_out_L;
                        }

                        if (flt2_type == 0) {
                            calcFilterSampleMono(&voices[v].vcf, driven_L, voice_flt_mod, &osc_out_L);
                        } else if (flt_routing == 0) {
                            float f1_L;
                            calcFilterSampleMono(&voices[v].vcf, driven_L, voice_flt_mod, &f1_L);
                            calcFilter2SampleMono(&voices[v].vcf2, f1_L, voice_flt_mod, &osc_out_L);
                        } else {
                            float f1_L, f2_L;
                            calcFilterSampleMono(&voices[v].vcf, driven_L, voice_flt_mod, &f1_L);
                            calcFilter2SampleMono(&voices[v].vcf2, driven_L, voice_flt_mod, &f2_L);
                            osc_out_L = 0.5f * (f1_L + f2_L);
                        }

                        if (drive_curve == 4 && drive_amt > 0) {
                            osc_out_L = fastTanh(osc_out_L * out_drive);
                        }
                        osc_out_R = osc_out_L;
                    } else {
                        float driven_L, driven_R;
                        if (drive_curve == 4 && drive_amt > 0) {
                            driven_L = osc_out_L + fastTanh(voices[v].vcf.last_out * fb_gain) * fb_amt * 1.25f;
                            driven_R = osc_out_R + fastTanh(voices[v].vcf.last_out_R * fb_gain) * fb_amt * 1.25f;
                        } else if (drive_curve > 0 && drive_amt > 0) {
                            driven_L = apply_pre_filter_drive_fast(osc_out_L, drive_curve, drive_gain, drive_makeup);
                            driven_R = apply_pre_filter_drive_fast(osc_out_R, drive_curve, drive_gain, drive_makeup);
                        } else {
                            driven_L = osc_out_L;
                            driven_R = osc_out_R;
                        }

                        if (flt2_type == 0) {
                            calcFilterSampleStereo(&voices[v].vcf, driven_L, driven_R, voice_flt_mod, &osc_out_L, &osc_out_R);
                        } else if (flt_routing == 0) {
                            float f1_L, f1_R;
                            calcFilterSampleStereo(&voices[v].vcf, driven_L, driven_R, voice_flt_mod, &f1_L, &f1_R);
                            calcFilter2SampleStereo(&voices[v].vcf2, f1_L, f1_R, voice_flt_mod, &osc_out_L, &osc_out_R);
                        } else {
                            float f1_L, f1_R, f2_L, f2_R;
                            calcFilterSampleStereo(&voices[v].vcf, driven_L, driven_R, voice_flt_mod, &f1_L, &f1_R);
                            calcFilter2SampleStereo(&voices[v].vcf2, driven_L, driven_R, voice_flt_mod, &f2_L, &f2_R);
                            osc_out_L = 0.5f * (f1_L + f2_L);
                            osc_out_R = 0.5f * (f1_R + f2_R);
                        }

                        if (drive_curve == 4 && drive_amt > 0) {
                            osc_out_L = fastTanh(osc_out_L * out_drive);
                            osc_out_R = fastTanh(osc_out_R * out_drive);
                        }
                    }

                    float v_gain = env_val * voices[v].velocity_scale * trem_gain;
                    if (PanMode_LCD > 0) {
                        float pan_gain_L = 1.0f, pan_gain_R = 1.0f;
                        compute_voice_pan_gains(v, voices[v].flt_env.value, voices[v].flt_env.state, env_val, voices[v].amp_env.state,
                                                voices[v].velocity_scale, voices[v].note, pan_lfo_val, &pan_gain_L, &pan_gain_R,
                                                pan_center_pre, pan_depth_pre, pan_slew_pre);
                        osc_out_L *= pan_gain_L;
                        osc_out_R *= pan_gain_R;
                    }
                    mix_L += osc_out_L * v_gain;
                    mix_R += osc_out_R * v_gain;
                }

                if (engineMode == 0) {
                    int n_oscs = get_super_osc_count();
                    for (int k = 0; k < n_oscs; k++) {
                        voices[v].super_phase[k] += voices[v].super_phase_inc[k] * total_pitch_mod;
                        if (voices[v].super_phase[k] >= 1.0f) voices[v].super_phase[k] -= 1.0f;
                        if (voices[v].super_phase[k] < 0.0f) voices[v].super_phase[k] += 1.0f;
                    }
                } else if (engineMode == 2 || engineMode == 4) {
                    for (int k = 0; k < 4; k++) {
                        voices[v].fm_phase[k] += voices[v].fm_phase_inc[k] * total_pitch_mod;
                        if (voices[v].fm_phase[k] >= _2PI) voices[v].fm_phase[k] -= _2PI;
                        else if (voices[v].fm_phase[k] < 0.0f) voices[v].fm_phase[k] += _2PI;
                    }
                } else if ((engineMode == 1 || engineMode == 3) && mono_sync == 1) {
                    // HardSync ON (Poly & Mono): Master (Osc 1) triggers Slave (Osc 2)
                    float master_inc = voices[v].phase_inc * total_pitch_mod;
                    float slave_inc = voices[v].phase_inc2 * total_pitch_mod;

                    voices[v].phase += master_inc;
                    bool sync_trig = false;
                    if (voices[v].phase >= 1.0f) {
                        voices[v].phase -= 1.0f;
                        sync_trig = true;
                    }

                    if (sync_trig) {
                        float prev_phase = voices[v].phase - master_inc;
                        if (prev_phase < 0.0f) prev_phase += 1.0f;
                        float delta_t = (master_inc > 0.0f) ? ((1.0f - prev_phase) / master_inc) : 0.0f;
                        if (delta_t < 0.0f) delta_t = 0.0f;
                        if (delta_t > 1.0f) delta_t = 1.0f;
                        voices[v].phase2 = (1.0f - delta_t) * slave_inc;
                    } else {
                        voices[v].phase2 += slave_inc;
                        if (voices[v].phase2 >= 1.0f) voices[v].phase2 -= 1.0f;
                        if (voices[v].phase2 < 0.0f) voices[v].phase2 += 1.0f;
                    }

                    if (classic_playMode == 0 && engineMode != 3 && sub_vol > 0) {
                        voices[v].phase_sub += voices[v].phase_inc_sub * total_pitch_mod;
                        if (voices[v].phase_sub >= 1.0f) voices[v].phase_sub -= 1.0f;
                        if (voices[v].phase_sub < 0.0f) voices[v].phase_sub += 1.0f;
                    } else if (classic_playMode == 1 || engineMode == 3) {
                        voices[v].phase3 += voices[v].phase_inc3 * total_pitch_mod;
                        if (voices[v].phase3 >= 1.0f) voices[v].phase3 -= 1.0f;
                        if (voices[v].phase3 < 0.0f) voices[v].phase3 += 1.0f;
                    }
                } else if (engineMode == 1 || engineMode == 3) {
                    // Classic Mode (Sync OFF): Cross-FM modulates Osc 1 frequency cleanly!
                    float master_inc = voices[v].phase_inc * total_pitch_mod;
                    if (total_fm > 0.001f) {
                        master_inc *= (1.0f + y2 * (total_fm * 2.5f));
                        if (master_inc < 0.0f) master_inc = 0.0f;
                    }
                    voices[v].phase += master_inc;
                    if (voices[v].phase >= 1.0f) voices[v].phase -= 1.0f;
                    if (voices[v].phase < 0.0f) voices[v].phase += 1.0f;

                    voices[v].phase2 += voices[v].phase_inc2 * total_pitch_mod;
                    if (voices[v].phase2 >= 1.0f) voices[v].phase2 -= 1.0f;
                    if (voices[v].phase2 < 0.0f) voices[v].phase2 += 1.0f;

                    if (classic_playMode == 0 && engineMode != 3 && sub_vol > 0) {
                        voices[v].phase_sub += voices[v].phase_inc_sub * total_pitch_mod;
                        if (voices[v].phase_sub >= 1.0f) voices[v].phase_sub -= 1.0f;
                        if (voices[v].phase_sub < 0.0f) voices[v].phase_sub += 1.0f;
                    } else if (classic_playMode == 1 || engineMode == 3) {
                        voices[v].phase3 += voices[v].phase_inc3 * total_pitch_mod;
                        if (voices[v].phase3 >= 1.0f) voices[v].phase3 -= 1.0f;
                        if (voices[v].phase3 < 0.0f) voices[v].phase3 += 1.0f;
                    }
                }
            }
        }

        if (paraphonic_mode) {
            if (flt_type == 0 && flt2_type == 0) {
                mix_L += pre_flt_mix_L;
                mix_R += pre_flt_mix_R;
            } else {
                float driven_L, driven_R;
                if (drive_curve == 4 && drive_amt > 0) {
                    driven_L = pre_flt_mix_L + fastTanh(global_vcf.last_out * fb_gain) * fb_amt * 1.25f;
                    driven_R = pre_flt_mix_R + fastTanh(global_vcf.last_out_R * fb_gain) * fb_amt * 1.25f;
                } else if (drive_curve > 0 && drive_amt > 0) {
                    driven_L = apply_pre_filter_drive_fast(pre_flt_mix_L, drive_curve, drive_gain, drive_makeup);
                    driven_R = apply_pre_filter_drive_fast(pre_flt_mix_R, drive_curve, drive_gain, drive_makeup);
                } else {
                    driven_L = pre_flt_mix_L;
                    driven_R = pre_flt_mix_R;
                }

                float f_out_L, f_out_R;
                if (flt2_type == 0) {
                    calcFilterSampleStereo(&global_vcf, driven_L, driven_R, flt_mod, &f_out_L, &f_out_R);
                } else if (flt_routing == 0) {
                    float f1_L, f1_R;
                    calcFilterSampleStereo(&global_vcf, driven_L, driven_R, flt_mod, &f1_L, &f1_R);
                    calcFilter2SampleStereo(&global_vcf2, f1_L, f1_R, flt_mod, &f_out_L, &f_out_R);
                } else {
                    float f1_L, f1_R, f2_L, f2_R;
                    calcFilterSampleStereo(&global_vcf, driven_L, driven_R, flt_mod, &f1_L, &f1_R);
                    calcFilter2SampleStereo(&global_vcf2, driven_L, driven_R, flt_mod, &f2_L, &f2_R);
                    f_out_L = 0.5f * (f1_L + f2_L);
                    f_out_R = 0.5f * (f1_R + f2_R);
                }

                if (drive_curve == 4 && drive_amt > 0) {
                    f_out_L = fastTanh(f_out_L * out_drive);
                    f_out_R = fastTanh(f_out_R * out_drive);
                }

                mix_L += f_out_L;
                mix_R += f_out_R;
            }
        }

        mix_L *= 4500.0f * master_vol;
        mix_R *= 4500.0f * master_vol;

        float sig_L = mix_L * (1.0f / 32767.0f);
        float sig_R = mix_R * (1.0f / 32767.0f);

        static DCBlock_t gater_pre_dcblock_L = {0.0f, 0.0f};
        static DCBlock_t gater_pre_dcblock_R = {0.0f, 0.0f};
        sig_L = process_DCBlock(&gater_pre_dcblock_L, sig_L);
        sig_R = process_DCBlock(&gater_pre_dcblock_R, sig_R);

        // --- Trance Gater Volume Slicing (Stereo) ---
        if (gaterSw_LCD) {
            uint8_t active_steps = (gater_active_steps >= 1 && gater_active_steps <= 32) ? gater_active_steps : 16;
            if (!midiClock) {
                gater_phase += gater_phase_inc;
                if (gater_phase >= 1.0f) {
                    gater_phase -= 1.0f;
                    gater_step++;
                    if (gater_step >= active_steps) gater_step = 0;
                }
            } else {
                if (gater_step >= active_steps) gater_step = 0;
            }

            uint8_t cur_vol_idx = gater_step_vol[gater_step & 31];
            uint8_t cur_len_idx = gater_step_len[gater_step & 31];
            static const float vol_tab[4] = {0.0f, 0.33f, 0.66f, 1.0f};
            static const float len_tab[4] = {0.25f, 0.50f, 0.75f, 1.0f};

            float target_vol = 0.0f;
            if (cur_len_idx == 3) {
                target_vol = vol_tab[cur_vol_idx & 3]; // holds 100% full cycle into next step (TIE)
            } else {
                target_vol = (gater_phase < len_tab[cur_len_idx & 3]) ? vol_tab[cur_vol_idx & 3] : 0.0f;
            }

            gater_current_vol += gater_slew_coef * (target_vol - gater_current_vol);

            float depth_norm = (float)gaterDepth_LCD * (1.0f / 127.0f);
            float gater_mult = 1.0f - depth_norm * (1.0f - gater_current_vol);

            sig_L *= gater_mult;
            sig_R *= gater_mult;

            static DCBlock_t gater_post_dcblock_L = {0.0f, 0.0f};
            static DCBlock_t gater_post_dcblock_R = {0.0f, 0.0f};
            sig_L = process_DCBlock(&gater_post_dcblock_L, sig_L);
            sig_R = process_DCBlock(&gater_post_dcblock_R, sig_R);
        }

        // Ring Modulator FX
        if (ringmodON) {
            RingMod_compute_stereo(&sig_L, &sig_R);
        }

        // 1. Phaser FX
        if (phaserON) {
            Phaser_compute_stereo(&sig_L, &sig_R);
        }

        // 2. Delay FX
        if (delayON) {
            Delay_compute(sig_L, sig_R);
            sig_L = Ldelay;
            sig_R = Rdelay;
        }

        // 3. Chorus FX (Stereo in -> Stereo out)
        if (chorusON) {
            float cL, cR;
            Chorus_compute(sig_L, sig_R, &cL, &cR);
            sig_L = cL;
            sig_R = cR;
        }

        // 4. Reverb FX (Stereo in -> Stereo out)
        if (reverbON) {
            float rL, rR;
            Reverb_compute(sig_L, sig_R, &rL, &rR);
            sig_L = rL;
            sig_R = rR;
        }

        float out_L = sig_L * 32767.0f;
        float out_R = sig_R * 32767.0f;

        if (out_L > 32000.0f)  out_L = 32000.0f;
        if (out_L < -32000.0f) out_L = -32000.0f;
        if (out_R > 32000.0f)  out_R = 32000.0f;
        if (out_R < -32000.0f) out_R = -32000.0f;

        ptr[i]     = (uint16_t)((int16_t)out_L);
        ptr[i + 1] = (uint16_t)((int16_t)out_R);
    }

    tone_active = any_active;
}

void HAL_I2S_TxHalfCpltCallback(I2S_HandleTypeDef *hi2s) {
    fill_audio_half(&audio_buffer[0], AUDIO_BUFF_SIZE / 2);
}

void HAL_I2S_TxCpltCallback(I2S_HandleTypeDef *hi2s) {
    fill_audio_half(&audio_buffer[AUDIO_BUFF_SIZE / 2], AUDIO_BUFF_SIZE / 2);
}

void audio_engine_init(void) {
    __set_FPSCR(__get_FPSCR() | (1UL << 24) | (1UL << 25));

    init_filter_tables();
    init_midi_freq_table();
    init_lfo_tables();
    Delay_init();
    Chorus_init();
    PhaserInit();
    Reverb_init();
    RingMod_Init();
    trem_lfo_smoothed = 0.0f;
    update_global_envelope_rates();

    memset(&global_vcf, 0, sizeof(global_vcf));
    memset(&global_vcf2, 0, sizeof(global_vcf2));
    global_flt_env.state = ENV_DONE;
    global_flt_env.value = 0.0f;
    paraphonic_held_notes = 0;

    for (int i = 0; i < POLY_VOICES; i++) {
        voices[i].note = 0;
        voices[i].velocity = 127;
        voices[i].velocity_scale = 1.0f;
        voices[i].active = false;
        voices[i].current_note = 0.0f;
        voices[i].phase = 0.0f;
        voices[i].phase_inc = 0.0f;
        voices[i].dt = 0.0f;
        voices[i].inv_dt = 1000.0f;
        voices[i].phase2 = 0.0f;
        voices[i].phase_inc2 = 0.0f;
        voices[i].dt2 = 0.0f;
        voices[i].inv_dt2 = 1000.0f;
        voices[i].phase3 = 0.0f;
        voices[i].phase_inc3 = 0.0f;
        voices[i].dt3 = 0.0f;
        voices[i].inv_dt3 = 1000.0f;
        voices[i].pan_pos = 0.0f;
        voices[i].timestamp = 0;
        voices[i].amp_env.state = ENV_DONE;
        voices[i].amp_env.value = 0.0f;
        voices[i].flt_env.state = ENV_DONE;
        voices[i].flt_env.value = 0.0f;
        voices[i].pitch_env.state = ENV_DONE;
        voices[i].pitch_env.value = 0.0f;
        ASR_init(&voices[i].vibr_asr);
        ASR_init(&voices[i].trem_asr);
        ASR_init(&voices[i].flt_lfo_asr);
        voices[i].vcf.samp1 = 0.0f;
        voices[i].vcf.samp2 = 0.0f;
        voices[i].vcf.qz = 0.0f;
        voices[i].vcf.last_out = 0.0f;
        voices[i].vcf.samp1_R = 0.0f;
        voices[i].vcf.samp2_R = 0.0f;
        voices[i].vcf.qz_R = 0.0f;
        voices[i].vcf.last_out_R = 0.0f;
        voices[i].vcf.g = 0.1f;
        voices[i].vcf.g_smooth = 0.1f;
        voices[i].vcf.g_step = 0.0f;
        voices[i].vcf.q = 0.5f;
        voices[i].vcf.r_smooth = 0.5f;
        voices[i].vcf.r_step = 0.0f;
        voices[i].vcf.f = 0.1f;
        voices[i].vcf2.samp1 = 0.0f;
        voices[i].vcf2.samp2 = 0.0f;
        voices[i].vcf2.qz = 0.0f;
        voices[i].vcf2.last_out = 0.0f;
        voices[i].vcf2.samp1_R = 0.0f;
        voices[i].vcf2.samp2_R = 0.0f;
        voices[i].vcf2.qz_R = 0.0f;
        voices[i].vcf2.last_out_R = 0.0f;
        voices[i].vcf2.g = 0.1f;
        voices[i].vcf2.g_smooth = 0.1f;
        voices[i].vcf2.g_step = 0.0f;
        voices[i].vcf2.q = 0.5f;
        voices[i].vcf2.r_smooth = 0.5f;
        voices[i].vcf2.r_step = 0.0f;
        voices[i].vcf2.f = 0.1f;
        voices[i].osc_dcblock.x1 = 0.0f;
        voices[i].osc_dcblock.y1 = 0.0f;
        voices[i].osc2_dcblock.x1 = 0.0f;
        voices[i].osc2_dcblock.y1 = 0.0f;
        voices[i].osc3_dcblock.x1 = 0.0f;
        voices[i].osc3_dcblock.y1 = 0.0f;
        for (int k = 0; k < 5; k++) {
            voices[i].super_phase[k] = 0.0f;
            voices[i].super_phase_inc[k] = 0.0f;
            voices[i].super_dt[k] = 0.0f;
            voices[i].super_inv_dt[k] = 1000.0f;
        }
        voices[i].super_dcblock.x1 = 0.0f;
        voices[i].super_dcblock.y1 = 0.0f;
        voices[i].super_dcblock_R.x1 = 0.0f;
        voices[i].super_dcblock_R.y1 = 0.0f;
    }

    mono_note_stack_size = 0;
    tone_active = false;
    pitch_bend_factor = 1.0f;
    pitch_bend_target = 1.0f;
    pitch_wheel_norm = 0.0f;
    pitch_wheel_val = 0.0f;
    memset(audio_buffer, 0, sizeof(audio_buffer));
    fill_audio_half(&audio_buffer[0], AUDIO_BUFF_SIZE);
    HAL_I2S_Transmit_DMA(&hi2s2, audio_buffer, AUDIO_BUFF_SIZE);
}

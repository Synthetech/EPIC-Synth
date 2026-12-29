#include "seq.h"
#include <stdio.h>
#include "main.h"
#include "synth_params.h"
#include "audio_engine.h"
#include "i2c.h"
#include "midi_sysex.h"

extern I2C_HandleTypeDef hi2c3;
extern I2C_HandleTypeDef hi2c1;
extern I2C_HandleTypeDef* eeprom_h2c;
extern uint8_t eeprom_addr;

volatile SeqPattern customSeqPatterns[8];
volatile uint8_t selectedSeqPatternIdx = 0;
uint8_t seq_edit_cursor = 0;
volatile uint8_t seq_step = 0;
volatile bool seq_step_was_tied = false;
volatile uint8_t seq_enabled = 0;
uint8_t seq_edit_mode = 0;
uint8_t seq_held_note = 0;
uint8_t seq_fwd_pressed = 0;
uint8_t seq_save_state = 0;
volatile uint8_t seq_clear_state = 0;
volatile uint8_t seq_param_sel = 1;
volatile uint8_t seq_play_mode = 0;
volatile uint8_t seq_last_active_mode = 1; // Default to KEY when PLAY toggles ON from OFF
volatile uint8_t seq_loop_mode = 0;
volatile uint8_t seq_beat_loop = 0; // 0=ALL, 1..4=B1..B4, 5..10=Pairs, 11..14=Triplets
volatile uint8_t seq_pending_beat_loop = 255; // 255 = none, otherwise queued mode
volatile bool seq_bl_single_mode = false;     // true = Single Beat Jump mode
volatile uint8_t seq_pool_size = 32;
uint8_t seq_step_pool[32] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31};
volatile uint8_t seq_virtual_step = 0;
volatile uint8_t seq_split_mode = 0;
volatile uint8_t seq_split_point = 60; // C4 default
volatile uint8_t seq_edit_focus = 0;
volatile int8_t seq_dir = 1;
volatile uint8_t seq_one_shot_finished = 0;
volatile uint8_t seq_reset_flag = 0;
volatile uint8_t seq_velocity = 100;
volatile uint8_t seq_scale_idx = 0;
volatile uint8_t seq_pending_save_mask = 0;
volatile int8_t seq_pending_dump_req = -1;

/* 32-Step Sequencer additions */
uint8_t seq_cursor = 0;
uint8_t seq_tab = 0;
uint8_t seq_active_steps = 16;
uint8_t seq_rec_armed = 0;
volatile bool seq_gate_released = false;
uint8_t seq_swing = 0; // 0..50 (50% straight to 75% max swing)

const char* seq_scale_names[9] = {"OFF", "MAJ", "MIN", "P.MAJ", "P.MIN", "DOR", "PHR", "LYD", "MIX"};
const char* seq_play_mode_names[4] = {"OFF", "KEY", "HOLD", "FREE"};
const char* seq_loop_mode_names[4] = {"FWD", "REV", "BNCE", "BROWN"};
const char* seq_gate_len_names[4] = {"25% STAC", "50% NORM", "75% PULS", "100% TIE"};

void seq_rebuild_step_pool(void) {
    uint8_t p = 0;
    switch (seq_beat_loop) {
        case SEQ_BL_B1: // Beat 1 only (steps 0..3)
            for (int i = 0; i < 4; i++) seq_step_pool[p++] = i;
            break;
        case SEQ_BL_B2: // Beat 2 only (steps 4..7)
            for (int i = 4; i < 8; i++) seq_step_pool[p++] = i;
            break;
        case SEQ_BL_B3: // Beat 3 only (steps 8..11)
            for (int i = 8; i < 12; i++) seq_step_pool[p++] = i;
            break;
        case SEQ_BL_B4: // Beat 4 only (steps 12..15)
            for (int i = 12; i < 16; i++) seq_step_pool[p++] = i;
            break;
        case SEQ_BL_1_2: // Beats 1 & 2 (steps 0..7)
            for (int i = 0; i < 8; i++) seq_step_pool[p++] = i;
            break;
        case SEQ_BL_2_3: // Beats 2 & 3 (steps 4..11)
            for (int i = 4; i < 12; i++) seq_step_pool[p++] = i;
            break;
        case SEQ_BL_3_4: // Beats 3 & 4 (steps 8..15)
            for (int i = 8; i < 16; i++) seq_step_pool[p++] = i;
            break;
        case SEQ_BL_1_3: // Beats 1 & 3 (steps 0..3, 8..11)
            for (int i = 0; i < 4; i++) seq_step_pool[p++] = i;
            for (int i = 8; i < 12; i++) seq_step_pool[p++] = i;
            break;
        case SEQ_BL_2_4: // Beats 2 & 4 (steps 4..7, 12..15)
            for (int i = 4; i < 8; i++) seq_step_pool[p++] = i;
            for (int i = 12; i < 16; i++) seq_step_pool[p++] = i;
            break;
        case SEQ_BL_1_4: // Beats 1 & 4 (steps 0..3, 12..15)
            for (int i = 0; i < 4; i++) seq_step_pool[p++] = i;
            for (int i = 12; i < 16; i++) seq_step_pool[p++] = i;
            break;
        case SEQ_BL_1_2_3: // Beats 1, 2, 3 (steps 0..11)
            for (int i = 0; i < 12; i++) seq_step_pool[p++] = i;
            break;
        case SEQ_BL_2_3_4: // Beats 2, 3, 4 (steps 4..15)
            for (int i = 4; i < 16; i++) seq_step_pool[p++] = i;
            break;
        case SEQ_BL_1_2_4: // Beats 1, 2, 4 (steps 0..7, 12..15)
            for (int i = 0; i < 8; i++) seq_step_pool[p++] = i;
            for (int i = 12; i < 16; i++) seq_step_pool[p++] = i;
            break;
        case SEQ_BL_1_3_4: // Beats 1, 3, 4 (steps 0..3, 8..15)
            for (int i = 0; i < 4; i++) seq_step_pool[p++] = i;
            for (int i = 8; i < 16; i++) seq_step_pool[p++] = i;
            break;
        case SEQ_BL_ALL: // All beats (steps 0..31)
            for (int i = 0; i < 32; i++) seq_step_pool[p++] = i;
            break;
        default:
            if (seq_beat_loop == 15) { // Beats 1-4 (0x0F, steps 0..15)
                for (int i = 0; i < 16; i++) seq_step_pool[p++] = i;
            } else if (seq_beat_loop >= 16 && seq_beat_loop < 255) { // 8-bit beatmask (Beats 1..8)
                for (int b = 0; b < 8; b++) {
                    if (seq_beat_loop & (1U << b)) {
                        int base = b * 4;
                        for (int s = 0; s < 4; s++) {
                            seq_step_pool[p++] = (uint8_t)(base + s);
                        }
                    }
                }
            }
            if (p == 0) {
                for (int i = 0; i < 32; i++) seq_step_pool[p++] = i;
            }
            break;
    }
    seq_pool_size = p;
    if (seq_virtual_step >= seq_pool_size) {
        seq_virtual_step = 0;
    }
    seq_step = seq_step_pool[seq_virtual_step];
}

void seq_format_beat_loop_name(uint8_t mode, char *buf, int buf_len) {
    if (!buf || buf_len <= 0) return;
    if (mode < SEQ_BL_COUNT) {
        snprintf(buf, buf_len, "%s", seq_beat_loop_names[mode]);
        return;
    }
    if (mode == 15) {
        snprintf(buf, buf_len, "B1-4 (1-16)");
        return;
    }
    if (mode == 255) {
        snprintf(buf, buf_len, "ALL");
        return;
    }
    int pos = 0;
    buf[0] = '\0';
    for (int b = 0; b < 8; b++) {
        if (mode & (1U << b)) {
            int written = snprintf(buf + pos, buf_len - pos, "%s%d", (pos > 0) ? "," : "B", b + 1);
            if (written > 0 && pos + written < buf_len) {
                pos += written;
            } else {
                break;
            }
        }
    }
    if (pos == 0) snprintf(buf, buf_len, "ALL");
}

static volatile bool seq_chop_expand_pending = false;

uint8_t seq_beat_loop_to_mask(uint8_t bl_mode) {
    switch (bl_mode) {
        case 0:
        case 255: return 0xFF;
        case 1:   return 0x01;
        case 2:   return 0x02;
        case 3:   return 0x04;
        case 4:   return 0x08;
        case 5:   return 0x03;
        case 6:   return 0x06;
        case 7:   return 0x0C;
        case 8:   return 0x05;
        case 9:   return 0x0A;
        case 10:  return 0x09;
        case 11:  return 0x07;
        case 12:  return 0x0E;
        case 13:  return 0x0B;
        case 14:  return 0x0D;
        case 15:  return 0x0F;
        default:  return bl_mode;
    }
}

uint8_t seq_mask_to_beat_loop(uint8_t mask) {
    if (mask == 0 || mask == 255) return 0;
    if ((mask & 0xF0) == 0) {
        switch (mask & 0x0F) {
            case 0x01: return 1;
            case 0x02: return 2;
            case 0x04: return 3;
            case 0x08: return 4;
            case 0x03: return 5;
            case 0x06: return 6;
            case 0x0C: return 7;
            case 0x05: return 8;
            case 0x0A: return 9;
            case 0x09: return 10;
            case 0x07: return 11;
            case 0x0E: return 12;
            case 0x0B: return 13;
            case 0x0D: return 14;
            case 0x0F: return 15;
        }
    }
    return mask;
}

void seq_set_beat_loop(uint8_t bl_mode) {
    if (bl_mode == 255) bl_mode = 0;
    
    // Check if sequencer is currently actively playing
    bool is_playing = (seq_play_mode == 3) ||
                      (seq_play_mode == 2 && last_kb_note > 0) ||
                      (seq_play_mode == 1 && seq_keys_held > 0);

    if (is_playing) {
        // Quantized: Arm for next beat boundary
        seq_pending_beat_loop = bl_mode;
        extern volatile bool screen_dirty;
        screen_dirty = true;
    } else {
        // Stopped: Apply immediately
        seq_pending_beat_loop = 255;
        seq_beat_loop = bl_mode;
        seq_rebuild_step_pool();
        volatile SeqPattern* ptn = &customSeqPatterns[0];
        if (seq_chop_expand_pending || ptn->range > seq_pool_size) {
            ptn->range = seq_pool_size;
            seq_active_steps = seq_pool_size;
        }
        seq_chop_expand_pending = false;
        seq_send_live_beat_loop(seq_beat_loop);
        seq_send_live_range(ptn->range);
    }
}

void seq_set_beat_loop_chop(uint8_t bl_mode) {
    seq_chop_expand_pending = true;
    seq_set_beat_loop(bl_mode);
}

const uint8_t scale_lut[9][12] = {
    // 0: OFF (Chromatic)
    {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11},
    // 1: MAJ (Major)
    {0, 0, 2, 4, 4, 5, 7, 7, 7, 9, 11, 11},
    // 2: MIN (Natural Minor)
    {0, 0, 2, 3, 3, 5, 7, 7, 8, 10, 10, 0},
    // 3: P-MJ (Pentatonic Major)
    {0, 0, 2, 4, 4, 4, 7, 7, 7, 9, 9, 0},
    // 4: P-MN (Pentatonic Minor)
    {0, 0, 3, 3, 5, 5, 7, 7, 7, 10, 10, 0},
    // 5: DOR (Dorian)
    {0, 0, 2, 3, 3, 5, 7, 7, 7, 9, 10, 0},
    // 6: PHR (Phrygian)
    {0, 1, 1, 3, 3, 5, 7, 7, 8, 8, 10, 0},
    // 7: LYD (Lydian)
    {0, 0, 2, 4, 4, 6, 6, 7, 7, 9, 11, 11},
    // 8: MIX (Mixolydian)
    {0, 0, 2, 4, 4, 5, 7, 7, 7, 9, 10, 0}
};

uint8_t seq_root_note = 60; // C4 default root
volatile uint8_t last_kb_note = 0;
volatile uint8_t pending_kb_note = 0;
volatile uint8_t pending_kb_vel = 0;
volatile uint8_t last_seq_midi_note = 0;
volatile uint8_t seq_keys_held = 0;
uint8_t seq_midiTicks = 0;
uint8_t seq_undo_step = 255;
uint8_t seq_undo_note = 0;

const SeqStepRect seq_step_rects[16] = {
    // Top Row (0..4)
    {11, 2, 29, 8},
    {32, 2, 51, 8},
    {54, 2, 73, 8},
    {76, 2, 95, 8},
    {98, 2, 116, 8},
    // Right Column (5..7)
    {119, 11, 125, 23},
    {119, 26, 125, 37},
    {119, 40, 125, 52},
    // Bottom Row (8..12)
    {98, 55, 116, 61},
    {76, 55, 95, 61},
    {54, 55, 73, 61},
    {32, 55, 51, 61},
    {11, 55, 29, 61},
    // Left Column (13..15)
    {2, 40, 8, 52},
    {2, 26, 8, 37},
    {2, 11, 8, 23}
};

const SeqStepRect seq_gap_rects[16] = {
    {30, 2, 31, 8},
    {52, 2, 53, 8},
    {74, 2, 75, 8},
    {96, 2, 97, 8},
    {117, 2, 125, 10},
    {119, 24, 125, 25},
    {119, 38, 125, 39},
    {117, 53, 125, 61},
    {96, 55, 97, 61},
    {74, 55, 75, 61},
    {52, 55, 53, 61},
    {30, 55, 31, 61},
    {2, 53, 10, 61},
    {2, 38, 8, 39},
    {2, 24, 8, 25},
    {2, 2, 10, 10}
};


void seq_init(void) {
    for (int p = 0; p < 8; p++) {
        for (int s = 0; s < 32; s++) {
            customSeqPatterns[p].notes[s] = 0; // REST default
            customSeqPatterns[p].velocities[s] = 100;
            customSeqPatterns[p].gate_lengths[s] = 1; // 50%
        }
        customSeqPatterns[p].ties = 0;
        customSeqPatterns[p].noteSize = 3; // 8th note
        customSeqPatterns[p].tempo = 51; // 120 BPM default (40 + 51*200/127 = 120)
        customSeqPatterns[p].range = 16; // 16 steps default
        customSeqPatterns[p].padding = 0;
    }
    seq_active_steps = 16;
    seq_beat_loop = 0;
    seq_rebuild_step_pool();
}

void load_seq_patterns_from_eeprom(void) {
    // Sequencer patterns are now stored directly within each SynthPreset in EEPROM/Flash.
}

void save_seq_pattern_to_eeprom(uint8_t idx) {
    // Sequencer patterns are now stored directly within each SynthPreset in EEPROM/Flash.
    (void)idx;
}

void seq_stop(void) {
    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    seq_pending_beat_loop = 255;
    if (last_seq_midi_note > 0) {
        audio_seq_note_off(last_seq_midi_note);
        last_seq_midi_note = 0;
    }
    seq_keys_held = 0;
    extern void seq_clear_key_stack(void);
    seq_clear_key_stack();
    last_kb_note = 0;
    pending_kb_note = 0;
    pending_kb_vel = 0;
    seq_one_shot_finished = 0;
    seq_reset_flag = 1;
    __set_PRIMASK(primask);
}

void seq_reset_clock(void) {
    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    seq_pending_beat_loop = 255;
    volatile SeqPattern* ptn = &customSeqPatterns[0];
    uint8_t pool_lim = (seq_pool_size >= 1 && seq_pool_size <= 32) ? seq_pool_size : 32;
    uint8_t current_range = (ptn->range >= 1 && ptn->range <= pool_lim) ? ptn->range : pool_lim;

    if (seq_loop_mode == 1) { // Rev (Backward)
        seq_virtual_step = current_range - 1;
    } else {
        seq_virtual_step = 0; // Fwd, Bnce, Brwn
    }
    seq_step = seq_step_pool[seq_virtual_step % pool_lim];
    seq_dir = 1;
    seq_one_shot_finished = 0;
    seq_reset_flag = 0;
    __set_PRIMASK(primask);
}

void seq_tick_playback(void) {
    uint32_t primask = __get_PRIMASK();
    __disable_irq();

    if (seq_play_mode == 0) {
        if (last_seq_midi_note > 0) {
            audio_seq_note_off(last_seq_midi_note);
            last_seq_midi_note = 0;
        }
        audio_seq_all_notes_off();
        seq_step_was_tied = false;
        __set_PRIMASK(primask);
        return;
    }

    // Play Mode 1 = KEY (gated: only plays while keys held)
    // Play Mode 2 = HOLD (latched: waits for first key press before playing)
    if ((seq_play_mode == 1 && seq_keys_held == 0) ||
        (seq_play_mode == 2 && last_kb_note == 0)) {
        if (last_seq_midi_note > 0) {
            audio_seq_note_off(last_seq_midi_note);
            last_seq_midi_note = 0;
        }
        audio_seq_all_notes_off();
        seq_step_was_tied = false;
        __set_PRIMASK(primask);
        return;
    }

    // Next-Step Key Quantization: apply pending transpose on the downbeat of this step
    if (pending_kb_note != 0) {
        last_kb_note = pending_kb_note;
        if (pending_kb_vel > 0) {
            seq_velocity = pending_kb_vel;
        }
        pending_kb_note = 0;
        pending_kb_vel = 0;
    }

    volatile SeqPattern* ptn = &customSeqPatterns[0];
    uint8_t pool_lim = (seq_pool_size >= 1 && seq_pool_size <= 32) ? seq_pool_size : 32;
    uint8_t current_range = (ptn->range >= 1 && ptn->range <= pool_lim) ? ptn->range : pool_lim;

    if (seq_virtual_step >= current_range) {
        seq_virtual_step = 0;
    }

    static uint8_t last_played_step = 255;
    static uint8_t last_virtual_step = 255;
    if ((seq_play_mode == 1 && seq_keys_held == 0) ||
        (seq_play_mode == 2 && last_kb_note == 0)) {
        last_played_step = 255;
        last_virtual_step = 255;
    }

    // Quantized BeatLoop Transition:
    // Switches on a 4-step beat boundary ((last_played_step & 3) == 3)
    // OR on loop turnaround if beat is fractured / range < 4 (last_virtual_step == current_range - 1)
    bool beat_boundary = (last_played_step != 255) && ((last_played_step & 3) == 3);
    bool loop_turnaround = (last_virtual_step != 255) && (last_virtual_step == current_range - 1);

    if (seq_pending_beat_loop != 255 && (beat_boundary || loop_turnaround)) {
        seq_beat_loop = seq_pending_beat_loop;
        seq_pending_beat_loop = 255;
        seq_rebuild_step_pool();
        pool_lim = (seq_pool_size >= 1 && seq_pool_size <= 32) ? seq_pool_size : 32;
        if (seq_chop_expand_pending || ptn->range > pool_lim) {
            ptn->range = pool_lim;
            seq_active_steps = pool_lim;
        }
        seq_chop_expand_pending = false;
        current_range = (ptn->range >= 1 && ptn->range <= pool_lim) ? ptn->range : pool_lim;
        seq_virtual_step = 0;
        seq_dir = 1;
        seq_send_live_beat_loop(seq_beat_loop);
        seq_send_live_range(ptn->range);
        extern volatile bool screen_dirty;
        screen_dirty = true;
    } else if (seq_reset_flag) {
        if (seq_loop_mode == 1) { // Rev (Backward)
            seq_virtual_step = current_range - 1;
        } else {
            seq_virtual_step = 0; // Fwd, Bnce, Brwn start at step 0
        }
        seq_dir = 1;
        seq_one_shot_finished = 0;
        seq_reset_flag = 0;
        last_played_step = 255;
        last_virtual_step = 255;
    } else {
        if (seq_loop_mode == 0) { // Fwd
            seq_virtual_step = (seq_virtual_step + 1) % current_range;
        } else if (seq_loop_mode == 1) { // Rev
            seq_virtual_step = (seq_virtual_step == 0) ? (current_range - 1) : (seq_virtual_step - 1);
        } else if (seq_loop_mode == 2) { // Bnce
            if (seq_dir == 1) {
                int next = (int)seq_virtual_step + 1;
                if (next >= current_range) {
                    seq_dir = -1;
                    seq_virtual_step = (current_range >= 2) ? (current_range - 2) : 0;
                } else {
                    seq_virtual_step = next;
                }
            } else {
                int next = (int)seq_virtual_step - 1;
                if (next < 0) {
                    seq_dir = 1;
                    seq_virtual_step = (current_range >= 2) ? 1 : 0;
                } else {
                    seq_virtual_step = next;
                }
            }
        } else if (seq_loop_mode == 3) { // Brwn (Brownian Walk: 50% Fwd, 25% Back, 25% Repeat)
            static uint32_t rng_state = 0x87654321;
            rng_state ^= rng_state << 13;
            rng_state ^= rng_state >> 17;
            rng_state ^= rng_state << 5;
            uint32_t r = rng_state & 3;

            int delta = 0;
            if (r == 0 || r == 1) {
                delta = 1;  // 50% +1 (Forward)
            } else if (r == 2) {
                delta = -1; // 25% -1 (Backward)
            } else {
                delta = 0;  // 25% 0 (Repeat)
            }

            int next = (int)seq_virtual_step + delta;
            if (next >= current_range) {
                seq_virtual_step = (current_range >= 2) ? (current_range - 2) : 0; // Bounce off upper bound
            } else if (next < 0) {
                seq_virtual_step = (current_range >= 2) ? 1 : 0; // Bounce off lower bound
            } else {
                seq_virtual_step = (uint8_t)next;
            }
        }
    }

    seq_step = seq_step_pool[seq_virtual_step % pool_lim];

    uint8_t note = ptn->notes[seq_step & 31];
    bool was_tied = false;
    if (last_played_step != 255 && last_played_step < 32) {
        was_tied = ((ptn->ties & (1U << (last_played_step & 31))) != 0) ||
                   (ptn->gate_lengths[last_played_step & 31] == 3);
    }
    seq_step_was_tied = was_tied;

    seq_gate_released = false;

    if (note == 0) { // REST
        if (last_seq_midi_note > 0) {
            audio_seq_note_off(last_seq_midi_note);
            last_seq_midi_note = 0;
        }
    } else {
        int final_note = note;
        if (seq_play_mode == 1 || seq_play_mode == 2) { // KEY or HOLD: Transpose relative to C4 (60)
            if (last_kb_note > 0) {
                final_note = (int)note + ((int)last_kb_note - 60);
                if (final_note < 1) final_note = 1;
                if (final_note > 127) final_note = 127;
            }
        }

        if (seq_scale_idx > 0 && seq_scale_idx <= 8) {
            int root = (last_kb_note > 0 && (seq_play_mode == 1 || seq_play_mode == 2)) ? (last_kb_note % 12) : 0;
            int octave = final_note / 12;
            int note_class = final_note % 12;
            int relative_note = (note_class - root + 12) % 12;
            int quantized_relative = scale_lut[seq_scale_idx][relative_note];
            int quantized_note_class = (quantized_relative + root) % 12;
            final_note = (octave * 12) + quantized_note_class;
            if (final_note < 1) final_note = 1;
            if (final_note > 127) final_note = 127;
        }

        uint8_t vel = ptn->velocities[seq_step & 31];
        if (vel == 0) vel = (seq_velocity > 0) ? seq_velocity : 100;

        if (was_tied && last_seq_midi_note > 0) {
            // SLIDE: Glide to new pitch without envelope retrigger (legato portamento)
            bool slid = audio_note_slide(last_seq_midi_note, (uint8_t)final_note);
            if (!slid) {
                audio_seq_note_off(last_seq_midi_note);
                audio_seq_note_on((uint8_t)final_note, vel);
            }
            last_seq_midi_note = (uint8_t)final_note;
        } else {
            // Normal retrigger: send note off, then note on
            if (last_seq_midi_note > 0) {
                audio_seq_note_off(last_seq_midi_note);
            }
            audio_seq_note_on((uint8_t)final_note, vel);
            last_seq_midi_note = (uint8_t)final_note;
        }
    }

    last_played_step = seq_step;
    last_virtual_step = seq_virtual_step;
    __set_PRIMASK(primask);
}

extern volatile bool screen_dirty;

static uint8_t seq_key_stack[16];
static uint8_t seq_key_stack_vel[16];
static uint8_t seq_key_stack_len = 0;

void seq_clear_key_stack(void) {
    seq_key_stack_len = 0;
    pending_kb_note = 0;
    pending_kb_vel = 0;
}

void seq_set_play_mode(uint8_t mode) {
    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    uint8_t clamped = (mode <= 3) ? mode : 0;
    seq_play_mode = clamped;
    if (clamped > 0) seq_last_active_mode = clamped;
    if (last_seq_midi_note > 0) {
        audio_seq_note_off(last_seq_midi_note);
        last_seq_midi_note = 0;
    }
    audio_seq_all_notes_off();
    seq_step_was_tied = false;
    seq_keys_held = 0;
    last_kb_note = 0;
    seq_clear_key_stack();
    seq_reset_flag = 1;
    seq_one_shot_finished = 0;
    seq_dir = 1;
    seq_step = 0;
    seq_reset_clock_phase();
    __set_PRIMASK(primask);
}

bool handle_seq_midi_note(uint8_t status, uint8_t note, uint8_t vel) {
    uint32_t primask = __get_PRIMASK();
    __disable_irq();

    uint8_t msg_type = status & 0xF0;
    if (seq_rec_armed || seq_edit_mode) {
        if (msg_type == 0x90 && vel > 0) {
            seq_held_note = note;
            last_kb_note = note;
            customSeqPatterns[0].notes[seq_cursor & 31] = note;
            customSeqPatterns[0].velocities[seq_cursor & 31] = vel;
            audio_note_on(note, vel);
            uint8_t rng = customSeqPatterns[0].range;
            if (rng < 1 || rng > 32) rng = 16;
            seq_cursor = (seq_cursor + 1) % rng;
            screen_dirty = true;
            __set_PRIMASK(primask);
            return true;
        }
        if (msg_type == 0x80 || (msg_type == 0x90 && vel == 0)) {
            if (note == seq_held_note) {
                audio_note_off(note);
                seq_held_note = 0;
                seq_fwd_pressed = 0;
                screen_dirty = true;
            }
            __set_PRIMASK(primask);
            return true;
        }
    } else if (seq_play_mode == 1 || seq_play_mode == 2) { // 1 = KEY (gated), 2 = HOLD (latched)
        if (msg_type == 0x90 && vel > 0) {
            uint8_t prev_keys_held = seq_keys_held;
            // Remove note if already in stack
            for (int i = 0; i < seq_key_stack_len; i++) {
                if (seq_key_stack[i] == note) {
                    for (int j = i; j < seq_key_stack_len - 1; j++) {
                        seq_key_stack[j] = seq_key_stack[j + 1];
                        seq_key_stack_vel[j] = seq_key_stack_vel[j + 1];
                    }
                    seq_key_stack_len--;
                    break;
                }
            }
            // Push new note to top of monophonic stack
            if (seq_key_stack_len < 16) {
                seq_key_stack[seq_key_stack_len] = note;
                seq_key_stack_vel[seq_key_stack_len] = vel;
                seq_key_stack_len++;
            }
            seq_keys_held = seq_key_stack_len;

            // Determine if sequence is already actively playing:
            // In KEY mode (1): running if at least one key was previously held.
            // In HOLD mode (2): running once a key press has latched playback (last_kb_note > 0).
            bool is_running = (seq_play_mode == 2 && last_kb_note > 0) || (prev_keys_held > 0);

            if (!is_running) {
                // Cold Start from silence: start immediately on Step 0 and align clock
                seq_reset_flag = 1;
                seq_midiTicks = 0;
                seq_reset_clock_phase();

                last_kb_note = note;
                seq_velocity = vel;
                pending_kb_note = 0;
                pending_kb_vel = 0;

                seq_tick_playback();
                screen_dirty = true;
            } else {
                // Live Transpose (Next-Step Quantize):
                // Do NOT reset the clock, do NOT jump to Step 0, do NOT retrigger immediately.
                // Queue the new root note for the very next step clock tick.
                pending_kb_note = note;
                pending_kb_vel = vel;
                screen_dirty = true;
            }
            __set_PRIMASK(primask);
            return true;
        }

        if (msg_type == 0x80 || (msg_type == 0x90 && vel == 0)) {
            int found_idx = -1;
            for (int i = 0; i < seq_key_stack_len; i++) {
                if (seq_key_stack[i] == note) {
                    found_idx = i;
                    break;
                }
            }
            if (found_idx != -1) {
                for (int j = found_idx; j < seq_key_stack_len - 1; j++) {
                    seq_key_stack[j] = seq_key_stack[j + 1];
                    seq_key_stack_vel[j] = seq_key_stack_vel[j + 1];
                }
                seq_key_stack_len--;
            }
            seq_keys_held = seq_key_stack_len;

            if (seq_key_stack_len > 0) {
                // Monophonic Priority: fallback to previous held key
                uint8_t prev_note = seq_key_stack[seq_key_stack_len - 1];
                uint8_t prev_vel = seq_key_stack_vel[seq_key_stack_len - 1];

                // Do not reset clock or step; queue fallback transposition for next step
                pending_kb_note = prev_note;
                pending_kb_vel = prev_vel;
                screen_dirty = true;
            } else {
                // All keys released
                if (seq_play_mode == 1) {
                    // KEY mode (gated): stop sequence sound when keys are released
                    last_kb_note = 0;
                    pending_kb_note = 0;
                    pending_kb_vel = 0;
                    if (last_seq_midi_note > 0) {
                        audio_seq_note_off(last_seq_midi_note);
                        last_seq_midi_note = 0;
                    }
                    audio_seq_all_notes_off();
                    seq_step_was_tied = false;
                    seq_reset_flag = 1;
                    seq_reset_clock_phase();
                    screen_dirty = true;
                }
                // HOLD mode (2): latched! Do NOT stop sequence; keep last_kb_note playing hands-free
            }
            __set_PRIMASK(primask);
            return true;
        }
    }
    __set_PRIMASK(primask);
    return false;
}

/**
 * @brief  Single-purpose Sequencer SysEx payload router.
 *         Reassembles high/low 4-bit nibbles and updates active Sequencer states.
 * @param  seq_cmd Specific Sequencer sub-command (0x20 - 0x29).
 * @param  payload Pointer to the first payload nibble.
 * @param  payload_len Number of available payload nibble bytes.
 */
void handle_sequencer_sysex_stream(uint8_t seq_cmd, uint8_t *payload, uint16_t payload_len) {
    if (payload == NULL) {
        return;
    }

    uint32_t primask = __get_PRIMASK();
    __disable_irq();

    volatile SeqPattern *ptn = &customSeqPatterns[0];

    switch (seq_cmd) {
        // Case 0x20: Single Step Pitch Change (expects 4 nibbles)
        case 0x20: {
            if (payload_len >= 4) {
                uint8_t step_target = (uint8_t)(((payload[0] & 0x0F) << 4) | (payload[1] & 0x0F));
                uint8_t pitch_val   = (uint8_t)(((payload[2] & 0x0F) << 4) | (payload[3] & 0x0F));
                if (step_target < 32 && pitch_val <= 127) {
                    ptn->notes[step_target] = pitch_val;
                }
            }
            break;
        }

        // Case 0x21: Legato Slide Tie Mask (expects 4 or 8 nibbles)
        case 0x21: {
            if (payload_len >= 8) {
                uint8_t b3 = (uint8_t)(((payload[0] & 0x0F) << 4) | (payload[1] & 0x0F));
                uint8_t b2 = (uint8_t)(((payload[2] & 0x0F) << 4) | (payload[3] & 0x0F));
                uint8_t b1 = (uint8_t)(((payload[4] & 0x0F) << 4) | (payload[5] & 0x0F));
                uint8_t b0 = (uint8_t)(((payload[6] & 0x0F) << 4) | (payload[7] & 0x0F));
                ptn->ties = ((uint32_t)b3 << 24) | ((uint32_t)b2 << 16) | ((uint32_t)b1 << 8) | (uint32_t)b0;
            } else if (payload_len >= 4) {
                uint8_t high_byte = (uint8_t)(((payload[0] & 0x0F) << 4) | (payload[1] & 0x0F));
                uint8_t low_byte  = (uint8_t)(((payload[2] & 0x0F) << 4) | (payload[3] & 0x0F));
                ptn->ties = ((uint16_t)high_byte << 8) | low_byte;
            }
            for (int s = 0; s < 32; s++) {
                if ((ptn->ties & (1U << s)) != 0) {
                    ptn->gate_lengths[s] = 3;
                } else if (ptn->gate_lengths[s] == 3) {
                    ptn->gate_lengths[s] = 1;
                }
            }
            break;
        }

        // Case 0x22: Sequence Step Range Clamping (expects 2 nibbles)
        case 0x22: {
            if (payload_len >= 2) {
                uint8_t val1 = (uint8_t)(((payload[0] & 0x0F) << 4) | (payload[1] & 0x0F));
                if (val1 >= 1 && val1 <= 32) {
                    ptn->range = val1;
                    seq_active_steps = val1;
                    seq_rebuild_step_pool();
                    if (seq_virtual_step >= val1) {
                        seq_virtual_step = 0;
                    }
                    extern volatile bool screen_dirty;
                    screen_dirty = true;
                }
            }
            break;
        }

        // Case 0x23: Keyboard Play Mode (expects 2 nibbles: 0=OFF, 1=KEY, 2=HOLD, 3=FREE)
        case 0x23: {
            if (payload_len >= 2) {
                uint8_t val1 = (uint8_t)(((payload[0] & 0x0F) << 4) | (payload[1] & 0x0F));
                if (val1 <= 3) {
                    seq_set_play_mode(val1);
                }
            }
            break;
        }

        // Case 0x24: Loop Playback Mode (expects 2 nibbles: 0=Fwd, 1=Rev, 2=Bnce, 3=Brwn)
        case 0x24: {
            if (payload_len >= 2) {
                uint8_t val1 = (uint8_t)(((payload[0] & 0x0F) << 4) | (payload[1] & 0x0F));
                if (val1 <= 3) {
                    seq_loop_mode = val1;
                    seq_reset_flag = 1;
                    seq_one_shot_finished = 0;
                    seq_dir = 1;
                    seq_step = 0;
                    seq_reset_clock_phase();
                }
            }
            break;
        }

        // Case 0x25: Quantizer Scale Selection (expects 2 nibbles)
        case 0x25: {
            if (payload_len >= 2) {
                uint8_t val1 = (uint8_t)(((payload[0] & 0x0F) << 4) | (payload[1] & 0x0F));
                if (val1 <= 8) {
                    seq_scale_idx = val1;
                }
            }
            break;
        }

        // Case 0x26: Master Sequencer Enable Switch (expects 2 nibbles)
        case 0x26: {
            if (payload_len >= 2) {
                uint8_t val1 = (uint8_t)(((payload[0] & 0x0F) << 4) | (payload[1] & 0x0F));
                seq_enabled = (val1 > 0) ? 1 : 0;
            }
            break;
        }

        // Case 0x27: Default Step Velocity (expects 2 nibbles)
        case 0x27: {
            if (payload_len >= 2) {
                uint8_t val1 = (uint8_t)(((payload[0] & 0x0F) << 4) | (payload[1] & 0x0F));
                if (val1 <= 127) {
                    seq_velocity = val1;
                }
            }
            break;
        }

        // Case 0x28: Scale Root Note Transposition (expects 2 nibbles)
        case 0x28: {
            if (payload_len >= 2) {
                uint8_t val1 = (uint8_t)(((payload[0] & 0x0F) << 4) | (payload[1] & 0x0F));
                if (val1 <= 127) {
                    seq_root_note = val1;
                }
            }
            break;
        }

        // Case 0x29: EEPROM Auto-Save Trigger (expects 2 nibbles - deferred to main loop)
        case 0x29: {
            if (payload_len >= 2) {
                uint8_t val1 = (uint8_t)(((payload[0] & 0x0F) << 4) | (payload[1] & 0x0F));
                if (val1 < 8) {
                    seq_pending_save_mask |= (1 << val1);
                }
            }
            break;
        }

        // Case 0x2A: Keyboard Split Mode (expects 2 nibbles)
        case 0x2A: {
            if (payload_len >= 2) {
                uint8_t val1 = (uint8_t)(((payload[0] & 0x0F) << 4) | (payload[1] & 0x0F));
                seq_split_mode = (val1 > 0) ? 1 : 0;
            }
            break;
        }

        // Case 0x2B: Keyboard Split Point (expects 2 nibbles)
        case 0x2B: {
            if (payload_len >= 2) {
                uint8_t val1 = (uint8_t)(((payload[0] & 0x0F) << 4) | (payload[1] & 0x0F));
                if (val1 <= 127) {
                    seq_split_point = val1;
                }
            }
            break;
        }

        // Case 0x2C: Step Sequencer Note Size (expects 2 nibbles: 0..5 -> 1/1, 1/2, 1/4, 1/8, 1/16, 1/32)
        case 0x2C: {
            if (payload_len >= 2) {
                uint8_t val1 = (uint8_t)(((payload[0] & 0x0F) << 4) | (payload[1] & 0x0F));
                if (val1 <= 5) {
                    ptn->noteSize = val1;
                }
            }
            break;
        }

        // Case 0x2D: Sequencer Pattern Dump Request (expects optional slot index 0..7)
        case 0x2D: {
            uint8_t target_idx = selectedSeqPatternIdx & 7;
            if (payload_len >= 2) {
                uint8_t req_idx = (uint8_t)(((payload[0] & 0x0F) << 4) | (payload[1] & 0x0F));
                if (req_idx < 8) {
                    target_idx = req_idx;
                }
            }
            seq_pending_dump_req = target_idx;
            break;
        }

        // Case 0x2E: Select Active Sequencer Pattern Slot (0..7)
        case 0x2E: {
            if (payload_len >= 2) {
                uint8_t val1 = (uint8_t)(((payload[0] & 0x0F) << 4) | (payload[1] & 0x0F));
                if (val1 < 8) {
                    selectedSeqPatternIdx = val1;
                    seq_pending_dump_req = val1;
                }
            }
            break;
        }

        // Case 0x2F: BeatLoop Mode Selection (accepts 1 or 2 nibbles: 0..14)
        case 0x2F: {
            if (payload_len >= 1) {
                uint8_t val1;
                if (payload_len >= 2) {
                    val1 = (uint8_t)(((payload[0] & 0x0F) << 4) | (payload[1] & 0x0F));
                } else {
                    val1 = (uint8_t)(payload[0] & 0x0F);
                }
                if (val1 == 255) val1 = 0;
                seq_set_beat_loop(val1);
                screen_dirty = true;
            }
            break;
        }

        // Case 0x40: Single Step Velocity (expects 4 nibbles: step_target, vel_val)
        case 0x40: {
            if (payload_len >= 4) {
                uint8_t step_target = (uint8_t)(((payload[0] & 0x0F) << 4) | (payload[1] & 0x0F));
                uint8_t vel_val     = (uint8_t)(((payload[2] & 0x0F) << 4) | (payload[3] & 0x0F));
                if (step_target < 32 && vel_val <= 127) {
                    ptn->velocities[step_target] = vel_val;
                }
            }
            break;
        }

        // Case 0x41: Single Step Gate Length (expects 4 nibbles: step_target, glen_val)
        case 0x41: {
            if (payload_len >= 4) {
                uint8_t step_target = (uint8_t)(((payload[0] & 0x0F) << 4) | (payload[1] & 0x0F));
                uint8_t glen_val    = (uint8_t)(((payload[2] & 0x0F) << 4) | (payload[3] & 0x0F));
                if (step_target < 32 && glen_val <= 3) {
                    ptn->gate_lengths[step_target] = glen_val;
                    if (glen_val == 3) {
                        ptn->ties |= (1U << step_target);
                    } else {
                        ptn->ties &= ~(1U << step_target);
                    }
                }
            }
            break;
        }

        default:
            break;
    }

    __set_PRIMASK(primask);
}

/**
 * @brief Dumps a Sequencer pattern (notes, ties, noteSize, range, and live states) to SysEx.
 * @param ptn_idx Pattern slot 0..7. If >= 8, active selectedSeqPatternIdx is used.
 */
void send_seq_sysex_dump(uint8_t ptn_idx) {
    uint8_t msg[70];
    uint16_t idx = 0;
    (void)ptn_idx;
    volatile SeqPattern *ptn = &customSeqPatterns[0];

    // SysEx Header
    msg[idx++] = SYSEX_START_BYTE;     // 0xF0
    msg[idx++] = SYSEX_MFR_ID;         // 0x7D
    msg[idx++] = SYSEX_MODEL_BYTE0;    // 'B'
    msg[idx++] = SYSEX_MODEL_BYTE1;    // 'P'
    msg[idx++] = SYSEX_MODEL_BYTE2;    // '5'
    msg[idx++] = SYSEX_DEVICE_ID;      // 0x01
    msg[idx++] = SYSEX_CMD_LIVE_TWEAK; // 0x01
    msg[idx++] = 0x2D;                 // Sequencer Dump Response (SubCmd 0x2D)

    // Pattern Slot Index (2 nibbles: 0 for active preset sequence)
    msg[idx++] = 0;
    msg[idx++] = 0;

    // 16 Notes (each 1 byte -> 2 nibbles = 32 nibbles)
    for (int s = 0; s < 16; s++) {
        uint8_t note = ptn->notes[s];
        msg[idx++] = (note >> 4) & 0x0F;
        msg[idx++] = note & 0x0F;
    }

    // Ties: 16-bit word (4 nibbles: hi byte then lo byte)
    uint8_t tie_hi = (uint8_t)(ptn->ties >> 8);
    uint8_t tie_lo = (uint8_t)(ptn->ties & 0xFF);
    msg[idx++] = (tie_hi >> 4) & 0x0F;
    msg[idx++] = tie_hi & 0x0F;
    msg[idx++] = (tie_lo >> 4) & 0x0F;
    msg[idx++] = tie_lo & 0x0F;

    // Note Size (2 nibbles)
    uint8_t nsz = (ptn->noteSize <= 5) ? ptn->noteSize : 3;
    msg[idx++] = (nsz >> 4) & 0x0F;
    msg[idx++] = nsz & 0x0F;

    // Range / Active Steps 1..32 (2 nibbles)
    uint8_t rng = (ptn->range >= 1 && ptn->range <= 32) ? ptn->range : 32;
    msg[idx++] = (rng >> 4) & 0x0F;
    msg[idx++] = rng & 0x0F;

    // Play Mode 0..2 (2 nibbles)
    uint8_t pm = (seq_play_mode <= 2) ? seq_play_mode : 0;
    msg[idx++] = (pm >> 4) & 0x0F;
    msg[idx++] = pm & 0x0F;

    // Loop Mode 0..3 (2 nibbles)
    uint8_t lm = (seq_loop_mode <= 3) ? seq_loop_mode : 0;
    msg[idx++] = (lm >> 4) & 0x0F;
    msg[idx++] = lm & 0x0F;

    // Scale Index 0..8 (2 nibbles)
    msg[idx++] = (seq_scale_idx >> 4) & 0x0F;
    msg[idx++] = seq_scale_idx & 0x0F;

    // Split Mode 0 (reserved / unused)
    msg[idx++] = 0;
    msg[idx++] = 0;

    // Split Point Note 60 (reserved / unused)
    msg[idx++] = (60 >> 4) & 0x0F;
    msg[idx++] = 60 & 0x0F;

    // Tempo (ArpTempo_LCD) (2 nibbles)
    msg[idx++] = (ArpTempo_LCD >> 4) & 0x0F;
    msg[idx++] = ArpTempo_LCD & 0x0F;

    // BeatLoop Mode 0..9 (2 nibbles)
    msg[idx++] = (seq_beat_loop >> 4) & 0x0F;
    msg[idx++] = seq_beat_loop & 0x0F;

    // SysEx Terminator
    msg[idx++] = SYSEX_END_BYTE; // 0xF7

    midi_sysex_send(msg, idx);
}

void seq_send_live_beat_loop(uint8_t mode) {
    uint8_t msg[11] = {
        SYSEX_START_BYTE,
        SYSEX_MFR_ID,
        SYSEX_MODEL_BYTE0,
        SYSEX_MODEL_BYTE1,
        SYSEX_MODEL_BYTE2,
        SYSEX_DEVICE_ID,
        SYSEX_CMD_LIVE_TWEAK,
        0x2F,
        (uint8_t)((mode >> 4) & 0x0F),
        (uint8_t)(mode & 0x0F),
        SYSEX_END_BYTE
    };
    midi_sysex_send(msg, 11);
}

void seq_send_live_range(uint8_t range) {
    uint8_t msg[11] = {
        SYSEX_START_BYTE,
        SYSEX_MFR_ID,
        SYSEX_MODEL_BYTE0,
        SYSEX_MODEL_BYTE1,
        SYSEX_MODEL_BYTE2,
        SYSEX_DEVICE_ID,
        SYSEX_CMD_LIVE_TWEAK,
        0x22,
        (uint8_t)((range >> 4) & 0x0F),
        (uint8_t)(range & 0x0F),
        SYSEX_END_BYTE
    };
    midi_sysex_send(msg, 11);
}



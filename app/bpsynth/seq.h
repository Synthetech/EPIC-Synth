#ifndef INC_SEQ_H_
#define INC_SEQ_H_

#include <stdint.h>
#include <stdbool.h>

#define SEQ_EEPROM_ADDR 0x6000

typedef struct {
    uint8_t notes[32];        // 0 = REST, 1..127 = MIDI Note
    uint8_t velocities[32];   // 0..127 step velocity (default 100)
    uint8_t gate_lengths[32]; // 0=25%, 1=50%, 2=75%, 3=100% TIE
    uint32_t ties;            // 32-bit bitmask of ties (1 = tied to next step)
    uint8_t noteSize;         // 0..5 (WHO, HLF, QTR, 8TH, 16T, 32D)
    uint8_t tempo;            // 0..127
    uint8_t range;            // 1..32 step range limit
    uint8_t padding;          // struct alignment padding
} SeqPattern;

extern volatile SeqPattern customSeqPatterns[8];
extern volatile uint8_t selectedSeqPatternIdx;
extern uint8_t seq_edit_cursor;
extern volatile uint8_t seq_step;
extern volatile bool seq_step_was_tied;
extern volatile uint8_t seq_enabled; // 0 = OFF, 1 = FREE, 2 = KEY
extern uint8_t seq_edit_mode;
extern uint8_t seq_held_note;
extern uint8_t seq_fwd_pressed;
extern uint8_t seq_save_state;
extern volatile uint8_t seq_clear_state;
extern volatile uint8_t seq_param_sel;
extern volatile uint8_t seq_virtual_step;
extern volatile uint8_t seq_play_mode; // 0=OFF, 1=KEY, 2=HOLD, 3=FREE
extern volatile uint8_t seq_last_active_mode; // Remembered active mode (1=KEY, 2=HOLD, 3=FREE) for PLAY toggle
extern volatile uint8_t seq_loop_mode; // 0=Fwd, 1=Rev, 2=Bnce, 3=Brwn
extern volatile uint8_t seq_beat_loop; // 0=ALL, 1..4=B1..B4, 5..10=Pairs, 11..14=Triplets
extern volatile uint8_t seq_pending_beat_loop; // 255 = none, or armed beat loop mode waiting for beat completion
extern volatile bool seq_bl_single_mode;       // true = Single Beat Jump mode, false = Combi mode
extern volatile uint8_t seq_pool_size;
extern uint8_t seq_step_pool[32];
extern volatile uint8_t seq_split_mode; // Legacy/Unused
extern volatile uint8_t seq_split_point; // Legacy/Unused
extern volatile uint8_t seq_edit_focus; // 0=Step, 1=BPM, 2=Size, 3=BL, 4=Range
extern volatile int8_t seq_dir;
extern volatile uint8_t seq_one_shot_finished;
extern volatile uint8_t seq_reset_flag;
extern volatile uint8_t seq_velocity;
extern volatile uint8_t seq_scale_idx;

/* 32-Step Note Sequencer additions */
extern uint8_t seq_cursor;
extern uint8_t seq_tab;
extern uint8_t seq_active_steps;
extern uint8_t seq_rec_armed;
extern volatile bool seq_gate_released;
extern uint8_t seq_swing;

void seq_rebuild_step_pool(void);
void seq_set_beat_loop(uint8_t bl_mode);
void seq_set_beat_loop_chop(uint8_t bl_mode);
uint8_t seq_beat_loop_to_mask(uint8_t bl_mode);
uint8_t seq_mask_to_beat_loop(uint8_t mask);
void seq_format_beat_loop_name(uint8_t mode, char *buf, int buf_len);
extern const uint8_t scale_lut[9][12];
extern const char* seq_scale_names[];
extern const char* seq_play_mode_names[];
extern const char* seq_loop_mode_names[];
extern const char* seq_gate_len_names[];

extern uint8_t seq_root_note;
extern volatile uint8_t last_kb_note;
extern volatile uint8_t pending_kb_note;
extern volatile uint8_t pending_kb_vel;
extern volatile uint8_t last_seq_midi_note;
extern volatile uint8_t seq_keys_held;
extern uint8_t seq_midiTicks;
extern uint8_t seq_undo_step;
extern uint8_t seq_undo_note;
extern volatile uint8_t seq_pending_save_mask;
extern volatile int8_t seq_pending_dump_req;

typedef struct {
    uint8_t x1, y1, x2, y2;
} SeqStepRect;

extern const SeqStepRect seq_step_rects[16];
extern const SeqStepRect seq_gap_rects[16];

void seq_init(void);
void seq_tick_playback(void);
void load_seq_patterns_from_eeprom(void);
void save_seq_pattern_to_eeprom(uint8_t idx);
void seq_stop(void);
void seq_reset_clock(void);
void seq_clear_key_stack(void);
void seq_set_play_mode(uint8_t mode);
void seq_reset_clock_phase(void);
void seq_trigger_clock_now(void);
bool handle_seq_midi_note(uint8_t status, uint8_t note, uint8_t vel);
void handle_sequencer_sysex_stream(uint8_t seq_cmd, uint8_t *payload, uint16_t payload_len);
void send_seq_sysex_dump(uint8_t ptn_idx);
void seq_send_live_beat_loop(uint8_t mode);
void seq_send_live_range(uint8_t range);

#endif /* INC_SEQ_H_ */

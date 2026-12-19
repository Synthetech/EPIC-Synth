#ifndef INC_GATER_H_
#define INC_GATER_H_

#include <stdint.h>
#include <stdbool.h>

// Patterns: 16 steps each, represented as 16-bit patterns
// Bit 15 is step 0, Bit 14 is step 1, etc.
extern const uint16_t GATER_PATTERNS[8];
extern const char* gaterPatterns[];
extern const char* gaterPatternsZoom[];

// Global control variables mapped to UI
extern uint8_t gaterSw_LCD;
extern uint8_t gaterPtn_LCD;
extern uint8_t gaterDepth_LCD;
extern uint8_t gaterSlew_LCD;
extern uint8_t gaterNoteSize_LCD;

// Gater DSP runtime variables
extern float gater_current_vol;
extern uint8_t gater_step;
extern uint8_t gater_step_vol[32];
extern uint8_t gater_step_len[32];
extern uint8_t gater_active_steps;
extern uint8_t gater_cursor;
extern uint8_t gater_tab;
extern uint8_t gater_template_idx;
extern const char * const gater_template_names[24];
void gater_snapshot_preset(void);
void load_gater_template(uint8_t template_idx);
extern uint16_t customGaterPatterns[8];
extern uint8_t customGaterNoteSizes[8];
extern uint8_t selectedGaterPatternIdx;
extern uint8_t gater_edit_cursor;
extern volatile uint8_t gater_clear_state;
extern uint8_t gater_undo_step;
extern uint8_t gater_undo_val;

extern volatile uint8_t gater_edit_mode;
extern volatile uint8_t gater_edit_substate;
extern volatile uint8_t gater_param_sel;
extern volatile uint8_t gater_noteSize;
extern volatile uint16_t gater_noteLength;
extern volatile uint32_t gater_lastTime;
extern volatile uint8_t gater_midiTicks;
extern uint8_t gater_save_state;
extern bool midiClock;

typedef struct {
    uint8_t x1, y1, x2, y2;
} StepRect;

extern const StepRect gater_step_rects[16];

// Increment step index (inlined for zero inner-loop function calls)
static inline void gater_tick(void) {
    gaterDepth_LCD = 127;
    gater_step = (gater_step + 1) & 15;
}

// EEPROM Storage functions
void load_gater_patterns_from_eeprom(void);
void save_gater_pattern_to_eeprom(uint8_t idx);

// Deferred SysEx operations (processed safely outside of ISR in main loop)
extern volatile int8_t gater_pending_dump_req;
extern volatile uint8_t gater_pending_save_mask;

// MIDI SysEx processing functions
void handle_gater_sysex_stream(uint8_t gater_cmd, uint8_t *payload, uint16_t payload_len);
void send_gater_sysex_dump(void);

#endif /* INC_GATER_H_ */


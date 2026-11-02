#ifndef BPSYNTH_BRIDGE_H
#define BPSYNTH_BRIDGE_H

#include <stdint.h>
#include <stdbool.h>

void bpsynth_fm1_init(void);
void bpsynth_fm1_render(int32_t *output, unsigned frames);
void bpsynth_fm1_note_on(uint8_t note, uint8_t vel);
void bpsynth_fm1_note_off(uint8_t note);
void bpsynth_fm1_cc(uint8_t cc, uint8_t val);
void bpsynth_fm1_encoder(unsigned encoder_idx, int delta);
void bpsynth_fm1_button(unsigned button_idx, int is_down);
void bpsynth_fm1_panic(void);
void bpsynth_fm1_realtime(uint8_t status);

#include <stdbool.h>
bool bpsynth_ui_is_save_open(void);
uint8_t *bpsynth_get_flash(void);
void bpsynth_dirty_flash(void);

#endif

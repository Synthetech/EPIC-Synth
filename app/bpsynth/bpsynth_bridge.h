#ifndef BPSYNTH_BRIDGE_H
#define BPSYNTH_BRIDGE_H

#include <stdint.h>
#include <stdbool.h>

#ifndef FM1_HOST_TEST
#include "fm1.h"
#endif
#ifndef FM1_AUDIO_CODE
#define FM1_AUDIO_CODE
#endif

void bpsynth_fm1_init(void);
void bpsynth_fm1_render(int32_t *output, unsigned frames);
void bpsynth_fm1_pump_audio(void);
void bpsynth_fm1_pull_isr(int32_t *output, unsigned frames);
void bpsynth_fm1_note_on(uint8_t note, uint8_t vel);
void bpsynth_fm1_pitch_bend(uint8_t lsb, uint8_t msb);
void bpsynth_fm1_note_off(uint8_t note);
void bpsynth_fm1_cc(uint8_t cc, uint8_t val);
void bpsynth_fm1_encoder(unsigned encoder_idx, int delta);
void bpsynth_fm1_button(unsigned button_idx, int is_down);
void bpsynth_fm1_panic(void);
void bpsynth_fm1_realtime(uint8_t status);

bool bpsynth_ui_is_save_open(void);
bool bpsynth_is_ble_page(void);
uint8_t *bpsynth_get_flash(void);
void bpsynth_dirty_flash(void);

#endif

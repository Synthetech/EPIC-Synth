#ifndef AUDIO_ENGINE_H
#define AUDIO_ENGINE_H

#include "main.h"
#include <stdbool.h>

extern volatile uint8_t last_midi_status;
extern volatile uint8_t last_midi_note;
extern volatile uint8_t last_midi_vel;
extern volatile bool midi_rx_event;

extern volatile bool tone_active;

void audio_engine_init(void);
void audio_set_frequency(float freq);
void audio_note_on(uint8_t note, uint8_t velocity);
void audio_note_off(uint8_t note);
void audio_seq_note_on(uint8_t note, uint8_t velocity);
void audio_seq_note_off(uint8_t note);
void audio_seq_all_notes_off(void);
void audio_all_notes_off(void);
bool audio_note_slide(uint8_t old_note, uint8_t new_note);
void audio_pitch_bend(uint8_t lsb, uint8_t msb);
extern volatile float pitch_bend_factor;

typedef struct {
    uint8_t status;
    uint8_t note;
    uint8_t vel;
} MidiEvent_t;

void midi_queue_push(uint8_t status, uint8_t note, uint8_t vel);
bool midi_queue_pop(MidiEvent_t *evt);
void midi_dispatch_message(uint8_t status, uint8_t note, uint8_t vel);

#endif
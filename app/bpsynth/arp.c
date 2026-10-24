#include "arp.h"
#include "synth_params.h"
#include "audio_engine.h"
#include "seq.h"
#include <string.h>

// Arpeggiator runtime state variables
volatile uint8_t arp_midiTicks = 0;
uint8_t arp_curr_note = 0;
uint8_t arpNotes[22] = {0};
uint8_t arpVels[22] = {0};
uint8_t notesHeld = 0;
bool arpPhysKeys[128] = {false};
uint8_t playBeat = 0;
bool beatFlg = false;
bool arpUp = true;
bool latch_pending_new_chord = false;

static uint8_t get_arp_count(void) {
    uint8_t count = 0;
    for (int i = 0; i < 22; i++) {
        if (arpNotes[i] != 0) {
            count++;
        } else {
            break;
        }
    }
    return count;
}

static void resetNotes(void) {
    for (int i = 0; i < 22; i++) {
        arpNotes[i] = 0;
        arpVels[i] = 0;
    }
}

static void arpNotes_add(uint8_t pitch, uint8_t vel) {
    for (int i = 0; i < 22; i++) {
        if (arpNotes[i] == pitch) {
            arpVels[i] = vel;
            return;
        }
    }

    int insert_idx = -1;
    for (int i = 0; i < 22; i++) {
        if (arpNotes[i] == 0) {
            insert_idx = i;
            break;
        }
        if (arpNotes[i] > pitch) {
            insert_idx = i;
            break;
        }
    }

    if (insert_idx != -1 && insert_idx < 21) {
        for (int j = 21; j > insert_idx; j--) {
            arpNotes[j] = arpNotes[j - 1];
            arpVels[j] = arpVels[j - 1];
        }
        arpNotes[insert_idx] = pitch;
        arpVels[insert_idx] = vel;
        arpNotes[21] = 0;
        arpVels[21] = 0;
    }
}

static void arpNotes_remove(uint8_t pitch) {
    int found_idx = -1;
    for (int i = 0; i < 22; i++) {
        if (arpNotes[i] == pitch) {
            found_idx = i;
            break;
        }
    }

    if (found_idx != -1) {
        for (int j = found_idx; j < 21; j++) {
            arpNotes[j] = arpNotes[j + 1];
            arpVels[j] = arpVels[j + 1];
        }
        arpNotes[21] = 0;
        arpVels[21] = 0;
    }

    uint8_t count = get_arp_count();
    if (count == 0 || playBeat >= count) {
        playBeat = 0;
    }
}

void ARP_init(void) {
    arp_stop();
    playBeat = 0;
    beatFlg = false;
    arpUp = true;
    latch_pending_new_chord = false;
}

void arp_note_on(uint8_t note, uint8_t velocity) {
    if (note >= 128) return;
    if (velocity == 0) {
        arp_note_off(note);
        return;
    }

    if (arpPhysKeys[note]) return;
    arpPhysKeys[note] = true;
    notesHeld++;

    if (ArpHold_LCD > 0) {
        if (latch_pending_new_chord) {
            resetNotes();
            playBeat = 0;
            beatFlg = false;
            arpUp = true;
            latch_pending_new_chord = false;
        }
    }

    arpNotes_add(note, velocity);
}

void arp_note_off(uint8_t note) {
    if (note >= 128) return;
    if (!arpPhysKeys[note]) return;
    arpPhysKeys[note] = false;
    if (notesHeld > 0) notesHeld--;

    if (ArpHold_LCD > 0) {
        if (notesHeld == 0) {
            // All keys released under HOLD mode: latch current chord
            latch_pending_new_chord = true;
        }
        // Do not remove notes from chord while HOLD is active
    } else {
        arpNotes_remove(note);
        if (notesHeld == 0) {
            if (arp_curr_note != 0) {
                audio_note_off(arp_curr_note);
                arp_curr_note = 0;
            }
            playBeat = 0;
            beatFlg = false;
            arpUp = true;
        }
    }
}

void arp_hold_off(void) {
    // When HOLD mode is deactivated, purge all notes not physically held
    for (int i = 0; i < 22; i++) {
        uint8_t note = arpNotes[i];
        if (note != 0 && !arpPhysKeys[note]) {
            arpNotes_remove(note);
            i--; // Re-check current index after shift
        }
    }

    if (notesHeld == 0) {
        arp_stop();
    }
}

void arp_stop(void) {
    if (arp_curr_note != 0) {
        audio_note_off(arp_curr_note);
        arp_curr_note = 0;
    }
    resetNotes();
    for (int i = 0; i < 128; i++) {
        arpPhysKeys[i] = false;
    }
    notesHeld = 0;
    playBeat = 0;
    beatFlg = false;
    arpUp = true;
    latch_pending_new_chord = false;
}

void arp_reset_clock(void) {
    arp_midiTicks = 0;
    playBeat = 0;
    beatFlg = false;
    arpUp = true;
}

void arp_tick(void) {
    if (ArpSw_LCD == 0) {
        if (arp_curr_note != 0) {
            audio_note_off(arp_curr_note);
            arp_curr_note = 0;
        }
        return;
    }

    uint8_t count = get_arp_count();
    if (count == 0) {
        if (arp_curr_note != 0) {
            audio_note_off(arp_curr_note);
            arp_curr_note = 0;
        }
        return;
    }

    if (notesHeld == 0 && ArpHold_LCD == 0) {
        if (arp_curr_note != 0) {
            audio_note_off(arp_curr_note);
            arp_curr_note = 0;
        }
        return;
    }

    // Silence previously sounding note
    if (arp_curr_note != 0) {
        audio_note_off(arp_curr_note);
        arp_curr_note = 0;
    }

    bool is_walk_mode = (ArpMode_LCD >= ARP_MODE_UP_WALK && ArpMode_LCD <= ARP_MODE_BOUNCE_WALK);
    bool is_qnt_mode  = (ArpMode_LCD >= ARP_MODE_UP_QNT  && ArpMode_LCD <= ARP_MODE_BOUNCE_QNT);

    static uint8_t walkNotes[64];
    uint8_t walkCount = 0;

    if (is_walk_mode) {
        uint8_t min_note = arpNotes[0];
        uint8_t max_note = arpNotes[count - 1];
        if (count == 1) {
            max_note = min_note + 12;
        }
        if (ArpOctPlus_LCD > 0) {
            max_note += 12;
        }
        if (max_note > 127) max_note = 127;

        uint8_t sc = (seq_scale_idx <= 8) ? seq_scale_idx : 0;
        int root = min_note % 12;
        for (int n = min_note; n <= max_note && walkCount < 64; n++) {
            int rel = ((n % 12) - root + 12) % 12;
            if (sc == 0 || scale_lut[sc][rel] == rel) {
                walkNotes[walkCount++] = (uint8_t)n;
            }
        }
        if (walkCount == 0) {
            walkNotes[0] = min_note;
            walkCount = 1;
        }
    }

    uint8_t total_steps = is_walk_mode ? walkCount : count;
    if (playBeat >= total_steps) {
        playBeat = 0;
    }

    uint8_t sound_note = 0;
    uint8_t vel = 96;

    if (is_walk_mode) {
        sound_note = walkNotes[playBeat];
        vel = (arpVels[0] > 0) ? arpVels[0] : 96;
    } else {
        uint8_t base_note = arpNotes[playBeat];
        sound_note = (beatFlg && (ArpOctPlus_LCD > 0)) ? (base_note + 12) : base_note;
        if (is_qnt_mode && seq_scale_idx > 0 && seq_scale_idx <= 8) {
            int root = arpNotes[0] % 12;
            int octave = sound_note / 12;
            int rel = ((sound_note % 12) - root + 12) % 12;
            int q_rel = scale_lut[seq_scale_idx][rel];
            sound_note = (octave * 12) + ((q_rel + root) % 12);
        }
        if (sound_note > 127) sound_note = 127;
        vel = arpVels[playBeat];
        if (vel == 0) vel = 96;
    }

    audio_note_on(sound_note, vel);
    arp_curr_note = sound_note;

    // Advance to next step based on direction
    if (ArpMode_LCD == ARP_MODE_UP || ArpMode_LCD == ARP_MODE_UP_QNT || ArpMode_LCD == ARP_MODE_UP_WALK) {
        playBeat++;
        if (playBeat >= total_steps) {
            playBeat = 0;
            if (!is_walk_mode && ArpOctPlus_LCD > 0) beatFlg = !beatFlg;
        }
    } else if (ArpMode_LCD == ARP_MODE_DOWN || ArpMode_LCD == ARP_MODE_DOWN_QNT || ArpMode_LCD == ARP_MODE_DOWN_WALK) {
        if (playBeat == 0) {
            playBeat = total_steps - 1;
            if (!is_walk_mode && ArpOctPlus_LCD > 0) beatFlg = !beatFlg;
        } else {
            playBeat--;
        }
    } else { // BOUNCE, BOUNCE_QNT, BOUNCE_WALK
        if (total_steps <= 1) {
            playBeat = 0;
            if (!is_walk_mode && ArpOctPlus_LCD > 0) beatFlg = !beatFlg;
        } else if (arpUp) {
            if (playBeat >= total_steps - 1) {
                if (!is_walk_mode && (ArpOctPlus_LCD > 0) && !beatFlg) {
                    beatFlg = true;
                    playBeat = 0;
                } else {
                    arpUp = false;
                    playBeat = total_steps - 2;
                }
            } else {
                playBeat++;
            }
        } else {
            if (playBeat == 0) {
                if (!is_walk_mode && (ArpOctPlus_LCD > 0) && beatFlg) {
                    beatFlg = false;
                    playBeat = total_steps - 1;
                } else {
                    arpUp = true;
                    playBeat = 1;
                }
            } else {
                playBeat--;
            }
        }
    }
}

#ifndef INC_ARP_H_
#define INC_ARP_H_

#include <stdint.h>
#include <stdbool.h>

#define ARP_MODE_UP          0
#define ARP_MODE_DOWN        1
#define ARP_MODE_BOUNCE      2
#define ARP_MODE_UP_QNT      3
#define ARP_MODE_DOWN_QNT    4
#define ARP_MODE_BOUNCE_QNT  5
#define ARP_MODE_UP_WALK     6
#define ARP_MODE_DOWN_WALK   7
#define ARP_MODE_BOUNCE_WALK 8

// Arpeggiator runtime state variables
extern volatile uint8_t arp_midiTicks;
extern uint8_t arp_curr_note;
extern uint8_t arpNotes[22];
extern uint8_t arpVels[22];
extern uint8_t notesHeld;
extern bool arpPhysKeys[128];
extern uint8_t playBeat;
extern bool beatFlg;
extern bool arpUp;
extern bool latch_pending_new_chord;

// Exported functions
void ARP_init(void);
void arp_note_on(uint8_t note, uint8_t velocity);
void arp_note_off(uint8_t note);
void arp_tick(void);
void arp_stop(void);
void arp_hold_off(void);
void arp_reset_clock(void);

#endif /* INC_ARP_H_ */

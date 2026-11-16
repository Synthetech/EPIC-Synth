#ifndef INC_MIDI_SYSEX_H_
#define INC_MIDI_SYSEX_H_

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#define SYSEX_MAX_LEN           1152

/* SysEx Framing Constants */
#define SYSEX_START_BYTE        0xF0
#define SYSEX_END_BYTE          0xF7
#define SYSEX_MFR_ID            0x7D // Non-commercial / Educational experimental
#define SYSEX_MODEL_BYTE0       0x42 // 'B'
#define SYSEX_MODEL_BYTE1       0x50 // 'P'
#define SYSEX_MODEL_BYTE2       0x35 // '5'
#define SYSEX_DEVICE_ID         0x01

/* High-Level Command IDs */
#define SYSEX_CMD_LIVE_TWEAK    0x01
#define SYSEX_CMD_SEQUENCER     0x02
#define SYSEX_CMD_PATCH_DUMP    0x03

/* Master SysEx validation callback */
void Process_Incoming_MIDI_Byte_Stream(uint8_t *midi_buffer, uint16_t length);

/* Stream feeding functions for DIN UART & USB MIDI */
bool midi_sysex_feed_din_byte(uint8_t byte);
void midi_sysex_feed_usb_packet(uint8_t cin, uint8_t b1, uint8_t b2, uint8_t b3);
bool midi_sysex_is_usb_active(void);

#include "synth_params.h"

/* Master SysEx transmission function (transmits via USB-MIDI & DIN UART) */
void midi_sysex_send(const uint8_t *sysex_bytes, uint16_t len);
void send_patch_names_sysex_chunk(uint8_t bank, uint8_t chunk);
void send_single_patch_dump(uint8_t bank, uint8_t slot);
void midi_sysex_process_save_queue(void);

typedef enum {
    PRESET_SAVE_NONE = 0,
    PRESET_SAVE_LIVE_ENGINE,
    PRESET_SAVE_FULL_DUMP,
    PRESET_SAVE_RENAME
} PresetSaveAction;

#define PRESET_SAVE_QUEUE_SIZE 16

typedef struct {
    PresetSaveAction action;
    uint8_t bank;
    uint8_t slot;
    uint8_t cat;
    char name[14];
    SynthPreset full_patch;
} PresetSaveItem;

typedef struct {
    PresetSaveItem items[PRESET_SAVE_QUEUE_SIZE];
    volatile uint8_t head;
    volatile uint8_t tail;
} PresetSaveQueue;

typedef struct {
    volatile bool pending;
    uint8_t bank;
    uint8_t slot;
    bool send_dump;
} PendingPresetDump;

typedef struct {
    volatile bool pending;
    uint8_t bank;
    uint8_t chunk;
} PendingChunkDump;

extern PresetSaveQueue preset_save_queue;
extern PendingPresetDump pending_preset_dump;
extern PendingChunkDump pending_chunk_dump;

#endif /* INC_MIDI_SYSEX_H_ */

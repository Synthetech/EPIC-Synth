#include "midi_sysex.h"
static void format_preset_name(char *dst, const char *prefix, int num) {
    if (num < 0) num = 0;
    if (num > 999) num = 999;
    dst[0] = prefix[0];
    dst[1] = prefix[1];
    dst[2] = prefix[2];
    dst[3] = prefix[3];
    dst[4] = ' ';
    dst[5] = '0' + (num / 100);
    dst[6] = '0' + ((num / 10) % 10);
    dst[7] = '0' + (num % 10);
    dst[8] = '\0';
}
#include "gater.h"
#include "seq.h"
#include "audio_engine.h"
#include "synth_params.h"
#include "ModWheel.h"
#include "usart.h"
#include "usbd_midi.h"
#include <string.h>

extern USBD_HandleTypeDef hUsbDeviceFS;

/* Independent SysEx accumulator buffers for DIN UART & USB MIDI */
static uint8_t din_sysex_buf[SYSEX_MAX_LEN];
static uint16_t din_sysex_len = 0;
static bool din_sysex_active = false;

static uint8_t usb_sysex_buf[SYSEX_MAX_LEN];
static uint16_t usb_sysex_len = 0;
static bool usb_sysex_active = false;

extern int currPage;
extern volatile bool screen_dirty;

PresetSaveQueue preset_save_queue = {0};
PendingPresetDump pending_preset_dump = {0};
PendingChunkDump pending_chunk_dump = {0};

void send_single_patch_dump(uint8_t bank, uint8_t slot) {
    if (slot >= TOTAL_PRESETS_PER_BANK) slot = TOTAL_PRESETS_PER_BANK - 1;

    SynthPreset patch;
    if (bank == 0) {
        memcpy(&patch, &factory_presets[slot], sizeof(SynthPreset));
    } else {
        if (!preset_read(1, slot, &patch)) {
            if (slot < 36) {
                memcpy(&patch, &factory_presets[slot], sizeof(SynthPreset));
                format_preset_name(patch.name, "USER", slot + 1);
                patch.category = factory_presets[slot].category;
            } else {
                memcpy(&patch, &factory_presets[36], sizeof(SynthPreset));
                format_preset_name(patch.name, "INIT", slot + 1);
                patch.category = CAT_INIT;
            }
        }
    }

    static uint8_t msg[1152];
    uint16_t idx = 0;

    msg[idx++] = SYSEX_START_BYTE;     // 0xF0
    msg[idx++] = SYSEX_MFR_ID;         // 0x7D
    msg[idx++] = SYSEX_MODEL_BYTE0;    // 'B'
    msg[idx++] = SYSEX_MODEL_BYTE1;    // 'P'
    msg[idx++] = SYSEX_MODEL_BYTE2;    // '5'
    msg[idx++] = SYSEX_DEVICE_ID;      // 0x01
    msg[idx++] = SYSEX_CMD_PATCH_DUMP; // 0x03
    msg[idx++] = 0x11;                 // Single Patch Dump Response

    // Bank (2 nibbles)
    msg[idx++] = (bank >> 4) & 0x0F;
    msg[idx++] = bank & 0x0F;

    // Slot (2 nibbles)
    msg[idx++] = (slot >> 4) & 0x0F;
    msg[idx++] = slot & 0x0F;

    // 512 bytes as 1024 nibbles
    const uint8_t *raw = (const uint8_t*)&patch;
    for (uint16_t i = 0; i < sizeof(SynthPreset); i++) {
        msg[idx++] = (raw[i] >> 4) & 0x0F;
        msg[idx++] = raw[i] & 0x0F;
    }

    msg[idx++] = SYSEX_END_BYTE; // 0xF7

    midi_sysex_send(msg, idx);
}

void send_patch_names_sysex_chunk(uint8_t bank, uint8_t chunk) {
    static uint8_t msg[256];
    uint16_t idx = 0;

    msg[idx++] = SYSEX_START_BYTE;     // 0xF0
    msg[idx++] = SYSEX_MFR_ID;         // 0x7D
    msg[idx++] = SYSEX_MODEL_BYTE0;    // 'B'
    msg[idx++] = SYSEX_MODEL_BYTE1;    // 'P'
    msg[idx++] = SYSEX_MODEL_BYTE2;    // '5'
    msg[idx++] = SYSEX_DEVICE_ID;      // 0x01
    msg[idx++] = SYSEX_CMD_PATCH_DUMP; // 0x03
    msg[idx++] = 0x14;                 // Patch Names Chunk Response

    // Bank (2 nibbles)
    msg[idx++] = (bank >> 4) & 0x0F;
    msg[idx++] = bank & 0x0F;

    // Chunk (2 nibbles)
    msg[idx++] = (chunk >> 4) & 0x0F;
    msg[idx++] = chunk & 0x0F;

    // 8 presets per chunk (16 chunks for 128 presets)
    uint8_t start_slot = chunk * 8;
    for (uint8_t i = 0; i < 8; i++) {
        uint8_t slot = start_slot + i;
        if (slot >= TOTAL_PRESETS_PER_BANK) slot = TOTAL_PRESETS_PER_BANK - 1;

        const char* name;
        uint8_t cat;
        if (bank == 0) {
            name = factory_presets[slot].name;
            cat  = factory_presets[slot].category;
        } else {
            name = user_preset_names[slot];
            cat  = user_preset_categories[slot];
        }

        // 10 bytes name -> 20 nibbles
        for (int c = 0; c < 10; c++) {
            uint8_t ch = (c < 9 && name[c] != '\0') ? (uint8_t)name[c] : 32;
            msg[idx++] = (ch >> 4) & 0x0F;
            msg[idx++] = ch & 0x0F;
        }

        // 1 byte category -> 2 nibbles
        msg[idx++] = (cat >> 4) & 0x0F;
        msg[idx++] = cat & 0x0F;

        // 1 byte reserved -> 2 nibbles
        msg[idx++] = 0x00;
        msg[idx++] = 0x00;
    }

    msg[idx++] = SYSEX_END_BYTE; // 0xF7

    midi_sysex_send(msg, idx);
}

static void handle_patch_dump_sysex_stream(uint8_t sub_cmd, uint8_t *payload, uint16_t payload_len) {
    if (payload == NULL) return;

    switch (sub_cmd) {
        // 0x10: Request Single Patch Dump (bank, slot)
        case 0x10: {
            if (payload_len < 4) return;
            uint8_t bank = (uint8_t)((payload[0] << 4) | (payload[1] & 0x0F));
            uint8_t slot = (uint8_t)((payload[2] << 4) | (payload[3] & 0x0F));
            if (slot >= TOTAL_PRESETS_PER_BANK) slot = TOTAL_PRESETS_PER_BANK - 1;

            pending_preset_dump.bank = bank;
            pending_preset_dump.slot = slot;
            pending_preset_dump.send_dump = true;
            pending_preset_dump.pending = true;
            break;
        }

        // 0x14: Request Patch Names Chunk (bank, chunk 0..15)
        case 0x14: {
            if (payload_len < 4) return;
            uint8_t bank  = (uint8_t)((payload[0] << 4) | (payload[1] & 0x0F));
            uint8_t chunk = (uint8_t)((payload[2] << 4) | (payload[3] & 0x0F));
            if (chunk > 15) chunk = 15;
            pending_chunk_dump.bank = bank;
            pending_chunk_dump.chunk = chunk;
            pending_chunk_dump.pending = true;
            break;
        }

        // 0x12: Write Full Patch Dump (bank, slot, 512 or 160 bytes raw preset data)
        case 0x12: {
            if (payload_len < 324) return;
            uint8_t bank = (uint8_t)((payload[0] << 4) | (payload[1] & 0x0F));
            uint8_t slot = (uint8_t)((payload[2] << 4) | (payload[3] & 0x0F));
            if (slot >= TOTAL_PRESETS_PER_BANK) slot = TOTAL_PRESETS_PER_BANK - 1;

            if (bank == 1) { // Only User bank is writable
                uint8_t next_head = (preset_save_queue.head + 1) % PRESET_SAVE_QUEUE_SIZE;
                if (next_head != preset_save_queue.tail) {
                    PresetSaveItem *item = &preset_save_queue.items[preset_save_queue.head];
                    item->bank   = bank;
                    item->slot   = slot;
                    item->action = PRESET_SAVE_FULL_DUMP;
                    memset(&item->full_patch, 0, sizeof(SynthPreset));

                    uint16_t num_bytes = (payload_len >= 1028) ? sizeof(SynthPreset) : 160;
                    if (num_bytes >= sizeof(SynthPreset)) {
                        uint8_t *raw = (uint8_t*)&item->full_patch;
                        for (uint16_t i = 0; i < sizeof(SynthPreset); i++) {
                            uint16_t nIdx = 4 + (i * 2);
                            raw[i] = (uint8_t)((payload[nIdx] << 4) | (payload[nIdx + 1] & 0x0F));
                        }
                    } else {
                        // Unpack 160-byte legacy format into 512-byte SynthPreset
                        uint8_t buf[160];
                        for (uint16_t i = 0; i < 160; i++) {
                            uint16_t nIdx = 4 + (i * 2);
                            buf[i] = (uint8_t)((payload[nIdx] << 4) | (payload[nIdx + 1] & 0x0F));
                        }
                        memcpy(item->full_patch.name, buf, 10);
                        item->full_patch.name[10] = '\0';
                        item->full_patch.name[11] = '\0';
                        item->full_patch.name[12] = '\0';
                        item->full_patch.category = buf[10];
                        memcpy(&item->full_patch.engineMode, &buf[11], 149);
                        item->full_patch.flt2_cutoff = 127;
                        item->full_patch.super_stereo_width = 96;
                        item->full_patch.gater_active_steps = 16;
                        item->full_patch.seq_active_steps = 16;
                        uint16_t g_ptn = ((uint16_t)buf[125] << 8) | buf[126];
                        if (g_ptn == 0 && item->full_patch.gaterPtn_LCD < 8) g_ptn = GATER_PATTERNS[item->full_patch.gaterPtn_LCD];
                        if (g_ptn == 0) g_ptn = 0xAAAA;
                        item->full_patch.gaterPattern_LCD = g_ptn;
                        for (int s = 0; s < 16; s++) {
                            bool cur_on = (g_ptn & (1 << (15 - s))) != 0;
                            int next_s = (s + 1) % 16;
                            bool next_on = (g_ptn & (1 << (15 - next_s))) != 0;
                            item->full_patch.gater_step_vol[s] = cur_on ? 3 : 0;
                            item->full_patch.gater_step_len[s] = (cur_on && next_on) ? 3 : 1; // 3 = TIE, 1 = 50% NORM
                            item->full_patch.gater_step_vol[s + 16] = item->full_patch.gater_step_vol[s];
                            item->full_patch.gater_step_len[s + 16] = item->full_patch.gater_step_len[s];
                            item->full_patch.seq_velocities[s] = 100;
                            item->full_patch.seq_gate_lengths[s] = 1;
                            item->full_patch.seq_velocities[s + 16] = 100;
                            item->full_patch.seq_gate_lengths[s + 16] = 1;
                        }
                    }
                    item->cat = item->full_patch.category;
                    strncpy(item->name, item->full_patch.name, 13);
                    item->name[12] = '\0';
                    preset_save_queue.head = next_head;
                }
            }
            break;
        }

        // 0x13: Audition / Direct Load to Live Engine (512 or 160 bytes)
        case 0x13: {
            if (payload_len < 320) return;
            SynthPreset temp;
            memset(&temp, 0, sizeof(SynthPreset));
            uint16_t num_bytes = (payload_len >= 1024) ? sizeof(SynthPreset) : 160;
            if (num_bytes >= sizeof(SynthPreset)) {
                uint8_t *raw = (uint8_t*)&temp;
                for (uint16_t i = 0; i < sizeof(SynthPreset); i++) {
                    uint16_t nIdx = i * 2;
                    raw[i] = (uint8_t)((payload[nIdx] << 4) | (payload[nIdx + 1] & 0x0F));
                }
            } else {
                // Unpack 160-byte legacy format into 512-byte SynthPreset
                uint8_t buf[160];
                for (uint16_t i = 0; i < 160; i++) {
                    uint16_t nIdx = i * 2;
                    buf[i] = (uint8_t)((payload[nIdx] << 4) | (payload[nIdx + 1] & 0x0F));
                }
                memcpy(temp.name, buf, 10);
                temp.name[10] = '\0';
                temp.name[11] = '\0';
                temp.name[12] = '\0';
                temp.category = buf[10];
                memcpy(&temp.engineMode, &buf[11], 149);
                temp.flt2_cutoff = 127;
                temp.super_stereo_width = 96;
                temp.gater_active_steps = 16;
                temp.seq_active_steps = 16;
                uint16_t g_ptn = ((uint16_t)buf[125] << 8) | buf[126];
                if (g_ptn == 0 && temp.gaterPtn_LCD < 8) g_ptn = GATER_PATTERNS[temp.gaterPtn_LCD];
                if (g_ptn == 0) g_ptn = 0xAAAA;
                temp.gaterPattern_LCD = g_ptn;
                for (int s = 0; s < 16; s++) {
                    bool cur_on = (g_ptn & (1 << (15 - s))) != 0;
                    int next_s = (s + 1) % 16;
                    bool next_on = (g_ptn & (1 << (15 - next_s))) != 0;
                    temp.gater_step_vol[s] = cur_on ? 3 : 0;
                    temp.gater_step_len[s] = (cur_on && next_on) ? 3 : 1; // 3 = TIE, 1 = 50% NORM
                    temp.gater_step_vol[s + 16] = temp.gater_step_vol[s];
                    temp.gater_step_len[s + 16] = temp.gater_step_len[s];
                    temp.seq_velocities[s] = 100;
                    temp.seq_gate_lengths[s] = 1;
                    temp.seq_velocities[s + 16] = 100;
                    temp.seq_gate_lengths[s + 16] = 1;
                }
            }
            preset_apply_to_engine(&temp);
            load_toast_until = HAL_GetTick() + 1000;
            screen_dirty = true;
            break;
        }

        // 0x15: Save current live engine state to user slot (slot, category, 10 bytes name)
        case 0x15: {
            // Needs 2 nibbles slot + 2 nibbles cat + 20 nibbles name = 24 nibbles
            if (payload_len < 24) return;
            uint8_t slot = (uint8_t)((payload[0] << 4) | (payload[1] & 0x0F));
            uint8_t cat  = (uint8_t)((payload[2] << 4) | (payload[3] & 0x0F));
            if (slot >= TOTAL_PRESETS_PER_BANK) slot = TOTAL_PRESETS_PER_BANK - 1;

            uint8_t next_head = (preset_save_queue.head + 1) % PRESET_SAVE_QUEUE_SIZE;
            if (next_head != preset_save_queue.tail) {
                PresetSaveItem *item = &preset_save_queue.items[preset_save_queue.head];
                item->bank   = 1;
                item->slot   = slot;
                item->cat    = cat;
                item->action = PRESET_SAVE_LIVE_ENGINE;
                for (int i = 0; i < 9; i++) {
                    uint16_t nIdx = 4 + (i * 2);
                    uint8_t ch = (uint8_t)((payload[nIdx] << 4) | (payload[nIdx + 1] & 0x0F));
                    item->name[i] = (ch >= 32 && ch <= 126) ? (char)ch : ' ';
                }
                item->name[9] = '\0';
                preset_save_queue.head = next_head;
            }
            break;
        }

        // 0x30: Rename slot (bank, slot, 10 bytes name)
        case 0x30: {
            if (payload_len < 24) return;
            uint8_t bank = (uint8_t)((payload[0] << 4) | (payload[1] & 0x0F));
            uint8_t slot = (uint8_t)((payload[2] << 4) | (payload[3] & 0x0F));
            if (slot >= TOTAL_PRESETS_PER_BANK) slot = TOTAL_PRESETS_PER_BANK - 1;

            if (bank == 1) {
                uint8_t next_head = (preset_save_queue.head + 1) % PRESET_SAVE_QUEUE_SIZE;
                if (next_head != preset_save_queue.tail) {
                    PresetSaveItem *item = &preset_save_queue.items[preset_save_queue.head];
                    item->bank   = bank;
                    item->slot   = slot;
                    item->action = PRESET_SAVE_RENAME;
                    for (int i = 0; i < 9; i++) {
                        uint16_t nIdx = 4 + (i * 2);
                        uint8_t ch = (uint8_t)((payload[nIdx] << 4) | (payload[nIdx + 1] & 0x0F));
                        item->name[i] = (ch >= 32 && ch <= 126) ? (char)ch : ' ';
                    }
                    item->name[9] = '\0';
                    preset_save_queue.head = next_head;
                }
            }
            break;
        }

        // 0x16: Request Current Active Preset Status (active bank, slot, full 160-byte patch data)
        case 0x16: {
            pending_preset_dump.bank = activePresetBank;
            pending_preset_dump.slot = activePresetSlot;
            pending_preset_dump.send_dump = true;
            pending_preset_dump.pending = true;
            break;
        }

        default:
            break;
    }
}

/**
 * @brief  Task 1: Master SysEx validation gate.
 *         Interrupt-safe global MIDI callback function.
 * @param  midi_buffer Pointer to raw received SysEx byte stream.
 * @param  length Total byte length of the buffer.
 */
void Process_Incoming_MIDI_Byte_Stream(uint8_t *midi_buffer, uint16_t length) {
    // Basic validation: non-null pointer and minimum frame length
    // Overhead = 8 header bytes (0..7) + 1 trailing 0xF7 = 9 bytes
    if (midi_buffer == NULL || length < 9) {
        return;
    }

    // 1. Verify boundaries: buffer must start with 0xF0 and close with 0xF7
    if (midi_buffer[0] != SYSEX_START_BYTE || midi_buffer[length - 1] != SYSEX_END_BYTE) {
        return;
    }

    // 2. Confirm 3-byte ASCII Model ID "BP5" signature matches exactly:
    // Buffer[1] == 0x7D (Mfr ID)
    // Buffer[2] == 0x42 ('B')
    // Buffer[3] == 0x50 ('P')
    // Buffer[4] == 0x35 ('5')
    // Buffer[5] == 0x01 (Device ID)
    if (midi_buffer[1] != SYSEX_MFR_ID ||
        midi_buffer[2] != SYSEX_MODEL_BYTE0 ||
        midi_buffer[3] != SYSEX_MODEL_BYTE1 ||
        midi_buffer[4] != SYSEX_MODEL_BYTE2 ||
        midi_buffer[5] != SYSEX_DEVICE_ID) {
        return;
    }

    // 3. Extract tracking elements:
    uint8_t command_id   = midi_buffer[6];
    uint8_t sub_cmd      = midi_buffer[7];
    uint8_t *payload_ptr = &midi_buffer[8];
    uint16_t payload_len = (uint16_t)(length - 9); // Discards framing bytes and trailing 0xF7

    // Update MIDI monitor event state
    last_midi_status = 0xF0;
    last_midi_note   = command_id;
    last_midi_vel    = sub_cmd;
    midi_rx_event    = true;

    // 4. Command Dispatcher
    switch (command_id) {
        case SYSEX_CMD_LIVE_TWEAK: // 0x01: Live parameter adjustments
            if (sub_cmd >= 0x10 && sub_cmd <= 0x1F) {
                // Route to Trance Gater
                handle_gater_sysex_stream(sub_cmd, payload_ptr, payload_len);
                if (currPage == 21) {
                    screen_dirty = true;
                }
            } else if ((sub_cmd >= 0x20 && sub_cmd <= 0x2F) || (sub_cmd >= 0x40 && sub_cmd <= 0x42)) {
                // Route to Step/Note Sequencer
                handle_sequencer_sysex_stream(sub_cmd, payload_ptr, payload_len);
                if (currPage == 31 || currPage == 32) {
                    screen_dirty = true;
                }
            } else if (sub_cmd >= 0x30 && sub_cmd <= 0x3B) {
                // Dual Filters, Pre-Drive & ModWheels
                if (payload_len >= 2) {
                    uint8_t byte_val = (uint8_t)(((payload_ptr[0] & 0x0F) << 4) | (payload_ptr[1] & 0x0F));
                    switch (sub_cmd) {
                        case 0x30: drive_amt = byte_val; break;
                        case 0x31: drive_curve = (byte_val <= 4) ? byte_val : 0; break;
                        case 0x32: flt_routing = (byte_val > 0) ? 1 : 0; break;
                        case 0x33: flt_link = (byte_val > 0) ? 1 : 0; break;
                        case 0x34: flt2_type = (byte_val <= 4) ? byte_val : 0; break;
                        case 0x35: flt2_cutoff = byte_val; break;
                        case 0x36: flt2_reso = byte_val; break;
                        case 0x37: flt_fm_amt = byte_val; break;
                        case 0x38: flt_fm_src = (byte_val <= 3) ? byte_val : 0; break;
                        case 0x39: wheelMod1_set(byte_val); break;
                        case 0x3A: wheelMod2_set(byte_val); break;
                        case 0x3B: wheelMod3_set(byte_val); break;
                        default: break;
                    }
                    screen_dirty = true;
                }
            }
            break;

        case SYSEX_CMD_SEQUENCER: // 0x02: Sequencer step/pattern updates
            // Reserved for future sequencer expansion
            break;

        case SYSEX_CMD_PATCH_DUMP: // 0x03: Preset/patch dump & bulk loads
            handle_patch_dump_sysex_stream(sub_cmd, payload_ptr, payload_len);
            break;

        default:
            break;
    }
}

/**
 * @brief  Feeds a single byte received from DIN UART (USART1) into the SysEx accumulator.
 * @param  byte The raw incoming byte from UART ISR.
 * @return true if the byte was consumed as part of a SysEx stream,
 *         false if normal channel voice message parsing should continue.
 */
bool midi_sysex_feed_din_byte(uint8_t byte) {
    if (byte == SYSEX_START_BYTE) {
        din_sysex_len = 0;
        din_sysex_buf[din_sysex_len++] = SYSEX_START_BYTE;
        din_sysex_active = true;
        return true;
    }

    if (din_sysex_active) {
        if (byte == SYSEX_END_BYTE) {
            if (din_sysex_len < SYSEX_MAX_LEN) {
                din_sysex_buf[din_sysex_len++] = SYSEX_END_BYTE;
            }
            din_sysex_active = false;
            Process_Incoming_MIDI_Byte_Stream(din_sysex_buf, din_sysex_len);
            return true;
        }

        // Non-realtime status byte (0x80 - 0xF6) prematurely terminates SysEx
        if (byte & 0x80) {
            din_sysex_active = false;
            din_sysex_len = 0;
            return false; // Allow standard voice parser to process this status byte
        }

        // Normal 7-bit data byte
        if (din_sysex_len < SYSEX_MAX_LEN) {
            din_sysex_buf[din_sysex_len++] = byte;
        } else {
            // Buffer overflow guard: abort stream
            din_sysex_active = false;
            din_sysex_len = 0;
        }
        return true;
    }

    return false;
}

/**
 * @brief Appends a single byte to the USB SysEx accumulator.
 */
static void usb_sysex_append_byte(uint8_t byte) {
    if (byte == SYSEX_START_BYTE) {
        usb_sysex_len = 0;
        usb_sysex_buf[usb_sysex_len++] = SYSEX_START_BYTE;
        usb_sysex_active = true;
        return;
    }

    if (usb_sysex_active) {
        if (byte == SYSEX_END_BYTE) {
            if (usb_sysex_len < SYSEX_MAX_LEN) {
                usb_sysex_buf[usb_sysex_len++] = SYSEX_END_BYTE;
            }
            usb_sysex_active = false;
            Process_Incoming_MIDI_Byte_Stream(usb_sysex_buf, usb_sysex_len);
            return;
        }

        // Non-realtime status byte aborts SysEx
        if (byte & 0x80) {
            usb_sysex_active = false;
            usb_sysex_len = 0;
            return;
        }

        // Data byte
        if (usb_sysex_len < SYSEX_MAX_LEN) {
            usb_sysex_buf[usb_sysex_len++] = byte;
        } else {
            // Buffer overflow guard
            usb_sysex_active = false;
            usb_sysex_len = 0;
        }
    }
}

/**
 * @brief  Unpacks and processes a 4-byte USB-MIDI event packet for SysEx.
 * @param  cin Code Index Number (packet[0] & 0x0F)
 * @param  b1 MIDI byte 1
 * @param  b2 MIDI byte 2
 * @param  b3 MIDI byte 3
 */
void midi_sysex_feed_usb_packet(uint8_t cin, uint8_t b1, uint8_t b2, uint8_t b3) {
    switch (cin) {
        case 0x04: // SysEx starts or continues (3 bytes)
            usb_sysex_append_byte(b1);
            usb_sysex_append_byte(b2);
            usb_sysex_append_byte(b3);
            break;

        case 0x05: // Single-byte System Common or SysEx ends with 1 byte
            usb_sysex_append_byte(b1);
            break;

        case 0x06: // SysEx ends with 2 bytes
            usb_sysex_append_byte(b1);
            usb_sysex_append_byte(b2);
            break;

        case 0x07: // SysEx ends with 3 bytes
            usb_sysex_append_byte(b1);
            usb_sysex_append_byte(b2);
            usb_sysex_append_byte(b3);
            break;

        default:
            // Fallback for non-standard USB-MIDI packets
            if (b1 == SYSEX_START_BYTE || usb_sysex_active) {
                usb_sysex_append_byte(b1);
                if (usb_sysex_active) {
                    usb_sysex_append_byte(b2);
                }
                if (usb_sysex_active) {
                    usb_sysex_append_byte(b3);
                }
            }
            break;
    }
}

/**
 * @brief Checks if a USB SysEx transfer is actively being assembled.
 */
bool midi_sysex_is_usb_active(void) {
    return usb_sysex_active;
}

/**
 * @brief Master SysEx transmission function.
 *        Packs raw SysEx byte streams into USB-MIDI 4-byte CIN packets
 *        and transmits simultaneously over USB-MIDI and DIN UART (USART1).
 */
extern void js_sysex_output(const uint8_t *data, int len);

void midi_sysex_send(const uint8_t *sysex_bytes, uint16_t len) {
    if (sysex_bytes == NULL || len == 0) return;

    js_sysex_output(sysex_bytes, len);

    // 1. Transmit via USB MIDI first (immediate, non-blocking)
    if (hUsbDeviceFS.dev_state == USBD_STATE_CONFIGURED) {
        static uint8_t usb_pkt_buf[1600];
        uint16_t pkt_idx = 0;
        uint16_t i = 0;

        while (i < len && (pkt_idx + 4) <= sizeof(usb_pkt_buf)) {
            uint16_t remaining = len - i;
            if (remaining >= 3) {
                uint8_t cin = (remaining == 3 && sysex_bytes[i + 2] == SYSEX_END_BYTE) ? 0x07 : 0x04;
                usb_pkt_buf[pkt_idx++] = cin;
                usb_pkt_buf[pkt_idx++] = sysex_bytes[i++];
                usb_pkt_buf[pkt_idx++] = sysex_bytes[i++];
                usb_pkt_buf[pkt_idx++] = sysex_bytes[i++];
            } else if (remaining == 2) {
                usb_pkt_buf[pkt_idx++] = 0x06; // Ends with 2 bytes
                usb_pkt_buf[pkt_idx++] = sysex_bytes[i++];
                usb_pkt_buf[pkt_idx++] = sysex_bytes[i++];
                usb_pkt_buf[pkt_idx++] = 0x00;
            } else if (remaining == 1) {
                usb_pkt_buf[pkt_idx++] = 0x05; // Ends with 1 byte
                usb_pkt_buf[pkt_idx++] = sysex_bytes[i++];
                usb_pkt_buf[pkt_idx++] = 0x00;
                usb_pkt_buf[pkt_idx++] = 0x00;
            }
        }

        if (pkt_idx > 0) {
            USBD_MIDI_SendReport(&hUsbDeviceFS, usb_pkt_buf, pkt_idx);
        }
    }

    // 2. Transmit raw bytes via DIN UART (non-blocking if UART is ready)
    if (huart1.gState == HAL_UART_STATE_READY) {
        HAL_UART_Transmit_IT(&huart1, (uint8_t *)sysex_bytes, len);
    }
}

void midi_sysex_process_save_queue(void) {
    while (preset_save_queue.head != preset_save_queue.tail) {
        PresetSaveItem item = preset_save_queue.items[preset_save_queue.tail];
        preset_save_queue.tail = (preset_save_queue.tail + 1) % PRESET_SAVE_QUEUE_SIZE;

        if (item.action == PRESET_SAVE_FULL_DUMP) {
            preset_save_user(item.slot, &item.full_patch);
        } else if (item.action == PRESET_SAVE_LIVE_ENGINE) {
            SynthPreset temp;
            preset_serialize_from_engine(&temp, item.name, item.cat);
            preset_save_user(item.slot, &temp);
        } else if (item.action == PRESET_SAVE_RENAME) {
            SynthPreset temp;
            if (preset_read(item.bank, item.slot, &temp)) {
                format_preset_name(temp.name, item.name, item.slot + 1);
                preset_save_user(item.slot, &temp);
            }
        }
    }

    if (pending_preset_dump.pending) {
        pending_preset_dump.pending = false;
        if (pending_preset_dump.send_dump) {
            send_single_patch_dump(pending_preset_dump.bank, pending_preset_dump.slot);
        }
    }

    if (pending_chunk_dump.pending) {
        pending_chunk_dump.pending = false;
        send_patch_names_sysex_chunk(pending_chunk_dump.bank, pending_chunk_dump.chunk);
    }
}

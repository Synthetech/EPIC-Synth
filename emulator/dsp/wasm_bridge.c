#include "main.h"
#include "audio_engine.h"
#include "synth_params.h"
#include "midi_sysex.h"
#include "arp.h"
#include "seq.h"
#include "gater.h"
#include "usbd_midi.h"
#include "user_presets_backup.h"
#include <emscripten.h>

/* Hardware Mocks */
I2C_HandleTypeDef hi2c1 = {HAL_I2C_STATE_READY, HAL_I2C_ERROR_NONE, HAL_I2C_MODE_NONE};
I2C_HandleTypeDef hi2c3 = {HAL_I2C_STATE_READY, HAL_I2C_ERROR_NONE, HAL_I2C_MODE_NONE};
I2S_HandleTypeDef hi2s2 = {0};
UART_HandleTypeDef huart1 = {HAL_UART_STATE_READY};
USBD_HandleTypeDef hUsbDeviceFS = {USBD_STATE_CONFIGURED};

volatile bool oled_dma_busy = false;
volatile bool screen_dirty = false;
void bpsynth_ui_show_toast(const char *msg) { (void)msg; }

void build_default_user_preset(int i, SynthPreset *p) {
    memset(p, 0, sizeof(SynthPreset));
    if (i < 0 || i >= TOTAL_PRESETS_PER_BANK) return;

    const uint8_t *orig = backup_user_presets[i];
    char orig_name[10];
    memcpy(orig_name, orig, 10);
    orig_name[9] = '\0';
    strncpy(p->name, orig_name, 12);
    p->name[12] = '\0';
    for (int k = (int)strlen(p->name); k < 12; k++) p->name[k] = ' ';
    p->category = orig[10];

    uint8_t *p_params = &p->engineMode;
    memcpy(p_params, &orig[11], 149);

    uint8_t orig_eng = orig[11];
    if (orig_eng == 0) {
        p->engineMode = 0;
        p->classic_playMode = 0;
    } else if (orig_eng == 4) {
        p->engineMode = 4;
        p->classic_playMode = 0;
    } else {
        p->engineMode = (orig_eng == 3) ? 3 : 2;
        p->classic_playMode = (orig_eng == 3) ? 1 : 0;
    }

    p->flt2_cutoff = 127;
    p->flt2_reso = 0;
    p->flt2_type = 0;
    p->flt_routing = 0;
    p->flt_link = 0;
    p->drive_amt = 0;
    p->drive_curve = 0;
    p->flt_fm_amt = 0;
    p->flt_fm_src = 0;
    p->super_stereo_width = 96;
    p->sub_wave = 0;
    p->sub_oct = 0;
    p->sub_vol = 0;
    p->fm_depth = 0;
    p->fm_env_mod = 0;
    p->pwm_phase_mode = 0;

    uint8_t rng = (p->seq_range >= 1 && p->seq_range <= 32) ? p->seq_range : 16;
    p->seq_active_steps = rng;
    for (int s = 0; s < 16; s++) {
        uint8_t note = (p->seq_notes[s] <= 127) ? p->seq_notes[s] : 0;
        p->seq_velocities[s] = (note > 0) ? 100 : 0;
        bool tied = (p->seq_ties & (1U << s)) != 0;
        p->seq_gate_lengths[s] = tied ? 3 : 2;
        if (rng == 16) {
            p->seq_notes_ext[s] = note;
            p->seq_velocities[s + 16] = p->seq_velocities[s];
            p->seq_gate_lengths[s + 16] = p->seq_gate_lengths[s];
        } else {
            p->seq_notes_ext[s] = 0;
            p->seq_velocities[s + 16] = 100;
            p->seq_gate_lengths[s + 16] = 1;
        }
    }
    p->seq_ties_ext = (rng == 16) ? p->seq_ties : 0;
}
int currPage = 0;
int presetNum = 1;

static uint64_t sample_total_frames = 0;

uint32_t HAL_GetTick(void) {
    return (uint32_t)((sample_total_frames * 1000ULL) / 44100ULL);
}

void HAL_Delay(uint32_t ms) {
    sample_total_frames += ((uint64_t)ms * 44100ULL) / 1000ULL;
}

/* Virtual 128KB EEPROM for Presets (0x0100 + 128 * 512 = 65792 bytes) */
static uint8_t virtual_eeprom[131072];

HAL_StatusTypeDef HAL_I2C_IsDeviceReady(I2C_HandleTypeDef *hi2c, uint16_t DevAddress, uint32_t Trials, uint32_t Timeout) {
    return HAL_OK;
}

HAL_StatusTypeDef HAL_I2C_Mem_Write(I2C_HandleTypeDef *hi2c, uint16_t DevAddress, uint16_t MemAddress, uint16_t MemAddSize, uint8_t *pData, uint16_t Size, uint32_t Timeout) {
    if (MemAddress + Size <= sizeof(virtual_eeprom)) {
        memcpy(&virtual_eeprom[MemAddress], pData, Size);
        return HAL_OK;
    }
    return HAL_ERROR;
}

HAL_StatusTypeDef HAL_I2C_Mem_Read(I2C_HandleTypeDef *hi2c, uint16_t DevAddress, uint16_t MemAddress, uint16_t MemAddSize, uint8_t *pData, uint16_t Size, uint32_t Timeout) {
    if (MemAddress + Size <= sizeof(virtual_eeprom)) {
        memcpy(pData, &virtual_eeprom[MemAddress], Size);
        return HAL_OK;
    }
    return HAL_ERROR;
}

HAL_StatusTypeDef HAL_I2S_Transmit_DMA(I2S_HandleTypeDef *hi2s, uint16_t *pData, uint16_t Size) {
    return HAL_OK;
}

HAL_StatusTypeDef HAL_UART_Transmit_IT(UART_HandleTypeDef *huart, const uint8_t *pData, uint16_t Size) {
    return HAL_OK;
}

void Error_Handler(void) {
    // No-op for emulator
}

/* JavaScript callback for SysEx messages sent by the synth back to the UI */
EM_JS(void, js_sysex_output, (const uint8_t *data, int len), {
    if (typeof window !== 'undefined' && window.onWasmSysExOutput) {
        let arr = new Uint8Array(Module.HEAPU8.buffer, data, len);
        window.onWasmSysExOutput(arr);
    }
});

void USBD_MIDI_SendReport(USBD_HandleTypeDef *pdev, uint8_t *report, uint16_t len) {
    // Unpack USB-MIDI packets into raw MIDI / SysEx stream for JS
    static uint8_t unpacked_sysex[SYSEX_MAX_LEN];
    uint16_t out_len = 0;

    for (uint16_t i = 0; i < len; i += 4) {
        uint8_t cin = report[i] & 0x0F;
        if (cin == 0x04) { // SysEx starts or continues (3 bytes)
            unpacked_sysex[out_len++] = report[i + 1];
            unpacked_sysex[out_len++] = report[i + 2];
            unpacked_sysex[out_len++] = report[i + 3];
        } else if (cin == 0x05) { // SysEx ends with 1 byte
            unpacked_sysex[out_len++] = report[i + 1];
        } else if (cin == 0x06) { // SysEx ends with 2 bytes
            unpacked_sysex[out_len++] = report[i + 1];
            unpacked_sysex[out_len++] = report[i + 2];
        } else if (cin == 0x07) { // SysEx ends with 3 bytes
            unpacked_sysex[out_len++] = report[i + 1];
            unpacked_sysex[out_len++] = report[i + 2];
            unpacked_sysex[out_len++] = report[i + 3];
        }
    }

    if (out_len > 0) {
        js_sysex_output(unpacked_sysex, out_len);
    }
}

/* Forward declaration from audio_engine.c */
extern void fill_audio_half(uint16_t* ptr, uint16_t samples);

/* Static rendering scratch buffer (128 frames stereo = 256 samples) */
#define MAX_RENDER_FRAMES 4096
static uint16_t pcm_scratch[MAX_RENDER_FRAMES * 2];

static bool is_cc_visible_on_current_page(uint8_t cc) {
    (void)cc;
    return false;
}

void process_midi_cc(uint8_t cc, uint8_t val) {
    val &= 0x7F;

    switch (cc) {
        case 0:
            activePresetBank = (val == 0) ? 0 : 1;
            break;

        case 1:
            ModWheel_set(val);
            break;

        case 2: vibr_atk = val; break;
        case 3: vibr_sus = val; break;
        case 4: vibr_rel = val; break;

        case 5:
            portamento = val;
            break;

        case 6: {
            uint8_t wave = (val <= 4) ? val : ((val * 5) / 128);
            if (wave > 4) wave = 4;
            poly1_wave1 = wave;
            poly2_wave1 = wave;
            mono_wave1 = wave;
            break;
        }

        case 7:
            amp_volume = val;
            break;

        case 8:
            legato = (val > 63) ? 1 : 0;
            break;

        case 9: {
            uint8_t m = (val <= 3) ? val : ((val * 4) / 128);
            if (m > 3) m = 3;
            MidiThru_LCD = m;
            break;
        }

        case 10: vibr_inv = (val > 63) ? 1 : 0; break;

        case 11: {
            int off1 = ((int)val * 48 + 63) / 127 - 24;
            if (off1 > 24) off1 = 24;
            if (off1 < -24) off1 = -24;
            poly1_off1 = off1;
            poly2_off1 = off1;
            mono_tune1 = (off1 * 63 + (off1 >= 0 ? 12 : -12)) / 24;
            break;
        }

        case 12: {
            int off2 = ((int)val * 48 + 63) / 127 - 24;
            if (off2 > 24) off2 = 24;
            if (off2 < -24) off2 = -24;
            poly2_off2 = off2;
            mono_tune2 = (off2 * 63 + (off2 >= 0 ? 12 : -12)) / 24;
            break;
        }

        case 13:
            if (val > 63) {
                if (can_enable_fx(FX_DELAY)) DelaySw_LCD = 1;
            } else {
                DelaySw_LCD = 0;
            }
            break;
        case 14: DelayTime_LCD = val; break;
        case 15: DelayFb_LCD = val; break;
        case 16: DelayMix_LCD = val; break;
        case 17: {
            uint8_t m = (val <= 5) ? val : ((val * 6) / 128);
            if (m > 5) m = 5;
            DelayMode_LCD = m;
            break;
        }
        case 18: DelayWow_LCD = val; break;
        case 19: DelayXpand_LCD = val; break;

        case 20: {
            uint8_t em = (val <= 4) ? val : ((val * 5) / 128);
            if (em > 4) em = 4;
            if (em == 0) {
                engineMode = 0; // Super Osc
                classic_playMode = 0;
            } else if (em == 4 || em == 2) {
                engineMode = 2; // 4-OP FM
                classic_playMode = 0;
            } else if (em == 3) {
                engineMode = 1; // Classic Mono
                classic_playMode = 1;
            } else {
                engineMode = 1; // Classic Poly
                classic_playMode = 0;
            }
            sanitize_synth_state();
            break;
        }
        case 21: {
            uint8_t w = (val <= 4) ? val : ((val * 5) / 128);
            if (w > 4) w = 4;
            poly2_wave2 = w;
            mono_wave2 = w;
            break;
        }
        case 22: {
            uint8_t w = (val <= 4) ? val : ((val * 5) / 128);
            if (w > 4) w = 4;
            mono_wave3 = w;
            break;
        }
        case 23:
            mono_sync = (val > 63) ? 1 : 0;
            break;
        case 24: {
            uint8_t sw = (val <= 2) ? val : ((val * 3) / 128);
            if (sw > 2) sw = 2;
            super_wave = sw;
            sanitize_synth_state();
            break;
        }

        case 25: {
            uint8_t stg = (val <= 2) ? val : ((val * 3) / 128);
            if (stg > 2) stg = 2;
            PhaserStages_LCD = stg;
            break;
        }
        case 26:
            if (val > 63) {
                if (can_enable_fx(FX_PHASER)) PhaserSw_LCD = 1;
            } else {
                PhaserSw_LCD = 0;
            }
            break;
        case 27: PhaserRate_LCD = val; break;
        case 28: PhaserDepth_LCD = val; break;
        case 29: PhaserFb_LCD = val; break;

        case 30: {
            int pdp = (int)val - 63;
            pitch_pdp = pdp;
            mono_pdp = pdp;
            break;
        }
        case 31: pitch_atk = val; break;
        case 32: pitch_dec = val; break;
        case 33: pitch_sus = val; break;

        case 34: {
            uint8_t new_sw = (val > 63) ? 1 : 0;
            if (ArpSw_LCD != new_sw) {
                ArpSw_LCD = new_sw;
                if (ArpSw_LCD == 0) arp_stop();
            }
            break;
        }
        case 35:
            ArpTempo_LCD = val;
            break;
        case 36: {
            uint8_t new_sync = (val > 63) ? 1 : 0;
            MidiSync_LCD = new_sync;
            extern bool midiClock;
            midiClock = (new_sync == 1);
            break;
        }
        case 37: {
            uint8_t nsz = (val <= 5) ? val : ((val * 6) / 128);
            if (nsz > 5) nsz = 5;
            ArpNoteSize_LCD = nsz;
            break;
        }
        case 38: {
            uint8_t mde = (val <= 8) ? val : ((val * 9) / 128);
            if (mde > 8) mde = 8;
            ArpMode_LCD = mde;
            beatFlg = false;
            break;
        }
        case 39: {
            uint8_t new_hold = (val > 63) ? 1 : 0;
            if (ArpHold_LCD != new_hold) {
                ArpHold_LCD = new_hold;
                if (ArpHold_LCD == 0) arp_hold_off();
            }
            break;
        }
        case 40:
            ArpOctPlus_LCD = (val > 63) ? 1 : 0;
            break;

        case 41: amp_atk = val; break;
        case 42: amp_dec = val; break;
        case 43: amp_sus = val; break;
        case 44: amp_rel = val; break;

        case 45: flt_atk = val; break;
        case 46: flt_dec = val; break;
        case 47: flt_sus = val; break;
        case 48: flt_rel = val; break;
        case 49: {
            flt_eg_depth = (int)val - 63;
            if (flt_eg_depth > 63) flt_eg_depth = 63;
            if (flt_eg_depth < -63) flt_eg_depth = -63;
            break;
        }
        case 50: amp_velocity = val; break;
        case 51: flt_vel = val; break;

        case 52: {
            uint8_t fmt = (val <= 5) ? val : ((val * 6) / 128);
            if (fmt > 5) fmt = 5;
            fm_template = fmt;
            break;
        }
        case 53: fm_index = val; break;
        case 54: fm_envdep = (int)val - 63; break;
        case 55: fm_feedback = val; break;
        case 56: fm_ratio = (int)val - 63; break;

        case 57: amp_lfo_depth = val; break;
        case 58: amp_lfo_rate = val; break;
        case 59: vibr_depth = val; break;
        case 60: vibr_speed = val; break;

        case 61: key_trk_sw = (val > 63) ? 1 : 0; break;
        case 62: key_trk_dep = val; break;
        case 63: key_trk_exp = val; break;

        case 65: {
            uint8_t d = (val <= 2) ? val : ((val * 3) / 128);
            if (d > 2) d = 2;
            vibr_des = d;
            break;
        }

        case 66: flt_lfo_speed = val; break;
        case 67: {
            uint8_t w = (val <= 5) ? val : ((val * 6) / 128);
            if (w > 5) w = 5;
            vibr_wave = w;
            break;
        }
        case 68: {
            uint8_t w = (val <= 5) ? val : ((val * 6) / 128);
            if (w > 5) w = 5;
            flt_lfo_wave = w;
            break;
        }

        case 69: pwm_depth = val; break;
        case 70: pwm_rate = val; break;
        case 71: flt_reso = val; break;
        case 72: flt_lfo_depth = val; break;
        case 73: {
            uint8_t t = (val <= 4) ? val : ((val * 5) / 128);
            if (t > 4) t = 4;
            flt_type = t;
            sanitize_synth_state();
            break;
        }
        case 74: flt_cutoff = val; break;
        case 75: flt2_cutoff = val; break;
        case 76: flt2_reso = val; break;
        case 77: drive_amt = val; break;
        case 78: flt_fm_amt = val; break;
        case 79: {
            uint8_t dc = (val <= 4) ? val : ((val * 5) / 128);
            if (dc > 4) dc = 4;
            drive_curve = dc;
            break;
        }

        case 80: {
            uint8_t w = (val <= 4) ? val : ((val * 5) / 128);
            if (w > 4) w = 4;
            amp_lfo_wave = w;
            break;
        }
        case 81: {
            uint8_t d = (val <= 2) ? val : ((val * 3) / 128);
            if (d > 2) d = 2;
            trem_des = d;
            break;
        }
        case 82: trem_atk = val; break;
        case 83: trem_sus = val; break;
        case 84: trem_rel = val; break;

        case 85: {
            uint8_t rm = (val <= 5) ? val : ((val * 6) / 128);
            if (rm > 5) rm = 5;
            ReverbMode_LCD = rm;
            break;
        }
        case 86:
            if (val > 63) {
                if (can_enable_fx(FX_REVERB)) ReverbSw_LCD = 1;
            } else {
                ReverbSw_LCD = 0;
            }
            break;
        case 87: ReverbDecay_LCD = val; break;
        case 88: ReverbDamp_LCD = val; break;
        case 89: ReverbMix_LCD = val; break;

        case 90:
            if (val > 63) {
                if (can_enable_fx(FX_CHORUS)) ChorusSw_LCD = 1;
            } else {
                ChorusSw_LCD = 0;
            }
            break;
        case 91: ChorusRate_LCD = val; break;
        case 92: ChorusDepth_LCD = val; break;
        case 93: ChorusMix_LCD = val; break;

        case 94:
            poly2_detune = val;
            super_spread = val;
            mono_detune = val;
            break;

        case 95: super_stereo_width = val; break;
        case 96: sub_vol = val; break;
        case 97: fm_depth = val; break;
        case 98: fm_env_mod = (int8_t)((int)val - 64); break;
        case 99: pwm_wav = val; break;
        case 100: analog_drift = val; break;
        case 101: mono_osc3_tune = (int8_t)((int)val - 64); break;
        case 102: RingModSw_LCD = (val > 63) ? 1 : 0; break;
        case 103: RingModFreq_LCD = val; break;
        case 104: RingModDepth_LCD = val; break;
        case 105: RingModMix_LCD = val; break;
        case 106: RingModLfo_LCD = val; break;
        case 107: RingModTrk_LCD = (val > 63) ? 1 : 0; break;
        case 108: {
            int r = (val <= 24) ? val : (1 + ((val * 23) / 127));
            if (r < 1) r = 1;
            if (r > 24) r = 24;
            pitch_bend_range = r;
            break;
        }
        case 109: PhaserMix_LCD = val; break;
        case 110: sub_wave = (val > 0) ? 1 : 0; break;
        case 111: sub_oct = (val > 0) ? 1 : 0; break;
        case 112: pwm_phase_mode = (val <= 4) ? val : 0; break;
        case 113: mono_osc3_wave = (val <= 4) ? val : 0; break;
        case 114: gaterSlew_LCD = val; break;

        case 115: flt_lfo_atk = val; break;
        case 116: flt_lfo_sus = val; break;
        case 117: flt_lfo_rel = val; break;
        case 118: flt_lfo_inv = (val > 63) ? 1 : 0; break;
        case 119: {
            uint8_t d = (val <= 2) ? val : ((val * 3) / 128);
            if (d > 2) d = 2;
            flt_lfo_des = d;
            break;
        }

        case 120:
            audio_all_notes_off();
            arp_stop();
            break;

        case 121:
            paraphonic_mode = (val > 63) ? 1 : 0;
            break;

        case 122: {
            uint8_t r = (val <= 32) ? val : (1 + ((val * 31) / 127));
            if (r < 1) r = 1;
            if (r > 32) r = 32;
            customSeqPatterns[0].range = r;
            seq_active_steps = r;
            seq_rebuild_step_pool();
            if (seq_virtual_step >= r) {
                seq_virtual_step = 0;
            }
            break;
        }
        case 123:
            audio_all_notes_off();
            arp_stop();
            break;

        case 124: {
            uint8_t pm = (val <= 3) ? val : ((val * 4) / 128);
            if (pm > 3) pm = 3;
            seq_play_mode = pm;
            break;
        }
        case 125: {
            uint8_t sz = (val <= 5) ? val : ((val * 6) / 128);
            if (sz > 5) sz = 5;
            customSeqPatterns[0].noteSize = sz;
            break;
        }
        case 126: {
            uint8_t lm = (val <= 3) ? val : ((val * 4) / 128);
            if (lm > 3) lm = 3;
            seq_loop_mode = lm;
            break;
        }
        case 127: {
            uint8_t sc = (val <= 8) ? val : ((val * 9) / 128);
            if (sc > 8) sc = 8;
            seq_scale_idx = sc;
            break;
        }

        default: break;
    }
}

/* --- Deferred Task Processing (matching STM32 main.c superloop) --- */
static void wasm_process_deferred_tasks(void) {
    // 1. Background Preset Save / EEPROM operations requested via SysEx
    while (preset_save_queue.head != preset_save_queue.tail) {
        PresetSaveItem item = preset_save_queue.items[preset_save_queue.tail];
        preset_save_queue.tail = (preset_save_queue.tail + 1) % PRESET_SAVE_QUEUE_SIZE;

        PresetSaveAction act = item.action;
        uint8_t slot = item.slot;
        uint8_t bank = item.bank;

        if (act == PRESET_SAVE_LIVE_ENGINE) {
            SynthPreset temp;
            preset_serialize_from_engine(&temp, item.name, item.cat);
            preset_save_user(slot, &temp);
            activePresetBank = 1;
            activePresetSlot = slot;
            presetNum = slot + 1;
            getEEprmPS(presetNum);
        } else if (act == PRESET_SAVE_FULL_DUMP) {
            if (bank == 1) {
                preset_save_user(slot, &item.full_patch);
                bool is_queue_empty = (preset_save_queue.head == preset_save_queue.tail);
                if ((activePresetBank == 1 && activePresetSlot == slot) || is_queue_empty) {
                    activePresetBank = 1;
                    activePresetSlot = slot;
                    presetNum = slot + 1;
                    preset_apply_to_engine(&item.full_patch);
                    getEEprmPS(presetNum);
                }
            }
        } else if (act == PRESET_SAVE_RENAME) {
            if (bank == 1) {
                SynthPreset temp;
                if (preset_load(1, slot, &temp)) {
                    strncpy(temp.name, item.name, 9);
                    temp.name[9] = '\0';
                    preset_save_user(slot, &temp);
                } else {
                    strncpy(user_preset_names[slot], item.name, 10);
                    user_preset_names[slot][9] = '\0';
                }
                if (activePresetBank == 1 && presetNum == slot + 1) {
                    getEEprmPS(presetNum);
                }
            }
        }
    }

    // 2. Deferred Single Preset Load / SysEx Dump (safe execution outside ISR)
    if (pending_preset_dump.pending) {
        uint8_t d_bank = pending_preset_dump.bank;
        uint8_t d_slot = pending_preset_dump.slot;
        bool do_dump = pending_preset_dump.send_dump;
        pending_preset_dump.pending = false;

        activePresetBank = (d_bank == 0) ? 0 : 1;
        activePresetSlot = d_slot;
        presetNum = d_slot + 1;
        SynthPreset p;
        if (preset_load(activePresetBank, d_slot, &p)) {
            preset_apply_to_engine(&p);
            getEEprmPS(presetNum);
        }
        if (do_dump) {
            send_single_patch_dump(d_bank, d_slot);
        }
    }

    // 3. Deferred Patch Names Chunk SysEx Dump to WebController
    if (pending_chunk_dump.pending) {
        pending_chunk_dump.pending = false;
        send_patch_names_sysex_chunk(pending_chunk_dump.bank, pending_chunk_dump.chunk);
    }
}

/* Hardware-matched 500-frame FIFO ring buffer */
#define FIFO_MAX_FRAMES 16384
static float fifo_left[FIFO_MAX_FRAMES];
static float fifo_right[FIFO_MAX_FRAMES];
static int fifo_head = 0;
static int fifo_tail = 0;
static int fifo_count = 0;

EMSCRIPTEN_KEEPALIVE
void wasm_clear_audio_buffer(void) {
    fifo_head = 0;
    fifo_tail = 0;
    fifo_count = 0;
}

EMSCRIPTEN_KEEPALIVE
void wasm_synth_init(void) {
    fifo_head = 0;
    fifo_tail = 0;
    fifo_count = 0;
    sample_total_frames = 0;
    memset(virtual_eeprom, 0, sizeof(virtual_eeprom));

    // Initialize Virtual EEPROM with User Presets from backup
    for (int i = 0; i < BACKUP_USER_PRESETS_COUNT; i++) {
        uint16_t addr = PRESET_EEPROM_BASE_ADDR + (PRESET_SIZE * i);
        SynthPreset *p = (SynthPreset*)&virtual_eeprom[addr];
        memset(p, 0, sizeof(SynthPreset));

        // Legacy format in backup_user_presets[i]:
        // 0..9: name (10 bytes)
        // 10: category (1 byte)
        // 11..159: parameters (149 bytes)
        memcpy(p->name, backup_user_presets[i], 10);
        p->name[10] = '\0';
        p->name[11] = '\0';
        p->name[12] = '\0';
        p->category = backup_user_presets[i][10];
        memcpy(&p->engineMode, &backup_user_presets[i][11], 149);

        p->flt2_cutoff = 127;
        p->flt2_type = 0;
        p->flt_routing = 0; // Series
        p->flt_link = 0;
        p->drive_amt = 0;
        p->drive_curve = 0;
        p->super_stereo_width = 96;
        p->gater_active_steps = 16;
        p->seq_active_steps = 16;
        uint16_t g_ptn = ((uint16_t)backup_user_presets[i][125] << 8) | backup_user_presets[i][126];
        if (g_ptn == 0 && p->gaterPtn_LCD < 8) g_ptn = GATER_PATTERNS[p->gaterPtn_LCD];
        if (g_ptn == 0) g_ptn = 0xAAAA;
        p->gaterPattern_LCD = g_ptn;
        for (int s = 0; s < 16; s++) {
            bool cur_on = (g_ptn & (1 << (15 - s))) != 0;
            int next_s = (s + 1) % 16;
            bool next_on = (g_ptn & (1 << (15 - next_s))) != 0;
            p->gater_step_vol[s] = cur_on ? 3 : 0;
            p->gater_step_len[s] = cur_on ? 3 : 1; // 3 = 100% full hold cycle (TIE), 1 = 50% NORM
            p->gater_step_vol[s + 16] = p->gater_step_vol[s];
            p->gater_step_len[s + 16] = p->gater_step_len[s];
            p->seq_velocities[s] = 100;
            p->seq_gate_lengths[s] = 1; // 50%
            p->seq_velocities[s + 16] = 100;
            p->seq_gate_lengths[s + 16] = 1;
        }
    }

    audio_engine_init();
    check_eeprom();
    preset_init_cache();
    preset_apply_to_engine(&factory_presets[0]);
}

EMSCRIPTEN_KEEPALIVE
void wasm_midi_receive(uint8_t status, uint8_t note, uint8_t vel) {
    midi_queue_push(status, note, vel);
}

EMSCRIPTEN_KEEPALIVE
void wasm_sysex_receive(uint8_t *data, uint16_t len) {
    Process_Incoming_MIDI_Byte_Stream(data, len);
    wasm_process_deferred_tasks();
}

EMSCRIPTEN_KEEPALIVE
float* wasm_get_left_buffer(void) {
    static float left_buf[MAX_RENDER_FRAMES];
    return left_buf;
}

EMSCRIPTEN_KEEPALIVE
float* wasm_get_right_buffer(void) {
    static float right_buf[MAX_RENDER_FRAMES];
    return right_buf;
}

EMSCRIPTEN_KEEPALIVE
uint8_t* wasm_get_sysex_input_buffer(void) {
    static uint8_t sysex_input_buf[SYSEX_MAX_LEN];
    return sysex_input_buf;
}

EMSCRIPTEN_KEEPALIVE
uint8_t* wasm_get_eeprom_pointer(void) {
    return virtual_eeprom;
}

EMSCRIPTEN_KEEPALIVE
void wasm_render_audio(int frames) {
    if (frames > MAX_RENDER_FRAMES) frames = MAX_RENDER_FRAMES;

    // Replenish the FIFO in exact 500-frame (1000-sample) blocks,
    // exactly matching STM32 hardware I2S DMA half-buffer timing (88.2 Hz).
    // This completely eliminates envelope glitches, filter ramp distortions,
    // and fractional remainder discontinuities.
    while (fifo_count < frames) {
        wasm_process_deferred_tasks();

        fill_audio_half(pcm_scratch, 1000); // Always exactly 1000 samples = 500 stereo frames

        for (int i = 0; i < 500; i++) {
            int16_t sL = (int16_t)pcm_scratch[i * 2];
            int16_t sR = (int16_t)pcm_scratch[i * 2 + 1];
            fifo_left[fifo_head]  = (float)sL * (1.0f / 32768.0f);
            fifo_right[fifo_head] = (float)sR * (1.0f / 32768.0f);
            fifo_head = (fifo_head + 1) % FIFO_MAX_FRAMES;
        }
        fifo_count += 500;
        sample_total_frames += 500;
    }

    float *out_left = wasm_get_left_buffer();
    float *out_right = wasm_get_right_buffer();

    for (int i = 0; i < frames; i++) {
        out_left[i]  = fifo_left[fifo_tail];
        out_right[i] = fifo_right[fifo_tail];
        fifo_tail = (fifo_tail + 1) % FIFO_MAX_FRAMES;
    }
    fifo_count -= frames;
}

EMSCRIPTEN_KEEPALIVE
int wasm_get_seq_step(void) {
    if (seq_play_mode == 0) return -1;
    if (seq_play_mode == 1 && seq_keys_held == 0) return -1;
    return (int)(seq_step & 31);
}

EMSCRIPTEN_KEEPALIVE
int wasm_get_gater_step(void) {
    if (gaterSw_LCD == 0) return -1;
    return (int)(gater_step & 31);
}


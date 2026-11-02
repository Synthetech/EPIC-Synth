#include <stdio.h>
#include "bpsynth_ui.h"
#include "default_eeprom.h"
#include "main.h"
#include "audio_engine.h"
#include "synth_params.h"
#include "midi_sysex.h"
#include "arp.h"
#include "seq.h"
#include "gater.h"
#include "ModWheel.h"
#include "usbd_midi.h"
#include "bpsynth_bridge.h"

/* Hardware Mocks */
I2C_HandleTypeDef hi2c1 = {HAL_I2C_STATE_READY, HAL_I2C_ERROR_NONE, HAL_I2C_MODE_NONE};
I2C_HandleTypeDef hi2c3 = {HAL_I2C_STATE_READY, HAL_I2C_ERROR_NONE, HAL_I2C_MODE_NONE};
I2S_HandleTypeDef hi2s2 = {0};
UART_HandleTypeDef huart1 = {HAL_UART_STATE_READY};
USBD_HandleTypeDef hUsbDeviceFS = {USBD_STATE_CONFIGURED};

volatile bool oled_dma_busy = false;
volatile bool screen_dirty = false;
int currPage = 0;
int presetNum = 1;

static uint64_t sample_total_frames = 0;

uint32_t HAL_GetTick(void) {
    return (uint32_t)((sample_total_frames * 1000ULL) / 44100ULL);
}

void HAL_Delay(uint32_t ms) {
    sample_total_frames += ((uint64_t)ms * 44100ULL) / 1000ULL;
}

#include "user_presets_backup.h"

#define BPSYNTH_EEPROM_FLASH_OFFSET 131072
#define BPSYNTH_STORAGE_MAGIC 0x36534e45 /* "E2S6" - EPIC2 Synth Magic V4 */

static void init_default_user_presets(void) {
    uint8_t *flash_mem = bpsynth_get_flash();
    if (!flash_mem) return;

    uint8_t *storage = flash_mem + BPSYNTH_EEPROM_FLASH_OFFSET;
    uint32_t magic = 0;
    memcpy(&magic, storage, 4);
    if (magic == BPSYNTH_STORAGE_MAGIC) {
        /* User presets already migrated and persisted! */
        return;
    }

    magic = BPSYNTH_STORAGE_MAGIC;
    memcpy(storage, &magic, 4);

    /* Populate each preset from your exact 128 User Presets backup into the 512-byte struct */
    for (int i = 0; i < TOTAL_PRESETS_PER_BANK; i++) {
        SynthPreset p;
        memset(&p, 0, sizeof(SynthPreset));

        const uint8_t *orig = backup_user_presets[i];

        // 1. Copy 9-char name and pad with spaces to 12 chars
        char orig_name[10];
        memcpy(orig_name, orig, 10);
        orig_name[9] = '\0';
        strncpy(p.name, orig_name, 12);
        p.name[12] = '\0';
        for (int k = strlen(p.name); k < 12; k++) p.name[k] = ' ';
        p.category = orig[10];

        // 2. Copy remaining 149 original sound parameters directly into p.engineMode..
        uint8_t *p_params = &p.engineMode;
        memcpy(p_params, &orig[11], 149);

        // 3. Set clean neutral defaults for the new expansion parameters
        p.flt2_cutoff = 127;
        p.flt2_reso = 0;
        p.flt2_type = 0;
        p.flt_routing = 0;
        p.flt_link = 0;
        p.drive_amt = 0;
        p.drive_curve = 0;
        p.flt_fm_amt = 0;
        p.flt_fm_src = 0;
        p.super_stereo_width = 96;
        p.classic_playMode = (p.engineMode == 3) ? 1 : 0;
        p.sub_wave = 0;
        p.sub_oct = 0;
        p.sub_vol = 0;
        p.fm_depth = 0;
        p.fm_env_mod = 0;
        p.pwm_phase_mode = 0;

        /* Convert authentic 16-bit preset gaterPattern_LCD into gater_step_vol and gater_step_len */
        uint16_t ptn = p.gaterPattern_LCD;
        if (ptn == 0 && p.gaterPtn_LCD < 8) {
            ptn = GATER_PATTERNS[p.gaterPtn_LCD];
        }
        if (ptn != 0) {
            for (int s = 0; s < 16; s++) {
                bool on = (ptn & (1 << (15 - s))) != 0;
                if (on) {
                    p.gater_step_vol[s] = 3; /* ACCENT full volume */
                    p.gater_step_len[s] = 3;  /* 100% full length / TIE into next step */
                } else {
                    p.gater_step_vol[s] = 0; /* OFF */
                    p.gater_step_len[s] = 1;  /* 50% default */
                }
                p.gater_step_vol[s + 16] = p.gater_step_vol[s];
                p.gater_step_len[s + 16] = p.gater_step_len[s];
            }
        }
        p.gater_active_steps = 16;

        /* For sequencer: translate authentic notes and ties into 32-step array preserving exact range! */
        uint8_t rng = (p.seq_range >= 1 && p.seq_range <= 32) ? p.seq_range : 16;
        p.seq_active_steps = rng;
        for (int s = 0; s < 16; s++) {
            uint8_t note = (p.seq_notes[s] <= 127) ? p.seq_notes[s] : 0;
            p.seq_velocities[s] = (note > 0) ? 100 : 0;
            bool tied = (p.seq_ties & (1U << s)) != 0;
            p.seq_gate_lengths[s] = tied ? 3 : 2; // 3=100% TIE, 2=75%
            if (rng == 16) {
                p.seq_notes_ext[s] = note;
                p.seq_velocities[s + 16] = p.seq_velocities[s];
                p.seq_gate_lengths[s + 16] = p.seq_gate_lengths[s];
            } else {
                p.seq_notes_ext[s] = 0;
                p.seq_velocities[s + 16] = 100;
                p.seq_gate_lengths[s + 16] = 1;
            }
        }
        p.seq_ties_ext = (rng == 16) ? p.seq_ties : 0;

        uint32_t addr = PRESET_EEPROM_BASE_ADDR + (PRESET_SIZE * i);
        if (addr + sizeof(SynthPreset) <= 131072) {
            memcpy(&storage[addr], &p, sizeof(SynthPreset));
        }
    }
    bpsynth_dirty_flash();
}

HAL_StatusTypeDef HAL_I2C_IsDeviceReady(I2C_HandleTypeDef *hi2c, uint16_t DevAddress, uint32_t Trials, uint32_t Timeout) {
    (void)hi2c; (void)DevAddress; (void)Trials; (void)Timeout;
    return HAL_OK;
}

HAL_StatusTypeDef HAL_I2C_Mem_Write(I2C_HandleTypeDef *hi2c, uint16_t DevAddress, uint16_t MemAddress, uint16_t MemAddSize, uint8_t *pData, uint16_t Size, uint32_t Timeout) {
    (void)hi2c; (void)DevAddress; (void)MemAddSize; (void)Timeout;
    uint8_t *flash_mem = bpsynth_get_flash();
    if (!flash_mem) return HAL_ERROR;
    if (MemAddress + Size <= 131072) {
        memcpy(&flash_mem[BPSYNTH_EEPROM_FLASH_OFFSET + MemAddress], pData, Size);
        /* Mark flash dirty so Simulator.js automatically syncs to localStorage! */
        bpsynth_dirty_flash();
        return HAL_OK;
    }
    return HAL_ERROR;
}

HAL_StatusTypeDef HAL_I2C_Mem_Read(I2C_HandleTypeDef *hi2c, uint16_t DevAddress, uint16_t MemAddress, uint16_t MemAddSize, uint8_t *pData, uint16_t Size, uint32_t Timeout) {
    (void)hi2c; (void)DevAddress; (void)MemAddSize; (void)Timeout;
    uint8_t *flash_mem = bpsynth_get_flash();
    if (!flash_mem) return HAL_ERROR;
    if (MemAddress + Size <= 131072) {
        memcpy(pData, &flash_mem[BPSYNTH_EEPROM_FLASH_OFFSET + MemAddress], Size);
        return HAL_OK;
    }
    return HAL_ERROR;
}

HAL_StatusTypeDef HAL_I2S_Transmit_DMA(I2S_HandleTypeDef *hi2s, uint16_t *pData, uint16_t Size) {
    (void)hi2s; (void)pData; (void)Size;
    return HAL_OK;
}

HAL_StatusTypeDef HAL_UART_Transmit_IT(UART_HandleTypeDef *huart, const uint8_t *pData, uint16_t Size) {
    (void)huart; (void)pData; (void)Size;
    return HAL_OK;
}

void Error_Handler(void) {}

void USBD_MIDI_SendReport(USBD_HandleTypeDef *pdev, uint8_t *report, uint16_t len) {
    (void)pdev; (void)report; (void)len;
}

/* Forward declaration from audio_engine.c */
extern void fill_audio_half(uint16_t* ptr, uint16_t samples);

/* Static rendering scratch buffer (128 frames stereo = 256 samples) */
#define MAX_RENDER_FRAMES 4096
static uint16_t pcm_scratch[MAX_RENDER_FRAMES * 2];

void bpsynth_fm1_cc(uint8_t cc, uint8_t val) {
    val &= 0x7F;
    switch (cc) {
        case 1:  ModWheel_set(val); break;
        case 5:  portamento = val; break;
        case 7:  amp_volume = val; break;
        case 13: DelaySw_LCD = (val > 63) ? 1 : 0; break;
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
            engineMode = em;
            sanitize_synth_state();
            break;
        }
        case 41: amp_atk = val; break;
        case 42: amp_dec = val; break;
        case 43: amp_sus = val; break;
        case 44: amp_rel = val; break;
        case 45: flt_atk = val; break;
        case 46: flt_dec = val; break;
        case 47: flt_sus = val; break;
        case 48: flt_rel = val; break;
        case 49: {
            int d = (int)val - 63;
            if (d > 63) d = 63;
            if (d < -63) d = -63;
            flt_eg_depth = d;
            break;
        }
        case 71: flt_reso = val; break;
        case 73: {
            uint8_t t = (val <= 4) ? val : ((val * 5) / 128);
            if (t > 4) t = 4;
            flt_type = t;
            sanitize_synth_state();
            break;
        }
        case 74: flt_cutoff = val; break;
        case 86: ReverbSw_LCD = (val > 63) ? 1 : 0; break;
        case 87: ReverbDecay_LCD = val; break;
        case 88: ReverbDamp_LCD = val; break;
        case 89: ReverbMix_LCD = val; break;
        case 90: ChorusSw_LCD = (val > 63) ? 1 : 0; break;
        case 91: ChorusRate_LCD = val; break;
        case 92: ChorusDepth_LCD = val; break;
        case 93: ChorusMix_LCD = val; break;
        case 94: poly2_detune = val; super_spread = val; mono_detune = val; break;
        case 120:
        case 123:
            audio_all_notes_off();
            arp_stop();
            break;
        default: break;
    }
}

/* Hardware-matched 500-frame FIFO ring buffer */
#define FIFO_MAX_FRAMES 16384
static int16_t fifo_left[FIFO_MAX_FRAMES];
static int16_t fifo_right[FIFO_MAX_FRAMES];
static int fifo_head = 0;
static int fifo_tail = 0;
static int fifo_count = 0;

void bpsynth_fm1_init(void) {
    fifo_head = 0;
    fifo_tail = 0;
    fifo_count = 0;
    sample_total_frames = 0;
        audio_engine_init();
    init_default_user_presets();
    check_eeprom();
    preset_init_cache();

    uint8_t boot_bank = 0, boot_slot = 0;
    if (preset_load_last_boot(&boot_bank, &boot_slot)) {
        activePresetBank = boot_bank;
        activePresetSlot = boot_slot;
        presetNum = boot_slot + 1;
        SynthPreset p;
        if (preset_load(activePresetBank, activePresetSlot, &p)) {
            preset_apply_to_engine(&p);
        }
    } else {
        activePresetBank = 0;
        activePresetSlot = 0;
        presetNum = 1;
        SynthPreset p;
        if (preset_load(0, 0, &p)) {
            preset_apply_to_engine(&p);
        }
    }
}

void bpsynth_fm1_realtime(uint8_t status) {
    midi_queue_push(status, 0, 0);
}

void bpsynth_fm1_panic(void) {
    audio_all_notes_off();
    arp_stop();
    fifo_head = fifo_tail = fifo_count = 0;
}

void bpsynth_fm1_note_on(uint8_t note, uint8_t vel) {
    midi_queue_push(0x90, note & 0x7F, vel & 0x7F);
}

void bpsynth_fm1_note_off(uint8_t note) {
    midi_queue_push(0x80, note & 0x7F, 0);
}

static inline int clamp_val(int v, int min, int max) {
    if (v < min) return min;
    if (v > max) return max;
    return v;
}

void bpsynth_fm1_button(unsigned button_idx, int is_down) {
    bpsynth_ui_button(button_idx, is_down);
}

void bpsynth_fm1_encoder(unsigned encoder_idx, int delta) {
    bpsynth_ui_encoder(encoder_idx, delta);
    return;
    switch (encoder_idx) {
        case 2: // KNOB 1 -> Cutoff
            flt_cutoff = clamp_val((int)flt_cutoff + delta * 2, 0, 127);
            break;
        case 3: // KNOB 2 -> Resonance
            flt_reso = clamp_val((int)flt_reso + delta * 2, 0, 127);
            break;
        case 4: // KNOB 3 -> Amp Release
            amp_rel = clamp_val((int)amp_rel + delta * 2, 0, 127);
            break;
        case 5: // KNOB 4 -> Reverb Mix
            ReverbSw_LCD = 1;
            ReverbMix_LCD = clamp_val((int)ReverbMix_LCD + delta * 2, 0, 127);
            break;
        case 6: { // PRESETS Knob -> Next / Prev User Preset
            presetNum = clamp_val(presetNum + delta, 1, 128);
            activePresetBank = 0;
            activePresetSlot = presetNum - 1;
            SynthPreset p;
            if (preset_load(1, activePresetSlot, &p)) {
                preset_apply_to_engine(&p);
            }
            break;
        }
        default:
            break;
    }
}

void bpsynth_fm1_render(int32_t *output, unsigned frames) {
    if (frames > MAX_RENDER_FRAMES) frames = MAX_RENDER_FRAMES;

    // Fill the FIFO in exact 500-frame (1000-sample) blocks matching hardware DMA
    while (fifo_count < (int)frames) {
        fill_audio_half(pcm_scratch, 1000);

        for (int i = 0; i < 500; i++) {
            fifo_left[fifo_head]  = (int16_t)pcm_scratch[i * 2];
            fifo_right[fifo_head] = (int16_t)pcm_scratch[i * 2 + 1];
            fifo_head = (fifo_head + 1) % FIFO_MAX_FRAMES;
        }
        fifo_count += 500;
        sample_total_frames += 500;
    }

    // Output interleaved 24-bit fixed-point samples for FM-1 pipeline
    for (unsigned i = 0; i < frames; i++) {
        int16_t sL = fifo_left[fifo_tail];
        int16_t sR = fifo_right[fifo_tail];
        output[i * 2]     = ((int32_t)sL) << 8;
        output[i * 2 + 1] = ((int32_t)sR) << 8;
        fifo_tail = (fifo_tail + 1) % FIFO_MAX_FRAMES;
    }
    fifo_count -= frames;
}

void process_midi_cc(uint8_t cc, uint8_t val) {
    bpsynth_fm1_cc(cc, val);
}
#include <stdio.h>
#include <string.h>
#include "bpsynth_ui.h"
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

#ifndef FM1_HOST_TEST
#include "fm1.h"
#include "fm1_engine_control.h"
#include "instrument.h"
#include <stdarg.h>

FM1_AUDIO_CODE long lrintf(float x) {
    return (long)(x >= 0.0f ? x + 0.5f : x - 0.5f);
}

FM1_AUDIO_CODE float sqrtf(float x) {
    if (x <= 0.0f) return 0.0f;
    union { float f; uint32_t i; } u = { x };
    u.i = 0x5f3759dfU - (u.i >> 1);
    float y = u.f;
    y = y * (1.5f - 0.5f * x * y * y);
    y = y * (1.5f - 0.5f * x * y * y);
    return x * y;
}

FM1_AUDIO_CODE float log2f(float x) {
    if (x <= 0.0f) return -126.0f;
    union { float f; uint32_t i; } u = { x };
    int exp = (int)((u.i >> 23) & 0xFF) - 127;
    u.i = (u.i & 0x7FFFFFU) | 0x3F800000U;
    float m = u.f;
    /* Pade/minimax polynomial for log2(m) on [1, 2] */
    float t = (m - 1.0f) / (m + 1.0f);
    float t2 = t * t;
    float lg = t * (2.88539008f + t2 * (0.96179669f + t2 * 0.57707802f));
    return (float)exp + lg;
}

FM1_AUDIO_CODE float exp2f(float x) {
    if (x < -126.0f) return 0.0f;
    if (x > 126.0f) x = 126.0f;
    int i = (int)x;
    if (x < (float)i) i--;
    float f = x - (float)i;
    /* Minimax polynomial for 2^f on [0, 1] */
    float p = 1.0f + f * (0.69314718f + f * (0.24022651f + f * (0.05550411f + f * (0.00961813f + f * 0.00133336f))));
    union { uint32_t i; float f; } scale;
    scale.i = (uint32_t)(i + 127) << 23;
    return p * scale.f;
}

FM1_AUDIO_CODE float expf(float x) {
    return exp2f(x * 1.44269504f);
}

FM1_AUDIO_CODE float powf(float base, float exp) {
    if (base <= 0.0f) return 0.0f;
    return exp2f(exp * log2f(base));
}

FM1_AUDIO_CODE float sinf(float x) {
    /* Wrap x to [-pi, pi] */
    float inv_two_pi = 0.15915494f;
    float k = x * inv_two_pi;
    int ki = (int)(k >= 0.0f ? k + 0.5f : k - 0.5f);
    x -= (float)ki * 6.28318531f;
    if (x > 1.57079633f) x = 3.14159265f - x;
    else if (x < -1.57079633f) x = -3.14159265f - x;
    float x2 = x * x;
    return x * (1.0f - x2 * (0.16666667f - x2 * (0.00833333f - x2 * 0.00019841f)));
}

FM1_AUDIO_CODE float tanf(float x) {
    float s = sinf(x);
    float c = sinf(x + 1.57079633f);
    if (c >= -1e-6f && c <= 1e-6f) return (s >= 0.0f) ? 1e6f : -1e6f;
    return s / c;
}

int snprintf(char *buf, size_t size, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    size_t pos = 0;
    while (*fmt) {
        if (*fmt != '%') {
            if (buf && size > 0 && pos + 1 < size) buf[pos] = *fmt;
            pos++;
            fmt++;
            continue;
        }
        fmt++;
        if (*fmt == '%') {
            if (buf && size > 0 && pos + 1 < size) buf[pos] = '%';
            pos++;
            fmt++;
            continue;
        }
        int left_align = 0, plus_sign = 0, zero_pad = 0;
        while (*fmt == '-' || *fmt == '+' || *fmt == '0' || *fmt == ' ') {
            if (*fmt == '-') left_align = 1;
            else if (*fmt == '+') plus_sign = 1;
            else if (*fmt == '0') zero_pad = 1;
            fmt++;
        }
        int width = 0;
        while (*fmt >= '0' && *fmt <= '9') {
            width = width * 10 + (*fmt - '0');
            fmt++;
        }
        int prec = -1;
        if (*fmt == '.') {
            fmt++;
            prec = 0;
            while (*fmt >= '0' && *fmt <= '9') {
                prec = prec * 10 + (*fmt - '0');
                fmt++;
            }
        }
        while (*fmt == 'l' || *fmt == 'h' || *fmt == 'z') fmt++;
        char spec = *fmt ? *fmt++ : '\0';
        if (spec == 's') {
            const char *s = va_arg(ap, const char *);
            if (!s) s = "";
            int len = 0;
            while (s[len] && (prec < 0 || len < prec)) len++;
            int pad = (width > len) ? (width - len) : 0;
            while (!left_align && pad-- > 0) {
                if (buf && size > 0 && pos + 1 < size) buf[pos] = ' ';
                pos++;
            }
            for (int i = 0; i < len; i++) {
                if (buf && size > 0 && pos + 1 < size) buf[pos] = s[i];
                pos++;
            }
            while (left_align && pad-- > 0) {
                if (buf && size > 0 && pos + 1 < size) buf[pos] = ' ';
                pos++;
            }
        } else if (spec == 'c') {
            char c = (char)va_arg(ap, int);
            if (buf && size > 0 && pos + 1 < size) buf[pos] = c;
            pos++;
        } else if (spec == 'd' || spec == 'i' || spec == 'u' || spec == 'x' || spec == 'X') {
            uint32_t uval;
            char sign = 0;
            if (spec == 'd' || spec == 'i') {
                int val = va_arg(ap, int);
                if (val < 0) {
                    sign = '-';
                    uval = (uint32_t)(-val);
                } else {
                    if (plus_sign) sign = '+';
                    uval = (uint32_t)val;
                }
            } else {
                uval = va_arg(ap, unsigned int);
            }
            uint32_t base = (spec == 'x' || spec == 'X') ? 16U : 10U;
            const char *digits = (spec == 'x') ? "0123456789abcdef" : "0123456789ABCDEF";
            char tmp[16];
            int n = 0;
            if (uval == 0) tmp[n++] = '0';
            else {
                while (uval > 0) {
                    tmp[n++] = digits[uval % base];
                    uval /= base;
                }
            }
            int total = n + (sign ? 1 : 0);
            int pad = (width > total) ? (width - total) : 0;
            if (!left_align && !zero_pad) {
                while (pad-- > 0) {
                    if (buf && size > 0 && pos + 1 < size) buf[pos] = ' ';
                    pos++;
                }
            }
            if (sign) {
                if (buf && size > 0 && pos + 1 < size) buf[pos] = sign;
                pos++;
            }
            if (!left_align && zero_pad) {
                while (pad-- > 0) {
                    if (buf && size > 0 && pos + 1 < size) buf[pos] = '0';
                    pos++;
                }
            }
            while (n-- > 0) {
                if (buf && size > 0 && pos + 1 < size) buf[pos] = tmp[n];
                pos++;
            }
            while (left_align && pad-- > 0) {
                if (buf && size > 0 && pos + 1 < size) buf[pos] = ' ';
                pos++;
            }
        }
    }
    if (buf && size > 0) {
        buf[pos < size ? pos : size - 1] = '\0';
    }
    va_end(ap);
    return (int)pos;
}
#endif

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

FM1_AUDIO_CODE uint32_t HAL_GetTick(void) {
    return (uint32_t)((sample_total_frames * 1000ULL) / 44100ULL);
}

void HAL_Delay(uint32_t ms) {
    sample_total_frames += ((uint64_t)ms * 44100ULL) / 1000ULL;
}

#include "user_presets_backup.h"

#define BPSYNTH_EEPROM_FLASH_OFFSET 131072U
#define BPSYNTH_STORAGE_MAGIC 0x36534e45U /* "E2S6" - EPIC2 Synth Magic V4 */

void build_default_user_preset(int i, SynthPreset *p) {
    memset(p, 0, sizeof(SynthPreset));
    if (i < 0 || i >= TOTAL_PRESETS_PER_BANK) return;

    const uint8_t *orig = backup_user_presets[i];

    /* 1. Copy 9-char name and pad with spaces to 12 chars */
    char orig_name[10];
    memcpy(orig_name, orig, 10);
    orig_name[9] = '\0';
    strncpy(p->name, orig_name, 12);
    p->name[12] = '\0';
    for (int k = (int)strlen(p->name); k < 12; k++) p->name[k] = ' ';
    p->category = orig[10];

    /* 2. Copy remaining 149 original sound parameters directly into p->engineMode.. */
    uint8_t *p_params = &p->engineMode;
    memcpy(p_params, &orig[11], 149);

    /* Convert legacy engine numbering (0=Super, 1=Poly1, 2=Poly2, 3=Mono, 4=FM)
       to preset storage numbering (0=Super, 2=Classic Poly, 3=Classic Mono, 4=4-OP FM) */
    uint8_t orig_eng = orig[11];
    if (orig_eng == 0) {
        p->engineMode = 0; // Super Osc
        p->classic_playMode = 0;
    } else if (orig_eng == 4) {
        p->engineMode = 4; // 4-OP FM
        p->classic_playMode = 0;
    } else {
        p->engineMode = (orig_eng == 3) ? 3 : 2; // Classic Mode (Poly-1 & Poly-2 -> Poly (2); Mono -> Mono (3))
        p->classic_playMode = (orig_eng == 3) ? 1 : 0;
        if (orig_eng == 1) {
            if (p->poly2_wave1 == 0 && p->poly1_wave1 != 0) p->poly2_wave1 = p->poly1_wave1;
            if (p->poly2_off1 == 0 && p->poly1_off1 != 0) p->poly2_off1 = p->poly1_off1;
        }
    }

    /* 3. Set clean neutral defaults for the new expansion parameters */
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

    /* Convert authentic 16-bit preset gaterPattern_LCD into gater_step_vol and gater_step_len */
    uint16_t ptn = p->gaterPattern_LCD;
    if (ptn == 0 && p->gaterPtn_LCD < 8) {
        ptn = GATER_PATTERNS[p->gaterPtn_LCD];
    }
    if (ptn != 0) {
        for (int s = 0; s < 16; s++) {
            bool on = (ptn & (1 << (15 - s))) != 0;
            if (on) {
                p->gater_step_vol[s] = 3; /* ACCENT full volume */
                p->gater_step_len[s] = 3; /* 100% full length / TIE into next step */
            } else {
                p->gater_step_vol[s] = 0; /* OFF */
                p->gater_step_len[s] = 1; /* 50% default */
            }
            p->gater_step_vol[s + 16] = p->gater_step_vol[s];
            p->gater_step_len[s + 16] = p->gater_step_len[s];
        }
    }
    p->gater_active_steps = 16;

    /* For sequencer: translate authentic notes and ties into 32-step array preserving exact range */
    uint8_t rng = (p->seq_range >= 1 && p->seq_range <= 32) ? p->seq_range : 16;
    p->seq_active_steps = rng;
    for (int s = 0; s < 16; s++) {
        uint8_t note = (p->seq_notes[s] <= 127) ? p->seq_notes[s] : 0;
        p->seq_velocities[s] = (note > 0) ? 100 : 0;
        bool tied = (p->seq_ties & (1U << s)) != 0;
        p->seq_gate_lengths[s] = tied ? 3 : 2; /* 3=100% TIE, 2=75% */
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

#ifdef FM1_HOST_TEST
static void init_default_user_presets(void) {
    uint8_t *flash_mem = bpsynth_get_flash();
    if (!flash_mem) return;

    uint8_t *storage = flash_mem + BPSYNTH_EEPROM_FLASH_OFFSET;
    uint32_t magic = 0;
    memcpy(&magic, storage, 4);
    if (magic == BPSYNTH_STORAGE_MAGIC) {
        return;
    }

    magic = BPSYNTH_STORAGE_MAGIC;
    memcpy(storage, &magic, 4);

    for (int i = 0; i < TOTAL_PRESETS_PER_BANK; i++) {
        SynthPreset p;
        build_default_user_preset(i, &p);
        uint32_t addr = PRESET_EEPROM_BASE_ADDR + (PRESET_SIZE * i);
        if (addr + sizeof(SynthPreset) <= 131072U) {
            memcpy(&storage[addr], &p, sizeof(SynthPreset));
        }
    }
    bpsynth_dirty_flash();
}
#else
uint8_t *bpsynth_get_flash(void) { return NULL; }
void bpsynth_dirty_flash(void) {}
static void init_default_user_presets(void) {}
#endif

HAL_StatusTypeDef HAL_I2C_IsDeviceReady(I2C_HandleTypeDef *hi2c, uint16_t DevAddress, uint32_t Trials, uint32_t Timeout) {
    (void)hi2c; (void)DevAddress; (void)Trials; (void)Timeout;
    return HAL_OK;
}

/* Forward declaration from audio_engine.c */
extern void fill_audio_half(uint16_t* ptr, uint16_t samples);

#ifdef FM1_HOST_TEST
#define MAX_RENDER_FRAMES 4096
#define FIFO_MAX_FRAMES 16384
#else
#define MAX_RENDER_FRAMES 512
#define FIFO_MAX_FRAMES 2048
#endif

static uint16_t pcm_scratch[MAX_RENDER_FRAMES * 2];
static int16_t fifo_left[FIFO_MAX_FRAMES];
static int16_t fifo_right[FIFO_MAX_FRAMES];
static int fifo_head = 0;
static int fifo_tail = 0;
static int fifo_count = 0;

#ifndef FM1_HOST_TEST
static volatile uint32_t hw_fifo_w = 0;
static volatile uint32_t hw_fifo_r = 0;
static volatile uint8_t isr_midi_q[64][3];
static volatile uint32_t isr_midi_w = 0;
static volatile uint32_t isr_midi_r = 0;
extern uint8_t fm1_exchange_begin[];

#define HW_CHUNK_FRAMES 250U
#define HW_CHUNK_SAMPLES (HW_CHUNK_FRAMES * 2U)

static FM1_AUDIO_CODE void hw_fill_fifo_to(uint32_t target_frames, uint32_t max_chunks) {
    uint32_t chunks = 0;
    while (chunks < max_chunks &&
           (uint32_t)(hw_fifo_w - hw_fifo_r) < target_frames &&
           (uint32_t)(hw_fifo_w - hw_fifo_r) <= (FIFO_MAX_FRAMES - HW_CHUNK_FRAMES)) {
        fill_audio_half(pcm_scratch, HW_CHUNK_SAMPLES);
        uint32_t w = hw_fifo_w;
        for (uint32_t i = 0; i < HW_CHUNK_FRAMES; i++) {
            uint32_t idx = (w + i) & (FIFO_MAX_FRAMES - 1U);
            fifo_left[idx]  = (int16_t)pcm_scratch[i * 2];
            fifo_right[idx] = (int16_t)pcm_scratch[i * 2 + 1];
        }
        hw_fifo_w = w + HW_CHUNK_FRAMES;
        sample_total_frames += HW_CHUNK_FRAMES;
        chunks++;
    }
}

static bool flash_write_region(uint32_t flash_addr, const uint8_t *src, uint32_t len) {
    static uint8_t sector_buf[4096];
    uint32_t addr = flash_addr;
    uint32_t remaining = len;
    while (remaining > 0) {
        uint32_t sector_base = addr & ~4095U;
        uint32_t sector_off  = addr & 4095U;
        uint32_t chunk       = 4096U - sector_off;
        if (chunk > remaining) chunk = remaining;
        if (fm1_flash_read(sector_base, sector_buf, 4096U) != 0) return false;
        if (memcmp(sector_buf + sector_off, src, chunk) != 0) {
            memcpy(sector_buf + sector_off, src, chunk);
            /* Top up SRAM audio FIFO to ~44ms before 4KB Flash sector erase */
            hw_fill_fifo_to(FIFO_MAX_FRAMES - HW_CHUNK_FRAMES, 8U);
            if (fm1_flash_erase(sector_base) != 0) return false;
            if (fm1_flash_write(sector_base, sector_buf, 4096U) != 0) return false;
        }
        addr      += chunk;
        src       += chunk;
        remaining -= chunk;
    }
    return true;
}
#endif

HAL_StatusTypeDef HAL_I2C_Mem_Write(I2C_HandleTypeDef *hi2c, uint16_t DevAddress, uint16_t MemAddress, uint16_t MemAddSize, uint8_t *pData, uint16_t Size, uint32_t Timeout) {
    (void)hi2c; (void)DevAddress; (void)MemAddSize; (void)Timeout;
#ifdef FM1_HOST_TEST
    uint8_t *flash_mem = bpsynth_get_flash();
    if (!flash_mem) return HAL_ERROR;
    if ((uint32_t)MemAddress + Size <= 131072U) {
        memcpy(&flash_mem[BPSYNTH_EEPROM_FLASH_OFFSET + MemAddress], pData, Size);
        bpsynth_dirty_flash();
        return HAL_OK;
    }
    return HAL_ERROR;
#else
    if ((uint32_t)MemAddress + Size > 126976U) return HAL_ERROR;
    if (MemAddress >= PRESET_EEPROM_BASE_ADDR &&
        ((uint32_t)MemAddress + Size) <= (PRESET_EEPROM_BASE_ADDR + (uint32_t)TOTAL_PRESETS_PER_BANK * PRESET_SIZE)) {
        static uint8_t preset_stage_buf[PRESET_SIZE];
        uint32_t rel = (uint32_t)MemAddress - PRESET_EEPROM_BASE_ADDR;
        uint32_t off_in_preset = rel & (PRESET_SIZE - 1U);
        if (off_in_preset + Size <= PRESET_SIZE) {
            if (off_in_preset == 0 && Size < PRESET_SIZE) {
                uint32_t preset_flash_addr = BPSYNTH_EEPROM_FLASH_OFFSET + ((uint32_t)MemAddress - off_in_preset);
                fm1_flash_read(preset_flash_addr, preset_stage_buf, PRESET_SIZE);
            }
            memcpy(preset_stage_buf + off_in_preset, pData, Size);
            if (off_in_preset + Size < PRESET_SIZE) {
                return HAL_OK;
            }
            uint32_t preset_flash_addr = BPSYNTH_EEPROM_FLASH_OFFSET + ((uint32_t)MemAddress - off_in_preset);
            return flash_write_region(preset_flash_addr, preset_stage_buf, PRESET_SIZE) ? HAL_OK : HAL_ERROR;
        }
    }
    return flash_write_region(BPSYNTH_EEPROM_FLASH_OFFSET + MemAddress, pData, Size) ? HAL_OK : HAL_ERROR;
#endif
}

HAL_StatusTypeDef HAL_I2C_Mem_Read(I2C_HandleTypeDef *hi2c, uint16_t DevAddress, uint16_t MemAddress, uint16_t MemAddSize, uint8_t *pData, uint16_t Size, uint32_t Timeout) {
    (void)hi2c; (void)DevAddress; (void)MemAddSize; (void)Timeout;
#ifdef FM1_HOST_TEST
    uint8_t *flash_mem = bpsynth_get_flash();
    if (!flash_mem) return HAL_ERROR;
    if ((uint32_t)MemAddress + Size <= 131072U) {
        memcpy(pData, &flash_mem[BPSYNTH_EEPROM_FLASH_OFFSET + MemAddress], Size);
        return HAL_OK;
    }
    return HAL_ERROR;
#else
    if ((uint32_t)MemAddress + Size > 126976U) return HAL_ERROR;
    if (fm1_flash_read(BPSYNTH_EEPROM_FLASH_OFFSET + MemAddress, pData, Size) != 0) {
        return HAL_ERROR;
    }
    if (MemAddress >= PRESET_EEPROM_BASE_ADDR &&
        (uint32_t)MemAddress < (PRESET_EEPROM_BASE_ADDR + (uint32_t)TOTAL_PRESETS_PER_BANK * PRESET_SIZE)) {
        uint32_t rel = (uint32_t)MemAddress - PRESET_EEPROM_BASE_ADDR;
        uint32_t slot = rel / PRESET_SIZE;
        uint32_t off_in_preset = rel % PRESET_SIZE;
        if (off_in_preset == 0 && Size > 0 && (pData[0] < 32 || pData[0] > 126 || pData[1] < 32 || pData[1] > 126)) {
            static SynthPreset default_p;
            build_default_user_preset((int)slot, &default_p);
            uint32_t copy_len = (Size <= sizeof(SynthPreset)) ? Size : (uint32_t)sizeof(SynthPreset);
            memcpy(pData, &default_p, copy_len);
        }
    }
    return HAL_OK;
#endif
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

void bpsynth_fm1_cc(uint8_t cc, uint8_t val) {
    val &= 0x7F;
    switch (cc) {
        case 0:  activePresetBank = (val > 0) ? 1 : 0; break;
        case 1:  ModWheel_set(val); break;
        case 2:  vibr_atk = val; break;
        case 3:  vibr_sus = val; break;
        case 4:  vibr_rel = val; break;
        case 5:  portamento = val; break;
        case 6: {
            uint8_t wave = (val <= 4) ? val : ((val * 5) / 128);
            if (wave > 4) wave = 4;
            poly1_wave1 = wave;
            poly2_wave1 = wave;
            mono_wave1 = wave;
            break;
        }
        case 7:  amp_volume = val; break;
        case 8:  legato = (val > 63) ? 1 : 0; bpsynth_ui_mark_dirty(); break;
        case 9:  flt_routing = (val > 63 || val == 1) ? 1 : 0; break;
        case 10: vibr_inv = (val > 63) ? 1 : 0; break;
        case 11: {
            int st = ((int)val * 48 + 63) / 127 - 24;
            if (st < -24) st = -24;
            if (st > 24) st = 24;
            poly1_off1 = (int8_t)st;
            poly2_off1 = (int8_t)st;
            mono_tune1 = (int8_t)((st >= 0) ? ((st * 63 + 12) / 24) : -(((-st) * 63 + 11) / 24));
            break;
        }
        case 12: {
            int st = ((int)val * 48 + 63) / 127 - 24;
            if (st < -24) st = -24;
            if (st > 24) st = 24;
            poly2_off2 = (int8_t)st;
            mono_tune2 = (int8_t)((st >= 0) ? ((st * 63 + 12) / 24) : -(((-st) * 63 + 11) / 24));
            break;
        }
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
            if (val == 0) {
                engineMode = 0; // Super Osc
                classic_playMode = 0;
            } else if (val == 4 || val == 2) {
                engineMode = 2; // 4-OP FM
                classic_playMode = 0;
            } else if (val == 3) {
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
        case 23: mono_sync = (val > 63) ? 1 : 0; break;
        case 24: {
            uint8_t w = (val <= 2) ? val : ((val * 3) / 128);
            if (w > 2) w = 2;
            super_wave = w;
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
            int d = (int)val - 63;
            if (d > 63) d = 63;
            if (d < -63) d = -63;
            mono_pdp = d;
            pitch_pdp = d;
            break;
        }
        case 31: pitch_atk = val; break;
        case 32: pitch_dec = val; break;
        case 33: pitch_sus = val; break;
        case 34:
            ArpSw_LCD = (val > 63) ? 1 : 0;
            if (ArpSw_LCD == 0) arp_stop();
            break;
        case 35: ArpTempo_LCD = val; break;
        case 36: midiClock = (val > 63) ? true : false; break;
        case 37: ArpNoteSize_LCD = (val <= 5) ? val : ((val * 6) / 128); break;
        case 38: ArpMode_LCD = (val <= 8) ? val : ((val * 9) / 128); break;
        case 39: ArpHold_LCD = (val > 63) ? 1 : 0; break;
        case 40: ArpOctPlus_LCD = (val > 63) ? 1 : 0; break;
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
        case 50: amp_velocity = val; break;
        case 51: flt_vel = val; break;
        case 52: fm_template = (val <= 5) ? val : ((val * 6) / 128); break;
        case 53: fm_index = val; break;
        case 54: {
            int d = (int)val - 63;
            if (d < -63) d = -63;
            if (d > 63) d = 63;
            fm_envdep = (int8_t)d;
            break;
        }
        case 55: fm_feedback = val; break;
        case 56: {
            int d = (int)val - 63;
            if (d < -63) d = -63;
            if (d > 63) d = 63;
            fm_ratio = (int8_t)d;
            break;
        }
        case 57: amp_lfo_depth = val; break;
        case 58: amp_lfo_rate = val; break;
        case 59: vibr_depth = val; break;
        case 60: vibr_speed = val; break;
        case 61: key_trk_sw = (val > 63) ? 1 : 0; break;
        case 62: key_trk_dep = val; break;
        case 63: key_trk_exp = val; break;
        case 64: trem_inv = (val > 63) ? 1 : 0; break;
        case 65: {
            uint8_t d = (val <= 2) ? val : ((val * 3) / 128);
            if (d > 2) d = 2;
            vibr_des = d;
            break;
        }
        case 66: flt_lfo_speed = val; break;
        case 67: vibr_wave = (val <= 5) ? val : ((val * 6) / 128); break;
        case 68: flt_lfo_wave = (val <= 5) ? val : ((val * 6) / 128); break;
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
        case 80: amp_lfo_wave = (val <= 5) ? val : ((val * 6) / 128); break;
        case 81: trem_des = (val <= 2) ? val : ((val * 3) / 128); break;
        case 82: trem_atk = val; break;
        case 83: trem_sus = val; break;
        case 84: trem_rel = val; break;
        case 85: {
            uint8_t rm = (val <= 5) ? val : ((val * 6) / 128);
            if (rm > 5) rm = 5;
            ReverbMode_LCD = rm;
            break;
        }
        case 86: ReverbSw_LCD = (val > 63) ? 1 : 0; break;
        case 87: ReverbDecay_LCD = val; break;
        case 88: ReverbDamp_LCD = val; break;
        case 89: ReverbMix_LCD = val; break;
        case 90: ChorusSw_LCD = (val > 63) ? 1 : 0; break;
        case 91: ChorusRate_LCD = val; break;
        case 92: ChorusDepth_LCD = val; break;
        case 93: ChorusMix_LCD = val; break;
        case 94: poly2_detune = val; super_spread = val; mono_detune = val; break;
        case 95: super_stereo_width = val; break;
        case 96: sub_vol = val; break;
        case 97: fm_depth = val; break;
        case 98: {
            int d = (int)val - 63;
            if (d < -63) d = -63;
            if (d > 63) d = 63;
            fm_env_mod = (int8_t)d;
            break;
        }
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
        case 119: flt_lfo_des = (val <= 2) ? val : ((val * 3) / 128); break;
        case 120:
        case 123:
            audio_all_notes_off();
            arp_stop();
            break;
        case 121:
            paraphonic_mode = (val > 63) ? 1 : 0;
            break;
        case 122: {
            int r = (val <= 32) ? val : (1 + ((val * 31) / 127));
            if (r < 1) r = 1;
            if (r > 32) r = 32;
            seq_active_steps = (uint8_t)r;
            customSeqPatterns[selectedSeqPatternIdx].range = (uint8_t)r;
            seq_rebuild_step_pool();
            if (seq_virtual_step >= (uint8_t)r) {
                seq_virtual_step = 0;
            }
            break;
        }
        case 124: seq_play_mode = (val <= 3) ? val : ((val * 4) / 128); break;
        case 125: customSeqPatterns[selectedSeqPatternIdx].noteSize = (val <= 5) ? val : ((val * 6) / 128); break;
        case 126: seq_loop_mode = (val <= 3) ? val : ((val * 4) / 128); break;
        case 127: seq_scale_idx = (val <= 8) ? val : ((val * 9) / 128); break;
        default: break;
    }
    screen_dirty = true;
}


void bpsynth_fm1_init(void) {
    fifo_head = 0;
    fifo_tail = 0;
    fifo_count = 0;
#ifndef FM1_HOST_TEST
    extern int groove_source_set(unsigned track, unsigned type);
    extern void groove_arp_set(unsigned track, unsigned enabled);
    extern void groove_clock_set(unsigned mode);
    extern void groove_sends_edit(unsigned track, unsigned parameter, int delta);
    extern void groove_control_edit(unsigned track, int program_steps, int volume_steps, int cutoff_steps);
    extern void groove_effects_edit(unsigned parameter, int delta);
    extern void groove_mix_toggle(unsigned track, int solo);
    extern void groove_get_view(unsigned track, unsigned step, struct groove_view *view);
    hw_fifo_w = 0;
    hw_fifo_r = 0;
    isr_midi_w = 0;
    isr_midi_r = 0;
    fm1_engine_pause();
    fm1_engine_stop();
    groove_clock_set(1U); /* GROOVE_CLOCK_MIDI: prevent groove_arp_render from running on internal clock */
    /* Mute all stock tracks, enable arp (to block live engine_note), and zero sends so fm1_engine_render consumes near-zero CPU */
    for (unsigned t = 0; t < 8U; ++t) {
        groove_source_set(t, 3U); /* GROOVE_PSG */
        groove_arp_set(t, 1U);    /* Block live USB-MIDI Note-On/Off from calling engine_note() */
        groove_sends_edit(t, 0U, -127);
        groove_sends_edit(t, 1U, -127);
        groove_control_edit(t, 0, -127, 0);
        struct groove_view v;
        groove_get_view(t, 0, &v);
        if (!v.muted) {
            groove_mix_toggle(t, 0); /* Explicitly mute track */
        }
    }
    groove_effects_edit(3U, -127);
    fm1_engine_resume();
#endif
    sample_total_frames = 0;
    audio_engine_init();
    init_default_user_presets();
    check_eeprom();
    preset_init_cache();

    global_settings_load();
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

FM1_AUDIO_CODE void bpsynth_fm1_realtime(uint8_t status) {
    midi_queue_push(status, 0, 0);
}

void bpsynth_fm1_panic(void) {
    audio_all_notes_off();
    arp_stop();
    fifo_head = fifo_tail = fifo_count = 0;
#ifndef FM1_HOST_TEST
    hw_fifo_r = hw_fifo_w;
#endif
}

FM1_AUDIO_CODE void bpsynth_fm1_note_on(uint8_t note, uint8_t vel) {
    midi_queue_push(0x90, note & 0x7F, vel & 0x7F);
}

FM1_AUDIO_CODE void bpsynth_fm1_note_off(uint8_t note) {
    midi_queue_push(0x80, note & 0x7F, 0);
}

FM1_AUDIO_CODE void bpsynth_fm1_pitch_bend(uint8_t lsb, uint8_t msb) {
    midi_queue_push(0xE0, lsb & 0x7F, msb & 0x7F);
}

void bpsynth_fm1_button(unsigned button_idx, int is_down) {
    bpsynth_ui_button(button_idx, is_down);
}

void bpsynth_fm1_encoder(unsigned encoder_idx, int delta) {
    bpsynth_ui_encoder(encoder_idx, delta);
}

void bpsynth_fm1_render(int32_t *output, unsigned frames) {
    if (frames > MAX_RENDER_FRAMES) frames = MAX_RENDER_FRAMES;

    /* Fill the FIFO in exact 500-frame (1000-sample) blocks matching hardware DMA */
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

    /* Output interleaved 24-bit fixed-point samples for FM-1 pipeline */
    for (unsigned i = 0; i < frames; i++) {
        int16_t sL = fifo_left[fifo_tail];
        int16_t sR = fifo_right[fifo_tail];
        output[i * 2]     = ((int32_t)sL) << 8;
        output[i * 2 + 1] = ((int32_t)sR) << 8;
        fifo_tail = (fifo_tail + 1) % FIFO_MAX_FRAMES;
    }
    fifo_count -= frames;
}

FM1_AUDIO_CODE void bpsynth_fm1_pump_audio(void) {
    /* Process queued SysEx saves and background requests safely in main thread */
    midi_sysex_process_save_queue();
}

FM1_AUDIO_CODE void bpsynth_fm1_pull_isr(int32_t *output, unsigned frames) {
#ifndef FM1_HOST_TEST
    uint32_t mcount = *(const volatile uint32_t *)(fm1_exchange_begin + 64);
    if (mcount > 32U) mcount = 32U;
    for (uint32_t m = 0; m < mcount; ++m) {
        const volatile uint8_t *pkt = fm1_exchange_begin + 68 + m * 4;
        if (pkt[1] == 0xFFU) continue; /* SDK queue overflow marker, not MIDI */
        uint8_t cin = pkt[0] & 0x0F;
        if (pkt[1] >= 0xF8) {
            // Realtime clock / transport
            midi_queue_push(pkt[1], 0, 0);
            if (pkt[1] == 0xFA || pkt[1] == 0xFB) {
                fm1_engine_stop(); /* Keep stock groove sequencer stopped */
            }
        } else if (cin == 0x04 || cin == 0x06 || cin == 0x07 ||
                   (pkt[1] == 0xF0) ||
                   (midi_sysex_is_usb_active() && cin == 0x05)) {
            // USB SysEx packet: starts (4), continues (4), or ends (5/6/7)
            midi_sysex_feed_usb_packet(cin, pkt[1], pkt[2], pkt[3]);
        } else if (pkt[0] >= 1U) {
            uint8_t len = pkt[0];
            midi_queue_push(pkt[1], (len >= 2U) ? pkt[2] : 0, (len >= 3U) ? pkt[3] : 0);
        }
    }
#endif

    if (frames > MAX_RENDER_FRAMES) frames = MAX_RENDER_FRAMES;
    fill_audio_half(pcm_scratch, frames * 2);
    sample_total_frames += frames;

    for (unsigned i = 0; i < frames; i++) {
        int16_t sL = (int16_t)pcm_scratch[i * 2];
        int16_t sR = (int16_t)pcm_scratch[i * 2 + 1];
        output[i * 2]     = ((int32_t)sL) << 8;
        output[i * 2 + 1] = ((int32_t)sR) << 8;
    }
}

void process_midi_cc(uint8_t cc, uint8_t val) {
    bpsynth_fm1_cc(cc, val);
}

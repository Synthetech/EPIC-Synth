#include "bpsynth_ui.h"
#include "bpsynth_fonts.h"
#include "bpsynth_aa_fonts.h"
#include "synth_params.h"
#include "ModWheel.h"
#include "audio_engine.h"
#include "bpsynth_bridge.h"
#include "gater.h"
#include "arp.h"
#include "seq.h"
#include "midi_sysex.h"
#include "version.h"
#include <string.h>
#include <stdio.h>
#include <math.h>

#ifndef FM1_HOST_TEST
#include "fm1.h"
#endif

extern int presetNum;

static void broadcast_preset_change(uint8_t bank, uint8_t slot) {
#ifndef FM1_HOST_TEST
    uint8_t bs[3] = { 0xB0, 0x00, (uint8_t)(bank & 0x01) };
    fm1_midi_send(bs, 3);
    uint8_t pc[2] = { 0xC0, (uint8_t)(slot & 0x7F) };
    fm1_midi_send(pc, 2);
#endif
}

/* Colors (RGB565) */
#define COL_BG          0x0000
#define COL_PANEL       0x18e3
#define COL_PANEL_HI    0x2965
#define COL_BORDER      0x4a49
#define COL_TEXT        0xffff
#define COL_DIM         0xad55
#define COL_ACCENT      0x07ff  /* Cyan */
#define COL_CYAN        0x07ff
#define COL_AMBER       0xfd20  /* Amber / Orange */
#define COL_GREEN       0x07e0  /* Neon Green */
#define COL_RED         0xf800
#define COL_PURPLE      0xd01f
#define COL_LAVENDER    0xD5BF  /* RGB(210, 180, 255) */

/* State */
static enum bpsynth_page current_page = BPSYNTH_PAGE_HOME;
static int browser_cat_filter = 0;

#define BROWSER_CAT_COUNT 11
static const char *browser_cat_names[BROWSER_CAT_COUNT] = {
    "ALL", "KEYS", "LEAD", "GATER", "BASS", "PAD", "STRINGS", "PLUCK", "ARP", "FX", "INIT"
};
static const uint8_t browser_cat_map[BROWSER_CAT_COUNT] = {
    255, 8, 1, 7, 2, 3, 4, 5, 6, 9, 0
};

static int engine_tab = 0;
enum { SUPER_FOCUS_WAVE = 0, SUPER_FOCUS_DETUNE = 1, SUPER_FOCUS_GLIDE = 2 };
static int super_focus_mode = SUPER_FOCUS_WAVE;
static int classic_focus_mode = SUPER_FOCUS_WAVE;
static bool fm_voice_glide_focus = false;
static int super_wave_accum = 0;
static int super_osc_accum = 0;
static int filter_tab = 0;
static int env_tab = 0;
static int lfo_tab = 0;
static int lfo_subtab = 0;
static int fx_tab = 0;
static int arp_tab = 0;
static int glo_tab = 0;
static bpsynth_bt_ui_t glo_bt = {0};
static enum bpsynth_page seq_last_page = BPSYNTH_PAGE_SEQ;
static uint8_t last_ui_preset_bank = 0xFF;
static uint8_t last_ui_preset_slot = 0xFF;

static bool sync_preset_tab_memory(void) {
    if (activePresetBank == last_ui_preset_bank && activePresetSlot == last_ui_preset_slot) {
        return false;
    }
    last_ui_preset_bank = activePresetBank;
    last_ui_preset_slot = activePresetSlot;
    engine_tab = 0;
    filter_tab = 0;
    env_tab = 0;
    lfo_tab = 0;
    lfo_subtab = 0;
    fx_tab = 0;
    arp_tab = 0;
    seq_tab = 0;
    gater_tab = 0;
    seq_last_page = BPSYNTH_PAGE_SEQ;
    return true;
}

static const char *arp_mode_names[9] = {
    "UP", "DOWN", "BOUNCE", "UP-QNT", "DOWN-QNT", "BNC-QNT", "UP-WALK", "DOWN-WALK", "BNC-WALK"
};
static const char *arp_notesize_names[6] = {
    "1/1", "1/2", "1/4", "1/8", "1/16", "1/32"
};
static const char *arp_scale_names[9] = {
    "OFF", "MAJ", "MIN", "PMJ", "PMN", "DOR", "PHR", "LYD", "MIX"
};

static const char *delay_mode_names[6] = {"SINGLE", "P-Pong", "2-Tap", "SPACE 1", "SPACE 2", "SPACE 3"};
static const char *reverb_mode_names[6] = {"ROOM", "HALL", "PLATE", "SPRING", "SHIMMER", "SPACE"};
static const char *phaser_stage_names[3] = {"4 STAGE", "8 STAGE", "12 STAGE"};
static const char *pan_mode_names[17] = {
    "OFF", "STATIC", "FLT CROSS", "FLT BOUNC", "AMP CROSS", "AMP BOUNC",
    "FLT LFO", "AMP LFO", "VIBR LFO", "LFO TRI", "LFO SINE", "LFO RAMP", "PING-PONG",
    "RAND NOTE", "ALT VOICE", "KEYTRACK", "PITCH CRS"
};
static const char *pan_env_names[4] = {"NONE", "FLT EG", "AMP EG", "VELOCITY"};
static const char *pan_pol_names[3] = {"NORM", "INV", "ALT"};
static uint8_t last_pan_mode = 1;
static enum bpsynth_popup active_popup = POPUP_NONE;
static uint32_t popup_until = 0;
static int popup_param_val = 0;
static const char *popup_title = "";
static const char *popup_sub = "";

/* ModWheel performance depth values */
static uint8_t mw1_val = 64;
static uint8_t mw2_val = 64;

/* Save / Rename / Copy Overlay State */
static bool save_dialog_open = false;
static bool save_confirm_prompt = false;
static char save_name[13];
static int  save_cursor = 0;
static int  save_category = 1;
static int  save_target_slot = 1;

static const char preset_charset[] = 
    "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
    "abcdefghijklmnopqrstuvwxyz"
    "0123456789"
    " -_./+#:!?()&*{}[];,$%=~<>@\"'^|\\";
#define CHARSET_UPPER_START 0
#define CHARSET_LOWER_START 26
#define CHARSET_NUM_START   52
#define CHARSET_SYM_START   62
#define CHARSET_LEN         (int)(sizeof(preset_charset) - 1)

static int char_to_charset_idx(char c) {
    for (int i = 0; i < CHARSET_LEN; i++) {
        if (preset_charset[i] == c) return i;
    }
    return 0;
}

static inline bool is_charset_num(char c) {
    return (c >= '0' && c <= '9');
}

static inline bool is_charset_sym(char c) {
    for (int i = CHARSET_SYM_START; i < CHARSET_LEN; i++) {
        if (preset_charset[i] == c) return true;
    }
    return false;
}
static uint32_t toast_until = 0;
static const char *toast_msg = "";

extern volatile bool screen_dirty;
static bool ui_dirty = true;

void bpsynth_ui_show_toast(const char *msg) {
    toast_msg = msg ? msg : "";
    toast_until = HAL_GetTick() + 1500;
    ui_dirty = true;
    screen_dirty = true;
}
static bool was_popup_visible = false;
static bool was_toast_visible = false;
static uint32_t last_cursor_blink = 0;
static uint8_t last_seq_step_drawn = 0xFF;
static uint8_t last_seq_keys_held_drawn = 0xFF;
static uint8_t last_seq_kb_note_drawn = 0xFF;
static uint8_t last_gater_step_drawn = 0xFF;
static uint32_t last_arp_anim_ms = 0;
static uint32_t last_pwm_anim_ms = 0;
static int last_pwm_duty_drawn = -1;
extern volatile float ui_live_pwm_duty;
static uint32_t last_glide_anim_ms = 0;
static int last_glide_prog_drawn = -1;
extern volatile float ui_live_glide_prog;
extern volatile int ui_live_glide_dir;
static uint32_t last_env_anim_ms = 0;
static int last_env_pos_drawn = -1;
extern volatile float ui_live_amp_pos;
extern volatile float ui_live_pan_pos;
extern volatile int ui_live_pan_dir;
extern volatile float ui_live_pan_lfo_phase;
extern volatile float ui_live_flt_lfo_phase;
extern volatile float ui_live_vibr_lfo_phase;
extern volatile float ui_live_trem_lfo_phase;
extern volatile float pitch_wheel_val;
extern volatile uint32_t ui_live_note_roll_cnt;
extern volatile float phaser_lfoPhase;
extern volatile float ui_live_flt_pos;
extern volatile float ui_live_pitch_pos;
extern volatile float ui_live_vibr_asr_pos;
extern volatile float ui_live_trem_asr_pos;
extern volatile float ui_live_flt_asr_pos;
extern volatile float ui_live_vibr_speed_mod;
extern volatile float ui_live_trem_speed_mod;
extern volatile float ui_live_flt_speed_mod;
extern volatile float ui_live_vibr_depth_mod;
extern volatile float ui_live_trem_depth_mod;
extern volatile float ui_live_flt_depth_mod;
extern volatile int ui_live_max_voices;
extern volatile int ui_live_active_voices;
static int last_max_voices_drawn = -1;
static int last_active_voices_drawn = -1;
static int latched_max_voices = 6;
static int latched_active_voices = 0;
static int latched_pwm_disp = 64;
static float latched_glide_prog = -1.0f;
static int latched_glide_dir = 1;
static float latched_amp_pos = -1.0f;
static float latched_flt_pos = -1.0f;
static float latched_pitch_pos = -1.0f;
static uint32_t last_dly_anim_ms = 0;
static float latched_dly_u = 0.0f;
static uint32_t last_phs_anim_ms = 0;
static float latched_phs_u = 0.0f;
static uint32_t last_pan_anim_ms = 0;
static float latched_pan_pos = -2.0f;
static int latched_pan_dir = 1;
static int last_pan_pos_drawn = -999;
static int last_pan_flt_drawn = -1;
static float latched_pan_lfo_u = 0.0f;
static float latched_flt_lfo_u = 0.0f;
static float latched_vibr_lfo_u = 0.0f;
static float latched_trem_lfo_u = 0.0f;
static float latched_pitch_wheel = 0.0f;
static int last_pan_wheel_drawn = -999;
static uint32_t last_dice_roll_cnt = 0;
static uint32_t dice_anim_until_ms = 0;
static uint32_t last_dice_anim_ms = 0;
static uint32_t latched_dice_seed = 0x12345678U;
static int latched_dice_hop1 = 0;
static int latched_dice_hop2 = 0;
static float latched_vibr_asr_pos = -1.0f;
static float latched_trem_asr_pos = -1.0f;
static float latched_flt_asr_pos = -1.0f;
static float latched_lfo_speed_mod = 1.0f;
static float latched_lfo_depth_mod = 1.0f;
static int last_lfo_env_pos_drawn = -1;
static uint32_t last_lfo_anim_ms = 0;
static float latched_lfo_u = 0.0f;
static unsigned ui_paint_rendering = 1, ui_clip_top = 0, ui_clip_bot = 240;

static inline float lfo_ui_speed_hz(int speed_val) {
    if (speed_val < 0) speed_val = 0;
    if (speed_val > 127) speed_val = 127;
    float x = (float)speed_val / 127.0f;
    return 0.05f + 47.95f * (x * x);
}

static inline float lfo_ui_cycles_f(float hz) {
    if (hz <= 1.0f) return 1.0f;
    float c = 1.0f + sqrtf(hz - 1.0f) * 1.02f;
    if (c > 8.0f) c = 8.0f;
    return c;
}

static inline int get_live_pwm_disp(void) {
    float d = ui_live_pwm_duty;
    if (d < 0.05f) d = 0.05f;
    if (d > 0.95f) d = 0.95f;
    int idx = (int)roundf(((d - 0.05f) / 0.90f) * 126.0f);
    if (idx < 0) idx = 0;
    if (idx > 126) idx = 126;
    return 1 + idx;
}

static inline bool ui_band_overlaps(unsigned y, unsigned h) {
    return !(y + h <= ui_clip_top || y >= ui_clip_bot);
}

void bpsynth_ui_mark_dirty(void) {
    ui_dirty = true;
}

bool bpsynth_ui_needs_redraw(uint32_t now) {
    if (sync_preset_tab_memory()) return true;
    if (ui_dirty || screen_dirty) return true;
    bool popup_vis = (active_popup != POPUP_NONE && (int32_t)(popup_until - now) > 0);
    if (popup_vis != was_popup_visible) return true;
    bool toast_vis = (toast_msg && toast_msg[0] && (int32_t)(toast_until - now) > 0);
    if (toast_vis != was_toast_visible) return true;
    if (save_dialog_open && ((now / 350U) & 1U) != last_cursor_blink) return true;
    if (current_page == BPSYNTH_PAGE_SEQ && seq_play_mode > 0 &&
        (seq_step != last_seq_step_drawn ||
         (seq_play_mode == 1 && (seq_keys_held > 0) != (last_seq_keys_held_drawn > 0)) ||
         (seq_play_mode == 2 && (last_kb_note > 0) != (last_seq_kb_note_drawn > 0)))) return true;
    if (current_page == BPSYNTH_PAGE_GATER && gaterSw_LCD > 0 && gater_step != last_gater_step_drawn) return true;
    if (current_page == BPSYNTH_PAGE_ARP && ArpSw_LCD > 0 && (now - last_arp_anim_ms >= 150U)) return true;
    if (current_page == BPSYNTH_PAGE_ENGINE &&
        ((engineMode == 0 && (engine_tab == 1 || (engine_tab == 0 && super_focus_mode == SUPER_FOCUS_WAVE)) && (super_wave == 1 || super_wave == 2)) ||
         (engineMode == 1 && (engine_tab != 0 || classic_focus_mode == SUPER_FOCUS_WAVE))) &&
        pwm_wav == 0 && (now - last_pwm_anim_ms >= 80U)) {
        if (get_live_pwm_disp() != last_pwm_duty_drawn) return true;
    }
    if (current_page == BPSYNTH_PAGE_ENGINE &&
        ((engine_tab == 0 &&
          ((engineMode == 0 && super_focus_mode == SUPER_FOCUS_GLIDE) ||
           (engineMode == 1 && classic_focus_mode == SUPER_FOCUS_GLIDE))) ||
         (engineMode == 2 && engine_tab == 1 && fm_voice_glide_focus)) &&
        (now - last_glide_anim_ms >= 50U)) {
        int gp = (portamento > 0 && ui_live_glide_prog >= 0.0f) ? (int)roundf(ui_live_glide_prog * 200.0f) : -1;
        if (gp != last_glide_prog_drawn) return true;
    }
    if (current_page == BPSYNTH_PAGE_ENV && (now - last_env_anim_ms >= 50U)) {
        float apos = (env_tab == 0) ? ui_live_amp_pos : ((env_tab == 1) ? ui_live_flt_pos : ui_live_pitch_pos);
        int ep = (apos >= 0.0f) ? (int)roundf(apos * 200.0f) : -1;
        if (ep != last_env_pos_drawn) return true;
    }
    if (current_page == BPSYNTH_PAGE_LFO && lfo_subtab == 0 && (now - last_lfo_anim_ms >= 40U)) {
        int spd = (lfo_tab == 0) ? vibr_speed : ((lfo_tab == 1) ? amp_lfo_rate : flt_lfo_speed);
        float smod = (lfo_tab == 0) ? ui_live_vibr_speed_mod : ((lfo_tab == 1) ? ui_live_trem_speed_mod : ui_live_flt_speed_mod);
        float asr_p = (lfo_tab == 0) ? ui_live_vibr_asr_pos : ((lfo_tab == 1) ? ui_live_trem_asr_pos : ui_live_flt_asr_pos);
        if (lfo_ui_speed_hz(spd) * smod <= 7.5f || asr_p >= 0.0f) return true;
    }
    if (current_page == BPSYNTH_PAGE_LFO && lfo_subtab == 1 && (now - last_env_anim_ms >= 50U)) {
        float apos = (lfo_tab == 0) ? ui_live_vibr_asr_pos : ((lfo_tab == 1) ? ui_live_trem_asr_pos : ui_live_flt_asr_pos);
        int ep = (apos >= 0.0f) ? (int)roundf(apos * 200.0f) : -1;
        if (ep != last_lfo_env_pos_drawn) return true;
    }
    if (current_page == BPSYNTH_PAGE_FX && fx_tab == 0 && DelaySw_LCD > 0 && (now - last_dly_anim_ms >= 40U)) {
        return true;
    }
    if (current_page == BPSYNTH_PAGE_FX && fx_tab == 3 && PhaserSw_LCD > 0 && (now - last_phs_anim_ms >= 40U)) {
        return true;
    }
    if (current_page == BPSYNTH_PAGE_FX && fx_tab == 5 && PanMode_LCD == 13) {
        if (ui_live_note_roll_cnt != last_dice_roll_cnt) {
            dice_anim_until_ms = now + 300U;
            return true;
        }
        if ((now < dice_anim_until_ms && (now - last_dice_anim_ms >= 50U)) ||
            (now >= dice_anim_until_ms && (latched_dice_hop1 != 0 || latched_dice_hop2 != 0))) {
            return true;
        }
    }
    if (current_page == BPSYNTH_PAGE_FX && fx_tab == 5 && PanMode_LCD > 0 && (now - last_pan_anim_ms >= 40U)) {
        if (PanMode_LCD == 6 && lfo_ui_speed_hz(flt_lfo_speed) <= 7.5f) return true;
        if (PanMode_LCD == 7 && lfo_ui_speed_hz(amp_lfo_rate) <= 7.5f) return true;
        if (PanMode_LCD == 8 && lfo_ui_speed_hz(vibr_speed) <= 7.5f) return true;
        if (PanMode_LCD >= 9 && PanMode_LCD <= 12 && lfo_ui_speed_hz(PanRate_LCD) <= 7.5f) return true;
        int pp = (ui_live_pan_pos >= -1.0f) ? (int)roundf(ui_live_pan_pos * 100.0f) : -999;
        float env_src = (PanMode_LCD == 4 || PanMode_LCD == 5) ? ui_live_amp_pos
                      : ((PanMode_LCD == 16 && pitch_pdp != 0) ? ui_live_pitch_pos : ui_live_flt_pos);
        int fp = (env_src >= 0.0f) ? (int)roundf(env_src * 200.0f) : -1;
        int pw = (PanMode_LCD == 16 && pitch_pdp == 0) ? (int)roundf(pitch_wheel_val * 100.0f) : -999;
        if (pp != last_pan_pos_drawn || fp != last_pan_flt_drawn || pw != last_pan_wheel_drawn) return true;
    }
    if ((current_page == BPSYNTH_PAGE_ENV || current_page == BPSYNTH_PAGE_ENGINE ||
         current_page == BPSYNTH_PAGE_LFO || current_page == BPSYNTH_PAGE_FILTER ||
         current_page == BPSYNTH_PAGE_FX || current_page == BPSYNTH_PAGE_SEQ ||
         current_page == BPSYNTH_PAGE_GATER || current_page == BPSYNTH_PAGE_ARP ||
         current_page == BPSYNTH_PAGE_HOME || current_page == BPSYNTH_PAGE_GLO) &&
        (ui_live_max_voices != last_max_voices_drawn || ui_live_active_voices != last_active_voices_drawn)) {
        return true;
    }
    return false;
}

static void (*draw_fill)(unsigned x, unsigned y, unsigned w, unsigned h, uint16_t col) = 0;
static void (*raw_draw_text)(unsigned x, unsigned y, const char *s, unsigned scale, uint16_t col, uint16_t bg) = 0;

static inline int clamp_val(int v, int min, int max) {
    if (v < min) return min;
    if (v > max) return max;
    return v;
}

static inline int step_signed_bipolar(int current, int delta, int min_val, int max_val) {
    if (delta == 0) return current;
    int next_val = current + delta;
    // Zero-crossing snap: always land squarely on 0 when crossing or hitting zero
    if ((current > 0 && next_val <= 0) || (current < 0 && next_val >= 0)) {
        return 0;
    }
    return clamp_val(next_val, min_val, max_val);
}

static void int_to_str(char *dest, int val) {
    if (val < 0) {
        *dest++ = '-';
        val = -val;
    }
    char temp[12];
    int idx = 0;
    if (val == 0) temp[idx++] = '0';
    while (val > 0) {
        temp[idx++] = '0' + (val % 10);
        val /= 10;
    }
    while (idx > 0) {
        *dest++ = temp[--idx];
    }
    *dest = '\0';
}

static const char *cat_abbreviations[CAT_COUNT] = {
    "INIT", "LEAD", "BASS", "PAD", "STRG", "PLUK", "ARP", "GATE", "KEYS", "FX"
};

static uint16_t get_category_color(uint8_t cat) {
    switch (cat) {
        case CAT_LEAD:    return COL_ACCENT; /* 0x07ff Cyan */
        case CAT_BASS:    return COL_AMBER;  /* 0xfd20 Amber */
        case CAT_PAD:     return 0xc43f;     /* Lavender / Purple */
        case CAT_STRINGS: return 0xfb90;     /* Coral / Rose */
        case CAT_PLUCK:   return 0x3dfd;     /* Sky Blue */
        case CAT_ARP:     return 0x36b3;     /* Mint Green */
        case CAT_GATER:   return 0xf273;     /* Hot Pink / Magenta */
        case CAT_KEYS:    return 0xffff;     /* Pure Crisp White */
        case CAT_FX:      return 0xa724;     /* Lime Green */
        default:          return COL_DIM;    /* Slate Grey */
    }
}

static void draw_char_7x10(unsigned x, unsigned y, char ch, uint16_t col, uint16_t bg) {
    if (!ui_band_overlaps(y, 10)) return;
    if (ch < 32 || ch > 126) ch = ' ';
    const uint16_t *glyph = &Font7x10[(ch - 32) * 10];
    if (bg != col && bg != 0) {
        draw_fill(x, y, 7, 10, bg);
    }
    for (int r = 0; r < 10; r++) {
        unsigned ry = y + (unsigned)r;
        if (ry < ui_clip_top || ry >= ui_clip_bot) continue;
        uint16_t row_bits = glyph[r];
        if (!row_bits) continue;
        int run_start = -1;
        for (int col_idx = 0; col_idx < 7; col_idx++) {
            if (row_bits & (0x8000 >> col_idx)) {
                if (run_start < 0) run_start = col_idx;
            } else {
                if (run_start >= 0) {
                    draw_fill(x + run_start, ry, col_idx - run_start, 1, col);
                    run_start = -1;
                }
            }
        }
        if (run_start >= 0) {
            draw_fill(x + run_start, ry, 7 - run_start, 1, col);
        }
    }
}

static void draw_text_7x10(unsigned x, unsigned y, const char *s, uint16_t col, uint16_t bg) {
    if (!s || !ui_band_overlaps(y, 10)) return;
    while (*s) {
        draw_char_7x10(x, y, *s, col, bg);
        x += 7;
        s++;
    }
}

static void draw_char_11x18(unsigned x, unsigned y, char ch, uint16_t col, uint16_t bg) {
    if (!ui_band_overlaps(y, 18)) return;
    if (ch < 32 || ch > 126) ch = ' ';
    const uint16_t *glyph = &Font11x18[(ch - 32) * 18];
    if (bg != col && bg != 0) {
        draw_fill(x, y, 12, 18, bg);
    }
    for (int r = 0; r < 18; r++) {
        unsigned ry = y + (unsigned)r;
        if (ry < ui_clip_top || ry >= ui_clip_bot) continue;
        uint16_t row_bits = glyph[r];
        if (!row_bits) continue;
        int run_start = -1;
        for (int col_idx = 0; col_idx < 11; col_idx++) {
            if (row_bits & (0x8000 >> col_idx)) {
                if (run_start < 0) run_start = col_idx;
            } else {
                if (run_start >= 0) {
                    draw_fill(x + run_start, ry, col_idx - run_start, 1, col);
                    run_start = -1;
                }
            }
        }
        if (run_start >= 0) {
            draw_fill(x + run_start, ry, 11 - run_start, 1, col);
        }
    }
}

static void draw_text_11x18(unsigned x, unsigned y, const char *s, uint16_t col, uint16_t bg) {
    if (!s || !ui_band_overlaps(y, 18)) return;
    while (*s) {
        draw_char_11x18(x, y, *s, col, bg);
        x += 12;
        s++;
    }
}

static void draw_text_11x18_tight(unsigned x, unsigned y, const char *s, uint16_t col, uint16_t bg) {
    if (!s || !ui_band_overlaps(y, 18)) return;
    while (*s) {
        draw_char_11x18(x, y, *s, col, bg);
        x += 11;
        s++;
    }
}

static void draw_text(unsigned x, unsigned y, const char *s, unsigned scale, uint16_t col, uint16_t bg) {
    if (!s) return;
    if (scale >= 2) {
        if (raw_draw_text && ui_band_overlaps(y, 8 * scale)) {
            raw_draw_text(x, y, s, scale, col, bg);
        }
        return;
    }
    unsigned ry_base = (y > 0) ? (y - 1) : y;
    if (!ui_band_overlaps(ry_base, 10)) return;
    while (*s) {
        char ch = *s++;
        if (ch < 32 || ch > 126) ch = ' ';
        const uint16_t *glyph = &Font7x10[(ch - 32) * 10];
        if (bg != col && bg != 0) {
            draw_fill(x, ry_base, 6, 10, bg);
        }
        for (int r = 0; r < 10; r++) {
            unsigned ry = ry_base + (unsigned)r;
            if (ry < ui_clip_top || ry >= ui_clip_bot) continue;
            uint16_t row_bits = (uint16_t)((glyph[r] << 1) & 0xF800U);
            if (!row_bits) continue;
            int run_start = -1;
            for (int col_idx = 0; col_idx < 5; col_idx++) {
                if (row_bits & (0x8000U >> col_idx)) {
                    if (run_start < 0) run_start = col_idx;
                } else {
                    if (run_start >= 0) {
                        draw_fill(x + (unsigned)run_start, ry, (unsigned)(col_idx - run_start), 1, col);
                        run_start = -1;
                    }
                }
            }
            if (run_start >= 0) {
                draw_fill(x + (unsigned)run_start, ry, (unsigned)(5 - run_start), 1, col);
            }
        }
        x += 6;
    }
}

static void trigger_popup(enum bpsynth_popup type, const char *title, const char *sub, int val) {
    active_popup = type;
    popup_title = title;
    popup_sub = sub;
    popup_param_val = val;
    popup_until = HAL_GetTick() + 1200;
    ui_dirty = true;
}

static const char *get_mw_name(uint8_t sel) {
    switch (sel) {
        case VIBRATO_MW:    return "VIBRATO";
        case TREMELO_MW:    return "TREMOLO";
        case FLTR_CO_MW:    return "CUTOFF";
        case LFO_FLTR_MW:   return "FLT LFO";
        case FLTR_SPD_MW:   return "FLT SPD";
        case VIBR_SPD_MW:   return "VIB SPD";
        case TREM_SPD_MW:   return "TRM SPD";
        case PWM_MW:        return "PWM DEP";
        case PWM_SPD_MW:    return "PWM SPD";
        case PHASER_SPD_MW: return "PHS SPD";
        case OSC1_FRQ_MW:   return "OSC1 FRQ";
        case OSC2_FRQ_MW:   return "OSC2 FRQ";
        default:            return "OFF";
    }
}

static const char *get_wave_name(int w) {
    switch (w) {
        case 0: return "SAW";
        case 1: return "PULSE";
        case 2: return "SHAPR";
        case 3: return "NOISE";
        case 4: return "TRI";
        default: return "SAW";
    }
}

static const char *get_super_wave_name(int w) {
    switch (w) {
        case 0: return "SUPER SAW";
        case 1: return "SUPER PULSE";
        case 2: return "SUPER WAVE";
        default: return "SUPER SAW";
    }
}

static const char *get_fm_template_name(int t) {
    switch (t) {
        case 0: return "E-PIANO";
        case 1: return "LATELY BASS";
        case 2: return "BELLS";
        case 3: return "ORGAN";
        case 4: return "BRASS";
        case 5: return "CUSTOM";
        default: return "E-PIANO";
    }
}

static const char *get_engine_name(int e) {
    switch (e) {
        case 0: return "SUPER OSC";
        case 1: return (classic_playMode == 1) ? "CLASSIC MONO" : "CLASSIC POLY";
        case 2: return "FM BASIC";
        default: return "CLASSIC POLY";
    }
}

static bool seq_beat_shift_held = false;
static bool seq_beat_shift_used = false;
static const uint8_t beat_chop_keys[8] = {0, 2, 4, 6, 7, 9, 11, 12};

bool bpsynth_ui_is_beat_shift_active(void) {
    return seq_beat_shift_held && (current_page == BPSYNTH_PAGE_SEQ) && !save_dialog_open;
}

void bpsynth_ui_beat_shift_key(unsigned key) {
    if (!bpsynth_ui_is_beat_shift_active()) return;

    uint8_t cur_bl = (seq_pending_beat_loop != 255) ? seq_pending_beat_loop : seq_beat_loop;
    uint8_t new_bl = cur_bl;
    bool handled = false;

    if (key == 1) { /* F#3 -> ALL BEATS (1-32) */
        seq_bl_single_mode = false;
        new_bl = 0;
        handled = true;
    } else if (key == 3) { /* G#3 -> SINGLE Mode Toggle */
        if (cur_bl == 0) {
            seq_bl_single_mode = true;
            new_bl = 1; /* Beat 1 */
        } else if (!seq_bl_single_mode) {
            seq_bl_single_mode = true;
            uint8_t mask = seq_beat_loop_to_mask(cur_bl);
            uint8_t first_mask = 0x01;
            for (int b = 0; b < 8; b++) {
                if (mask & (1U << b)) {
                    first_mask = (uint8_t)(1U << b);
                    break;
                }
            }
            new_bl = seq_mask_to_beat_loop(first_mask);
        } else {
            seq_bl_single_mode = false; /* Switch to MULTI mode */
        }
        handled = true;
    } else {
        for (int b = 0; b < 8; b++) {
            if (key == beat_chop_keys[b]) {
                uint8_t bit = (uint8_t)(1U << b);
                if (seq_bl_single_mode) {
                    new_bl = seq_mask_to_beat_loop(bit);
                } else {
                    uint8_t mask = seq_beat_loop_to_mask(cur_bl) ^ bit;
                    if (mask == 0) mask = bit;
                    new_bl = seq_mask_to_beat_loop(mask);
                }
                handled = true;
                break;
            }
        }
    }

    if (!handled) return;
    seq_beat_shift_used = true;
    if (new_bl != cur_bl) {
        seq_set_beat_loop_chop(new_bl);
    }
    char bl_buf[24];
    seq_format_beat_loop_name(new_bl, bl_buf, sizeof(bl_buf));
    const char *title = (new_bl == 0) ? "BEAT: ALL" : (seq_bl_single_mode ? "BEAT: SINGLE" : "BEAT: MULTI");
    trigger_popup(POPUP_SLIDER, title, bl_buf, (new_bl == 0) ? 127 : 64);
    ui_dirty = true;
}

bool bpsynth_ui_is_save_open(void) {
    return save_dialog_open;
}

void bpsynth_ui_get_led_state(int octave, uint16_t *btn_bits, uint32_t *key_bits) {
    if (btn_bits) {
        uint16_t b = 0;
        if (octave < 0) b |= (1U << 0); /* OCT_DOWN */
        if (octave > 0) b |= (1U << 1); /* OCT_UP */
        if (current_page == BPSYNTH_PAGE_FX)     b |= (1U << 2);  /* FX */
        if (current_page == BPSYNTH_PAGE_FILTER) b |= (1U << 3);  /* SCL */
        if (current_page == BPSYNTH_PAGE_ENV)    b |= (1U << 4);  /* ENV */
        if (current_page == BPSYNTH_PAGE_LFO)    b |= (1U << 5);  /* LFO */
        if (current_page == BPSYNTH_PAGE_ENGINE) b |= (1U << 6);  /* EDIT */
        if (current_page == BPSYNTH_PAGE_HOME && !save_dialog_open) b |= (1U << 8); /* HOME */
        if (save_dialog_open)                    b |= (1U << 9);  /* SAVE */
        if (ArpSw_LCD > 0 || current_page == BPSYNTH_PAGE_ARP) b |= (1U << 10); /* ARP */
        if (current_page == BPSYNTH_PAGE_SEQ || current_page == BPSYNTH_PAGE_GATER) b |= (1U << 11); /* SEQ */
        if (seq_play_mode > 0 || gaterSw_LCD > 0 || ArpSw_LCD > 0) b |= (1U << 12); /* PLAY */
        if (seq_rec_armed)                       b |= (1U << 13); /* REC */
        *btn_bits = b;
    }
    if (key_bits) {
        if (bpsynth_ui_is_beat_shift_active()) {
            uint8_t cur_bl = (seq_pending_beat_loop != 255) ? seq_pending_beat_loop : seq_beat_loop;
            uint8_t mask = seq_beat_loop_to_mask(cur_bl);
            uint32_t kb = 0;
            for (int b = 0; b < 8; b++) {
                if (mask & (1U << b)) kb |= (1U << beat_chop_keys[b]);
            }
            if (cur_bl == 0) kb |= (1U << 1); /* F#3: ALL lit */
            else if (seq_bl_single_mode) kb |= (1U << 3); /* G#3: SINGLE lit */
            *key_bits = kb;
        } else if (seq_play_mode > 0 && last_seq_midi_note > 0) {
            int k = (int)last_seq_midi_note - (48 + octave * 12);
            if (k >= 0 && k < 27) {
                *key_bits |= (1U << k);
            }
        }
    }
}

void bpsynth_ui_init(void) {
    current_page = BPSYNTH_PAGE_HOME;
    browser_cat_filter = 0;
    engine_tab = 0;
    filter_tab = 0;
    save_dialog_open = false;
    save_confirm_prompt = false;
    active_popup = POPUP_NONE;
    ui_dirty = true;
}

void bpsynth_ui_button(unsigned button_idx, int is_down) {
    if (button_idx == 11) { /* SEQ Button -> Beat-Chop Shift on SEQ page, else Cycles Seq & Gater */
        if (!is_down) {
            if (seq_beat_shift_held) {
                seq_beat_shift_held = false;
                if (!seq_beat_shift_used && current_page == BPSYNTH_PAGE_SEQ) {
                    seq_tab++;
                    if (seq_tab >= 3) {
                        seq_tab = 0;
                        current_page = BPSYNTH_PAGE_GATER;
                        gater_tab = 0;
                    }
                    seq_last_page = current_page;
                    ui_dirty = true;
                }
            }
            return;
        }
        ui_dirty = true;
        if (current_page == BPSYNTH_PAGE_SEQ && !save_dialog_open) {
            seq_beat_shift_held = true;
            seq_beat_shift_used = false;
            return;
        }
    }
    if (!is_down) return;
    ui_dirty = true;
    sync_preset_tab_memory();

    /* When Save Dialog is open: OCT+ / OCT- character helpers */
    if (save_dialog_open && !save_confirm_prompt) {
        if (button_idx == 1) { /* OCT + Button -> UP/LOW CASE */
            char ch = save_name[save_cursor];
            if (ch >= 'A' && ch <= 'Z') {
                ch = ch - 'A' + 'a';
            } else if (ch >= 'a' && ch <= 'z') {
                ch = ch - 'a' + 'A';
            } else {
                ch = 'A';
            }
            save_name[save_cursor] = ch;
            return;
        }
        if (button_idx == 0) { /* OCT - Button -> Toggle between NUM and SYM */
            char ch = save_name[save_cursor];
            if (is_charset_num(ch)) {
                ch = preset_charset[CHARSET_SYM_START]; /* Jump to Symbols starting at Space ' ' */
            } else if (is_charset_sym(ch)) {
                ch = preset_charset[CHARSET_NUM_START]; /* Jump to Numbers starting at '0' */
            } else {
                ch = preset_charset[CHARSET_NUM_START]; /* From letters, jump to Numbers '0' */
            }
            save_name[save_cursor] = ch;
            return;
        }
    }

    if (button_idx == 8) { /* HOME Button */
        if (save_dialog_open) {
            save_dialog_open = false;
            save_confirm_prompt = false;
        } else {
            current_page = BPSYNTH_PAGE_HOME;
        }
        return;
    }

    if (button_idx == 9) { /* SAVE Button */
        if (!save_dialog_open) {
            save_dialog_open = true;
            save_confirm_prompt = false;
            save_cursor = 0;
            save_target_slot = activePresetSlot + 1;
            strncpy(save_name, psMemCopy, 12);
            save_name[12] = '\0';
            save_category = (activePresetCategory < CAT_COUNT) ? activePresetCategory : CAT_INIT;
        } else if (!save_confirm_prompt) {
            save_confirm_prompt = true;
        } else {
            /* Confirmed Save / Copy */
            SynthPreset sp;
            preset_serialize_from_engine(&sp, save_name, (uint8_t)save_category);
            preset_save_user(save_target_slot - 1, &sp);
            activePresetBank = 1;
            activePresetSlot = save_target_slot - 1;
            last_ui_preset_bank = activePresetBank;
            last_ui_preset_slot = activePresetSlot;
            presetNum = save_target_slot;
            preset_apply_to_engine(&sp);
            send_single_patch_dump(1, activePresetSlot);
            toast_msg = "SAVED TO EEPROM!";
            toast_until = HAL_GetTick() + 1500;
            save_dialog_open = false;
            save_confirm_prompt = false;
        }
        return;
    }

    if (button_idx == 2) { /* FX Button (6-Tab FX Suite) */
        if (current_page == BPSYNTH_PAGE_FX) {
            fx_tab = (fx_tab + 1) % 6;
        } else {
            current_page = BPSYNTH_PAGE_FX;
        }
        return;
    }

    if (button_idx == 3) { /* SCL / FILTER Button (4 Tabs: FLT1, FLT2, DRIVE, KTRK) */
        if (current_page == BPSYNTH_PAGE_FILTER) {
            filter_tab = (filter_tab + 1) % 4;
        } else {
            current_page = BPSYNTH_PAGE_FILTER;
        }
        return;
    }

    if (button_idx == 4) { /* ENV Button (3 Voice EGs) */
        if (current_page == BPSYNTH_PAGE_ENV) {
            env_tab = (env_tab + 1) % 3;
        } else {
            current_page = BPSYNTH_PAGE_ENV;
        }
        return;
    }

    if (button_idx == 5) { /* LFO Button: Cycle VIBRATO -> TREMOLO -> FILTER */
        if (current_page == BPSYNTH_PAGE_LFO) {
            lfo_tab = (lfo_tab + 1) % 3;
        } else {
            current_page = BPSYNTH_PAGE_LFO;
        }
        return;
    }

    if (button_idx == 6) { /* EDIT (Engine) Button */
        super_focus_mode = SUPER_FOCUS_WAVE;
        classic_focus_mode = SUPER_FOCUS_WAVE;
        fm_voice_glide_focus = false;
        super_wave_accum = 0;
        super_osc_accum = 0;
        int max_tabs = (engineMode == 1) ? 5 : ((engineMode == 0) ? 3 : 2);
        if (current_page == BPSYNTH_PAGE_ENGINE) {
            engine_tab = (engine_tab + 1) % max_tabs;
        } else {
            current_page = BPSYNTH_PAGE_ENGINE;
            if (engine_tab >= max_tabs) engine_tab = 0;
        }
        return;
    }

    if (button_idx == 10) { /* ARP Button */
        current_page = BPSYNTH_PAGE_ARP;
        arp_tab = 0;
        return;
    }

    if (button_idx == 11) { /* SEQ Button -> Cycles Sequencer & Gater */
        if (current_page == BPSYNTH_PAGE_SEQ) {
            seq_tab++;
            if (seq_tab >= 3) {
                seq_tab = 0;
                current_page = BPSYNTH_PAGE_GATER;
                gater_tab = 0;
            }
        } else if (current_page == BPSYNTH_PAGE_GATER) {
            gater_tab++;
            if (gater_tab >= 2) {
                gater_tab = 0;
                current_page = BPSYNTH_PAGE_SEQ;
                seq_tab = 0;
            }
        } else {
            current_page = seq_last_page;
            if (current_page == BPSYNTH_PAGE_SEQ && seq_tab >= 3) seq_tab = 0;
            if (current_page == BPSYNTH_PAGE_GATER && gater_tab >= 2) gater_tab = 0;
        }
        seq_last_page = current_page;
        return;
    }

    if (button_idx == 12) { /* PLAY Button -> Transport Toggle (scoped to SEQ / GATER / ARP) */
        if (current_page == BPSYNTH_PAGE_GATER) {
            gaterSw_LCD = !gaterSw_LCD;
            trigger_popup(POPUP_SLIDER, "GATER", gaterSw_LCD ? "RUNNING" : "STOPPED", gaterSw_LCD ? 127 : 0);
        } else if (current_page == BPSYNTH_PAGE_SEQ) {
            if (seq_play_mode > 0) {
                seq_last_active_mode = seq_play_mode;
                seq_set_play_mode(0);
            } else {
                uint8_t resume = (seq_last_active_mode >= 1U && seq_last_active_mode <= 3U) ? seq_last_active_mode : 1U;
                seq_set_play_mode(resume);
                if (seq_play_mode == 3) seq_trigger_clock_now();
            }
            trigger_popup(POPUP_SLIDER, "SEQ PLAY", seq_play_mode_names[seq_play_mode], seq_play_mode * 42);
        } else if (current_page == BPSYNTH_PAGE_ARP) {
            ArpSw_LCD = !ArpSw_LCD;
            if (!ArpSw_LCD) arp_stop();
            trigger_popup(POPUP_SLIDER, "ARPEGGIATOR", ArpSw_LCD ? "RUNNING" : "STOPPED", ArpSw_LCD ? 127 : 0);
        }
        return;
    }

    if (button_idx == 13) { /* REC Button -> Step Record Arm */
        seq_rec_armed = !seq_rec_armed;
        if (current_page != BPSYNTH_PAGE_SEQ) {
            current_page = BPSYNTH_PAGE_SEQ;
            seq_tab = 0;
        }
        trigger_popup(POPUP_SLIDER, "STEP REC", seq_rec_armed ? "ARMED (PLAY KEYS)" : "DISARMED", seq_rec_armed ? 127 : 0);
        return;
    }
}

static void get_engine_pwm_targets(bool *out_has_pulse, bool *out_has_wave) {
    bool has_pulse = false;
    bool has_wave = false;

    if (engineMode == 1) { /* CLASSIC MODE */
        if (classic_playMode == 1) {
            if (mono_wave1 == 1 || mono_wave2 == 1 || mono_wave3 == 1) has_pulse = true;
            if (mono_wave1 == 2 || mono_wave2 == 2 || mono_wave3 == 2) has_wave = true;
        } else {
            if (poly2_wave1 == 1 || poly2_wave2 == 1) has_pulse = true;
            if (poly2_wave1 == 2 || poly2_wave2 == 2) has_wave = true;
        }
    } else if (engineMode == 0) { /* SUPER OSC */
        if (super_wave == 1) has_pulse = true;
        if (super_wave == 2) has_wave = true;
    }

    if (!has_pulse && !has_wave) {
        has_pulse = true;
    }

    *out_has_pulse = has_pulse;
    *out_has_wave = has_wave;
}

static const char *get_pwm_mode_sub(int is_rate) {
    if (is_rate) return "[LFO PWM]";
    if (pwm_wav > 0) return "[MANUAL SHAPE]";
    if (pwm_depth > 0) return "[LFO PWM]";
    return "[EG FOLLOW]";
}

/* Dual-stage encoder acceleration for 0..127 parameters:
 * slow turn (>45 ms or direction change) = step 1, fast turn (<=45 ms) = step 4. */
static int enc_accel_delta(unsigned encoder_idx, int delta) {
    static uint32_t last_enc_tick[8] = {0};
    static int8_t last_enc_dir[8] = {0};
    if (delta == 0 || encoder_idx >= 8U) return delta;
    uint32_t now = HAL_GetTick();
    int dir = (delta > 0) ? 1 : -1;
    uint32_t elapsed = now - last_enc_tick[encoder_idx];
    int mult = (last_enc_dir[encoder_idx] == dir && elapsed <= 45U) ? 4 : 1;
    last_enc_tick[encoder_idx] = now;
    last_enc_dir[encoder_idx] = (int8_t)dir;
    return delta * mult;
}

void bpsynth_ui_encoder(unsigned encoder_idx, int delta) {
    ui_dirty = true;
    int accel_delta = enc_accel_delta(encoder_idx, delta);
    if (save_dialog_open) {
        if (save_confirm_prompt) {
            return;
        }
        switch (encoder_idx) {
            case 0: /* SELECT Knob -> Move Cursor (same as Knob 2) */
                save_cursor = clamp_val(save_cursor + delta, 0, 11);
                break;
            case 1: /* ALGORITHM Knob -> Target Slot Jump +/-10 */
                save_target_slot = clamp_val(save_target_slot + delta * 10, 1, 128);
                break;
            case 6: /* PRESETS Encoder -> Target Slot +/-1 */
                save_target_slot = clamp_val(save_target_slot + delta, 1, 128);
                break;
            case 2: { /* Knob 1 -> Change Character (Grouped Preset Charset) */
                char c = save_name[save_cursor];
                int idx = char_to_charset_idx(c);
                idx += delta;
                if (idx < 0) idx = CHARSET_LEN - 1;
                if (idx >= CHARSET_LEN) idx = 0;
                save_name[save_cursor] = preset_charset[idx];
                break;
            }
            case 3: /* Knob 2 -> Move Cursor */
                save_cursor = clamp_val(save_cursor + delta, 0, 11);
                break;
            case 4: /* Knob 3 -> Change Category */
                save_category = clamp_val(save_category + delta, 0, CAT_COUNT - 1);
                break;
            case 5: /* Knob 4 -> Target Slot */
                save_target_slot = clamp_val(save_target_slot + delta, 1, 128);
                break;
        }
        return;
    }

    /* PRESETS Encoder (6) -> Next / Prev Preset */
    if (encoder_idx == 6) {
        if (current_page == BPSYNTH_PAGE_HOME && browser_cat_filter > 0) {
            /* Category-filtered stepping */
            uint8_t target_cat = browser_cat_map[browser_cat_filter];
            int next_slot = activePresetSlot;
            int dir = (delta > 0) ? 1 : -1;
            for (int i = 1; i <= 128; i++) {
                int s = (activePresetSlot + i * dir + 128) % 128;
                uint8_t c = (activePresetBank == 1) ? user_preset_categories[s] : factory_presets[s].category;
                if (c == target_cat) {
                    next_slot = s;
                    break;
                }
            }
            activePresetSlot = next_slot;
            presetNum = activePresetSlot + 1;
            SynthPreset p;
            preset_load(activePresetBank, activePresetSlot, &p);
            broadcast_preset_change(activePresetBank, activePresetSlot);
        } else {
            presetNum = clamp_val(presetNum + delta, 1, 128);
            activePresetSlot = presetNum - 1;
            SynthPreset p;
            preset_load(activePresetBank, activePresetSlot, &p);
            broadcast_preset_change(activePresetBank, activePresetSlot);
        }
        return;
    }

    /* SELECT Encoder (0) */
    if (encoder_idx == 0) {
        if (current_page == BPSYNTH_PAGE_HOME) {
            /* CW -> User Bank (1), CCW -> Preset / Factory Bank (0) */
            int new_bank = (delta > 0) ? 1 : 0;
            if (new_bank != activePresetBank) {
                activePresetBank = new_bank;
                SynthPreset p;
                preset_load(activePresetBank, activePresetSlot, &p);
                broadcast_preset_change(activePresetBank, activePresetSlot);
            }
        } else if (current_page == BPSYNTH_PAGE_ENGINE) {
            /* Switch Engine Mode: 0=SUPER OSC, 1=CLASSIC POLY, 2=CLASSIC MONO, 3=FM BASIC */
            int cur_mode = (engineMode == 0) ? 0 : ((engineMode == 1) ? (classic_playMode ? 2 : 1) : 3);
            int next_mode = clamp_val(cur_mode + delta, 0, 3);
            if (next_mode != cur_mode) {
                if (next_mode == 0) {
                    engineMode = 0;
                    classic_playMode = 0;
                } else if (next_mode == 1) {
                    engineMode = 1;
                    classic_playMode = 0;
                } else if (next_mode == 2) {
                    engineMode = 1;
                    classic_playMode = 1;
                    paraphonic_mode = 0;
                } else {
                    engineMode = 2;
                    classic_playMode = 0;
                }
                engine_tab = 0;
                fm_voice_glide_focus = false;
                sanitize_synth_state();
                audio_all_notes_off();
                trigger_popup(POPUP_NONE, get_engine_name(engineMode), "ENGINE SWITCH", next_mode);
            }
        } else if (current_page == BPSYNTH_PAGE_FILTER) {
            if (filter_tab == 0) {
                /* Change Filter 1 Type */
                if (engineMode == 2) {
                    if (delta > 0) {
                        if (flt_type == 0) flt_type = 3;
                        else if (flt_type == 3) flt_type = 4;
                        else flt_type = 4;
                    } else if (delta < 0) {
                        if (flt_type == 4) flt_type = 3;
                        else if (flt_type == 3) flt_type = 0;
                        else flt_type = 0;
                    }
                } else {
                    flt_type = clamp_val(flt_type + delta, 0, 4);
                }
                sanitize_synth_state();
                trigger_popup(POPUP_NONE, flt_types[flt_type], "FLT 1 TYPE", flt_type);
            } else if (filter_tab == 1) {
                /* Change Filter 2 Type */
                flt2_type = clamp_val(flt2_type + delta, 0, 4);
                sanitize_synth_state();
                trigger_popup(POPUP_NONE, flt2_types[flt2_type], "FLT 2 TYPE", flt2_type);
            } else if (filter_tab == 2) {
                /* Change Drive Curve */
                drive_curve = clamp_val(drive_curve + delta, 0, 4);
                sanitize_synth_state();
                trigger_popup(POPUP_NONE, drive_curves[drive_curve], "DRIVE CURVE", drive_curve);
            } else if (filter_tab == 3) {
                /* Keytrack ON/OFF */
                key_trk_sw = (delta > 0) ? 1 : 0;
            } else if (filter_tab == 4) {
                /* Filter EG Depth (-63..+63) */
                flt_eg_depth = step_signed_bipolar(flt_eg_depth, accel_delta, -63, 63);
            }
        } else if (current_page == BPSYNTH_PAGE_ENV) {
            if (env_tab == 0) {
                amp_velocity = clamp_val(amp_velocity + accel_delta, 0, 127);
            } else if (env_tab == 1) {
                /* SELECT Knob: Filter Velocity (0..127) */
                flt_vel = clamp_val(flt_vel + accel_delta, 0, 127);
            } else if (env_tab == 2) {
                pitch_bend_range = clamp_val(pitch_bend_range + delta, 1, 24);
            }
        } else if (current_page == BPSYNTH_PAGE_LFO) {
            if (lfo_subtab == 0) { /* Subtab A: Waveform */
                if (lfo_tab == 0) vibr_wave = clamp_val(vibr_wave + delta, 0, 5);
                else if (lfo_tab == 1) amp_lfo_wave = clamp_val(amp_lfo_wave + delta, 0, 5);
                else if (lfo_tab == 2) flt_lfo_wave = clamp_val(flt_lfo_wave + delta, 0, 5);
            } else { /* Subtab B: Invert Toggle (CW = ON, CCW = OFF) */
                int new_inv = (delta > 0) ? 1 : 0;
                if (lfo_tab == 0) vibr_inv = new_inv;
                else if (lfo_tab == 1) trem_inv = new_inv;
                else if (lfo_tab == 2) flt_lfo_inv = new_inv;
            }
        } else if (current_page == BPSYNTH_PAGE_SEQ) {
            seq_cursor = (uint8_t)clamp_val((int)seq_cursor + delta, 0, 31);
        } else if (current_page == BPSYNTH_PAGE_GATER) {
            gater_cursor = (uint8_t)clamp_val((int)gater_cursor + delta, 0, 31);
        } else if (current_page == BPSYNTH_PAGE_ARP) {
            ArpMode_LCD = (uint8_t)clamp_val((int)ArpMode_LCD + delta, 0, 8);
            trigger_popup(POPUP_SLIDER, "ARP MODE", arp_mode_names[ArpMode_LCD], ArpMode_LCD * 15);
        } else if (current_page == BPSYNTH_PAGE_FX) {
            if (fx_tab == 0) {
                DelaySw_LCD = (delta > 0) ? 1 : 0;
                sanitize_synth_state();
                trigger_popup(POPUP_NONE, DelaySw_LCD ? "DELAY: ON" : "DELAY: OFF", "", DelaySw_LCD);
            } else if (fx_tab == 1) {
                ReverbSw_LCD = (delta > 0) ? 1 : 0;
                sanitize_synth_state();
                trigger_popup(POPUP_NONE, ReverbSw_LCD ? "REVERB: ON" : "REVERB: OFF", "", ReverbSw_LCD);
            } else if (fx_tab == 2) {
                ChorusSw_LCD = (delta > 0) ? 1 : 0;
                sanitize_synth_state();
                trigger_popup(POPUP_NONE, ChorusSw_LCD ? "CHORUS: ON" : "CHORUS: OFF", "", ChorusSw_LCD);
            } else if (fx_tab == 3) {
                PhaserSw_LCD = (delta > 0) ? 1 : 0;
                sanitize_synth_state();
                trigger_popup(POPUP_NONE, PhaserSw_LCD ? "PHASER: ON" : "PHASER: OFF", "", PhaserSw_LCD);
            } else if (fx_tab == 4) {
                RingModSw_LCD = (delta > 0) ? 1 : 0;
                trigger_popup(POPUP_NONE, RingModSw_LCD ? "RINGMOD: ON" : "RINGMOD: OFF", "", RingModSw_LCD);
            } else if (fx_tab == 5) {
                PanPol_LCD = (uint8_t)clamp_val((int)PanPol_LCD + delta, 0, 2);
                static const char *pol_p[3] = {"PAN POL: NORMAL", "PAN POL: INVERT", "PAN POL: ALTERNATE"};
                trigger_popup(POPUP_NONE, pol_p[PanPol_LCD % 3], "", PanPol_LCD + 1);
            }
        }
        return;
    }

    /* ALGORITHM Encoder (1) */
    if (encoder_idx == 1) {
        if (current_page == BPSYNTH_PAGE_HOME) {
            /* Decade Page Jump (+/- 10), preserving units digit */
            int cur_unit = activePresetSlot % 10;
            int cur_dec = activePresetSlot / 10;
            int new_dec = clamp_val(cur_dec + delta, 0, 12);
            int new_slot = new_dec * 10 + cur_unit;
            if (new_slot > 127) new_slot = 127;
            activePresetSlot = new_slot;
            presetNum = activePresetSlot + 1;
            SynthPreset p;
            preset_load(activePresetBank, activePresetSlot, &p);
            broadcast_preset_change(activePresetBank, activePresetSlot);
        } else if (current_page == BPSYNTH_PAGE_ENGINE) {
            if (engineMode == 2) {
                fm_template = clamp_val(fm_template + delta, 0, 5);
                engine_tab = 0;
                fm_voice_glide_focus = false;
            } else {
                int max_tabs = (engineMode == 1) ? 5 : 3;
                engine_tab = clamp_val(engine_tab + delta, 0, max_tabs - 1);
            }
        } else if (current_page == BPSYNTH_PAGE_FILTER) {
            filter_tab = clamp_val(filter_tab + delta, 0, 3);
        } else if (current_page == BPSYNTH_PAGE_ENV) {
            if (env_tab == 0) {
                legato = (delta > 0) ? 1 : 0;
            } else if (env_tab == 1) {
                flt_eg_depth = step_signed_bipolar(flt_eg_depth, accel_delta, -63, 63);
            } else if (env_tab == 2) {
                pitch_pdp = step_signed_bipolar(pitch_pdp, accel_delta, -63, 63);
            }
        } else if (current_page == BPSYNTH_PAGE_LFO) {
            lfo_subtab = clamp_val(lfo_subtab + delta, 0, 1);
        } else if (current_page == BPSYNTH_PAGE_SEQ || current_page == BPSYNTH_PAGE_GATER) {
            int combined = (current_page == BPSYNTH_PAGE_SEQ) ? (int)seq_tab : (3 + (int)gater_tab);
            combined = clamp_val(combined + delta, 0, 4);
            if (combined < 3) {
                current_page = BPSYNTH_PAGE_SEQ;
                seq_tab = (uint8_t)combined;
            } else {
                current_page = BPSYNTH_PAGE_GATER;
                gater_tab = (uint8_t)(combined - 3);
            }
            seq_last_page = current_page;
        } else if (current_page == BPSYNTH_PAGE_ARP) {
            ArpTempo_LCD = clamp_val((int)ArpTempo_LCD + accel_delta, 0, 127);
            uint16_t bpm = 40 + ((uint16_t)ArpTempo_LCD * 200) / 127;
            char bpm_str[16];
            int_to_str(bpm_str, bpm);
            strcat(bpm_str, " BPM");
            trigger_popup(POPUP_SLIDER, "ARP TEMPO", bpm_str, ArpTempo_LCD);
        } else if (current_page == BPSYNTH_PAGE_FX) {
            if (fx_tab == 0) {
                DelayMix_LCD = clamp_val((int)DelayMix_LCD + accel_delta, 0, 127);
                trigger_popup(POPUP_SLIDER, "DELAY WET MIX", "", DelayMix_LCD);
            } else if (fx_tab == 1) {
                ReverbMix_LCD = clamp_val((int)ReverbMix_LCD + accel_delta, 0, 127);
                trigger_popup(POPUP_SLIDER, "REVERB WET MIX", "", ReverbMix_LCD);
            } else if (fx_tab == 2) {
                ChorusMix_LCD = clamp_val((int)ChorusMix_LCD + accel_delta, 0, 127);
                trigger_popup(POPUP_SLIDER, "CHORUS WET MIX", "", ChorusMix_LCD);
            } else if (fx_tab == 3) {
                PhaserMix_LCD = clamp_val((int)PhaserMix_LCD + accel_delta, 0, 127);
                trigger_popup(POPUP_SLIDER, "PHASER WET MIX", "", PhaserMix_LCD);
            } else if (fx_tab == 4) {
                RingModMix_LCD = clamp_val((int)RingModMix_LCD + accel_delta, 0, 127);
                trigger_popup(POPUP_SLIDER, "RINGMOD WET MIX", "", RingModMix_LCD);
            } else if (fx_tab == 5) {
                PanDepth_LCD = clamp_val((int)PanDepth_LCD + accel_delta, 0, 127);
                trigger_popup(POPUP_SLIDER, "PAN DEPTH", "", PanDepth_LCD);
            }
        }
        return;
    }

    /* Top Right Parameter Knobs (KNOB 1..4: index 2..5) */
    if (current_page == BPSYNTH_PAGE_HOME) {
        switch (encoder_idx) {
            case 2:
                flt_cutoff = clamp_val((int)flt_cutoff + accel_delta, 0, 127);
                trigger_popup(POPUP_SLIDER, "CUTOFF", "", flt_cutoff);
                break;
            case 3:
                flt_reso = clamp_val((int)flt_reso + accel_delta, 0, 127);
                trigger_popup(POPUP_SLIDER, "RESONANCE", "", flt_reso);
                break;
            case 4:
                mw1_val = (uint8_t)clamp_val((int)mw1_val + accel_delta, 0, 127);
                WheelMod_setup(ModWhlSel1_LCD, mw1_val);
                trigger_popup(POPUP_SLIDER, "MOD WHEEL 1", get_mw_name(ModWhlSel1_LCD), mw1_val);
                break;
            case 5: {
                browser_cat_filter = clamp_val(browser_cat_filter + delta, 0, BROWSER_CAT_COUNT - 1);
                trigger_popup(POPUP_SLIDER, "CAT FILTER", browser_cat_names[browser_cat_filter], browser_cat_filter * (127 / (BROWSER_CAT_COUNT - 1)));
                if (browser_cat_filter > 0) {
                    uint8_t target_cat = browser_cat_map[browser_cat_filter];
                    uint8_t cur_cat = (activePresetBank == 1) ? user_preset_categories[activePresetSlot] : factory_presets[activePresetSlot].category;
                    if (cur_cat != target_cat) {
                        for (int s = 0; s < 128; s++) {
                            uint8_t c = (activePresetBank == 1) ? user_preset_categories[s] : factory_presets[s].category;
                            if (c == target_cat) {
                                activePresetSlot = s;
                                presetNum = s + 1;
                                SynthPreset p;
                                preset_load(activePresetBank, activePresetSlot, &p);
                                broadcast_preset_change(activePresetBank, activePresetSlot);
                                break;
                            }
                        }
                    }
                }
                break;
            }
        }
        return;
    }

    if (current_page == BPSYNTH_PAGE_ENGINE) {
        if (engineMode == 1) { /* CLASSIC MODE (POLY / MONO) */
            if (engine_tab == 0) { /* Tab 1: OSC 1 & 2 */
                switch (encoder_idx) {
                    case 2:
                        if (classic_focus_mode != SUPER_FOCUS_WAVE) {
                            classic_focus_mode = SUPER_FOCUS_WAVE;
                        } else {
                            if (classic_playMode == 0) poly2_wave1 = clamp_val(poly2_wave1 + delta, 0, 4);
                            else mono_wave1 = clamp_val(mono_wave1 + delta, 0, 4);
                        }
                        active_popup = POPUP_NONE;
                        popup_until = 0;
                        break;
                    case 3:
                        if (classic_focus_mode != SUPER_FOCUS_WAVE) {
                            classic_focus_mode = SUPER_FOCUS_WAVE;
                        } else {
                            if (classic_playMode == 0) poly2_wave2 = clamp_val(poly2_wave2 + delta, 0, 4);
                            else mono_wave2 = clamp_val(mono_wave2 + delta, 0, 4);
                        }
                        active_popup = POPUP_NONE;
                        popup_until = 0;
                        break;
                    case 4:
                        if (classic_playMode == 0) poly2_detune = clamp_val(poly2_detune + accel_delta, 0, 127);
                        else mono_detune = clamp_val(mono_detune + accel_delta, 0, 127);
                        active_popup = POPUP_NONE;
                        popup_until = 0;
                        break;
                    case 5:
                        if (classic_focus_mode != SUPER_FOCUS_GLIDE) {
                            classic_focus_mode = SUPER_FOCUS_GLIDE;
                        } else {
                            portamento = clamp_val(portamento + accel_delta, 0, 127);
                        }
                        active_popup = POPUP_NONE;
                        popup_until = 0;
                        break;
                }
            } else if (engine_tab == 1) { /* Tab 2: PWM */
                switch (encoder_idx) {
                    case 2:
                        pwm_wav = clamp_val(pwm_wav + accel_delta, 0, 127);
                        classic_focus_mode = SUPER_FOCUS_WAVE;
                        active_popup = POPUP_NONE;
                        popup_until = 0;
                        break;
                    case 3:
                        if (pwm_wav == 0) {
                            pwm_depth = clamp_val(pwm_depth + accel_delta, 0, 127);
                            classic_focus_mode = SUPER_FOCUS_WAVE;
                            active_popup = POPUP_NONE;
                            popup_until = 0;
                        }
                        break;
                    case 4:
                        if (pwm_wav == 0 && pwm_depth > 0) {
                            pwm_rate = clamp_val(pwm_rate + accel_delta, 0, 127);
                            classic_focus_mode = SUPER_FOCUS_WAVE;
                            active_popup = POPUP_NONE;
                            popup_until = 0;
                        }
                        break;
                    case 5:
                        pwm_phase_mode = clamp_val(pwm_phase_mode + delta, 0, 4);
                        classic_focus_mode = SUPER_FOCUS_WAVE;
                        active_popup = POPUP_NONE;
                        popup_until = 0;
                        break;
                }
            } else if (engine_tab == 2) { /* Tab 3: TUNE & SYNC */
                switch (encoder_idx) {
                    case 2:
                        if (classic_playMode == 0) {
                            poly2_off1 = clamp_val(poly2_off1 + delta, -24, 24);
                        } else {
                            int st1 = (mono_tune1 >= 0) ? ((mono_tune1 * 24 + 31) / 63) : -(((-mono_tune1) * 24 + 31) / 63);
                            st1 = clamp_val(st1 + delta, -24, 24);
                            mono_tune1 = (st1 >= 0) ? ((st1 * 63 + 12) / 24) : -(((-st1) * 63 + 11) / 24);
                        }
                        break;
                    case 3:
                        if (classic_playMode == 0) {
                            poly2_off2 = clamp_val(poly2_off2 + delta, -24, 24);
                        } else {
                            int st2 = (mono_tune2 >= 0) ? ((mono_tune2 * 24 + 31) / 63) : -(((-mono_tune2) * 24 + 31) / 63);
                            st2 = clamp_val(st2 + delta, -24, 24);
                            mono_tune2 = (st2 >= 0) ? ((st2 * 63 + 12) / 24) : -(((-st2) * 63 + 11) / 24);
                        }
                        break;
                    case 4:
                        // Rotary switch: CW turns ON, CCW turns OFF
                        if (delta > 0) mono_sync = 1;
                        else if (delta < 0) mono_sync = 0;
                        break;
                    case 5:
                        mono_pdp = step_signed_bipolar(mono_pdp, accel_delta, -63, 63);
                        pitch_pdp = mono_pdp;
                        break;
                }
            } else if (engine_tab == 3) { /* Tab 4: SUB-OSC / OSC 3 & VOICE MODE */
                switch (encoder_idx) {
                    case 2:
                        if (classic_playMode == 0) {
                            sub_vol = clamp_val((int)sub_vol + accel_delta, 0, 127);
                        } else {
                            mono_wave3 = clamp_val(mono_wave3 + delta, 0, 4);
                            active_popup = POPUP_NONE;
                            popup_until = 0;
                        }
                        break;
                    case 3:
                        if (classic_playMode == 0) {
                            int sub_idx = ((sub_wave & 1) << 1) | (sub_oct & 1);
                            sub_idx = clamp_val(sub_idx + delta, 0, 3);
                            sub_wave = (sub_idx >> 1) & 1;
                            sub_oct = sub_idx & 1;
                        } else {
                            int st1 = (mono_tune1 >= 0) ? ((mono_tune1 * 24 + 31) / 63) : -(((-mono_tune1) * 24 + 31) / 63);
                            st1 = clamp_val(st1 + delta, -24, 24);
                            mono_tune1 = (st1 >= 0) ? ((st1 * 63 + 12) / 24) : -(((-st1) * 63 + 11) / 24);
                        }
                        break;
                    case 4:
                        legato = clamp_val(legato + delta, 0, 1);
                        active_popup = POPUP_NONE;
                        popup_until = 0;
                        break;
                    case 5: /* Knob 4: Voice Mode Toggle in Classic Poly: POLY (0) <-> PARA (1) */
                        if (classic_playMode == 0) {
                            int new_para = clamp_val(paraphonic_mode + delta, 0, 1);
                            if (new_para != paraphonic_mode) {
                                paraphonic_mode = new_para;
                                audio_all_notes_off();
                                trigger_popup(POPUP_NONE, "VOICE MODE", paraphonic_mode ? "PARA (6)" : "POLY", paraphonic_mode);
                            }
                        }
                        break;
                }
            } else if (engine_tab == 4) { /* Tab 5: CROSS-FM & ANALOG DRIFT */
                switch (encoder_idx) {
                    case 2:
                        fm_depth = clamp_val((int)fm_depth + accel_delta, 0, 127);
                        break;
                    case 3:
                        fm_env_mod = step_signed_bipolar(fm_env_mod, accel_delta, -63, 63);
                        break;
                    case 4:
                        analog_drift = clamp_val((int)analog_drift + accel_delta, 0, 127);
                        break;
                    case 5:
                        if (classic_playMode == 0) {
                            poly2_off2 = clamp_val(poly2_off2 + delta, -24, 24);
                        } else {
                            int st2 = (mono_tune2 >= 0) ? ((mono_tune2 * 24 + 31) / 63) : -(((-mono_tune2) * 24 + 31) / 63);
                            st2 = clamp_val(st2 + delta, -24, 24);
                            mono_tune2 = (st2 >= 0) ? ((st2 * 63 + 12) / 24) : -(((-st2) * 63 + 11) / 24);
                        }
                        break;
                }
            }

        } else if (engineMode == 0) { /* SUPER OSC */
            if (engine_tab == 0) {
                switch (encoder_idx) {
                    case 2:
                        if (super_focus_mode != SUPER_FOCUS_WAVE) {
                            super_focus_mode = SUPER_FOCUS_WAVE;
                            super_wave_accum = 0;
                        } else {
                            super_wave_accum += delta;
                            if (super_wave_accum >= 3) {
                                super_wave = clamp_val(super_wave + 1, 0, 2);
                                super_wave_accum = 0;
                            } else if (super_wave_accum <= -3) {
                                super_wave = clamp_val(super_wave - 1, 0, 2);
                                super_wave_accum = 0;
                            }
                        }
                        active_popup = POPUP_NONE;
                        popup_until = 0;
                        break;
                    case 3:
                        if (super_focus_mode != SUPER_FOCUS_GLIDE) {
                            super_focus_mode = SUPER_FOCUS_GLIDE;
                        } else {
                            portamento = clamp_val(portamento + accel_delta, 0, 127);
                        }
                        active_popup = POPUP_NONE;
                        popup_until = 0;
                        break;
                    case 4:
                        if (super_focus_mode != SUPER_FOCUS_DETUNE) {
                            super_focus_mode = SUPER_FOCUS_DETUNE;
                        } else {
                            super_spread = clamp_val(super_spread + accel_delta, 0, 127);
                        }
                        active_popup = POPUP_NONE;
                        popup_until = 0;
                        break;
                    case 5:
                        if (super_focus_mode != SUPER_FOCUS_DETUNE) {
                            super_focus_mode = SUPER_FOCUS_DETUNE;
                            super_osc_accum = 0;
                        } else {
                            super_osc_accum += delta;
                            if (super_osc_accum >= 3) {
                                int cur = get_super_osc_count();
                                if (cur == 3) super_stereo_width = 64;
                                else if (cur == 4) super_stereo_width = 127;
                                super_osc_accum = 0;
                            } else if (super_osc_accum <= -3) {
                                int cur = get_super_osc_count();
                                if (cur == 5) super_stereo_width = 64;
                                else if (cur == 4) super_stereo_width = 0;
                                super_osc_accum = 0;
                            }
                        }
                        active_popup = POPUP_NONE;
                        popup_until = 0;
                        break;
                }
            } else if (engine_tab == 1) {
                switch (encoder_idx) {
                    case 2:
                        pwm_wav = clamp_val(pwm_wav + accel_delta, 0, 127);
                        super_focus_mode = SUPER_FOCUS_WAVE;
                        active_popup = POPUP_NONE;
                        popup_until = 0;
                        break;
                    case 3:
                        if (pwm_wav == 0) {
                            pwm_depth = clamp_val(pwm_depth + accel_delta, 0, 127);
                            super_focus_mode = SUPER_FOCUS_WAVE;
                            active_popup = POPUP_NONE;
                            popup_until = 0;
                        }
                        break;
                    case 4:
                        if (pwm_wav == 0 && pwm_depth > 0) {
                            pwm_rate = clamp_val(pwm_rate + accel_delta, 0, 127);
                            super_focus_mode = SUPER_FOCUS_WAVE;
                            active_popup = POPUP_NONE;
                            popup_until = 0;
                        }
                        break;
                    case 5:
                        pwm_phase_mode = clamp_val(pwm_phase_mode + delta, 0, 4);
                        super_focus_mode = SUPER_FOCUS_WAVE;
                        active_popup = POPUP_NONE;
                        popup_until = 0;
                        break;
                }
            } else if (engine_tab == 2) { /* Tab 3: VOICE & PERFORMANCE */
                switch (encoder_idx) {
                    case 2:
                    case 3:
                        legato = clamp_val(legato + delta, 0, 1);
                        active_popup = POPUP_NONE;
                        popup_until = 0;
                        break;
                    case 4:
                    case 5:
                        paraphonic_mode = clamp_val(paraphonic_mode + delta, 0, 1);
                        audio_all_notes_off();
                        active_popup = POPUP_NONE;
                        popup_until = 0;
                        break;
                }
            }
        } else if (engineMode == 2) { /* FM BASIC */
            if (engine_tab == 0) {
                switch (encoder_idx) {
                    case 2:
                        fm_index = clamp_val(fm_index + accel_delta, 0, 127);
                        break;
                    case 3:
                        fm_envdep = step_signed_bipolar(fm_envdep, accel_delta, -63, 63);
                        break;
                    case 4:
                        fm_feedback = clamp_val(fm_feedback + accel_delta, 0, 127);
                        break;
                    case 5:
                        fm_ratio = step_signed_bipolar(fm_ratio, accel_delta, -63, 63);
                        break;
                }
            } else if (engine_tab == 1) {
                switch (encoder_idx) {
                    case 2:
                        if (!fm_voice_glide_focus) {
                            fm_voice_glide_focus = true;
                        } else {
                            portamento = clamp_val(portamento + accel_delta, 0, 127);
                        }
                        active_popup = POPUP_NONE;
                        popup_until = 0;
                        break;
                    case 3:
                        fm_voice_glide_focus = false;
                        legato = clamp_val(legato + delta, 0, 1);
                        active_popup = POPUP_NONE;
                        popup_until = 0;
                        break;
                    case 4:
                    case 5:
                        fm_voice_glide_focus = false;
                        paraphonic_mode = clamp_val(paraphonic_mode + delta, 0, 1);
                        audio_all_notes_off();
                        active_popup = POPUP_NONE;
                        popup_until = 0;
                        break;
                }
            }
        }
        return;
    }

    if (current_page == BPSYNTH_PAGE_FILTER) {
        if (filter_tab == 0) {
            switch (encoder_idx) {
                case 2: /* Knob 1: Cutoff */
                    flt_cutoff = clamp_val((int)flt_cutoff + accel_delta, 0, 127);
                    break;
                case 3: /* Knob 2: Resonance */
                    flt_reso = clamp_val((int)flt_reso + accel_delta, 0, 127);
                    break;
                case 4: /* Knob 3: EG Depth */
                    flt_eg_depth = step_signed_bipolar(flt_eg_depth, accel_delta, -63, 63);
                    break;
                case 5: /* Knob 4: Filter Link (Toggle 0/1) */
                    flt_link = clamp_val(flt_link + delta, 0, 1);
                    trigger_popup(POPUP_NONE, flt_links[flt_link], "FILTER LINK", flt_link);
                    break;
            }
        } else if (filter_tab == 1) {
            switch (encoder_idx) {
                case 2: /* Knob 1: Cutoff 2 (or Spread if linked) */
                    flt2_cutoff = clamp_val((int)flt2_cutoff + accel_delta, 0, 127);
                    break;
                case 3: /* Knob 2: Resonance 2 */
                    flt2_reso = clamp_val((int)flt2_reso + accel_delta, 0, 127);
                    break;
                case 4: /* Knob 3: Filter 2 Type (0=OFF, 1=LP12, 2=HP12, 3=BP12, 4=NOTCH) */
                    flt2_type = clamp_val(flt2_type + delta, 0, 4);
                    trigger_popup(POPUP_NONE, flt2_types[flt2_type], "FLT 2 TYPE", flt2_type);
                    break;
                case 5: /* Knob 4: Routing (0=Serial, 1=Parallel) */
                    flt_routing = clamp_val(flt_routing + delta, 0, 1);
                    trigger_popup(POPUP_NONE, flt_routings[flt_routing], "ROUTING", flt_routing);
                    break;
            }
        } else if (filter_tab == 2) {
            switch (encoder_idx) {
                case 2: /* Knob 1: Drive Amount */
                    drive_amt = clamp_val((int)drive_amt + accel_delta, 0, 127);
                    break;
                case 3: /* Knob 2: Drive Curve (0=OFF, 1=TANH, 2=DIODE, 3=SINE, 4=MOOG FB) */
                    drive_curve = clamp_val(drive_curve + delta, 0, 4);
                    trigger_popup(POPUP_NONE, drive_curves[drive_curve], "DRIVE CURVE", drive_curve);
                    break;
                case 4: /* Knob 3: Filter FM Depth (0..127) */
                    flt_fm_amt = clamp_val((int)flt_fm_amt + accel_delta, 0, 127);
                    break;
                case 5: /* Knob 4: Filter FM Source */
                    flt_fm_src = clamp_val(flt_fm_src + delta, 0, 3);
                    trigger_popup(POPUP_NONE, flt_fm_sources[flt_fm_src], "FLT FM SRC", flt_fm_src);
                    break;
            }
        } else if (filter_tab == 3) {
            switch (encoder_idx) {
                case 2: /* Knob 1: Keytrack ON/OFF */
                    key_trk_sw = (delta > 0) ? 1 : 0;
                    break;
                case 3: /* Knob 2: Depth (0..127) */
                    key_trk_dep = clamp_val((int)key_trk_dep + accel_delta, 0, 127);
                    break;
                case 4: /* Knob 3: Curve (-64..0..+64) */
                    {
                        int cur_curve = (int)key_trk_exp - 64;
                        cur_curve = step_signed_bipolar(cur_curve, accel_delta, -64, 64);
                        key_trk_exp = cur_curve + 64;
                    }
                    break;
                case 5: /* Knob 4: Cutoff (0..127) */
                    flt_cutoff = clamp_val((int)flt_cutoff + accel_delta, 0, 127);
                    break;
            }
        } else if (filter_tab == 4) {
            switch (encoder_idx) {
                case 2: /* Knob 1: Attack */
                    flt_atk = clamp_val((int)flt_atk + accel_delta, 0, 127);
                    break;
                case 3: /* Knob 2: Decay */
                    flt_dec = clamp_val((int)flt_dec + accel_delta, 0, 127);
                    break;
                case 4: /* Knob 3: Sustain */
                    flt_sus = clamp_val((int)flt_sus + accel_delta, 0, 127);
                    break;
                case 5: /* Knob 4: Release */
                    flt_rel = clamp_val((int)flt_rel + accel_delta, 0, 127);
                    break;
            }
        }
        return;
    }

    if (current_page == BPSYNTH_PAGE_ENV) {
        if (env_tab == 0) { /* AMP EG */
            switch (encoder_idx) {
                case 2: amp_atk = clamp_val((int)amp_atk + accel_delta, 0, 127); break;
                case 3: amp_dec = clamp_val((int)amp_dec + accel_delta, 0, 127); break;
                case 4: amp_sus = clamp_val((int)amp_sus + accel_delta, 0, 127); break;
                case 5: amp_rel = clamp_val((int)amp_rel + accel_delta, 0, 127); break;
            }
        } else if (env_tab == 1) { /* FILTER EG */
            switch (encoder_idx) {
                case 2: flt_atk = clamp_val((int)flt_atk + accel_delta, 0, 127); break;
                case 3: flt_dec = clamp_val((int)flt_dec + accel_delta, 0, 127); break;
                case 4: flt_sus = clamp_val((int)flt_sus + accel_delta, 0, 127); break;
                case 5: flt_rel = clamp_val((int)flt_rel + accel_delta, 0, 127); break;
            }
        } else if (env_tab == 2) { /* PITCH EG */
            switch (encoder_idx) {
                case 2: pitch_atk = clamp_val((int)pitch_atk + accel_delta, 0, 127); break;
                case 3: pitch_dec = clamp_val((int)pitch_dec + accel_delta, 0, 127); break;
                case 4: pitch_sus = clamp_val((int)pitch_sus + accel_delta, 0, 127); break;
                case 5:
                    pitch_pdp = step_signed_bipolar(pitch_pdp, accel_delta, -63, 63);
                    mono_pdp = pitch_pdp;
                    break;
            }
        }
        return;
    }

    if (current_page == BPSYNTH_PAGE_LFO) {
        if (lfo_subtab == 0) { /* Subtab A: CORE */
            if (lfo_tab == 0) { /* VIBRATO */
                switch (encoder_idx) {
                    case 2: vibr_wave        = clamp_val(vibr_wave + delta, 0, 5); break;
                    case 3: vibr_speed       = clamp_val((int)vibr_speed + accel_delta, 0, 127); break;
                    case 4: vibr_depth       = clamp_val((int)vibr_depth + accel_delta, 0, 127); break;
                    case 5: pitch_bend_range = clamp_val(pitch_bend_range + delta, 1, 24); break;
                }
            } else if (lfo_tab == 1) { /* TREMOLO */
                switch (encoder_idx) {
                    case 2: amp_lfo_wave  = clamp_val(amp_lfo_wave + delta, 0, 5); break;
                    case 3: amp_lfo_rate  = clamp_val((int)amp_lfo_rate + accel_delta, 0, 127); break;
                    case 4: amp_lfo_depth = clamp_val((int)amp_lfo_depth + accel_delta, 0, 127); break;
                    case 5: amp_volume    = clamp_val((int)amp_volume + accel_delta, 0, 127); break;
                }
            } else if (lfo_tab == 2) { /* FILTER LFO */
                switch (encoder_idx) {
                    case 2: flt_lfo_wave  = clamp_val(flt_lfo_wave + delta, 0, 5); break;
                    case 3: flt_lfo_speed = clamp_val((int)flt_lfo_speed + accel_delta, 0, 127); break;
                    case 4: flt_lfo_depth = clamp_val((int)flt_lfo_depth + accel_delta, 0, 127); break;
                    case 5: flt_cutoff    = clamp_val((int)flt_cutoff + accel_delta, 0, 127); break;
                }
            }
        } else { /* Subtab B: ASR ENV */
            if (lfo_tab == 0) { /* VIBRATO */
                switch (encoder_idx) {
                    case 2: vibr_atk = clamp_val((int)vibr_atk + accel_delta, 0, 127); break;
                    case 3: vibr_sus = clamp_val((int)vibr_sus + accel_delta, 0, 127); break;
                    case 4: vibr_rel = clamp_val((int)vibr_rel + accel_delta, 0, 127); break;
                    case 5: vibr_des = clamp_val((int)vibr_des + delta, 0, 2); break;
                }
            } else if (lfo_tab == 1) { /* TREMOLO */
                switch (encoder_idx) {
                    case 2: trem_atk = clamp_val((int)trem_atk + accel_delta, 0, 127); break;
                    case 3: trem_sus = clamp_val((int)trem_sus + accel_delta, 0, 127); break;
                    case 4: trem_rel = clamp_val((int)trem_rel + accel_delta, 0, 127); break;
                    case 5: trem_des = clamp_val((int)trem_des + delta, 0, 2); break;
                }
            } else if (lfo_tab == 2) { /* FILTER LFO */
                switch (encoder_idx) {
                    case 2: flt_lfo_atk = clamp_val((int)flt_lfo_atk + accel_delta, 0, 127); break;
                    case 3: flt_lfo_sus = clamp_val((int)flt_lfo_sus + accel_delta, 0, 127); break;
                    case 4: flt_lfo_rel = clamp_val((int)flt_lfo_rel + accel_delta, 0, 127); break;
                    case 5: flt_lfo_des = clamp_val((int)flt_lfo_des + delta, 0, 2); break;
                }
            }
        }
        return;
    }

    if (current_page == BPSYNTH_PAGE_FX) {
        if (fx_tab == 0) { /* 1.DELAY */
            switch (encoder_idx) {
                case 2: DelayMode_LCD = clamp_val((int)DelayMode_LCD + delta, 0, 5); break;
                case 3: DelayTime_LCD = clamp_val((int)DelayTime_LCD + accel_delta, 0, 127); break;
                case 4: DelayFb_LCD   = clamp_val((int)DelayFb_LCD + accel_delta, 0, 127); break;
                case 5:
                    if (DelayMode_LCD < 3) DelayXpand_LCD = clamp_val((int)DelayXpand_LCD + accel_delta, 0, 127);
                    else DelayWow_LCD = clamp_val((int)DelayWow_LCD + accel_delta, 0, 127);
                    break;
            }
        } else if (fx_tab == 1) { /* 2.REVERB */
            switch (encoder_idx) {
                case 2: ReverbMode_LCD  = clamp_val((int)ReverbMode_LCD + delta, 0, 5); break;
                case 3: ReverbDecay_LCD = clamp_val((int)ReverbDecay_LCD + accel_delta, 0, 127); break;
                case 4: ReverbDamp_LCD  = clamp_val((int)ReverbDamp_LCD + accel_delta, 0, 127); break;
                case 5: ReverbMix_LCD   = clamp_val((int)ReverbMix_LCD + accel_delta, 0, 127); break;
            }
        } else if (fx_tab == 2) { /* 3.CHORUS */
            switch (encoder_idx) {
                case 2: ChorusRate_LCD  = clamp_val((int)ChorusRate_LCD + accel_delta, 0, 127); break;
                case 3: ChorusDepth_LCD = clamp_val((int)ChorusDepth_LCD + accel_delta, 0, 127); break;
                case 4:
                case 5: ChorusMix_LCD   = clamp_val((int)ChorusMix_LCD + accel_delta, 0, 127); break;
            }
        } else if (fx_tab == 3) { /* 4.PHASER */
            switch (encoder_idx) {
                case 2: PhaserStages_LCD = clamp_val((int)PhaserStages_LCD + delta, 0, 2); break;
                case 3: PhaserRate_LCD   = clamp_val((int)PhaserRate_LCD + accel_delta, 0, 127); break;
                case 4: PhaserDepth_LCD  = clamp_val((int)PhaserDepth_LCD + accel_delta, 0, 127); break;
                case 5: PhaserFb_LCD     = clamp_val((int)PhaserFb_LCD + accel_delta, 0, 127); break;
            }
        } else if (fx_tab == 4) { /* 5.RINGMOD */
            switch (encoder_idx) {
                case 2: RingModFreq_LCD  = clamp_val((int)RingModFreq_LCD + accel_delta, 0, 127); break;
                case 3: RingModDepth_LCD = clamp_val((int)RingModDepth_LCD + accel_delta, 0, 127); break;
                case 4: RingModLfo_LCD   = clamp_val((int)RingModLfo_LCD + accel_delta, 0, 127); break;
                case 5: RingModTrk_LCD   = (delta > 0) ? 1 : 0; break;
            }
        } else if (fx_tab == 5) { /* 6.PANNER */
            switch (encoder_idx) {
                case 2: PanMode_LCD   = (uint8_t)clamp_val((int)PanMode_LCD + delta, 0, 16); break;
                case 3: PanRate_LCD   = clamp_val((int)PanRate_LCD + accel_delta, 0, 127); break;
                case 4: PanCenter_LCD = clamp_val((int)PanCenter_LCD + accel_delta, 0, 127); break;
                case 5: PanEnv_LCD    = (uint8_t)clamp_val((int)PanEnv_LCD + delta, 0, 3); break;
            }
        }
        active_popup = POPUP_NONE;
        popup_until = 0;
        return;
    }

    if (current_page == BPSYNTH_PAGE_ARP) {
        switch (encoder_idx) {
            case 2: /* Knob 1 -> RATE */
                ArpNoteSize_LCD = (uint8_t)clamp_val((int)ArpNoteSize_LCD + delta, 0, 5);
                trigger_popup(POPUP_SLIDER, "ARP RATE", arp_notesize_names[ArpNoteSize_LCD], ArpNoteSize_LCD * 25);
                break;
            case 3: /* Knob 2 -> OCTAVE */
                ArpOctPlus_LCD = (uint8_t)clamp_val((int)ArpOctPlus_LCD + delta, 0, 1);
                trigger_popup(POPUP_NONE, ArpOctPlus_LCD ? "OCTAVE: 2 OCT" : "OCTAVE: 1 OCT", "", ArpOctPlus_LCD);
                break;
            case 4: { /* Knob 3 -> LATCH */
                uint8_t new_hold = (uint8_t)clamp_val((int)ArpHold_LCD + delta, 0, 1);
                if (new_hold != ArpHold_LCD) {
                    ArpHold_LCD = new_hold;
                    if (!ArpHold_LCD) arp_hold_off();
                    trigger_popup(POPUP_NONE, ArpHold_LCD ? "LATCH: ON" : "LATCH: OFF", "", ArpHold_LCD);
                }
                break;
            }
            case 5: /* Knob 4 -> SCALE */
                seq_scale_idx = (uint8_t)clamp_val((int)seq_scale_idx + delta, 0, 8);
                trigger_popup(POPUP_SLIDER, "ARP SCALE", arp_scale_names[seq_scale_idx], seq_scale_idx * 15);
                break;
        }
        return;
    }

    if (current_page == BPSYNTH_PAGE_SEQ) {
        if (seq_tab == 0) { /* 1.PATTERN TAB */
            switch (encoder_idx) {
                case 2: { /* Knob 1 -> NOTE PITCH */
                    int note = (int)customSeqPatterns[0].notes[seq_cursor & 31] + delta;
                    note = clamp_val(note, 0, 127);
                    customSeqPatterns[0].notes[seq_cursor & 31] = (uint8_t)note;
                    if (note > 0) {
                        audio_note_on((uint8_t)note, 100);
                    }
                    char nbuf[16];
                    if (note == 0) snprintf(nbuf, sizeof(nbuf), "REST");
                    else {
                        static const char* nms[] = {"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
                        snprintf(nbuf, sizeof(nbuf), "%s%d (%d)", nms[note % 12], (note / 12) - 1, note);
                    }
                    trigger_popup(POPUP_SLIDER, "NOTE PITCH", nbuf, note);
                    break;
                }
                case 3: { /* Knob 2 -> GATE LENGTH / TIE */
                    uint8_t cur = customSeqPatterns[0].gate_lengths[seq_cursor & 31];
                    cur = (uint8_t)clamp_val((int)cur + delta, 0, 3);
                    customSeqPatterns[0].gate_lengths[seq_cursor & 31] = cur;
                    if (cur == 3) {
                        customSeqPatterns[0].ties |= (1U << (seq_cursor & 31));
                    } else {
                        customSeqPatterns[0].ties &= ~(1U << (seq_cursor & 31));
                    }
                    trigger_popup(POPUP_SLIDER, "GATE LEN", seq_gate_len_names[cur], cur * 42);
                    break;
                }
                case 4: { /* Knob 3 -> VELOCITY */
                    int step = (abs(delta) > 1) ? 4 : 1;
                    int vel = (int)customSeqPatterns[0].velocities[seq_cursor & 31] + (delta > 0 ? step : -step);
                    vel = clamp_val(vel, 0, 127);
                    customSeqPatterns[0].velocities[seq_cursor & 31] = (uint8_t)vel;
                    char vbuf[16];
                    snprintf(vbuf, sizeof(vbuf), "%d", vel);
                    trigger_popup(POPUP_SLIDER, "VELOCITY", vbuf, vel);
                    break;
                }
                case 5: { /* Knob 4 -> ACTIVE STEPS (1..32) */
                    seq_active_steps = (uint8_t)clamp_val((int)seq_active_steps + delta, 1, 32);
                    customSeqPatterns[0].range = seq_active_steps;
                    seq_rebuild_step_pool();
                    char sbuf[16];
                    snprintf(sbuf, sizeof(sbuf), "%d / 32", seq_active_steps);
                    trigger_popup(POPUP_SLIDER, "STEPS", sbuf, (seq_active_steps * 127) / 32);
                    break;
                }
            }
        } else if (seq_tab == 1) { /* 2.PLAYBACK TAB */
            switch (encoder_idx) {
                case 2: { /* Knob 1 -> PLAY MODE */
                    seq_set_play_mode((uint8_t)clamp_val((int)seq_play_mode + delta, 0, 3));
                    if (seq_play_mode == 3) seq_trigger_clock_now();
                    trigger_popup(POPUP_SLIDER, "PLAY MODE", seq_play_mode_names[seq_play_mode], seq_play_mode * 42);
                    break;
                }
                case 3: { /* Knob 2 -> RATE / SIZE */
                    uint8_t sz = customSeqPatterns[0].noteSize;
                    sz = (uint8_t)clamp_val((int)sz + delta, 0, 5);
                    customSeqPatterns[0].noteSize = sz;
                    trigger_popup(POPUP_SLIDER, "RATE", arp_notesize_names[sz], sz * 25);
                    break;
                }
                case 4: { /* Knob 3 -> LOOP MODE */
                    seq_loop_mode = (uint8_t)clamp_val((int)seq_loop_mode + delta, 0, 3);
                    trigger_popup(POPUP_SLIDER, "LOOP MODE", seq_loop_mode_names[seq_loop_mode], seq_loop_mode * 42);
                    break;
                }
                case 5: { /* Knob 4 -> SCALE QUANTIZE */
                    seq_scale_idx = (uint8_t)clamp_val((int)seq_scale_idx + delta, 0, 8);
                    trigger_popup(POPUP_SLIDER, "SCALE", seq_scale_names[seq_scale_idx], seq_scale_idx * 15);
                    break;
                }
            }
        } else if (seq_tab == 2) { /* 3.GROOVE TAB */
            switch (encoder_idx) {
                case 2: { /* Knob 1 -> TEMPO */
                    ArpTempo_LCD = (uint8_t)clamp_val((int)ArpTempo_LCD + accel_delta, 0, 127);
                    uint16_t bpm = 40 + ((uint16_t)ArpTempo_LCD * 200) / 127;
                    char bbuf[16];
                    snprintf(bbuf, sizeof(bbuf), "%d BPM", bpm);
                    trigger_popup(POPUP_SLIDER, "TEMPO", bbuf, ArpTempo_LCD);
                    break;
                }
                case 3: { /* Knob 2 -> SWING */
                    seq_swing = (uint8_t)clamp_val((int)seq_swing + accel_delta, 0, 50);
                    char swbuf[16];
                    snprintf(swbuf, sizeof(swbuf), "%d%%", 50 + seq_swing / 2);
                    trigger_popup(POPUP_SLIDER, "SWING", swbuf, seq_swing * 2);
                    break;
                }
                case 4: { /* Knob 3 -> BEAT LOOP */
                    int cur_bl = (seq_beat_loop < SEQ_BL_COUNT) ? (int)seq_beat_loop : 0;
                    seq_beat_loop = (uint8_t)clamp_val(cur_bl + delta, 0, SEQ_BL_COUNT - 1);
                    seq_rebuild_step_pool();
                    char bl_buf[24];
                    seq_format_beat_loop_name(seq_beat_loop, bl_buf, sizeof(bl_buf));
                    trigger_popup(POPUP_SLIDER, "BEAT LOOP", bl_buf, seq_beat_loop * 9);
                    break;
                }
                case 5: { /* Knob 4 -> TEMPLATE / CLEAR */
                    static uint8_t seq_template = 0;
                    seq_template = (uint8_t)clamp_val((int)seq_template + delta, 0, 3);
                    if (seq_template == 0) {
                        for (int s = 0; s < 32; s++) {
                            customSeqPatterns[0].notes[s] = 0;
                            customSeqPatterns[0].velocities[s] = 100;
                            customSeqPatterns[0].gate_lengths[s] = 1;
                        }
                        customSeqPatterns[0].ties = 0;
                    } else if (seq_template == 1) { // Up Chromatic
                        for (int s = 0; s < 32; s++) customSeqPatterns[0].notes[s] = 48 + s;
                    } else if (seq_template == 2) { // 5ths
                        static const uint8_t fths[] = {48, 55, 60, 67, 48, 55, 60, 67};
                        for (int s = 0; s < 32; s++) customSeqPatterns[0].notes[s] = fths[s % 8];
                    } else if (seq_template == 3) { // Octaves
                        static const uint8_t octs[] = {48, 60, 48, 60, 48, 60, 72, 60};
                        for (int s = 0; s < 32; s++) customSeqPatterns[0].notes[s] = octs[s % 8];
                    }
                    static const char* tnames[] = {"CLEAR ALL", "CHROMATIC", "FIFTHS", "OCTAVES"};
                    trigger_popup(POPUP_SLIDER, "TEMPLATE", tnames[seq_template], seq_template * 42);
                    break;
                }
            }
        }
        return;
    }

    if (current_page == BPSYNTH_PAGE_GATER) {
        if (gater_tab == 0) { /* 1.PATTERN TAB */
            switch (encoder_idx) {
                case 2: { /* Knob 1 -> STEP VOL */
                    uint8_t cur = gater_step_vol[gater_cursor & 31];
                    cur = (uint8_t)clamp_val((int)cur + delta, 0, 3);
                    gater_step_vol[gater_cursor & 31] = cur;
                    static const char *vol_names[] = {"OFF", "GHOST", "NORM", "ACCENT"};
                    trigger_popup(POPUP_SLIDER, "STEP VOL", vol_names[cur], cur * 42);
                    break;
                }
                case 3: { /* Knob 2 -> GATE LEN */
                    uint8_t cur = gater_step_len[gater_cursor & 31];
                    cur = (uint8_t)clamp_val((int)cur + delta, 0, 3);
                    gater_step_len[gater_cursor & 31] = cur;
                    static const char *len_names[] = {"25% STAC", "50% NORM", "75% PULS", "100% TIE"};
                    trigger_popup(POPUP_SLIDER, "GATE LEN", len_names[cur], cur * 42);
                    break;
                }
                case 4: { /* Knob 3 -> RATE (default 1/8) */
                    gaterNoteSize_LCD = (uint8_t)clamp_val((int)gaterNoteSize_LCD + delta, 0, 5);
                    gater_noteSize = gaterNoteSize_LCD;
                    trigger_popup(POPUP_SLIDER, "RATE", arp_notesize_names[gaterNoteSize_LCD], gaterNoteSize_LCD * 25);
                    break;
                }
                case 5: { /* Knob 4 -> STEPS */
                    gater_active_steps = (uint8_t)clamp_val((int)gater_active_steps + delta, 1, 32);
                    char buf[16];
                    snprintf(buf, sizeof(buf), "%d / 32", gater_active_steps);
                    trigger_popup(POPUP_SLIDER, "STEPS", buf, (gater_active_steps * 127) / 32);
                    break;
                }
            }
        } else if (gater_tab == 1) { /* 2.TIMING TAB */
            switch (encoder_idx) {
                case 2: { /* Knob 1 -> TEMPO */
                    ArpTempo_LCD = (uint8_t)clamp_val((int)ArpTempo_LCD + delta, 0, 127);
                    uint16_t bpm = 40 + ((uint16_t)ArpTempo_LCD * 200) / 127;
                    char buf[16];
                    snprintf(buf, sizeof(buf), "%d BPM", bpm);
                    trigger_popup(POPUP_SLIDER, "TEMPO", buf, ArpTempo_LCD);
                    break;
                }
                case 3: { /* Knob 2 -> SLEW */
                    gaterSlew_LCD = (uint8_t)clamp_val((int)gaterSlew_LCD + accel_delta, 0, 127);
                    trigger_popup(POPUP_SLIDER, "SLEW", "", gaterSlew_LCD);
                    break;
                }
                case 4: { /* Knob 3 -> DEPTH */
                    gaterDepth_LCD = (uint8_t)clamp_val((int)gaterDepth_LCD + accel_delta, 0, 127);
                    trigger_popup(POPUP_SLIDER, "DEPTH", "", gaterDepth_LCD);
                    break;
                }
                case 5: { /* Knob 4 -> TEMP */
                    gater_template_idx = (uint8_t)clamp_val((int)gater_template_idx + delta, 0, 23);
                    load_gater_template(gater_template_idx);
                    trigger_popup(POPUP_SLIDER, "TEMP", gater_template_names[gater_template_idx], (gater_template_idx * 127) / 23);
                    break;
                }
            }
        }
        return;
    }
}

static uint16_t blend565(uint16_t bg, uint16_t fg, float alpha) {
    if (alpha <= 0.0f) return bg;
    if (alpha >= 1.0f) return fg;
    int a = (int)(alpha * 255.0f + 0.5f);
    int inv = 255 - a;
    int fg_r = (fg >> 11) & 0x1F, fg_g = (fg >> 5) & 0x3F, fg_b = fg & 0x1F;
    int bg_r = (bg >> 11) & 0x1F, bg_g = (bg >> 5) & 0x3F, bg_b = bg & 0x1F;
    int r = (fg_r * a + bg_r * inv + 127) / 255;
    int g = (fg_g * a + bg_g * inv + 127) / 255;
    int b = (fg_b * a + bg_b * inv + 127) / 255;
    /* Prevent green/magenta tint on neutral grays due to 6-bit green vs 5-bit R/B */
    if (fg_r == fg_b && bg_r == bg_b && (fg_g / 2 == fg_r) && (bg_g / 2 == bg_r)) {
        g = (r << 1);
    }
    return (uint16_t)((r << 11) | (g << 5) | b);
}

static unsigned aa_text_width(const AAFont *f, const char *s) {
    unsigned w = 0;
    while (s && *s) {
        unsigned char c = (unsigned char)*s++;
        if (c < 32 || c > 126) c = '?';
        w += f->glyphs[c - 32].adv;
    }
    return w;
}

static void draw_text_aa_impl(unsigned x, unsigned y, const char *s, const AAFont *f,
                              uint16_t fg, unsigned grad_y, unsigned grad_h,
                              uint16_t top_col, uint16_t mid_col, uint16_t bot_col) {
    if (!ui_band_overlaps(y, f->height)) return;
    int cx = (int)x;
    while (s && *s) {
        unsigned char c = (unsigned char)*s++;
        if (c < 32 || c > 126) c = '?';
        const AAGlyph *g = &f->glyphs[c - 32];
        const uint8_t *p = &f->data[g->offset];
        unsigned idx = 0;
        for (unsigned row = 0; row < g->h; row++) {
            unsigned py = y + row;
            if (py >= 240U) { idx += g->w; continue; }
            uint16_t row_bg = mid_col;
            if (grad_h > 1U && py >= grad_y && py < grad_y + grad_h) {
                float ty = (float)(py - grad_y) / (float)(grad_h - 1U);
                row_bg = (ty < 0.5f)
                    ? blend565(top_col, mid_col, ty * 2.0f)
                    : blend565(mid_col, bot_col, (ty - 0.5f) * 2.0f);
            }
            for (unsigned col = 0; col < g->w; col++) {
                uint8_t byte = p[idx >> 1];
                uint8_t q = (idx & 1U) ? (byte & 0x0FU) : (byte >> 4);
                idx++;
                if (q <= 1U) continue;
                int px = cx + (int)col;
                if (px < 0 || px >= 240) continue;
                uint16_t col565 = (q >= 12U) ? fg : blend565(row_bg, fg, (float)q / 15.0f);
                draw_fill((unsigned)px, py, 1, 1, col565);
            }
        }
        cx += (int)g->adv;
    }
}

static void draw_text_aa(unsigned x, unsigned y, const char *s, const AAFont *f, uint16_t fg, uint16_t bg) {
    draw_text_aa_impl(x, y, s, f, fg, 0, 0, bg, bg, bg);
}

static void draw_pill_tab_ex(unsigned x, unsigned y, unsigned w, unsigned h,
                             const char *label, bool active, bool on_outline, uint16_t accent_col) {
    if (!ui_band_overlaps(y, h)) return;
    uint16_t top_col = active ? blend565(accent_col, 0xFFFF, 0.22f) : 0x0841;
    uint16_t mid_col = active ? accent_col : 0x0841;
    uint16_t bot_col = active ? blend565(0x0000, accent_col, 0.25f) : 0x0841;
    uint16_t border  = active ? blend565(accent_col, 0xFFFF, 0.55f) : (on_outline ? accent_col : 0x2104);
    uint16_t txt     = active ? 0x0000 : blend565(accent_col, 0xFFFF, on_outline ? 0.38f : 0.30f);

    float rad = (float)h * 0.5f;
    float cx_l = (float)x + rad - 0.5f;
    float cx_r = (float)(x + w) - rad - 0.5f;
    float cy_m = (float)y + rad - 0.5f;
    float border_w = active ? 1.5f : (on_outline ? 1.1f : 0.8f);

    unsigned py_start = (y > ui_clip_top) ? y : ui_clip_top;
    unsigned py_end   = (y + h < ui_clip_bot) ? (y + h) : ui_clip_bot;
    unsigned ix_l = (unsigned)ceilf(cx_l);
    unsigned ix_r = (unsigned)floorf(cx_r);
    if (ix_l < x) ix_l = x;
    if (ix_r >= x + w) ix_r = x + w - 1U;

    for (unsigned py = py_start; py < py_end; py++) {
        float ty = (h > 1U) ? ((float)(py - y) / (float)(h - 1U)) : 0.0f;
        uint16_t row_fill = (ty < 0.5f)
            ? blend565(top_col, mid_col, ty * 2.0f)
            : blend565(mid_col, bot_col, (ty - 0.5f) * 2.0f);

        float dy = (float)py - cy_m;
        float abs_dy = fabsf(dy);
        float bcov_mid = abs_dy - (rad - border_w) + 0.5f;
        if (ix_r >= ix_l && bcov_mid <= 0.0f && (rad - abs_dy + 0.5f) >= 1.0f) {
            draw_fill(ix_l, py, ix_r - ix_l + 1U, 1U, row_fill);
        } else if (ix_r >= ix_l) {
            float cov_mid = rad - abs_dy + 0.5f;
            if (cov_mid > 0.0f) {
                if (cov_mid > 1.0f) cov_mid = 1.0f;
                uint16_t px_col = (bcov_mid <= 0.0f) ? row_fill
                                : (bcov_mid >= 1.0f) ? border
                                : blend565(row_fill, border, bcov_mid);
                draw_fill(ix_l, py, ix_r - ix_l + 1U, 1U, blend565(0x0000, px_col, cov_mid));
            }
        }

        for (unsigned px = x; px < x + w; px++) {
            if (px >= ix_l && px <= ix_r) {
                px = ix_r;
                continue;
            }
            float dx = ((float)px < cx_l) ? (cx_l - (float)px) : ((float)px - cx_r);
            float d = sqrtf(dx * dx + dy * dy);
            float cov = rad - d + 0.5f;
            if (cov <= 0.0f) continue;
            if (cov > 1.0f) cov = 1.0f;

            float bcov = d - (rad - border_w) + 0.5f;
            uint16_t px_col = (bcov <= 0.0f) ? row_fill
                            : (bcov >= 1.0f) ? border
                            : blend565(row_fill, border, bcov);
            draw_fill(px, py, 1, 1, blend565(0x0000, px_col, cov));
        }
    }

    const AAFont *pf = (w < 54U || h < 20U)
                         ? ((aa_text_width(&font_sg_14, label) + 8U <= w) ? &font_sg_14 : &font_jb_11)
                         : &font_sg_16;
    unsigned tw = aa_text_width(pf, label);
    unsigned tx = (w > tw) ? (x + (w - tw) / 2U) : (x + 2U);
    unsigned ty = (h > pf->height) ? (y + (h - pf->height) / 2U) : y;
    if (ty >= y + 2U) ty -= 2U;
    else ty = y;
    draw_text_aa_impl(tx, ty, label, pf, txt, y, h, top_col, mid_col, bot_col);
}

static void draw_pill_tab(unsigned x, unsigned y, unsigned w, unsigned h,
                          const char *label, bool active, uint16_t accent_col) {
    draw_pill_tab_ex(x, y, w, h, label, active, false, accent_col);
}

static inline float ui_atan2f(float y, float x) {
    float abs_y = fabsf(y) + 1e-10f;
    float r, angle;
    if (x >= 0.0f) {
        r = (x - abs_y) / (x + abs_y);
        angle = (0.1963f * r * r - 0.9817f) * r + 0.7853982f;
    } else {
        r = (x + abs_y) / (abs_y - x);
        angle = (0.1963f * r * r - 0.9817f) * r + 2.3561945f;
    }
    return (y < 0.0f) ? -angle : angle;
}

static void draw_rotary_knob(unsigned cx, unsigned cy, unsigned r,
                             int val, int min, int max,
                             uint16_t accent_col, uint16_t track_col, uint16_t bg_col) {
    int box = (int)r + 2;
    unsigned box_y = (cy > (unsigned)box) ? (cy - (unsigned)box) : 0U;
    if (!ui_band_overlaps(box_y, (unsigned)(box * 2 + 1))) return;

    int span = max - min;
    float norm = (span > 0) ? ((float)(val - min) / (float)span) : 0.0f;
    if (norm < 0.0f) norm = 0.0f;
    if (norm > 1.0f) norm = 1.0f;

    /* 270 deg sweep: gap at bottom (+45 deg .. +135 deg) */
    const float gap_min = 0.7853982f;  /* +45 deg */
    const float gap_max = 2.3561945f;  /* +135 deg */
    const float sweep   = 4.7123890f;  /* 270 deg */
    float val_rad = gap_max + norm * sweep;
    if (val_rad > 3.1415927f) val_rad -= 6.2831853f;

    float r_out = (float)r;
    float r_in  = r_out - 2.5f;
    float r_cap = r_in - 3.0f;
    float r_mid = (r_out + r_in) * 0.5f;
    /* End-dot positions spaced ~1.5px inside the bottom gap from each ring end */
    float d1x = sinf((gap_max - 0.16f) + 1.57079633f) * r_mid, d1y = sinf(gap_max - 0.16f) * r_mid;
    float d2x = sinf((gap_min + 0.16f) + 1.57079633f) * r_mid, d2y = sinf(gap_min + 0.16f) * r_mid;
    const float dot_r = 1.25f;

    float pc = sinf(val_rad + 1.57079633f);
    float ps = sinf(val_rad);
    float p_len = r_cap - 1.0f;
    float p_x2 = pc * p_len;
    float p_y2 = ps * p_len;
    float p_x1 = pc * 3.0f;
    float p_y1 = ps * 3.0f;
    float seg_dx = p_x2 - p_x1;
    float seg_dy = p_y2 - p_y1;
    float seg_len2 = seg_dx * seg_dx + seg_dy * seg_dy;

    int dy_start = -box;
    int dy_end   = box;
    if ((int)cy + dy_start < (int)ui_clip_top) dy_start = (int)ui_clip_top - (int)cy;
    if ((int)cy + dy_end   >= (int)ui_clip_bot) dy_end = (int)ui_clip_bot - 1 - (int)cy;
    float max_r2 = (r_out + 1.0f) * (r_out + 1.0f);
    float r_cap_in2  = (r_cap - 0.6f) * (r_cap - 0.6f);
    float r_cap_out2 = (r_cap + 0.6f) * (r_cap + 0.6f);
    float r_ring_in2 = (r_in - 0.6f) * (r_in - 0.6f);
    float r_ring_out2 = (r_out + 0.6f) * (r_out + 0.6f);
    float dot_out2 = (dot_r + 0.6f) * (dot_r + 0.6f);

    for (int dy = dy_start; dy <= dy_end; dy++) {
        int py = (int)cy + dy;
        if (py < 0 || py >= 240) continue;
        float cap_ty = ((float)dy + r_cap) / (2.0f * r_cap);
        if (cap_ty < 0.0f) cap_ty = 0.0f;
        if (cap_ty > 1.0f) cap_ty = 1.0f;
        const uint16_t cap_top = 0x7BCF; /* Highlighted 0x5268 */
        const uint16_t cap_mid = 0x5268;
        const uint16_t cap_bot = 0x3186; /* Softer 3D shadow */
        uint16_t cap_row_col = (cap_ty < 0.5f)
            ? blend565(cap_top, cap_mid, cap_ty * 2.0f)
            : blend565(cap_mid, cap_bot, (cap_ty - 0.5f) * 2.0f);
        for (int dx = -box; dx <= box; dx++) {
            int px = (int)cx + dx;
            if (px < 0 || px >= 240) continue;

            float fdx = (float)dx;
            float fdy = (float)dy;
            float d2 = fdx * fdx + fdy * fdy;
            if (d2 > max_r2) continue;

            uint16_t col = bg_col;
            bool touched = false;

            /* Inner knob cap with 3D vertical gradient */
            if (d2 <= r_cap_out2) {
                if (d2 <= r_cap_in2) {
                    col = cap_row_col;
                    touched = true;
                } else {
                    float cap_cov = r_cap - sqrtf(d2) + 0.5f;
                    if (cap_cov > 1.0f) cap_cov = 1.0f;
                    if (cap_cov > 0.0f) {
                        col = blend565(bg_col, cap_row_col, cap_cov);
                        touched = true;
                    }
                }
                /* Anti-aliased pointer needle */
                if (seg_len2 > 0.01f) {
                    float u = ((fdx - p_x1) * seg_dx + (fdy - p_y1) * seg_dy) / seg_len2;
                    if (u < 0.0f) u = 0.0f;
                    if (u > 1.0f) u = 1.0f;
                    float ndx = fdx - (p_x1 + u * seg_dx);
                    float ndy = fdy - (p_y1 + u * seg_dy);
                    float nd2 = ndx * ndx + ndy * ndy;
                    if (nd2 < 1.5625f) {
                        float ncov = 1.25f - sqrtf(nd2);
                        if (ncov > 1.0f) ncov = 1.0f;
                        col = blend565(col, 0xFFFF, ncov);
                        touched = true;
                    }
                }
            } else if (d2 >= r_ring_in2 && d2 <= r_ring_out2) {
                /* 270 deg arc ring */
                float d = sqrtf(d2);
                float a = ui_atan2f(fdy, fdx);
                if (a < gap_min || a > gap_max) {
                    float c_out = r_out - d + 0.5f;
                    float c_in  = d - r_in + 0.5f;
                    float rcov = (c_out < c_in) ? c_out : c_in;
                    if (rcov > 1.0f) rcov = 1.0f;
                    if (rcov > 0.0f) {
                        float rel = a - gap_max;
                        if (rel < 0.0f) rel += 6.2831853f;
                        float t = rel / sweep;
                        uint16_t arc_col = (t <= norm) ? accent_col : track_col;
                        col = blend565(col, arc_col, rcov);
                        touched = true;
                    }
                }
            }

            /* End dots at both ends of the 270 deg ring */
            float dd1_2 = (fdx - d1x) * (fdx - d1x) + (fdy - d1y) * (fdy - d1y);
            float dd2_2 = (fdx - d2x) * (fdx - d2x) + (fdy - d2y) * (fdy - d2y);
            float dd2 = (dd1_2 < dd2_2) ? dd1_2 : dd2_2;
            if (dd2 <= dot_out2) {
                float dcov = dot_r - sqrtf(dd2) + 0.5f;
                if (dcov > 1.0f) dcov = 1.0f;
                if (dcov > 0.0f) {
                    col = blend565(col, 0x6225, dcov);
                    touched = true;
                }
            }

            if (touched) {
                draw_fill((unsigned)px, (unsigned)py, 1, 1, col);
            }
        }
    }
}

static void draw_staggered_knob_at(unsigned cx, const char *label, int val, int min, int max,
                                   const char *tag, uint16_t ring_col, uint16_t label_col, uint16_t val_col) {
    const uint16_t deck_bg = 0x2945;

    unsigned ring_cy = 183U;
    unsigned label_y = 203U;
    unsigned val_y   = 217U;

    draw_rotary_knob(cx, ring_cy, 18U, val, min, max, ring_col, 0x18E3, deck_bg);

    if (ui_band_overlaps(label_y, font_sg_14.height)) {
        unsigned lw = aa_text_width(&font_sg_14, label);
        int lx = (int)cx - (int)(lw / 2U);
        if (lx < 2) lx = 2;
        if (lx + (int)lw > 238) lx = 238 - (int)lw;
        draw_text_aa((unsigned)lx, label_y, label, &font_sg_14, label_col, deck_bg);
    }

    if (ui_band_overlaps(val_y, font_sg_16.height)) {
        char buf[12];
        if (tag) {
            strncpy(buf, tag, sizeof(buf) - 1);
            buf[sizeof(buf) - 1] = '\0';
        } else {
            int_to_str(buf, val);
        }
        unsigned vw = aa_text_width(&font_sg_16, buf);
        int vx = (int)cx - (int)(vw / 2U);
        if (vx < 2) vx = 2;
        draw_text_aa((unsigned)vx, val_y, buf, &font_sg_16, val_col, deck_bg);
    }
}

static void draw_staggered_knob(unsigned col, const char *label, int val, int min, int max,
                                const char *tag, uint16_t accent_col) {
    static const unsigned col_cx[4] = {27, 89, 151, 213};
    draw_staggered_knob_at(col_cx[col & 3U], label, val, min, max, tag, accent_col, 0xFFFF, accent_col);
}

static void draw_slider(unsigned x, unsigned y, unsigned w, unsigned h,
                        const char *label, int val, int min, int max,
                        bool disabled, const char *tag) {
    if (y == 135 && h == 40) { y = 128; h = 54; }
    else if (y == 130 && h == 40) { y = 126; h = 48; }
    else if (y == 55 && h == 40) { y = 128; h = 54; }

    if (!ui_band_overlaps(y, h)) return;

    draw_fill(x, y, w, h, disabled ? COL_PANEL : COL_PANEL_HI);
    draw_fill(x, y, w, 1, COL_BORDER);
    draw_fill(x, y + h - 1, w, 1, COL_BORDER);

    /* Label */
    if (strlen(label) <= 7) {
        draw_text_7x10(x + 3, y + 3, label, disabled ? COL_DIM : COL_TEXT, 0);
    } else {
        draw_text(x + 3, y + 4, label, 1, disabled ? COL_DIM : COL_TEXT, 0);
    }

    if (disabled) {
        if (tag) draw_text(x + 3, y + 24, tag, 1, COL_DIM, 0);
        return;
    }

    /* Bar Track */
    unsigned bar_w = w - 8;
    draw_fill(x + 4, y + 15, bar_w, 8, COL_BG);

    /* Filled Level */
    int span = max - min;
    if (span > 0) {
        int fill = ((val - min) * (int)bar_w) / span;
        if (fill > (int)bar_w) fill = bar_w;
        if (fill > 0) draw_fill(x + 4, y + 15, (unsigned)fill, 8, COL_ACCENT);
    }

    /* Numeric / Tag Value */
    char buf[12];
    if (tag) {
        strncpy(buf, tag, sizeof(buf)-1);
        buf[sizeof(buf)-1] = '\0';
    } else {
        int_to_str(buf, val);
    }
    unsigned blen = (unsigned)strlen(buf);
    if (blen <= 4) {
        draw_text_11x18_tight(x + 4, y + 26, buf, COL_AMBER, 0);
    } else if (blen <= 7) {
        draw_text_7x10(x + 3, y + 31, buf, COL_AMBER, 0);
    } else {
        draw_text(x + 3, y + 31, buf, 1, COL_AMBER, 0);
    }
}


static void draw_mode_card(unsigned x, unsigned y, unsigned w, unsigned h,
                           const char *label, const char *mode_str, uint16_t val_col) {
    if (y == 135 && h == 40) { y = 128; h = 54; }
    else if (y == 130 && h == 40) { y = 126; h = 48; }
    else if (y == 55 && h == 40) { y = 128; h = 54; }

    if (!ui_band_overlaps(y, h)) return;

    draw_fill(x, y, w, h, COL_PANEL_HI);
    draw_fill(x, y, w, 1, COL_BORDER);
    draw_fill(x, y + h - 1, w, 1, COL_BORDER);
    if (strlen(label) <= 7) {
        draw_text_7x10(x + 3, y + 3, label, COL_TEXT, 0);
    } else {
        draw_text(x + 3, y + 4, label, 1, COL_TEXT, 0);
    }
    unsigned mlen = (unsigned)strlen(mode_str);
    if (mlen <= 4) {
        draw_text_11x18_tight(x + 4, y + 25, mode_str, val_col, 0);
    } else if (mlen <= 7) {
        draw_text_7x10(x + 3, y + 30, mode_str, val_col, 0);
    } else {
        draw_text(x + 3, y + 30, mode_str, 1, val_col, 0);
    }
}

static void render_pulse_wave_bg(unsigned cx, unsigned cy, unsigned w, unsigned h, int duty_idx, uint16_t col, uint16_t bg_col, uint16_t line_col) {
    if (!ui_band_overlaps(cy, h)) return;
    draw_fill(cx, cy, w, h, bg_col);
    draw_fill(cx, cy + h / 2, w, 1, line_col);

    if (duty_idx < 0) duty_idx = 0;
    if (duty_idx > 126) duty_idx = 126;

    unsigned num_cycles = (w >= 100) ? 2 : 1;
    unsigned cw = w / num_cycles;

    /* Margin so outer vertical lines never touch each other */
    int min_m = cw / 14;
    if (min_m < 3) min_m = 3;

    for (unsigned c = 0; c < num_cycles; c++) {
        unsigned x0 = cx + c * cw;
        int high_w = min_m + (duty_idx * (cw - 2 * min_m)) / 126;
        if (high_w < min_m) high_w = min_m;
        if (high_w > (int)cw - min_m) high_w = (int)cw - min_m;

        /* Left edge */
        draw_fill(x0, cy + 3, 2, h - 6, col);
        /* Top rail */
        draw_fill(x0, cy + 3, high_w, 2, col);
        /* Vertical transition */
        draw_fill(x0 + high_w, cy + 3, 2, h - 6, col);
        /* Bottom rail */
        draw_fill(x0 + high_w, cy + h - 4, cw - high_w, 2, col);
        /* Right edge */
        draw_fill(x0 + cw - 2, cy + 3, 2, h - 6, col);
    }
}

static void render_pulse_wave(unsigned cx, unsigned cy, unsigned w, unsigned h, int duty_idx, uint16_t col) {
    render_pulse_wave_bg(cx, cy, w, h, duty_idx, col, COL_BG, COL_DIM);
}

static void render_waveshaper_wave_bg(unsigned cx, unsigned cy, unsigned w, unsigned h, int duty_idx, uint16_t col, uint16_t bg_col, uint16_t line_col) {
    if (!ui_band_overlaps(cy, h)) return;
    draw_fill(cx, cy, w, h, bg_col);
    draw_fill(cx, cy + h / 2, w, 1, line_col);

    if (duty_idx < 0) duty_idx = 0;
    if (duty_idx > 126) duty_idx = 126;

    unsigned num_cycles = (w >= 100) ? 2 : 1;
    unsigned cw = w / num_cycles;

    int min_w = cw / 16;
    if (min_w < 2) min_w = 2;
    int max_w = (cw / 2) - (cw / 7);
    if (max_w < min_w + 1) max_w = min_w + 1;
    int w_px = min_w + (duty_idx * (max_w - min_w)) / 126;

    int min_h = (h - 6) / 14;
    if (min_h < 2) min_h = 2;
    int max_h = ((h - 6) * 4) / 10;
    if (max_h < min_h + 1) max_h = min_h + 1;
    int half_h = min_h + (duty_idx * (max_h - min_h)) / 126;

    int mid_y = cy + h / 2;
    int y_ramp_top = mid_y - half_h;
    int y_ramp_bot = mid_y + half_h;
    int dy_ramp = y_ramp_bot - y_ramp_top;

    for (unsigned c = 0; c < num_cycles; c++) {
        unsigned x0 = cx + c * cw;
        int mid_x = x0 + cw / 2;
        int x_m1 = mid_x - w_px;
        int x_m2 = mid_x + w_px;
        int dx_ramp = x_m2 - x_m1;
        if (dx_ramp < 1) dx_ramp = 1;

        /* Outer "N" left vertical edge */
        draw_fill(x0, cy + 3, 2, h - 6, col);

        /* Main rising ramp section 1 */
        for (int x = x0; x < x_m1; x++) {
            int y = cy + 3 + ((x - (int)x0) * (int)(h - 6)) / (int)cw;
            draw_fill(x, y, 1, 2, col);
        }

        /* Vertical connect at x_m1 */
        int y_main_m1 = cy + 3 + ((x_m1 - (int)x0) * (int)(h - 6)) / (int)cw;
        int y1_start = (y_main_m1 < y_ramp_bot) ? y_main_m1 : y_ramp_bot;
        int y1_end   = (y_main_m1 > y_ramp_bot) ? y_main_m1 : y_ramp_bot;
        draw_fill(x_m1, y1_start, 2, y1_end - y1_start + 1, col);

        /* Inner dynamic backwards "N" */
        for (int x = x_m1; x <= x_m2; x++) {
            int y = y_ramp_bot - ((x - x_m1) * dy_ramp) / dx_ramp;
            draw_fill(x, y, 1, 2, col);
        }

        /* Vertical connect at x_m2 */
        int y_main_m2 = cy + 3 + ((x_m2 - (int)x0) * (int)(h - 6)) / (int)cw;
        int y2_start = (y_main_m2 < y_ramp_top) ? y_main_m2 : y_ramp_top;
        int y2_end   = (y_main_m2 > y_ramp_top) ? y_main_m2 : y_ramp_top;
        draw_fill(x_m2, y2_start, 2, y2_end - y2_start + 1, col);

        /* Main rising ramp section 2 */
        for (int x = x_m2 + 1; x < (int)(x0 + cw - 2); x++) {
            int y = cy + 3 + ((x - (int)x0) * (int)(h - 6)) / (int)cw;
            draw_fill(x, y, 1, 2, col);
        }

        /* Outer "N" right vertical edge */
        draw_fill(x0 + cw - 2, cy + 3, 2, h - 6, col);
    }
}

static void render_waveshaper_wave(unsigned cx, unsigned cy, unsigned w, unsigned h, int duty_idx, uint16_t col) {
    render_waveshaper_wave_bg(cx, cy, w, h, duty_idx, col, COL_BG, COL_DIM);
}

static void render_lfo_sine_graphic(unsigned cx, unsigned cy, unsigned w, unsigned h, int rate_val) {
    if (!ui_band_overlaps(cy, h)) return;
    draw_fill(cx, cy, w, h, COL_BG);
    draw_fill(cx, cy + h / 2, w, 1, COL_DIM);

    if (rate_val < 0) rate_val = 0;
    if (rate_val > 127) rate_val = 127;

    float num_cycles = 1.0f + ((float)rate_val / 127.0f) * 8.0f;
    int amp = ((int)h / 2) - 5;
    int mid_y = cy + h / 2;
    int prev_y = -1;

    for (unsigned i = 0; i < w; i++) {
        float angle = ((float)i / (float)(w - 1)) * (num_cycles * 6.2831853f);
        int y = mid_y - (int)(sinf(angle) * (float)amp);
        if (y < (int)cy + 2) y = cy + 2;
        if (y > (int)(cy + h - 3)) y = cy + h - 3;

        if (prev_y >= 0 && abs(y - prev_y) > 1) {
            int y1 = (prev_y < y) ? prev_y : y;
            int y2 = (prev_y > y) ? prev_y : y;
            draw_fill(cx + i, y1, 2, y2 - y1 + 1, COL_ACCENT);
        } else {
            draw_fill(cx + i, y, 2, 2, COL_ACCENT);
        }
        prev_y = y;
    }
}

static void render_wave_graphic_col(unsigned cx, unsigned cy, unsigned w, unsigned h, int wave, int pw_val,
                                    uint16_t col, uint16_t bg_col, uint16_t line_col) {
    if (!ui_band_overlaps(cy, h)) return;
    if (wave == 0) { /* SAW */
        draw_fill(cx, cy, w, h, bg_col);
        draw_fill(cx, cy + h / 2, w, 1, line_col);
        unsigned cycles = 3;
        unsigned cw = w / cycles;
        for (unsigned c = 0; c < cycles; c++) {
            unsigned x0 = cx + c * cw;
            for (unsigned x = 0; x < cw; x++) {
                int y = cy + h - 4 - (x * (h - 8)) / cw;
                draw_fill(x0 + x, y, 1, 2, col);
            }
            draw_fill(x0 + cw - 1, cy + 4, 1, h - 8, col);
        }
    } else if (wave == 1) { /* PULSE */
        int duty = (pw_val > 0) ? (pw_val - 1) : 63;
        render_pulse_wave_bg(cx, cy, w, h, duty, col, bg_col, line_col);
    } else if (wave == 2) { /* WAVESHAPER */
        /* Accurate OLED waveshaper render at ~mid amount (duty 64) for OSC selection */
        int duty = (pw_val > 0) ? (pw_val - 1) : 64;
        render_waveshaper_wave_bg(cx, cy, w, h, duty, col, bg_col, line_col);
    } else if (wave == 4) { /* TRIANGLE */
        draw_fill(cx, cy, w, h, bg_col);
        draw_fill(cx, cy + h / 2, w, 1, line_col);
        unsigned cycles = 3;
        unsigned cw = w / cycles;
        int top_y = (int)cy + 4;
        int bot_y = (int)cy + (int)h - 5;
        int span  = bot_y - top_y;
        int mid_y = (top_y + bot_y) / 2;
        int prev_y = mid_y;
        for (unsigned c = 0; c < cycles; c++) {
            unsigned x0 = cx + c * cw;
            for (unsigned x = 0; x < cw; x++) {
                float ph = (float)x / (float)cw;
                int y;
                if (ph < 0.25f) y = mid_y - (int)roundf((ph * 4.0f) * (float)(span / 2));
                else if (ph < 0.75f) y = top_y + (int)roundf(((ph - 0.25f) * 2.0f) * (float)span);
                else y = bot_y - (int)roundf(((ph - 0.75f) * 4.0f) * (float)(span / 2));
                int y1 = (prev_y < y) ? prev_y : y;
                int y2 = (prev_y > y) ? prev_y : y;
                draw_fill(x0 + x, (unsigned)y1, 1, (unsigned)(y2 - y1 + 2), col);
                prev_y = y;
            }
        }
    } else { /* NOISE OSC: Tight continuous jagged V and ^ vertical noise waveform */
        draw_fill(cx, cy, w, h, bg_col);
        draw_fill(cx, cy + h / 2, w, 1, line_col);

        int mid_y = cy + h / 2;
        int max_amp = (h / 2) - 4;
        if (max_amp < 4) max_amp = 4;

        uint32_t seed = 0x193a4e5b;
        int prev_y = mid_y;

        for (unsigned x = 0; x < w; x++) {
            seed = seed * 1664525U + 1013904223U;
            uint32_t v1 = seed ^ (seed >> 16);
            seed = seed * 1664525U + 1013904223U;
            uint32_t v2 = seed ^ (seed >> 16);

            float norm = ((float)(int)(v1 & 0x7FFF) - (float)(int)(v2 & 0x7FFF)) / 32767.0f;
            if ((x % 2 == 1) && (norm * norm < 0.25f)) {
                norm = -norm * 1.5f;
            }
            if (norm > 1.0f) norm = 1.0f;
            if (norm < -1.0f) norm = -1.0f;

            int y = mid_y + (int)(norm * (float)max_amp);
            if (y < (int)cy + 2) y = cy + 2;
            if (y > (int)(cy + h - 3)) y = cy + h - 3;

            int y1 = (prev_y < y) ? prev_y : y;
            int y2 = (prev_y > y) ? prev_y : y;
            draw_fill(cx + x, y1, 1, y2 - y1 + 1, COL_AMBER);

            prev_y = y;
        }
    }
}

static void render_wave_graphic(unsigned cx, unsigned cy, unsigned w, unsigned h, int wave, int pw_val) {
    render_wave_graphic_col(cx, cy, w, h, wave, pw_val, COL_ACCENT, COL_BG, COL_DIM);
}

static void render_super_detune_graphic(unsigned cx, unsigned cy, unsigned w, unsigned h, int spread, int osc_cnt) {
    if (!ui_band_overlaps(cy, h)) return;
    const uint16_t va_cyan  = 0x079F;
    const uint16_t va_red   = 0xF228;
    const uint16_t va_amber = 0xFBE0;
    draw_fill(cx, cy, w, h, 0x0841);
    draw_fill(cx, cy + h / 2, w, 1, 0x18E3);

    unsigned center = cx + w / 2;
    unsigned d1 = ((unsigned)spread * (w / 5)) / 127U;
    unsigned d2 = ((unsigned)spread * (w / 2 - 8)) / 127U;

    if (osc_cnt <= 3) {
        if (d2 > 0) {
            draw_fill(center - d2 - 1, cy + 12, 3, h - 24, va_amber);
            draw_fill(center + d2 - 1, cy + 12, 3, h - 24, va_amber);
        }
        draw_fill(center - 2, cy + 4, 4, h - 8, va_red);
    } else if (osc_cnt == 4) {
        if (d2 > 0) {
            draw_fill(center - d2 - 1, cy + 12, 3, h - 24, va_cyan);
            draw_fill(center + d2 - 1, cy + 12, 3, h - 24, va_cyan);
        }
        draw_fill(center - d1 - 1, cy + 6, 3, h - 12, va_amber);
        draw_fill(center + d1 - 1, cy + 6, 3, h - 12, va_amber);
    } else {
        if (d2 > 0) {
            draw_fill(center - d2 - 1, cy + 14, 3, h - 28, va_cyan);
            draw_fill(center + d2 - 1, cy + 14, 3, h - 28, va_cyan);
        }
        if (d1 > 0) {
            draw_fill(center - d1 - 1, cy + 8, 3, h - 16, va_amber);
            draw_fill(center + d1 - 1, cy + 8, 3, h - 16, va_amber);
        }
        draw_fill(center - 2, cy + 4, 4, h - 8, va_red);
    }
}

static void draw_fm_op_box(unsigned x, unsigned y, unsigned w, unsigned h, const char *lbl, uint16_t fill_col) {
    draw_fill(x, y, w, h, fill_col);
    unsigned tw = aa_text_width(&font_jb_11, lbl);
    draw_text_aa(x + (w > tw ? (w - tw) / 2U : 1U), y + (h > 13U ? (h - 13U) / 2U : 0U), lbl, &font_jb_11, 0x0000, fill_col);
}

static void draw_fm_fb_loop(unsigned x, unsigned y, unsigned bw, unsigned bh, bool on_left, uint16_t fb_col) {
    unsigned top_y = (y >= 6U) ? (y - 5U) : 0U;
    unsigned mid_x = x + bw / 2U;
    if (on_left) {
        unsigned lx = (x >= 7U) ? (x - 6U) : 0U;
        draw_fill(lx, y + bh / 2U, x - lx, 2U, fb_col);
        draw_fill(lx, top_y, 2U, (y + bh / 2U) - top_y + 2U, fb_col);
        draw_fill(lx, top_y, mid_x - lx + 2U, 2U, fb_col);
        draw_fill(mid_x, top_y, 2U, y - top_y, fb_col);
    } else {
        unsigned rx = x + bw + 5U;
        draw_fill(x + bw, y + bh / 2U, 6U, 2U, fb_col);
        draw_fill(rx, top_y, 2U, (y + bh / 2U) - top_y + 2U, fb_col);
        draw_fill(mid_x, top_y, rx - mid_x + 2U, 2U, fb_col);
        draw_fill(mid_x, top_y, 2U, y - top_y, fb_col);
    }
}

static uint16_t fm_ratio_node_color(int ratio) {
    if (ratio == 0) return 0x079F; /* Cyan */
    if (ratio > 0) {
        if (ratio >= 63) return 0xF228; /* Red */
        float t = (float)ratio / 63.0f;
        if (t < 0.25f) return blend565(0x079F, 0x2FE6, t * 4.0f);          /* Cyan -> Green */
        if (t < 0.50f) return blend565(0x2FE6, 0xFFE0, (t - 0.25f) * 4.0f); /* Green -> Yellow */
        if (t < 0.75f) return blend565(0xFFE0, 0xFBE0, (t - 0.50f) * 4.0f); /* Yellow -> Orange */
        return blend565(0xFBE0, 0xF228, (t - 0.75f) * 4.0f);                /* Orange -> Red */
    }
    int mag = -ratio;
    if (mag >= 63) return 0xF99F; /* Magenta */
    float t = (float)mag / 63.0f;
    if (t < (1.0f / 3.0f)) return blend565(0x079F, 0x2C9F, t * 3.0f);              /* Cyan -> Blue */
    if (t < (2.0f / 3.0f)) return blend565(0x2C9F, 0x9A9F, (t - 1.0f / 3.0f) * 3.0f); /* Blue -> Violet */
    return blend565(0x9A9F, 0xF99F, (t - 2.0f / 3.0f) * 3.0f);                    /* Violet -> Magenta */
}

static void render_fm_alg_diagram(unsigned cx, unsigned cy, unsigned w, unsigned h, int tmpl,
                                  int idx_val, int fb_val, int ratio_val) {
    if (!ui_band_overlaps(cy, h)) return;
    /* Map tmpl 0..5 -> alg: 0:E-PIANO(7), 1:BASS(2), 2:BELLS(1), 3:ORGAN(8), 4:BRASS(4), 5:CUSTOM(1) */
    static const uint8_t tmpl_algs[6] = {7, 2, 1, 8, 4, 1};
    uint8_t alg = tmpl_algs[(tmpl >= 0 && tmpl < 6) ? tmpl : 0];
    float idx_t = (float)clamp_val(idx_val, 0, 127) / 127.0f;
    float fb_t  = (float)clamp_val(fb_val,  0, 127) / 127.0f;
    const uint16_t line   = blend565(0x20CB, 0xFFFF, idx_t);
    const uint16_t fb_col = blend565(0x4088, 0xFFFF, fb_t);
    const uint16_t outc   = 0xFFFF;
    const uint16_t op1_col = 0x079F;
    const uint16_t mod_col = fm_ratio_node_color(ratio_val);
    const unsigned bw = 24U, bh = 15U;

    if (alg == 7) {
        /* (4 -> 3) + (2 -> 1) */
        unsigned lx = cx + 16U, rx = cx + w - 16U - bw;
        unsigned ty = cy + 10U, by = cy + 40U;
        draw_fm_fb_loop(lx, ty, bw, bh, true, fb_col);
        draw_fm_op_box(lx, ty, bw, bh, "4", mod_col);
        draw_fm_op_box(rx, ty, bw, bh, "2", mod_col);
        draw_fill(lx + bw / 2U, ty + bh, 2U, by - (ty + bh), line);
        draw_fill(rx + bw / 2U, ty + bh, 2U, by - (ty + bh), line);
        draw_fm_op_box(lx, by, bw, bh, "3", mod_col);
        draw_fm_op_box(rx, by, bw, bh, "1", op1_col);
        draw_fill(lx + bw / 2U, by + bh, 2U, 10U, outc);
        draw_fill(rx + bw / 2U, by + bh, 2U, 10U, outc);
        draw_fill(lx + bw / 2U, by + bh + 9U, (rx - lx) + 2U, 2U, outc);
    } else if (alg == 2) {
        /* (4 + 3) -> 2 -> 1 */
        unsigned lx = cx + 16U, rx = cx + w - 16U - bw, mx = cx + (w - bw) / 2U;
        unsigned y0 = cy + 8U, y1 = cy + 33U, y2 = cy + 58U;
        draw_fm_fb_loop(lx, y0, bw, bh, true, fb_col);
        draw_fm_op_box(lx, y0, bw, bh, "4", mod_col);
        draw_fm_op_box(rx, y0, bw, bh, "3", mod_col);
        draw_fill(lx + bw / 2U, y0 + bh, 2U, 5U, line);
        draw_fill(rx + bw / 2U, y0 + bh, 2U, 5U, line);
        draw_fill(lx + bw / 2U, y0 + bh + 4U, (rx - lx) + 2U, 2U, line);
        draw_fill(mx + bw / 2U, y0 + bh + 5U, 2U, y1 - (y0 + bh + 5U), line);
        draw_fm_op_box(mx, y1, bw, bh, "2", mod_col);
        draw_fill(mx + bw / 2U, y1 + bh, 2U, y2 - (y1 + bh), line);
        draw_fm_op_box(mx, y2, bw, bh, "1", op1_col);
        draw_fill(mx + bw / 2U, y2 + bh, 2U, 8U, outc);
    } else if (alg == 4) {
        /* 4 -> (3 + 2) -> 1 */
        unsigned lx = cx + 16U, rx = cx + w - 16U - bw, mx = cx + (w - bw) / 2U;
        unsigned y0 = cy + 8U, y1 = cy + 33U, y2 = cy + 58U;
        draw_fm_fb_loop(mx, y0, bw, bh, false, fb_col);
        draw_fm_op_box(mx, y0, bw, bh, "4", mod_col);
        draw_fill(mx + bw / 2U, y0 + bh, 2U, 5U, line);
        draw_fill(lx + bw / 2U, y0 + bh + 4U, (rx - lx) + 2U, 2U, line);
        draw_fill(lx + bw / 2U, y0 + bh + 5U, 2U, y1 - (y0 + bh + 5U), line);
        draw_fill(rx + bw / 2U, y0 + bh + 5U, 2U, y1 - (y0 + bh + 5U), line);
        draw_fm_op_box(lx, y1, bw, bh, "3", mod_col);
        draw_fm_op_box(rx, y1, bw, bh, "2", mod_col);
        draw_fill(lx + bw / 2U, y1 + bh, 2U, 5U, line);
        draw_fill(rx + bw / 2U, y1 + bh, 2U, 5U, line);
        draw_fill(lx + bw / 2U, y1 + bh + 4U, (rx - lx) + 2U, 2U, line);
        draw_fill(mx + bw / 2U, y1 + bh + 5U, 2U, y2 - (y1 + bh + 5U), line);
        draw_fm_op_box(mx, y2, bw, bh, "1", op1_col);
        draw_fill(mx + bw / 2U, y2 + bh, 2U, 8U, outc);
    } else if (alg == 8) {
        /* 4 + 3 + 2 + 1 (parallel carriers) */
        unsigned lx = cx + 16U, rx = cx + w - 16U - bw;
        unsigned ty = cy + 12U, by = cy + 42U;
        draw_fm_fb_loop(lx, ty, bw, bh, true, fb_col);
        draw_fm_op_box(lx, ty, bw, bh, "4", mod_col);
        draw_fm_op_box(rx, ty, bw, bh, "3", mod_col);
        draw_fm_op_box(lx, by, bw, bh, "2", mod_col);
        draw_fm_op_box(rx, by, bw, bh, "1", op1_col);
        draw_fill(lx + bw / 2U, ty + bh, 2U, 11U, outc);
        draw_fill(rx + bw / 2U, ty + bh, 2U, 11U, outc);
        draw_fill(lx + bw / 2U, by + bh, 2U, 11U, outc);
        draw_fill(rx + bw / 2U, by + bh, 2U, 11U, outc);
        draw_fill(lx + bw / 2U, ty + bh + 10U, (rx - lx) + 2U, 2U, outc);
        draw_fill(lx + bw / 2U, by + bh + 10U, (rx - lx) + 2U, 2U, outc);
    } else {
        /* alg 1: 4 -> 3 -> 2 -> 1 (snake 2x2) */
        unsigned lx = cx + 16U, rx = cx + w - 16U - bw;
        unsigned ty = cy + 12U, by = cy + 42U;
        draw_fm_fb_loop(lx, ty, bw, bh, true, fb_col);
        draw_fm_op_box(lx, ty, bw, bh, "4", mod_col);
        draw_fill(lx + bw, ty + bh / 2U, rx - (lx + bw), 2U, line);
        draw_fm_op_box(rx, ty, bw, bh, "3", mod_col);
        draw_fill(rx + bw / 2U, ty + bh, 2U, by - (ty + bh), line);
        draw_fm_op_box(rx, by, bw, bh, "2", mod_col);
        draw_fill(lx + bw, by + bh / 2U, rx - (lx + bw), 2U, line);
        draw_fm_op_box(lx, by, bw, bh, "1", op1_col);
        draw_fill(lx + bw / 2U, by + bh, 2U, 10U, outc);
    }
}

static void render_voice_routing_graphic(unsigned cx, unsigned cy, unsigned w, unsigned h,
                                         int is_legato, int is_para) {
    if (!ui_band_overlaps(cy, h)) return;
    const uint16_t va_cyan  = 0x079F;
    const uint16_t va_amber = 0xFBE0;
    const uint16_t va_blue  = 0x539B;
    const uint16_t va_red   = 0xF228;
    const uint16_t bg_col   = 0x0841;

    draw_fill(cx, cy, w, h, bg_col);
    draw_fill(cx, cy, w, 1, 0x3186);

    /* Top header bar inside focal box: Voice mode + Trigger envelope icon */
    int max_v = latched_max_voices;
    if (max_v < 1) max_v = 1;
    if (max_v > 6) max_v = 6;
    char v_str[20];
    snprintf(v_str, sizeof(v_str), is_para ? "VOICE: PARA (%d)" : "VOICE: POLY (%d)", max_v);
    draw_text_aa(cx + 8U, cy + 4U, v_str, &font_jb_11, is_para ? va_amber : va_cyan, bg_col);

    const char *r_str = is_legato ? "LEGATO" : "MULTI";
    uint16_t r_col = is_legato ? va_red : va_blue;
    unsigned rw = aa_text_width(&font_jb_11, r_str);
    unsigned rx = cx + w - 8U - rw;
    draw_text_aa(rx, cy + 4U, r_str, &font_jb_11, r_col, bg_col);

    /* Mini 2-note trigger icon to the left of MULTI/LEGATO */
    unsigned ix = rx - 28U;
    unsigned iy = cy + 6U;
    if (is_legato) {
        for (unsigned k = 0; k < 5U; k++) draw_fill(ix + k, iy + 9U - k * 2U, 1, 2, r_col);
        draw_fill(ix + 5U, iy + 1U, 14U, 2, r_col);
        for (unsigned k = 0; k < 5U; k++) draw_fill(ix + 19U + k, iy + 1U + k * 2U, 1, 2, r_col);
    } else {
        for (unsigned n = 0; n < 2U; n++) {
            unsigned nx = ix + n * 12U;
            for (unsigned k = 0; k < 4U; k++) draw_fill(nx + k, iy + 9U - k * 2U, 1, 2, r_col);
            draw_fill(nx + 4U, iy + 2U, 3U, 2, r_col);
            for (unsigned k = 0; k < 4U; k++) draw_fill(nx + 7U + k, iy + 2U + k * 2U, 1, 2, r_col);
        }
    }

    draw_fill(cx + 4U, cy + 21U, w - 8U, 1, 0x18E3);

    /* Dynamic voice signal flow diagram */
    if (!is_para) {
        /* POLY (max_v): independent OSC -> FLT -> AMP lanes, vertically centered */
        unsigned total_h = (unsigned)max_v * 14U - 3U;
        unsigned start_y = cy + 24U + ((88U > total_h) ? (88U - total_h) / 2U : 0U);
        for (unsigned i = 0; i < (unsigned)max_v; i++) {
            unsigned ry = start_y + i * 14U;
            char vtag[4];
            vtag[0] = 'V';
            vtag[1] = (char)('1' + i);
            vtag[2] = '\0';
            draw_fill(cx + 10U, ry, 28U, 11U, 0x18E3);
            draw_text_aa(cx + 17U, ry, vtag, &font_jb_11, 0xFFFF, 0x18E3);
            draw_fill(cx + 38U, ry + 5U, 18U, 1U, va_blue);

            draw_fill(cx + 56U, ry, 58U, 11U, 0x10A4);
            draw_fill(cx + 56U, ry, 2U, 11U, va_cyan);
            draw_text_aa(cx + 68U, ry, "FILTER", &font_jb_11, va_cyan, 0x10A4);
            draw_fill(cx + 114U, ry + 5U, 18U, 1U, va_blue);

            draw_fill(cx + 132U, ry, 82U, 11U, 0x10A4);
            draw_fill(cx + 132U, ry, 2U, 11U, va_blue);
            draw_text_aa(cx + 148U, ry, "AMP + EG", &font_jb_11, va_blue, 0x10A4);
        }
    } else {
        /* PARA (6): 6 OSCs merging into 1 shared FILTER + EG block */
        for (unsigned i = 0; i < 6U; i++) {
            unsigned ry = cy + 26U + i * 14U;
            char otag[4];
            otag[0] = 'O';
            otag[1] = (char)('1' + i);
            otag[2] = '\0';
            draw_fill(cx + 10U, ry, 34U, 11U, 0x18E3);
            draw_text_aa(cx + 19U, ry, otag, &font_jb_11, va_amber, 0x18E3);
            draw_fill(cx + 44U, ry + 5U, 36U, 1U, va_amber);
        }
        /* Vertical collector bus merging all 6 oscillators */
        draw_fill(cx + 80U, cy + 31U, 2U, 71U, va_amber);
        draw_fill(cx + 82U, cy + 66U, 22U, 2U, va_amber);

        /* Shared Filter + EG destination block */
        draw_fill(cx + 104U, cy + 34U, 110U, 66U, 0x18E3);
        draw_fill(cx + 104U, cy + 34U, 3U, 66U, va_amber);
        draw_text_aa(cx + 118U, cy + 44U, "SHARED", &font_sg_14, 0xFFFF, 0x18E3);
        draw_text_aa(cx + 118U, cy + 61U, "FILTER + EG", &font_jb_11, va_amber, 0x18E3);
        draw_text_aa(cx + 118U, cy + 77U, "PARAPHONIC", &font_jb_11, 0x9CF3, 0x18E3);
    }
}

static void render_detune_graphic(unsigned cx, unsigned cy, unsigned w, unsigned h, int detune) {
    if (!ui_band_overlaps(cy, h)) return;
    draw_fill(cx, cy, w, h, COL_BG);
    draw_fill(cx, cy + h / 2, w, 1, COL_DIM);

    unsigned center = cx + w / 2;
    unsigned spread = (detune * (w / 3)) / 127;

    draw_fill(center, cy + 4, 2, h - 8, COL_ACCENT);
    if (spread > 0) {
        draw_fill(center - spread, cy + 8, 2, h - 16, COL_AMBER);
        draw_fill(center + spread, cy + 8, 2, h - 16, COL_AMBER);
    }
}

static void render_spread_graphic(unsigned cx, unsigned cy, unsigned w, unsigned h, int spread) {
    if (!ui_band_overlaps(cy, h)) return;
    draw_fill(cx, cy, w, h, COL_BG);
    draw_fill(cx, cy + h / 2, w, 1, COL_DIM);

    unsigned center = cx + w / 2;
    unsigned d1 = (spread * (w / 5)) / 127;
    unsigned d2 = (spread * (w / 2 - 4)) / 127;

    draw_fill(center, cy + 4, 2, h - 8, COL_ACCENT);
    draw_fill(center - d1, cy + 8, 2, h - 16, COL_AMBER);
    draw_fill(center + d1, cy + 8, 2, h - 16, COL_AMBER);
    draw_fill(center - d2, cy + 12, 2, h - 24, COL_PURPLE);
    draw_fill(center + d2, cy + 12, 2, h - 24, COL_PURPLE);
}


static void render_filter_curve(unsigned cx, unsigned cy, unsigned w, unsigned h, int type, int cutoff, int reso) {
    if (!ui_band_overlaps(cy, h)) return;
    draw_fill(cx, cy, w, h, COL_BG);
    draw_fill(cx, cy, w, 1, COL_BORDER);
    draw_fill(cx, cy + h - 1, w, 1, COL_BORDER);

    /* Frequency Grid Lines (at approx 100Hz, 1kHz, 5kHz) */
    unsigned grid1 = cx + (w * 25) / 100;
    unsigned grid2 = cx + (w * 55) / 100;
    unsigned grid3 = cx + (w * 80) / 100;
    for (unsigned y = cy + 16; y < cy + h - 14; y += 4) {
        draw_fill(grid1, y, 1, 2, COL_DIM);
        draw_fill(grid2, y, 1, 2, COL_DIM);
        draw_fill(grid3, y, 1, 2, COL_DIM);
    }
    draw_text(cx + 4, cy + h - 11, "20Hz", 1, COL_DIM, COL_BG);
    draw_text(grid2 - 12, cy + h - 11, "1kHz", 1, COL_DIM, COL_BG);
    draw_text(cx + w - 32, cy + h - 11, "16kHz", 1, COL_DIM, COL_BG);

    int floor_y = cy + h - 14;   /* Y = 111 */
    int base_y  = cy + 28;       /* Y = 78 (Passband baseline) */
    int reso_max = 10;           /* Max reso peak lifts up to Y = 68, safely below header text at Y=54..61 */

    if (type == 0) { /* OFF -> Flat Line Across Passband with BYPASS indicator */
        draw_fill(cx + 4, base_y, w - 8, 2, COL_DIM);
        draw_text(cx + w / 2 - 18, base_y + 12, "BYPASS", 1, COL_DIM, COL_BG);
        return;
    }

    int cut_x = cx + 8 + (cutoff * (int)(w - 24)) / 127;
    int reso_h = (reso * reso_max) / 127;
    int prev_py = base_y;

    for (unsigned x = 0; x < w - 12; x++) {
        int px = cx + 6 + x;
        int py = floor_y;

        if (type == 1 || type == 3) { /* LowPass (12dB or 24dB) */
            if (px < cut_x - 14) {
                py = base_y;
            } else if (px < cut_x) {
                int ratio = (px - (cut_x - 14));
                py = base_y - (ratio * reso_h) / 14;
            } else {
                int drop = px - cut_x;
                int slope = (type == 3) ? 10 : 16; /* 24dB drops faster than 12dB */
                int drop_y = base_y - reso_h + (drop * drop) / slope;
                py = (drop_y > floor_y) ? floor_y : drop_y;
            }
        } else { /* HighPass */
            if (px > cut_x + 14) {
                py = base_y;
            } else if (px > cut_x) {
                int ratio = ((cut_x + 14) - px);
                py = base_y - (ratio * reso_h) / 14;
            } else {
                int drop = cut_x - px;
                int slope = (type == 4) ? 10 : 16;
                int drop_y = base_y - reso_h + (drop * drop) / slope;
                py = (drop_y > floor_y) ? floor_y : drop_y;
            }
        }

        /* Clamp py to safe viewport */
        if (py < (int)cy + 17) py = cy + 17;
        if (py > floor_y) py = floor_y;

        if (x == 0) prev_py = py;
        int y_min = (py < prev_py) ? py : prev_py;
        int y_max = (py > prev_py) ? py : prev_py;
        draw_fill(px, y_min, 1, y_max - y_min + 2, COL_ACCENT);
        prev_py = py;

        /* Subtle amber marker column under cutoff point */
        if (px == cut_x) {
            draw_fill(px, py, 2, floor_y - py, COL_AMBER);
        }
    }
}

static void render_filter2_curve(unsigned cx, unsigned cy, unsigned w, unsigned h, int type, int cutoff, int reso) {
    if (!ui_band_overlaps(cy, h)) return;
    draw_fill(cx, cy, w, h, COL_BG);
    draw_fill(cx, cy, w, 1, COL_BORDER);
    draw_fill(cx, cy + h - 1, w, 1, COL_BORDER);

    /* Frequency Grid Lines */
    unsigned grid1 = cx + (w * 25) / 100;
    unsigned grid2 = cx + (w * 55) / 100;
    unsigned grid3 = cx + (w * 80) / 100;
    for (unsigned y = cy + 16; y < cy + h - 14; y += 4) {
        draw_fill(grid1, y, 1, 2, COL_DIM);
        draw_fill(grid2, y, 1, 2, COL_DIM);
        draw_fill(grid3, y, 1, 2, COL_DIM);
    }
    draw_text(cx + 4, cy + h - 11, "20Hz", 1, COL_DIM, COL_BG);
    draw_text(grid2 - 12, cy + h - 11, "1kHz", 1, COL_DIM, COL_BG);
    draw_text(cx + w - 32, cy + h - 11, "16kHz", 1, COL_DIM, COL_BG);

    int floor_y = cy + h - 14;
    int base_y  = cy + 28;
    int reso_max = 12;

    if (type == 0) {
        draw_fill(cx + 4, base_y, w - 8, 2, COL_DIM);
        draw_text(cx + w / 2 - 18, base_y + 12, "BYPASS", 1, COL_DIM, COL_BG);
        return;
    }

    int cut_x = cx + 8 + (cutoff * (int)(w - 24)) / 127;
    int reso_h = (reso * reso_max) / 127;

    for (unsigned x = 0; x < w - 12; x++) {
        int px = cx + 6 + x;
        int py = floor_y;

        if (type == 1) { /* LP 12 */
            if (px < cut_x - 14) {
                py = base_y;
            } else if (px < cut_x) {
                int ratio = (px - (cut_x - 14));
                py = base_y - (ratio * reso_h) / 14;
            } else {
                int drop = px - cut_x;
                int drop_y = base_y - reso_h + (drop * drop) / 16;
                py = (drop_y > floor_y) ? floor_y : drop_y;
            }
        } else if (type == 2) { /* HP 12 */
            if (px > cut_x + 14) {
                py = base_y;
            } else if (px > cut_x) {
                int ratio = ((cut_x + 14) - px);
                py = base_y - (ratio * reso_h) / 14;
            } else {
                int drop = cut_x - px;
                int drop_y = base_y - reso_h + (drop * drop) / 16;
                py = (drop_y > floor_y) ? floor_y : drop_y;
            }
        } else if (type == 3) { /* BP 12 (Peak centered at cut_x) */
            int dist = abs((int)px - cut_x);
            int peak_y = base_y - reso_h;
            int drop_y = peak_y + (dist * dist) / 12;
            py = (drop_y > floor_y) ? floor_y : drop_y;
        } else if (type == 4) { /* NOTCH (Dip at cut_x) */
            int dist = abs((int)px - cut_x);
            if (dist < 18) {
                int dip = 18 - dist;
                int dip_y = base_y + (dip * (floor_y - base_y)) / 18;
                py = (dip_y > floor_y) ? floor_y : dip_y;
            } else {
                py = base_y;
            }
        }

        draw_fill(px, py, 1, 2, COL_ACCENT);
    }
}

static inline float ui_fast_tanh(float x) {
    if (x < -3.0f) return -1.0f;
    if (x > 3.0f) return 1.0f;
    return x * (27.0f + x * x) / (27.0f + 9.0f * x * x);
}

static void render_drive_curve(unsigned cx, unsigned cy, unsigned w, unsigned h, int curve, int amt) {
    if (!ui_band_overlaps(cy, h)) return;
    draw_fill(cx, cy, w, h, COL_BG);
    draw_fill(cx, cy, w, 1, COL_BORDER);
    draw_fill(cx, cy + h - 1, w, 1, COL_BORDER);

    /* Center Axes */
    int mid_x = cx + w / 2;
    int mid_y = cy + h / 2;
    for (unsigned x = cx + 8; x < cx + w - 8; x += 4) {
        draw_fill(x, mid_y, 2, 1, COL_DIM);
    }
    for (unsigned y = cy + 10; y < cy + h - 10; y += 4) {
        draw_fill(mid_x, y, 1, 2, COL_DIM);
    }

    draw_text(cx + 6, cy + 6, "-IN", 1, COL_DIM, COL_BG);
    draw_text(cx + w - 24, cy + h - 14, "+IN", 1, COL_DIM, COL_BG);

    if (curve == 0 || amt == 0) {
        /* Bypassed: Linear Diagonal */
        for (unsigned i = 0; i < w - 24; i++) {
            int px = cx + 12 + i;
            int py = (cy + h - 12) - (i * (h - 24)) / (w - 24);
            draw_fill(px, py, 1, 2, COL_DIM);
        }
        draw_text(mid_x - 18, mid_y + 12, "BYPASS", 1, COL_DIM, COL_BG);
        return;
    }

    float gain = 1.0f + ((float)amt / 127.0f) * 7.0f;
    float makeup = 1.0f / sqrtf(sqrtf(gain));
    float y_scale = (float)(h - 24) * 0.5f;

    for (unsigned i = 0; i < w - 24; i++) {
        int px = cx + 12 + i;
        float norm_x = ((float)i / (float)(w - 24)) * 2.0f - 1.0f;
        float in_val = norm_x * gain;
        float norm_y = norm_x;

        if (curve == 1) { // TANH
            norm_y = ui_fast_tanh(in_val) * makeup;
        } else if (curve == 2) { // DIODE
            if (in_val > 0.0f) {
                norm_y = (in_val / (1.0f + in_val)) * (makeup * 1.4f);
            } else {
                norm_y = (in_val / (1.0f + fabsf(in_val * 0.5f))) * (makeup * 1.4f);
            }
        } else if (curve == 3) { // SINE FOLD
            norm_y = sinf(in_val * 0.785398f) * makeup;
        } else if (curve == 4) { // MOOG FB
            float fb_in = in_val * 1.35f;
            norm_y = ui_fast_tanh(fb_in + 0.35f * sinf(in_val * 1.8f)) * (makeup * 1.25f);
        }

        if (flt_fm_amt > 0) {
            float fm_ripple = sinf(norm_x * 20.0f) * (((float)flt_fm_amt / 127.0f) * 0.12f);
            norm_y += fm_ripple;
        }

        if (norm_y > 1.0f) norm_y = 1.0f;
        if (norm_y < -1.0f) norm_y = -1.0f;

        int py = mid_y - (int)(norm_y * y_scale);
        if (py < (int)cy + 4) py = cy + 4;
        if (py > (int)(cy + h - 6)) py = cy + h - 6;

        draw_fill(px, py, 1, 2, COL_AMBER);
    }
}

static void render_key_track_graphic(unsigned cx, unsigned cy, unsigned w, unsigned h, int sw, int dep, int exp_val) {
    if (!ui_band_overlaps(cy, h)) return;
    draw_fill(cx, cy, w, h, COL_BG);
    draw_fill(cx, cy, w, 1, COL_BORDER);
    draw_fill(cx, cy + h - 1, w, 1, COL_BORDER);

    /* Octave Key Markers along bottom */
    const char* octs[] = {"C1", "C2", "C3", "C4", "C5", "C6", "C7"};
    for (int i = 0; i < 7; i++) {
        unsigned ox = cx + 8 + (i * (w - 24)) / 6;
        for (unsigned y = cy + 16; y < cy + h - 14; y += 4) {
            draw_fill(ox, y, 1, 2, COL_DIM);
        }
        draw_text(ox - 6, cy + h - 11, octs[i], 1, (i == 3) ? COL_AMBER : COL_DIM, COL_BG);
    }

    /* Header text */
    draw_text(cx + 6, cy + 4, "KEY TRACK", 1, COL_AMBER, COL_BG);

    int curve_val = exp_val - 64;
    char c_badge[24];
    strcpy(c_badge, "[CURVE: ");
    if (curve_val > 0) {
        strcat(c_badge, "+");
        char cnum[8];
        int_to_str(cnum, curve_val);
        strcat(c_badge, cnum);
    } else {
        char cnum[8];
        int_to_str(cnum, curve_val);
        strcat(c_badge, cnum);
    }
    strcat(c_badge, "]");
    draw_text(cx + 68, cy + 4, c_badge, 1, (curve_val != 0) ? COL_ACCENT : COL_DIM, COL_BG);

    if (sw) {
        draw_text(cx + w - 74, cy + 4, "[TRACK: ON]", 1, COL_GREEN, COL_BG);
    } else {
        draw_text(cx + w - 80, cy + 4, "[TRACK: OFF]", 1, COL_DIM, COL_BG);
    }

    int mid_y = cy + h / 2 - 2;

    if (!sw) {
        /* Flat horizontal response */
        draw_fill(cx + 8, mid_y, w - 16, 2, COL_DIM);
        draw_text(cx + w / 2 - 36, mid_y - 12, "TRACKING OFF", 1, COL_DIM, COL_BG);
        return;
    }

    /* Accurate DSP curve:
       note from 24 (C1) to 96 (C7), center pivot at A4 (69).
       exp_offset = (exp_val - 64) / 64
       exp_weight = 2 ^ ( (note - 69)/36 * exp_offset )
       octaves = (note - 69)/12 * (dep / 64) * exp_weight
    */
    unsigned plot_w = w - 16;
    unsigned x_start = cx + 8;
    int prev_py = mid_y;

    for (unsigned x = 0; x < plot_w; x++) {
        int px = x_start + x;
        float note = 24.0f + ((float)x / (float)(plot_w - 1)) * 72.0f;
        float note_offset = note - 69.0f;
        float exp_offset = ((float)exp_val - 64.0f) / 64.0f;
        float exp_weight = powf(2.0f, (note_offset * (1.0f / 36.0f)) * exp_offset);
        float octaves = (note_offset * (1.0f / 12.0f)) * ((float)dep / 64.0f) * exp_weight;

        int py = mid_y - (int)(octaves * 2.6f);

        if (x == 0) prev_py = py;

        int y_start = prev_py;
        int y_end   = py;
        prev_py = py;

        int y_min = (y_start < y_end) ? y_start : y_end;
        int y_max = (y_start > y_end) ? y_start : y_end;

        /* Clip segment to plot viewport without clamping py into a flat shelf */
        if (y_max < (int)cy + 15 || y_min > (int)(cy + h - 14)) {
            continue;
        }
        if (y_min < (int)cy + 15) y_min = cy + 15;
        if (y_max > (int)(cy + h - 14)) y_max = cy + h - 14;

        draw_fill(px, y_min, 1, y_max - y_min + 2, COL_ACCENT);
    }

    // Pivot marker at note 69 (A4)
    unsigned pivot_x = x_start + (unsigned)((45.0f / 72.0f) * (float)plot_w);
    draw_fill(pivot_x - 1, mid_y - 1, 3, 3, COL_AMBER);
}

static void render_adsr_graphic(unsigned cx, unsigned cy, unsigned w, unsigned h, const char* title, int atk, int dec, int sus, int rel, int eg_depth, const char* extra_badge) {
    if (!ui_band_overlaps(cy, h)) return;
    draw_fill(cx, cy, w, h, COL_BG);
    draw_fill(cx, cy, w, 1, COL_BORDER);
    draw_fill(cx, cy + h - 1, w, 1, COL_BORDER);

    int floor_y = cy + h - 14;
    int top_y   = cy + 17;
    int act_h   = floor_y - top_y;

    if (title && title[0] != '\0') {
        draw_text(cx + 6, cy + 4, title, 1, COL_AMBER, COL_BG);
    }

    /* Segment widths in pixels */
    int a_w = 4 + (atk * 42) / 127;
    int d_w = 4 + (dec * 42) / 127;
    int s_w = 34;
    int r_w = 4 + (rel * 44) / 127;

    int x0 = cx + 10;
    int x1 = x0 + a_w;
    int x2 = x1 + d_w;
    int x3 = x2 + s_w;
    int x4 = x3 + r_w;

    if (extra_badge) {
        draw_text(cx + 64, cy + 4, extra_badge, 1, COL_ACCENT, COL_BG);
    }

    if (!extra_badge) {
        /* Filter EG Depth Badge next to "EG Depth:" at cx + 64 */
        char dep_str[24];
        if (eg_depth > 0) {
            strcpy(dep_str, "[+");
            char dnum[8];
            int_to_str(dnum, eg_depth);
            strcat(dep_str, dnum);
            strcat(dep_str, "]");
            draw_text(cx + 64, cy + 4, dep_str, 1, COL_ACCENT, COL_BG);
        } else if (eg_depth < 0) {
            strcpy(dep_str, "[");
            char dnum[8];
            int_to_str(dnum, eg_depth);
            strcat(dep_str, dnum);
            strcat(dep_str, "]");
            draw_text(cx + 64, cy + 4, dep_str, 1, COL_RED, COL_BG);
            draw_text(cx + w - 75, cy + 4, "[INVERTED]", 1, COL_RED, COL_BG);
        } else {
            draw_text(cx + 64, cy + 4, "[0]", 1, COL_DIM, COL_BG);
        }
    }

    if (eg_depth == 0) {
        /* Flat horizontal baseline when depth is 0 */
        int mid_y = floor_y;
        draw_fill(x0, mid_y, (x4 - x0), 2, COL_DIM);
        draw_fill(x0 - 1, mid_y - 1, 3, 3, COL_TEXT);
        draw_fill(x4 - 1, mid_y - 1, 3, 3, COL_TEXT);
    } else if (eg_depth > 0) {
        /* Normal: Baseline is at bottom (floor_y), peak scaled upwards by depth */
        int abs_dep = eg_depth > 63 ? 63 : eg_depth;
        int peak_span = (abs_dep * act_h) / 63;
        int peak_y = floor_y - peak_span;
        int s_y = floor_y - (sus * peak_span) / 127;

        // Attack: floor_y -> peak_y (upward curve)
        for (int x = 0; x < a_w; x++) {
            int px = x0 + x;
            float t = (float)x / (float)a_w;
            float curve = (t * (2.0f - t));
            int py = floor_y - (int)(curve * peak_span);
            draw_fill(px, py, 1, 2, COL_ACCENT);
        }
        // Decay: peak_y -> s_y (downward curve)
        for (int x = 0; x < d_w; x++) {
            int px = x1 + x;
            float t = (float)x / (float)d_w;
            float curve = t * t;
            int py = peak_y + (int)(curve * (s_y - peak_y));
            draw_fill(px, py, 1, 2, COL_AMBER);
        }
        // Sustain
        draw_fill(x2, s_y, s_w, 2, COL_GREEN);
        // Release: s_y -> floor_y (downward curve)
        int rel_drop = floor_y - s_y;
        for (int x = 0; x < r_w; x++) {
            int px = x3 + x;
            float t = (float)x / (float)r_w;
            float curve = t * t;
            int py = s_y + (int)(curve * rel_drop);
            draw_fill(px, py, 1, 2, COL_PURPLE);
        }
        // Division dots / grab markers matching GUI
        draw_fill(x0 - 1, floor_y - 1, 3, 3, COL_TEXT);
        draw_fill(x1 - 1, peak_y - 1, 4, 4, COL_TEXT);
        draw_fill(x2 - 1, s_y - 1, 4, 4, COL_TEXT);
        draw_fill(x3 - 1, s_y - 1, 4, 4, COL_TEXT);
        draw_fill(x4 - 1, floor_y - 1, 3, 3, COL_TEXT);
    } else {
        /* Inverted: Baseline is at top (top_y), peak plunges downwards */
        int abs_dep = -eg_depth > 63 ? 63 : -eg_depth;
        int peak_span = (abs_dep * act_h) / 63;
        int peak_y = top_y + peak_span;
        int s_y = top_y + (sus * peak_span) / 127;

        // Inverted top baseline guide
        draw_fill(x0, top_y, (x4 - x0), 1, COL_DIM);

        // Attack: top_y -> peak_y (downward plunge)
        for (int x = 0; x < a_w; x++) {
            int px = x0 + x;
            float t = (float)x / (float)a_w;
            float curve = (t * (2.0f - t));
            int py = top_y + (int)(curve * peak_span);
            draw_fill(px, py, 1, 2, COL_RED);
        }
        // Decay: peak_y -> s_y (upward recovery to sustain)
        for (int x = 0; x < d_w; x++) {
            int px = x1 + x;
            float t = (float)x / (float)d_w;
            float curve = t * t;
            int py = peak_y - (int)(curve * (peak_y - s_y));
            draw_fill(px, py, 1, 2, COL_AMBER);
        }
        // Sustain
        draw_fill(x2, s_y, s_w, 2, COL_GREEN);
        // Release: s_y -> top_y (upward return to top baseline)
        int rel_rise = s_y - top_y;
        for (int x = 0; x < r_w; x++) {
            int px = x3 + x;
            float t = (float)x / (float)r_w;
            float curve = t * t;
            int py = s_y - (int)(curve * rel_rise);
            draw_fill(px, py, 1, 2, COL_PURPLE);
        }
        // Division dots / grab markers matching GUI
        draw_fill(x0 - 1, top_y - 1, 3, 3, COL_TEXT);
        draw_fill(x1 - 1, peak_y - 1, 4, 4, COL_RED);
        draw_fill(x2 - 1, s_y - 1, 4, 4, COL_AMBER);
        draw_fill(x3 - 1, s_y - 1, 4, 4, COL_GREEN);
        draw_fill(x4 - 1, top_y - 1, 3, 3, COL_TEXT);
    }

    /* Labels below envelope */
    draw_text(x0 + a_w / 2 - 3, cy + h - 11, "A", 1, (eg_depth < 0) ? COL_RED : COL_ACCENT, COL_BG);
    draw_text(x1 + d_w / 2 - 3, cy + h - 11, "D", 1, COL_AMBER, COL_BG);
    draw_text(x2 + s_w / 2 - 3, cy + h - 11, "S", 1, COL_GREEN, COL_BG);
    draw_text(x3 + r_w / 2 - 3, cy + h - 11, "R", 1, COL_PURPLE, COL_BG);
}

static void render_asr_graphic(unsigned cx, unsigned cy, unsigned w, unsigned h,
                               const char* title, int atk, int sus, int rel, int inv, int des, const char* des_name) {
    if (!ui_band_overlaps(cy, h)) return;
    draw_fill(cx, cy, w, h, COL_BG);
    draw_fill(cx, cy, w, 1, COL_BORDER);
    draw_fill(cx, cy + h - 1, w, 1, COL_BORDER);

    int floor_y = cy + h - 14;
    int top_y   = cy + 17;
    int act_h   = floor_y - top_y;

    if (title && title[0] != '\0') {
        draw_text(cx + 6, cy + 4, title, 1, COL_AMBER, COL_BG);
    }

    /* Segment widths in pixels */
    int a_w = 4 + (atk * 55) / 127;
    int s_w = 48;
    int r_w = 4 + (rel * 55) / 127;

    int x0 = cx + 12;
    int x1 = x0 + a_w;
    int x2 = x1 + s_w;
    int x3 = x2 + r_w;

    /* Sustain level is proportional: 0 is at bottom (floor_y), 127 is at top (top_y) */
    int s_span = (sus * act_h) / 127;
    int s_y = floor_y - s_span;

    if (!inv) {
        /* Normal: starts at bottom baseline, climbs to sustain, holds at sustain, drops to bottom */
        // Attack: floor_y -> s_y (curved upward)
        for (int x = 0; x < a_w; x++) {
            int px = x0 + x;
            float t = (float)x / (float)a_w;
            float curve = t * (2.0f - t);
            int py = floor_y - (int)(curve * s_span);
            draw_fill(px, py, 1, 2, COL_ACCENT);
        }
        // Sustain: horizontal line
        draw_fill(x1, s_y, s_w, 2, COL_GREEN);

        // Release: s_y -> floor_y (decay downward)
        for (int x = 0; x < r_w; x++) {
            int px = x2 + x;
            float t = (float)x / (float)r_w;
            float curve = t * t;
            int py = s_y + (int)(curve * s_span);
            draw_fill(px, py, 1, 2, COL_PURPLE);
        }

        // Glowing nodes
        draw_fill(x0 - 1, floor_y - 1, 3, 3, COL_TEXT);
        draw_fill(x1 - 1, s_y - 1, 4, 4, COL_ACCENT);
        draw_fill(x2 - 1, s_y - 1, 4, 4, COL_GREEN);
        draw_fill(x3 - 1, floor_y - 1, 3, 3, COL_PURPLE);

        draw_text(cx + 52, cy + 4, "[OFF]", 1, COL_DIM, COL_BG);
    } else {
        /* Inverted: starts at top baseline, plunges down to sustain, holds at sustain, climbs back to top */
        draw_fill(x0, top_y, (x3 - x0), 1, COL_DIM);

        int inv_s_y = top_y + (act_h - s_span);

        // Attack: top_y -> inv_s_y (downward plunge)
        for (int x = 0; x < a_w; x++) {
            int px = x0 + x;
            float t = (float)x / (float)a_w;
            float curve = t * (2.0f - t);
            int py = top_y + (int)(curve * (inv_s_y - top_y));
            draw_fill(px, py, 1, 2, COL_RED);
        }
        // Sustain: horizontal line
        draw_fill(x1, inv_s_y, s_w, 2, COL_GREEN);

        // Release: inv_s_y -> top_y (recovery upward)
        int rel_rise = inv_s_y - top_y;
        for (int x = 0; x < r_w; x++) {
            int px = x2 + x;
            float t = (float)x / (float)r_w;
            float curve = t * t;
            int py = inv_s_y - (int)(curve * rel_rise);
            draw_fill(px, py, 1, 2, COL_PURPLE);
        }

        // Glowing nodes
        draw_fill(x0 - 1, top_y - 1, 3, 3, COL_TEXT);
        draw_fill(x1 - 1, inv_s_y - 1, 4, 4, COL_RED);
        draw_fill(x2 - 1, inv_s_y - 1, 4, 4, COL_GREEN);
        draw_fill(x3 - 1, top_y - 1, 3, 3, COL_TEXT);

        draw_text(cx + 52, cy + 4, "[ON]", 1, COL_RED, COL_BG);
    }

    /* Labels below envelope */
    draw_text(x0 + a_w / 2 - 3, cy + h - 11, "A", 1, inv ? COL_RED : COL_ACCENT, COL_BG);
    draw_text(x1 + s_w / 2 - 3, cy + h - 11, "S", 1, COL_GREEN, COL_BG);
    draw_text(x2 + r_w / 2 - 3, cy + h - 11, "R", 1, COL_PURPLE, COL_BG);

    /* Destination badge in bottom right corner of graphic */
    char des_str[24];
    strcpy(des_str, "MOD: ");
    strcat(des_str, des_name);
    draw_text(cx + w - 75, cy + 4, des_str, 1, COL_AMBER, COL_BG);
}

static void render_pitch_eg_graphic(unsigned cx, unsigned cy, unsigned w, unsigned h, int atk, int dec, int sus, int depth, int bend_range) {
    if (!ui_band_overlaps(cy, h)) return;
    draw_fill(cx, cy, w, h, COL_BG);
    draw_fill(cx, cy, w, 1, COL_BORDER);
    draw_fill(cx, cy + h - 1, w, 1, COL_BORDER);

    int floor_y = cy + h - 14;
    int top_y   = cy + 17;
    int act_h   = floor_y - top_y;

    draw_text(cx + 6, cy + 4, "BendRange:", 1, COL_AMBER, COL_BG);

    /* Bend Range Badge */
    char bend_badge[24];
    strcpy(bend_badge, "[+/-");
    char bnum[8];
    int_to_str(bnum, bend_range);
    strcat(bend_badge, bnum);
    strcat(bend_badge, "st]");
    draw_text(cx + 68, cy + 4, bend_badge, 1, COL_ACCENT, COL_BG);

    int a_w = 4 + (atk * 55) / 127;
    int d_w = 4 + (dec * 55) / 127;
    int s_w = 46;

    int x0 = cx + 12;
    int x1 = x0 + a_w;
    int x2 = x1 + d_w;
    int x3 = x2 + s_w;

    if (depth == 0) {
        int mid_y = floor_y;
        draw_fill(x0, mid_y, (x3 - x0), 2, COL_DIM);
        draw_fill(x0 - 1, mid_y - 1, 3, 3, COL_TEXT);
        draw_fill(x3 - 1, mid_y - 1, 3, 3, COL_TEXT);
        draw_text(cx + w - 75, cy + 4, "DEPTH: 0", 1, COL_DIM, COL_BG);
    } else if (depth > 0) {
        int abs_dep = depth > 63 ? 63 : depth;
        int peak_span = (abs_dep * act_h) / 63;
        int peak_y = floor_y - peak_span;
        int s_y = floor_y - (sus * peak_span) / 127;

        for (int x = 0; x < a_w; x++) {
            int px = x0 + x;
            float t = (float)x / (float)a_w;
            float curve = t * (2.0f - t);
            int py = floor_y - (int)(curve * peak_span);
            draw_fill(px, py, 1, 2, COL_ACCENT);
        }
        for (int x = 0; x < d_w; x++) {
            int px = x1 + x;
            float t = (float)x / (float)d_w;
            float curve = t * t;
            int py = peak_y + (int)(curve * (s_y - peak_y));
            draw_fill(px, py, 1, 2, COL_AMBER);
        }
        draw_fill(x2, s_y, s_w, 2, COL_GREEN);

        draw_fill(x0 - 1, floor_y - 1, 3, 3, COL_TEXT);
        draw_fill(x1 - 1, peak_y - 1, 4, 4, COL_ACCENT);
        draw_fill(x2 - 1, s_y - 1, 4, 4, COL_AMBER);
        draw_fill(x3 - 1, s_y - 1, 4, 4, COL_GREEN);

        char dep_str[24];
        strcpy(dep_str, "DEPTH: +");
        char dnum[8];
        int_to_str(dnum, depth);
        strcat(dep_str, dnum);
        draw_text(cx + w - 75, cy + 4, dep_str, 1, COL_ACCENT, COL_BG);
    } else {
        int abs_dep = -depth > 63 ? 63 : -depth;
        int peak_span = (abs_dep * act_h) / 63;
        int peak_y = top_y + peak_span;
        int s_y = top_y + (sus * peak_span) / 127;

        draw_fill(x0, top_y, (x3 - x0), 1, COL_DIM);

        for (int x = 0; x < a_w; x++) {
            int px = x0 + x;
            float t = (float)x / (float)a_w;
            float curve = t * (2.0f - t);
            int py = top_y + (int)(curve * peak_span);
            draw_fill(px, py, 1, 2, COL_RED);
        }
        for (int x = 0; x < d_w; x++) {
            int px = x1 + x;
            float t = (float)x / (float)d_w;
            float curve = t * t;
            int py = peak_y - (int)(curve * (peak_y - s_y));
            draw_fill(px, py, 1, 2, COL_AMBER);
        }
        draw_fill(x2, s_y, s_w, 2, COL_GREEN);

        draw_fill(x0 - 1, top_y - 1, 3, 3, COL_TEXT);
        draw_fill(x1 - 1, peak_y - 1, 4, 4, COL_RED);
        draw_fill(x2 - 1, s_y - 1, 4, 4, COL_AMBER);
        draw_fill(x3 - 1, s_y - 1, 4, 4, COL_GREEN);

        char dep_str[24];
        strcpy(dep_str, "INV: ");
        char dnum[8];
        int_to_str(dnum, depth);
        strcat(dep_str, dnum);
        draw_text(cx + w - 75, cy + 4, dep_str, 1, COL_RED, COL_BG);
    }

    draw_text(x0 + a_w / 2 - 3, cy + h - 11, "A", 1, (depth < 0) ? COL_RED : COL_ACCENT, COL_BG);
    draw_text(x1 + d_w / 2 - 3, cy + h - 11, "D", 1, COL_AMBER, COL_BG);
    draw_text(x2 + s_w / 2 - 3, cy + h - 11, "S", 1, COL_GREEN, COL_BG);
}

static void render_lfo_wave_graphic(unsigned cx, unsigned cy, unsigned w, unsigned h,
                                    const char *title, int wave, int speed, int depth) {
    if (!ui_band_overlaps(cy, h)) return;
    draw_fill(cx, cy, w, h, COL_BG);
    draw_fill(cx, cy, w, 1, COL_BORDER);
    draw_fill(cx, cy + h - 1, w, 1, COL_BORDER);

    int mid_y    = cy + h / 2;
    int amp_span = ((depth > 0 ? depth : 10) * (int)(h / 2 - 12)) / 127;
    if (amp_span < 2) amp_span = 2;

    draw_fill(cx + 6, mid_y, w - 12, 1, COL_DIM);
    draw_text(cx + 6, cy + 4, title, 1, COL_AMBER, COL_BG);
    draw_text(cx + w - 68, cy + 4, lfo_wave_names[wave % 6], 1, COL_ACCENT, COL_BG);

    unsigned plot_w = w - 24;
    unsigned x_start = cx + 12;
    unsigned cycles = 2 + (speed * 4) / 127;
    unsigned cycle_len = plot_w / cycles;
    if (cycle_len < 4) cycle_len = 4;

    int prev_py = mid_y;
    for (unsigned x = 0; x < plot_w; x++) {
        int px = x_start + x;
        unsigned pos = x % cycle_len;
        int py = mid_y;

        switch (wave % 6) {
            case 0: { /* TRIANGLE */
                unsigned half = cycle_len / 2;
                if (pos < half) py = (mid_y - amp_span) + (pos * (2 * amp_span)) / half;
                else py = (mid_y + amp_span) - ((pos - half) * (2 * amp_span)) / half;
                break;
            }
            case 1: { /* SINE */
                float angle = ((float)pos / (float)cycle_len) * 6.2831853f;
                py = mid_y - (int)(sinf(angle) * amp_span);
                break;
            }
            case 2: { /* SAW UP */
                py = (mid_y + amp_span) - (pos * (2 * amp_span)) / cycle_len;
                break;
            }
            case 3: { /* SAW DOWN */
                py = (mid_y - amp_span) + (pos * (2 * amp_span)) / cycle_len;
                break;
            }
            case 4: { /* SQUARE */
                py = (pos < cycle_len / 2) ? (mid_y - amp_span) : (mid_y + amp_span);
                break;
            }
            case 5: { /* RANDOM / S&H: grouped dense random dashes */
                unsigned step_len = 6 + ((127 - speed) * 6) / 127;
                if (step_len < 4) step_len = 4;
                unsigned step_idx = (x / step_len);
                unsigned hval = (step_idx * 2654435761U) ^ ((step_idx * 1597) << 4);
                hval ^= (hval >> 13);
                hval *= 1274126177U;
                int pseudo = (int)(hval % (2 * amp_span + 1));
                py = (mid_y - amp_span) + pseudo;
                break;
            }
        }
        if (py < (int)cy + 4) py = cy + 4;
        if (py > (int)(cy + h - 5)) py = cy + h - 5;

        if (x == 0) prev_py = py;

        /* Vertical connecting lines for solid continuous waveform trace */
        int y_min = (py < prev_py) ? py : prev_py;
        int y_max = (py > prev_py) ? py : prev_py;
        draw_fill(px, y_min, 1, y_max - y_min + 2, COL_ACCENT);
        prev_py = py;
    }
}


/* ---------------- FX GRAPHIC SCOPE RENDERERS ---------------- */

static void midi_note_to_str(char *dest, uint8_t note) {
    if (note == 0 || note > 127) {
        strcpy(dest, "---");
        return;
    }
    static const char *note_names[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    int semi = note % 12;
    int oct  = ((int)note / 12) - 1;
    strcpy(dest, note_names[semi]);
    char oct_str[4];
    int_to_str(oct_str, oct);
    strcat(dest, oct_str);
}

static void draw_round_box(unsigned x, unsigned y, unsigned w, unsigned h,
                           uint16_t fill_col, uint16_t border_col, bool do_fill);

static void render_arp_va(unsigned cx, unsigned cy, unsigned w, unsigned h) {
    if (!ui_band_overlaps(cy, h)) return;
    const uint16_t va_bg     = 0x0841;
    const uint16_t va_grid   = 0x18E3;
    const uint16_t va_cyan   = 0x079F; /* AMP EG fill color */
    const uint16_t va_coral  = 0xF624; /* AMP EG outline color */
    const uint16_t va_amber  = 0xFBE0;
    const uint16_t inact_fill = ArpSw_LCD ? blend565(va_bg, va_cyan, 0.25f) : va_grid;
    const uint16_t inact_bdr  = ArpSw_LCD ? blend565(va_bg, va_coral, 0.55f) : 0x3186;

    draw_fill(cx, cy, w, h, va_bg);
    draw_fill(cx, cy, w, 1, 0x3186);

    int floor_y = (int)cy + (int)h - 5;
    int top_y   = (int)cy + 20;
    draw_fill(cx + 8U, (unsigned)top_y, w - 16U, 1, va_grid);
    draw_fill(cx + 8U, (unsigned)floor_y, w - 16U, 1, va_grid);
    if (h >= 140U) {
        int span_y = floor_y - top_y;
        draw_fill(cx + 8U, (unsigned)(top_y + span_y / 3), w - 16U, 1, 0x1082);
        draw_fill(cx + 8U, (unsigned)(top_y + (span_y * 2) / 3), w - 16U, 1, 0x1082);
    }

    uint8_t safeMde = (ArpMode_LCD > 8) ? 8 : ArpMode_LCD;
    uint8_t safeNsz = (ArpNoteSize_LCD > 5) ? 5 : ArpNoteSize_LCD;

    /* Top Info Row: Mode + Latch Pill + BPM/Rate */
    draw_text_aa(cx + 8U, cy + 4U, arp_mode_names[safeMde], &font_jb_11, ArpSw_LCD ? va_coral : 0x7BEF, va_bg);

    if (ArpHold_LCD) {
        unsigned lx = cx + 8U + aa_text_width(&font_jb_11, "DOWN-WALK") + 6U;
        if (lx + 40U < cx + w - 76U) {
            draw_round_box(lx, cy + 4U, 38U, 12U, 0xF285, 0xF285, true);
            draw_text(lx + 4U, cy + 7U, "LATCH", 1U, 0x0000, 0xF285);
        }
    }

    char tempo_buf[24];
    uint16_t bpm = 40U + ((uint16_t)ArpTempo_LCD * 200U) / 127U;
    snprintf(tempo_buf, sizeof(tempo_buf), "%u BPM %s", (unsigned)bpm, arp_notesize_names[safeNsz]);
    unsigned tw = aa_text_width(&font_jb_11, tempo_buf);
    draw_text_aa(cx + w - 8U - tw, cy + 4U, tempo_buf, &font_jb_11, 0x9CF3, va_bg);

    uint8_t count = 0;
    for (int i = 0; i < 22; i++) {
        if (arpNotes[i] != 0) count++;
        else break;
    }

    /* Main Canvas: Live Pitch Ladder vs Pattern Geometry Preview */
    if (count > 0) {
        int max_disp = (count > 8) ? 8 : count;
        int step_w = ((int)w - 20) / max_disp;
        int cur_beat = (int)(playBeat % (uint8_t)(max_disp > 0 ? max_disp : 1));

        int min_p = arpNotes[0];
        int max_p = arpNotes[count - 1];
        if (ArpOctPlus_LCD) max_p += 12;
        int range = max_p - min_p;
        if (range <= 0) range = 12;

        int max_pitch_h = (floor_y - top_y) - 36;
        if (max_pitch_h < 24) max_pitch_h = 24;

        for (int i = 0; i < max_disp; i++) {
            uint8_t n = arpNotes[i];
            int bx = (int)cx + 10 + i * step_w;
            int rel_h = ((int)(n - min_p) * max_pitch_h) / range;
            if (rel_h < 0) rel_h = 0;
            if (rel_h > max_pitch_h) rel_h = max_pitch_h;
            int ny = floor_y - 32 - rel_h;

            bool is_active_step = (arp_curr_note == n) || (i == cur_beat);
            char n_name[8];
            midi_note_to_str(n_name, n);
            unsigned box_w = (unsigned)(step_w - 4);
            unsigned box_h = 28U;
            const AAFont *nf = (max_disp <= 4 && aa_text_width(&font_sg_16, n_name) + 4U <= box_w)
                                 ? &font_sg_16
                                 : ((aa_text_width(&font_sg_14, n_name) + 4U <= box_w) ? &font_sg_14 : &font_jb_11);
            unsigned text_w = aa_text_width(nf, n_name);
            unsigned tx = (box_w > text_w) ? ((unsigned)bx + (box_w - text_w) / 2U) : (unsigned)(bx + 1);
            unsigned ty = (unsigned)ny + (box_h - nf->height) / 2U - 2U;

            if (is_active_step && ArpSw_LCD) {
                draw_round_box((unsigned)bx, (unsigned)ny, box_w, box_h, va_cyan, va_coral, true);
                draw_text_aa(tx, ty, n_name, nf, 0x0000, va_cyan);
            } else {
                draw_round_box((unsigned)bx, (unsigned)ny, box_w, box_h, inact_fill, inact_bdr, true);
                draw_text_aa(tx, ty, n_name, nf, ArpSw_LCD ? 0xFFFF : 0x9CF3, inact_fill);
            }

            if (i < max_disp - 1) {
                int nx = (int)cx + 10 + (i + 1) * step_w;
                if (nx > bx + step_w - 4) {
                    draw_fill((unsigned)(bx + step_w - 4), (unsigned)(ny + 14),
                              (unsigned)(nx - (bx + step_w - 4)), 1U, 0x3186);
                }
            }
        }
    } else {
        uint32_t now = HAL_GetTick();
        int anim_tick = (int)((now / 150U) % 8U);
        int step_w = ((int)w - 20) / 8;

        for (int i = 0; i < 8; i++) {
            int bx = (int)cx + 10 + i * step_w;
            int step_val = 0;
            if (safeMde == 0 || safeMde == 3 || safeMde == 6) {
                step_val = i;
            } else if (safeMde == 1 || safeMde == 4 || safeMde == 7) {
                step_val = 7 - i;
            } else {
                step_val = (i < 4) ? (i * 2) : (7 - (i - 4) * 2);
            }

            int step_px = ((floor_y - top_y) > 100) ? 12 : 6;
            int bar_h = 14 + step_val * step_px;
            int max_bar_h = (floor_y - top_y) - 24;
            if (bar_h > max_bar_h) bar_h = max_bar_h;
            int by = floor_y - 4 - bar_h;
            bool is_anim = (i == anim_tick) && ArpSw_LCD;

            if (is_anim) {
                draw_round_box((unsigned)bx, (unsigned)by, (unsigned)(step_w - 4), (unsigned)bar_h, va_cyan, va_coral, true);
            } else {
                draw_round_box((unsigned)bx, (unsigned)by, (unsigned)(step_w - 4), (unsigned)bar_h, inact_fill, inact_bdr, true);
            }
        }

        const char *prompt = ArpSw_LCD ? "PLAY KEYS TO ARP" : "PRESS PLAY TO START ARP";
        unsigned pw = aa_text_width(&font_jb_11, prompt);
        draw_text_aa(cx + (w - pw) / 2U, (unsigned)(top_y + 6), prompt, &font_jb_11, 0x7BEF, va_bg);
    }
}

static void render_delay_graphic(unsigned cx, unsigned cy, unsigned w, unsigned h) {
    if (!ui_band_overlaps(cy, h)) return;
    draw_fill(cx, cy, w, h, COL_BG);
    draw_fill(cx, cy, w, 1, COL_BORDER);
    draw_fill(cx, cy + h - 1, w, 1, COL_BORDER);

    int floor_y = cy + h - 14;
    int top_y   = cy + 18;
    int act_h   = floor_y - top_y;

    /* Header */
    draw_text(cx + 6, cy + 4, "DELAY", 1, COL_AMBER, COL_BG);

    const char *dmode = delay_mode_names[DelayMode_LCD % 6];
    draw_fill(cx + 42, cy + 3, (unsigned)strlen(dmode) * 6 + 8, 11, COL_PANEL_HI);
    draw_text(cx + 46, cy + 4, dmode, 1, COL_ACCENT, COL_PANEL_HI);

    if (DelaySw_LCD) {
        draw_text(cx + w - 86, cy + 4, "[ON]", 1, COL_GREEN, COL_BG);
    } else {
        draw_text(cx + w - 86, cy + 4, "[OFF]", 1, COL_DIM, COL_BG);
    }
    char mix_buf[16];
    strcpy(mix_buf, "WET:");
    char mval[8];
    int_to_str(mval, DelayMix_LCD);
    strcat(mix_buf, mval);
    draw_text(cx + w - 46, cy + 4, mix_buf, 1, COL_AMBER, COL_BG);

    /* Impulse Ladder */
    int x0 = cx + 18;
    draw_fill(x0, top_y + 4, 3, act_h - 4, COL_TEXT); /* Initial dry impulse */

    int spacing = 12 + ((int)DelayTime_LCD * 18) / 127;
    float fb = ((float)DelayFb_LCD / 127.0f) * 0.88f;

    for (int k = 1; k <= 7; k++) {
        int xk = x0 + k * spacing;
        if (xk > (int)(cx + w - 12)) break;
        float amp = powf(fb, (float)k);
        int th = (int)(amp * (float)(act_h - 6));
        if (th < 2) th = 2;
        int ty = floor_y - th;

        uint16_t col = COL_ACCENT;
        if (DelayMode_LCD == 1) { /* PING PONG */
            col = (k % 2 == 1) ? COL_ACCENT : COL_LAVENDER;
        } else if (DelayMode_LCD >= 3) { /* SPACE ECHO */
            col = COL_AMBER;
        }

        draw_fill(xk, ty, 2, th, col);
        draw_fill(xk - 1, ty - 1, 4, 2, col);

        if (DelayMode_LCD == 1) {
            draw_text(xk - 2, floor_y + 2, (k % 2 == 1) ? "L" : "R", 1, col, COL_BG);
        }
    }

    /* Envelope decay guide */
    for (int x = x0; x < (int)(cx + w - 14); x += 2) {
        float norm = (float)(x - x0) / (float)(spacing > 0 ? spacing : 1);
        float env = powf(fb, norm);
        int ey = floor_y - (int)(env * (float)(act_h - 6));
        if (ey >= top_y && ey <= floor_y) {
            draw_fill(x, ey, 1, 1, COL_DIM);
        }
    }

    /* Sub-bar detail */
    if (DelayMode_LCD >= 3) {
        draw_text(cx + 6, floor_y + 2, "TAPE ECHO [WOW/FLUTTER ACTIVE]", 1, COL_AMBER, COL_BG);
    } else {
        char xp_buf[24];
        strcpy(xp_buf, "STEREO XPAND: ");
        char xpv[8];
        int_to_str(xpv, DelayXpand_LCD);
        strcat(xp_buf, xpv);
        draw_text(cx + 6, floor_y + 2, xp_buf, 1, COL_DIM, COL_BG);
    }
}

static void render_reverb_graphic(unsigned cx, unsigned cy, unsigned w, unsigned h) {
    if (!ui_band_overlaps(cy, h)) return;
    draw_fill(cx, cy, w, h, COL_BG);
    draw_fill(cx, cy, w, 1, COL_BORDER);
    draw_fill(cx, cy + h - 1, w, 1, COL_BORDER);

    int floor_y = cy + h - 14;
    int top_y   = cy + 18;
    int act_h   = floor_y - top_y;

    /* Header */
    draw_text(cx + 6, cy + 4, "REVERB", 1, COL_AMBER, COL_BG);

    const char *rmode = reverb_mode_names[ReverbMode_LCD % 6];
    draw_fill(cx + 48, cy + 3, (unsigned)strlen(rmode) * 6 + 8, 11, COL_PANEL_HI);
    draw_text(cx + 52, cy + 4, rmode, 1, COL_ACCENT, COL_PANEL_HI);

    if (ReverbSw_LCD) {
        draw_text(cx + w - 86, cy + 4, "[ON]", 1, COL_GREEN, COL_BG);
    } else {
        draw_text(cx + w - 86, cy + 4, "[OFF]", 1, COL_DIM, COL_BG);
    }
    char mix_buf[16];
    strcpy(mix_buf, "WET:");
    char mval[8];
    int_to_str(mval, ReverbMix_LCD);
    strcat(mix_buf, mval);
    draw_text(cx + w - 46, cy + 4, mix_buf, 1, COL_AMBER, COL_BG);

    /* Early reflections */
    draw_fill(cx + 16, top_y + 4, 2, act_h - 4, COL_TEXT);
    if (ReverbMode_LCD == 0 || ReverbMode_LCD == 2) { /* ROOM or PLATE: immediate reflections */
        draw_fill(cx + 20, top_y + 12, 1, act_h - 12, COL_ACCENT);
        draw_fill(cx + 25, top_y + 16, 1, act_h - 16, COL_AMBER);
        draw_fill(cx + 31, top_y + 20, 1, act_h - 20, COL_LAVENDER);
    } else { /* HALL / SPACE: spaced early reflections */
        draw_fill(cx + 24, top_y + 10, 1, act_h - 10, COL_ACCENT);
        draw_fill(cx + 33, top_y + 18, 1, act_h - 18, COL_AMBER);
    }

    /* Exponential decay curve */
    float k_dec = 0.015f + ((127.0f - (float)ReverbDecay_LCD) * 0.050f) / 127.0f;
    for (int x = 0; x < (int)w - 38; x++) {
        float t = (float)x;
        float env = expf(-k_dec * t);
        int py = floor_y - (int)(env * (float)(act_h - 4));
        if (py < top_y) py = top_y;
        if (py > floor_y) py = floor_y;

        uint16_t c = (x < 35) ? COL_ACCENT : ((ReverbDamp_LCD > 60) ? COL_AMBER : COL_LAVENDER);
        draw_fill(cx + 24 + x, py, 1, 2, c);

        /* Density shimmer / particles */
        if ((x % 7 == 0) && py < floor_y - 4) {
            int dot_y = py + 2 + ((x * 11) % (floor_y - py - 2));
            draw_fill(cx + 24 + x, dot_y, 1, 1, COL_PANEL_HI);
        }
    }

    /* Spring or Shimmer special badge */
    if (ReverbMode_LCD == 3) {
        draw_text(cx + 6, floor_y + 2, "DUAL SPRING TANK [DISPERSION FLUTTER]", 1, COL_AMBER, COL_BG);
    } else if (ReverbMode_LCD == 4) {
        draw_text(cx + 6, floor_y + 2, "SHIMMER WASH [OCTAVE HARMONICS]", 1, COL_ACCENT, COL_BG);
    } else {
        const char *verb_desc[] = {"TIGHT ROOM ACOUSTICS", "CONCERT HALL STEREO TAIL", "EMT VINTAGE METAL PLATE", "SPRING", "SHIMMER", "MASSIVE FREEZE EXPANSE"};
        draw_text(cx + 6, floor_y + 2, verb_desc[ReverbMode_LCD % 6], 1, COL_DIM, COL_BG);
    }
}

static void render_chorus_graphic(unsigned cx, unsigned cy, unsigned w, unsigned h) {
    if (!ui_band_overlaps(cy, h)) return;
    draw_fill(cx, cy, w, h, COL_BG);
    draw_fill(cx, cy, w, 1, COL_BORDER);
    draw_fill(cx, cy + h - 1, w, 1, COL_BORDER);

    int floor_y = cy + h - 14;
    int mid_y   = cy + 42;

    /* Header */
    draw_text(cx + 6, cy + 4, "CHORUS", 1, COL_AMBER, COL_BG);
    draw_fill(cx + 48, cy + 3, 94, 11, COL_PANEL_HI);
    draw_text(cx + 52, cy + 4, "[DIMENSION BBD]", 1, COL_ACCENT, COL_PANEL_HI);

    if (ChorusSw_LCD) {
        draw_text(cx + w - 86, cy + 4, "[ON]", 1, COL_GREEN, COL_BG);
    } else {
        draw_text(cx + w - 86, cy + 4, "[OFF]", 1, COL_DIM, COL_BG);
    }
    char mix_buf[16];
    strcpy(mix_buf, "WET:");
    char mval[8];
    int_to_str(mval, ChorusMix_LCD);
    strcat(mix_buf, mval);
    draw_text(cx + w - 46, cy + 4, mix_buf, 1, COL_AMBER, COL_BG);

    /* Centerline */
    draw_fill(cx + 10, mid_y, w - 20, 1, COL_DIM);

    /* Dual undulating quadrature sine waves */
    float num_cycles = 1.5f + ((float)ChorusRate_LCD / 127.0f) * 3.5f;
    int amp = ((int)ChorusDepth_LCD * 19) / 127;
    if (amp < 1) amp = 1;

    for (int x = 0; x < (int)w - 20; x++) {
        float angleL = ((float)x / (float)(w - 20)) * (num_cycles * 6.2831853f);
        float angleR = angleL + 1.5707963f; /* 90-degree phase shift */

        int yL = mid_y - (int)(sinf(angleL) * (float)amp);
        int yR = mid_y - (int)(sinf(angleR) * (float)amp);

        draw_fill(cx + 10 + x, yL, 1, 2, COL_ACCENT);
        draw_fill(cx + 10 + x, yR, 1, 2, COL_LAVENDER);

        if (abs(yL - yR) <= 1) {
            draw_fill(cx + 10 + x, yL, 2, 2, COL_GREEN);
        }
    }

    draw_text(cx + 6, floor_y + 2, "DUAL DELAY LINE [L: CYAN   R: LAVENDER]", 1, COL_DIM, COL_BG);
}

static void render_phaser_graphic(unsigned cx, unsigned cy, unsigned w, unsigned h) {
    if (!ui_band_overlaps(cy, h)) return;
    draw_fill(cx, cy, w, h, COL_BG);
    draw_fill(cx, cy, w, 1, COL_BORDER);
    draw_fill(cx, cy + h - 1, w, 1, COL_BORDER);

    int floor_y = cy + h - 14;
    int top_y   = cy + 18;
    int act_h   = floor_y - top_y;

    /* Header */
    draw_text(cx + 6, cy + 4, "PHASER", 1, COL_AMBER, COL_BG);

    const char *stg = phaser_stage_names[PhaserStages_LCD % 3];
    draw_fill(cx + 48, cy + 3, (unsigned)strlen(stg) * 6 + 8, 11, COL_PANEL_HI);
    draw_text(cx + 52, cy + 4, stg, 1, COL_ACCENT, COL_PANEL_HI);

    if (PhaserSw_LCD) {
        draw_text(cx + w - 86, cy + 4, "[ON]", 1, COL_GREEN, COL_BG);
    } else {
        draw_text(cx + w - 86, cy + 4, "[OFF]", 1, COL_DIM, COL_BG);
    }
    char mix_buf[16];
    strcpy(mix_buf, "WET:");
    char mval[8];
    int_to_str(mval, PhaserMix_LCD);
    strcat(mix_buf, mval);
    draw_text(cx + w - 46, cy + 4, mix_buf, 1, COL_AMBER, COL_BG);

    /* Notch spectrum curve */
    int num_notches = (PhaserStages_LCD == 0) ? 2 : ((PhaserStages_LCD == 1) ? 4 : 6);
    int notch_depth = ((int)PhaserDepth_LCD * (act_h - 6)) / 127;
    int fb_boost = ((int)PhaserFb_LCD * 5) / 127;

    int prev_py = -1;
    for (int x = 0; x < (int)w - 20; x++) {
        float norm_x = (float)x / (float)(w - 20);
        float curve = 0.0f;

        /* Sum notch dips */
        for (int n = 0; n < num_notches; n++) {
            float center = (float)(n + 1) / (float)(num_notches + 1);
            float dist = fabsf(norm_x - center);
            if (dist < 0.12f) {
                float dip = 1.0f - (dist / 0.12f);
                curve += dip * dip;
            }
        }
        if (curve > 1.0f) curve = 1.0f;

        int py = top_y + 4 + (int)(curve * (float)notch_depth) - fb_boost;
        if (py < top_y) py = top_y;
        if (py > floor_y) py = floor_y;

        if (prev_py >= 0 && abs(py - prev_py) > 1) {
            int y1 = (prev_py < py) ? prev_py : py;
            int y2 = (prev_py > py) ? prev_py : py;
            draw_fill(cx + 10 + x, y1, 1, y2 - y1 + 1, COL_ACCENT);
        } else {
            draw_fill(cx + 10 + x, py, 1, 2, COL_ACCENT);
        }
        prev_py = py;
    }

    draw_text(cx + 6, floor_y + 2, "ALLPASS NOTCH SPECTRUM [SWEEP RESONANCE]", 1, COL_DIM, COL_BG);
}

static void render_ringmod_graphic(unsigned cx, unsigned cy, unsigned w, unsigned h) {
    if (!ui_band_overlaps(cy, h)) return;
    draw_fill(cx, cy, w, h, COL_BG);
    draw_fill(cx, cy, w, 1, COL_BORDER);
    draw_fill(cx, cy + h - 1, w, 1, COL_BORDER);

    int floor_y = cy + h - 14;
    int top_y   = cy + 18;
    int act_h   = floor_y - top_y;

    /* Header */
    draw_text(cx + 6, cy + 4, "RING MOD", 1, COL_AMBER, COL_BG);

    draw_fill(cx + 56, cy + 3, RingModTrk_LCD ? 78 : 84, 11, COL_PANEL_HI);
    draw_text(cx + 60, cy + 4, RingModTrk_LCD ? "[KEY TRK: ON]" : "[KEY TRK: OFF]", 1, COL_ACCENT, COL_PANEL_HI);

    if (RingModSw_LCD) {
        draw_text(cx + w - 86, cy + 4, "[ON]", 1, COL_GREEN, COL_BG);
    } else {
        draw_text(cx + w - 86, cy + 4, "[OFF]", 1, COL_DIM, COL_BG);
    }
    char mix_buf[16];
    strcpy(mix_buf, "WET:");
    char mval[8];
    int_to_str(mval, RingModMix_LCD);
    strcat(mix_buf, mval);
    draw_text(cx + w - 46, cy + 4, mix_buf, 1, COL_AMBER, COL_BG);

    /* Spectrum with Carrier & Sidebands */
    int mid_x = cx + w / 2;

    /* Carrier Spike */
    draw_fill(mid_x - 1, top_y + 4, 3, act_h - 4, COL_AMBER);
    draw_text(mid_x - 6, top_y + 1, "Fc", 1, COL_AMBER, COL_BG);

    /* Sideband offset */
    int sb_offset = 12 + ((int)RingModFreq_LCD * 68) / 127;
    int sb_h = ((int)RingModDepth_LCD * (act_h - 8)) / 127;
    if (sb_h < 4) sb_h = 4;

    /* Lower sideband (Fc - Fm) */
    int x_lsb = mid_x - sb_offset;
    if (x_lsb > (int)cx + 10) {
        draw_fill(x_lsb, floor_y - sb_h, 2, sb_h, COL_ACCENT);
        draw_text(x_lsb - 6, floor_y + 2, "LSB", 1, COL_ACCENT, COL_BG);
    }

    /* Upper sideband (Fc + Fm) */
    int x_usb = mid_x + sb_offset;
    if (x_usb < (int)(cx + w - 12)) {
        draw_fill(x_usb, floor_y - sb_h, 2, sb_h, COL_ACCENT);
        draw_text(x_usb - 6, floor_y + 2, "USB", 1, COL_ACCENT, COL_BG);
    }

    /* Modulation amplitude envelope wave */
    for (int x = 0; x < (int)w - 24; x++) {
        float angle = ((float)x / (float)(w - 24)) * 12.56637f;
        int y_wave = (cy + 42) + (int)(sinf(angle) * (float)(((int)RingModLfo_LCD * 10) / 127));
        draw_fill(cx + 12 + x, y_wave, 1, 1, COL_DIM);
    }

    draw_text(cx + 6, floor_y + 2, "BALANCED MODULATOR [CARRIER & SIDEBANDS]", 1, COL_DIM, COL_BG);
}

static void render_panner_graphic(unsigned cx, unsigned cy, unsigned w, unsigned h) {
    if (!ui_band_overlaps(cy, h)) return;
    draw_fill(cx, cy, w, h, COL_BG);
    draw_fill(cx, cy, w, 1, COL_BORDER);
    draw_fill(cx, cy + h - 1, w, 1, COL_BORDER);

    int floor_y = cy + h - 14;
    int top_y   = cy + 18;

    /* Header */
    draw_text(cx + 6, cy + 4, "PANNER", 1, COL_AMBER, COL_BG);

    const char *pm_str = pan_mode_names[PanMode_LCD % 17];
    draw_fill(cx + 48, cy + 3, (unsigned)strlen(pm_str) * 6 + 8, 11, COL_PANEL_HI);
    draw_text(cx + 52, cy + 4, pm_str, 1, COL_ACCENT, COL_PANEL_HI);

    if (PanMode_LCD > 0) {
        draw_text(cx + w - 86, cy + 4, "[ON]", 1, COL_GREEN, COL_BG);
    } else {
        draw_text(cx + w - 86, cy + 4, "[OFF]", 1, COL_DIM, COL_BG);
    }
    char dep_buf[16];
    strcpy(dep_buf, "DEP:");
    char dval[8];
    int_to_str(dval, PanDepth_LCD);
    strcat(dep_buf, dval);
    draw_text(cx + w - 46, cy + 4, dep_buf, 1, COL_AMBER, COL_BG);

    /* Stereo Soundstage Visualizer */
    int left_x  = cx + 24;
    int right_x = cx + w - 24;
    int sound_w = right_x - left_x;
    int mid_x   = left_x + sound_w / 2;
    int stage_y = cy + 38;

    /* Left / Center / Right soundstage markers */
    draw_text(left_x - 12, stage_y - 4, "L", 1, COL_ACCENT, COL_BG);
    draw_text(mid_x - 3, stage_y - 14, "C", 1, COL_DIM, COL_BG);
    draw_text(right_x + 6, stage_y - 4, "R", 1, COL_ACCENT, COL_BG);

    /* Background soundstage rails */
    draw_fill(left_x, stage_y, sound_w, 2, COL_PANEL_HI);
    draw_fill(mid_x - 1, stage_y - 6, 2, 14, COL_BORDER);

    /* Modulated Pan Range Bracket / Span */
    int ctr_px = left_x + ((int)PanCenter_LCD * sound_w) / 127;
    int half_span = (((int)PanDepth_LCD * sound_w) / 2) / 127;
    int span_l = ctr_px - half_span;
    int span_r = ctr_px + half_span;
    if (span_l < left_x) span_l = left_x;
    if (span_r > right_x) span_r = right_x;

    if (PanMode_LCD > 0 && half_span > 2) {
        draw_fill(span_l, stage_y - 2, span_r - span_l, 6, COL_PANEL);
        draw_fill(span_l, stage_y - 4, 2, 10, COL_CYAN);
        draw_fill(span_r - 2, stage_y - 4, 2, 10, COL_CYAN);
    }

    /* Center cursor dot */
    draw_fill(ctr_px - 2, stage_y - 3, 5, 8, (PanMode_LCD > 0) ? COL_ACCENT : COL_DIM);

    /* Dynamic Visuals per mode family */
    if (PanMode_LCD == 0) {
        draw_text(mid_x - 36, floor_y - 8, "[BYPASS - STEREO CTR]", 1, COL_DIM, COL_BG);
    } else if (PanMode_LCD == 1) {
        draw_text(mid_x - 28, floor_y - 8, "STATIC STEREO PIN", 1, COL_AMBER, COL_BG);
    } else if (PanMode_LCD >= 2 && PanMode_LCD <= 5) {
        for (int ax = span_l + 4; ax < span_r - 4; ax += 8) {
            draw_fill(ax, stage_y - 8, 3, 1, COL_AMBER);
            draw_fill(ax + 1, stage_y - 9, 1, 3, COL_AMBER);
        }
        draw_text(mid_x - 32, floor_y - 8, (PanMode_LCD == 2 || PanMode_LCD == 4) ? "DUAL-PATH CROSS" : "DYNAMIC BOUNCE", 1, COL_AMBER, COL_BG);
    } else if (PanMode_LCD >= 6 && PanMode_LCD <= 11) {
        int prev_wy = -1;
        for (int wx = span_l; wx <= span_r; wx++) {
            float phase = ((float)(wx - span_l) / (float)(span_r - span_l + 1)) * 6.28318f;
            int wy = stage_y + (int)(sinf(phase) * 7.0f);
            if (prev_wy >= 0 && abs(wy - prev_wy) > 1) {
                int y1 = (prev_wy < wy) ? prev_wy : wy;
                int y2 = (prev_wy > wy) ? prev_wy : wy;
                draw_fill(wx, y1, 1, y2 - y1 + 1, COL_GREEN);
            } else {
                draw_fill(wx, wy, 1, 1, COL_GREEN);
            }
            prev_wy = wy;
        }
        draw_text(mid_x - 30, floor_y - 8, "LFO OSCILLATION", 1, COL_GREEN, COL_BG);
    } else if (PanMode_LCD == 12) {
        draw_fill(span_l, stage_y - 6, 6, 14, COL_ACCENT);
        draw_fill(span_r - 6, stage_y - 6, 6, 14, COL_ACCENT);
        draw_text(mid_x - 24, floor_y - 8, "PING-PONG FLIP", 1, COL_ACCENT, COL_BG);
    } else if (PanMode_LCD == 13) {
        draw_fill(span_l + 6, stage_y - 5, 3, 3, COL_CYAN);
        draw_fill(span_l + 16, stage_y + 4, 3, 3, COL_CYAN);
        draw_fill(span_r - 18, stage_y - 6, 3, 3, COL_CYAN);
        draw_fill(span_r - 8, stage_y + 3, 3, 3, COL_CYAN);
        draw_text(mid_x - 28, floor_y - 8, "RAND NOTE SCATTER", 1, COL_CYAN, COL_BG);
    } else if (PanMode_LCD == 14) {
        draw_text(span_l, stage_y - 12, "V1,3", 1, COL_AMBER, COL_BG);
        draw_text(span_r - 20, stage_y - 12, "V2,4", 1, COL_AMBER, COL_BG);
        draw_text(mid_x - 30, floor_y - 8, "ALT VOICE SPLIT", 1, COL_AMBER, COL_BG);
    } else if (PanMode_LCD == 15) {
        draw_text(span_l, stage_y - 12, "LOW", 1, COL_CYAN, COL_BG);
        draw_text(span_r - 22, stage_y - 12, "HIGH", 1, COL_CYAN, COL_BG);
        draw_text(mid_x - 30, floor_y - 8, "PITCH KEYTRACK", 1, COL_CYAN, COL_BG);
    } else if (PanMode_LCD == 16) {
        draw_text(span_l, stage_y - 12, "<-BEND", 1, COL_ACCENT, COL_BG);
        draw_text(span_r - 28, stage_y - 12, "BEND->", 1, COL_ACCENT, COL_BG);
        draw_text(mid_x - 32, floor_y - 8, "PITCH EG / WHEEL", 1, COL_ACCENT, COL_BG);
    }

    /* Sub-status in footer: Polarity and Env Mod badges */
    char sub_status[36];
    strcpy(sub_status, "POL:");
    strcat(sub_status, pan_pol_names[PanPol_LCD % 3]);
    strcat(sub_status, "  ENV:");
    strcat(sub_status, pan_env_names[PanEnv_LCD % 4]);
    draw_text(cx + 6, floor_y + 2, sub_status, 1, COL_DIM, COL_BG);
}

static void draw_round_box(unsigned x, unsigned y, unsigned w, unsigned h,
                           uint16_t fill_col, uint16_t border_col, bool do_fill) {
    if (w < 4U || h < 4U) return;
    if (do_fill) {
        draw_fill(x + 1U, y, w - 2U, 1U, fill_col);
        draw_fill(x, y + 1U, w, h - 2U, fill_col);
        draw_fill(x + 1U, y + h - 1U, w - 2U, 1U, fill_col);
    }
    draw_fill(x + 1U, y, w - 2U, 1U, border_col);
    draw_fill(x + 1U, y + h - 1U, w - 2U, 1U, border_col);
    draw_fill(x, y + 1U, 1U, h - 2U, border_col);
    draw_fill(x + w - 1U, y + 1U, 1U, h - 2U, border_col);
}

static void render_seq_grid(unsigned x, unsigned y, unsigned w, unsigned h) {
    if (!ui_band_overlaps(y, h)) return;
    draw_fill(x, y, w, h, 0x0841);

    static const char *nms[12] = {"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
    uint8_t bmask = seq_beat_loop_to_mask(seq_beat_loop);
    const uint16_t col_cyan_bg   = 0x0966; /* ~1/3 tint of 0x1C12 */
    const uint16_t col_cyan_bdr  = 0x1C12; /* active step outline */
    const uint16_t col_sel_bg    = 0x226A; /* ~1/3 tint of 0x66DD */
    const uint16_t col_sel_bdr   = 0x66DD; /* selected step outline */
    const uint16_t col_rec_bg    = 0x33AF; /* brighter ~1/2 tint of 0x66DD for STEP REC */
    const uint16_t col_inact_bg  = 0x1082; /* greyed out inactive card */
    const uint16_t col_inact_bdr = 0x2945;
    const uint16_t col_amber_lt  = 0xFD68; /* light amber beat-group & playhead */
    const uint16_t col_play_bg   = 0x39E0; /* warm amber tint for playhead */
    const bool playhead_active   = (seq_play_mode == 3) || (seq_play_mode == 2 && last_kb_note > 0) || (seq_play_mode == 1 && seq_keys_held > 0);

    /* Active 4-step beat group outlines (2 groups of 4 per row) */
    for (int beat = 0; beat < 8; beat++) {
        int row = beat >> 1;
        int half = beat & 1;
        bool beat_active = ((bmask & (1U << beat)) != 0) &&
                           (seq_beat_loop > 0 || (beat * 4) < seq_active_steps);
        if (beat_active) {
            unsigned gx = (half == 0) ? (x + 0U) : (x + 118U);
            unsigned gy = y + (unsigned)row * 39U;
            draw_round_box(gx, gy, 114U, 37U, 0x0841, 0x802B, false);
        }
    }

    for (int step = 0; step < 32; step++) {
        int row = step >> 3; /* 4 rows of 8 steps */
        int col = step & 7;  /* 8 columns */
        int half = col >> 2;
        int sub = col & 3;

        unsigned cx = ((half == 0) ? (x + 2U) : (x + 120U)) + (unsigned)sub * 28U; /* 26px card + 2px gap */
        unsigned cy = y + 2U + (unsigned)row * 39U; /* 33px card inside 37px beat box */

        bool beat_ok = (bmask & (1U << (step >> 2))) != 0;
        bool is_active = (seq_beat_loop == 0) ? (step < seq_active_steps) : beat_ok;
        bool is_cursor = (step == seq_cursor);
        bool is_rec_step = (is_cursor && seq_rec_armed);
        bool is_playhead = playhead_active && (step == (seq_step & 31));

        uint8_t note = customSeqPatterns[0].notes[step & 31];
        uint8_t glen = customSeqPatterns[0].gate_lengths[step & 31] & 3U;
        uint8_t vel  = customSeqPatterns[0].velocities[step & 31];

        uint16_t card_bg  = is_playhead ? col_play_bg : (is_rec_step ? col_rec_bg : (is_cursor ? col_sel_bg : (is_active ? col_cyan_bg : col_inact_bg)));
        uint16_t card_bdr = is_playhead ? col_amber_lt : (is_cursor ? col_sel_bdr : (is_active ? col_cyan_bdr : col_inact_bdr));
        draw_round_box(cx, cy, 26U, 33U, card_bg, card_bdr, true);

        /* Center: note name (C4, F#3, --) without step numbers */
        char sname[8];
        if (note == 0) {
            strcpy(sname, "--");
        } else {
            int oct = (note / 12) - 1;
            snprintf(sname, sizeof(sname), "%s%d", nms[note % 12], oct);
        }
        unsigned nw = aa_text_width(&font_jb_11, sname);
        unsigned nx = (nw < 26U) ? (cx + (26U - nw) / 2U) : (cx + 1U);
        uint16_t ncol = (is_playhead || is_rec_step) ? 0xFFFF : (is_active ? ((note > 0) ? 0xFFFF : 0x5AEB) : 0x4A49);
        draw_text_aa(nx, cy + 5U, sname, &font_jb_11, ncol, card_bg);

        /* Bottom: Velocity bar + Gate/Tie bar (dimmed when inactive) */
        if (note > 0 && vel > 0) {
            unsigned vw = ((unsigned)vel * 20U) / 127U;
            if (vw < 2U) vw = 2U;
            uint16_t vcol = is_playhead ? col_amber_lt : (is_active ? 0x079F : 0x39E7);
            draw_fill(cx + 3U, cy + 20U, vw, 3U, vcol);
        }
        if (note > 0) {
            static const unsigned gate_w[4] = {6U, 10U, 15U, 20U};
            if (glen == 3U) {
                uint16_t tie_bdr  = is_active ? 0xF228 : 0x5800; /* red outline */
                uint16_t tie_fill = is_active ? 0x999B : 0x3006; /* purple fill */
                draw_fill(cx + 3U,  cy + 24U, 20U, 1U, tie_bdr);
                draw_fill(cx + 3U,  cy + 28U, 20U, 1U, tie_bdr);
                draw_fill(cx + 3U,  cy + 24U, 1U,  5U, tie_bdr);
                draw_fill(cx + 22U, cy + 24U, 1U,  5U, tie_bdr);
                draw_fill(cx + 4U,  cy + 25U, 18U, 3U, tie_fill);
            } else {
                uint16_t gcol = is_active ? 0x7BEF : 0x39E7;
                draw_fill(cx + 3U, cy + 25U, gate_w[glen], 3U, gcol);
            }
        }
    }
}

static void draw_seq_k_strip(const char *l0, const char *v0, uint16_t c0,
                             const char *l1, const char *v1, uint16_t c1,
                             const char *l2, const char *v2, uint16_t c2,
                             const char *l3, const char *v3, uint16_t c3) {
    if (!ui_band_overlaps(202U, 38U)) return;
    const uint16_t bg = 0x2945;
    draw_fill(0U, 202U, 240U, 38U, bg);
    draw_fill(0U, 202U, 240U, 1U, 0x4A49);
    const char *lbls[4] = {l0, l1, l2, l3};
    const char *vals[4] = {v0, v1, v2, v3};
    uint16_t cols[4]    = {c0, c1, c2, c3};
    for (int i = 0; i < 4; i++) {
        unsigned bx = (unsigned)i * 60U;
        if (i > 0) draw_fill(bx, 205U, 1U, 32U, 0x39E7);
        unsigned lw = aa_text_width(&font_jb_11, lbls[i]);
        unsigned lx = (lw < 58U) ? (bx + (60U - lw) / 2U) : (bx + 1U);
        draw_text_aa(lx, 205U, lbls[i], &font_jb_11, 0x9CF3, bg);
        const AAFont *vf = (aa_text_width(&font_sg_14, vals[i]) <= 56U) ? &font_sg_14 : &font_jb_11;
        unsigned vw = aa_text_width(vf, vals[i]);
        unsigned vx = (vw < 58U) ? (bx + (60U - vw) / 2U) : (bx + 1U);
        draw_text_aa(vx, 220U, vals[i], vf, cols[i], bg);
    }
}

static void render_gater_grid(unsigned x, unsigned y, unsigned w, unsigned h) {
    if (!ui_band_overlaps(y, h)) return;
    draw_fill(x, y, w, h, 0x0841);

    const uint16_t col_amb_bg    = 0x2100; /* subtle dark amber tint */
    const uint16_t col_amb_bdr   = 0xCB64; /* active step outline */
    const uint16_t col_sel_bg    = 0x4A20; /* lighter amber inner fill for cursor/playhead */
    const uint16_t col_sel_bdr   = 0xFEB1; /* selected step outline */
    const uint16_t col_inact_bg  = 0x1082; /* greyed out inactive card */
    const uint16_t col_inact_bdr = 0x2945;

    for (int step = 0; step < 32; step++) {
        int row = step >> 3; /* 4 rows of 8 steps */
        int col = step & 7;  /* 8 columns */

        unsigned cx = x + 1U + (unsigned)col * 29U; /* 26px card + 3px gap */
        unsigned cy = y + 2U + (unsigned)row * 39U; /* 33px card + 6px row gap */

        bool is_active   = (step < gater_active_steps);
        bool is_cursor   = (step == gater_cursor);
        bool is_playhead = (step == (gater_step & 31)) && (gaterSw_LCD > 0);
        bool is_lit      = (is_playhead || is_cursor);

        uint8_t vol_lvl = gater_step_vol[step & 31] & 3U;
        uint8_t len_lvl = gater_step_len[step & 31] & 3U;

        uint16_t card_bg  = is_lit ? col_sel_bg  : (is_active ? col_amb_bg  : col_inact_bg);
        uint16_t card_bdr = is_playhead ? 0xFFFF : (is_cursor ? col_sel_bdr : (is_active ? col_amb_bdr : col_inact_bdr));
        draw_round_box(cx, cy, 26U, 33U, card_bg, card_bdr, true);

        /* Bottom-to-top volume fill (same color for GHOST, NORMAL, ACCENT) */
        if (vol_lvl > 0) {
            static const unsigned fh_tbl[4] = {0U, 10U, 20U, 31U};
            unsigned fill_h = fh_tbl[vol_lvl];
            uint16_t fill_col = !is_active ? 0x4208
                                           : (is_playhead ? 0xDC8A : (is_cursor ? 0xFEB1 : 0xCB64));
            draw_fill(cx + 1U, cy + 32U - fill_h, 24U, fill_h, fill_col);
        }

        /* Gate/Tie bar at the very bottom */
        if (vol_lvl > 0) {
            static const unsigned gate_w[4] = {6U, 10U, 15U, 20U};
            if (len_lvl == 3U) {
                uint16_t tie_bdr  = is_active ? 0xF228 : 0x5800; /* red outline */
                uint16_t tie_fill = is_active ? 0x999B : 0x3006; /* purple fill */
                draw_fill(cx + 3U,  cy + 27U, 20U, 1U, tie_bdr);
                draw_fill(cx + 3U,  cy + 31U, 20U, 1U, tie_bdr);
                draw_fill(cx + 3U,  cy + 27U, 1U,  5U, tie_bdr);
                draw_fill(cx + 22U, cy + 27U, 1U,  5U, tie_bdr);
                draw_fill(cx + 4U,  cy + 28U, 18U, 3U, tie_fill);
            } else {
                uint16_t gcol = is_active ? 0x2104 : 0x18C3;
                uint16_t gbar = is_active ? 0xFFFF : 0x5AEB;
                draw_fill(cx + 3U, cy + 28U, 20U, 3U, gcol);
                draw_fill(cx + 3U, cy + 28U, gate_w[len_lvl], 3U, gbar);
            }
        }
    }
}

static void draw_aa_line_seg(int x1, float y1, int x2, float y2,
                             float thickness, uint16_t line_col,
                             uint16_t bg_col, uint16_t grid_col,
                             unsigned box_x, unsigned box_y, unsigned box_w, unsigned box_h,
                             int base_y, bool inv,
                             const uint16_t *fill_lut, const uint16_t *grid_lut) {
    if (x2 <= x1) return;
    float dx = (float)(x2 - x1);
    float dy = y2 - y1;
    float inv_len = 1.0f / sqrtf(dx * dx + dy * dy);
    float half_w = thickness * 0.5f;

    int clip_lo = ((int)ui_clip_top > (int)box_y) ? (int)ui_clip_top : (int)box_y;
    int clip_hi = ((int)ui_clip_bot < (int)(box_y + box_h)) ? (int)ui_clip_bot : (int)(box_y + box_h);
    if (clip_lo >= clip_hi) return;

    int min_y = (int)floorf((y1 < y2 ? y1 : y2) - half_w - 1.5f);
    int max_y = (int)ceilf((y1 > y2 ? y1 : y2) + half_w + 1.5f);
    int s_top = (min_y > clip_lo) ? min_y : clip_lo;
    int s_bot = (max_y < clip_hi - 1) ? max_y : (clip_hi - 1);

    for (int px = x1; px < x2; px++) {
        float t = (float)(px - x1) / dx;
        float yc = y1 + t * dy;
        int iy = (int)roundf(yc);

        /* Transparent vertical gradient fill from curve down to baseline, preserving grid lines */
        bool on_vgrid = (px >= (int)box_x + 44 && px < (int)(box_x + box_w) - 10 && ((px - ((int)box_x + 44)) % 44) == 0);
        if (fill_lut && grid_lut) {
            int f_top = inv ? base_y : iy;
            int f_bot = inv ? iy : base_y;
            if (f_top < clip_lo) f_top = clip_lo;
            if (f_bot > clip_hi) f_bot = clip_hi;
            for (int py = f_top; py < f_bot; py++) {
                bool on_hgrid = (py >= (int)box_y + 20 && py < (int)(box_y + box_h) - 6 && ((py - ((int)box_y + 20)) & 15) == 0);
                uint16_t c = (on_vgrid || on_hgrid) ? grid_lut[py - (int)box_y] : fill_lut[py - (int)box_y];
                draw_fill((unsigned)px, (unsigned)py, 1, 1, c);
            }
        }

        /* Anti-aliased stroke around the curve */
        for (int py = s_top; py <= s_bot; py++) {
            float dist = fabsf(((float)px - (float)x1) * dy - ((float)py - y1) * dx) * inv_len;
            float cov = half_w - dist + 0.5f;
            if (cov <= 0.0f) continue;
            if (cov > 1.0f) cov = 1.0f;
            bool on_hgrid = (py >= (int)box_y + 20 && py < (int)(box_y + box_h) - 6 && ((py - ((int)box_y + 20)) & 15) == 0);
            bool inside_fill = (fill_lut && grid_lut) && (inv ? ((float)py < yc) : ((float)py > yc));
            uint16_t under = inside_fill
                ? ((on_vgrid || on_hgrid) ? grid_lut[py - (int)box_y] : fill_lut[py - (int)box_y])
                : ((on_vgrid || on_hgrid) ? grid_col : bg_col);
            draw_fill((unsigned)px, (unsigned)py, 1, 1, blend565(under, line_col, cov));
        }
    }
}

static void draw_aa_dot(int cx, int cy, float r, uint16_t col, uint16_t bg_col) {
    int ir = (int)ceilf(r + 1.0f);
    int dy_lo = -ir, dy_hi = ir;
    if (cy + dy_lo < (int)ui_clip_top) dy_lo = (int)ui_clip_top - cy;
    if (cy + dy_hi >= (int)ui_clip_bot) dy_hi = (int)ui_clip_bot - 1 - cy;
    for (int dy = dy_lo; dy <= dy_hi; dy++) {
        int py = cy + dy;
        if (py < 0 || py >= 240) continue;
        for (int dx = -ir; dx <= ir; dx++) {
            int px = cx + dx;
            if (px < 0 || px >= 240) continue;
            float d = sqrtf((float)(dx * dx + dy * dy));
            float cov = r - d + 0.5f;
            if (cov <= 0.0f) continue;
            if (cov > 1.0f) cov = 1.0f;
            draw_fill((unsigned)px, (unsigned)py, 1, 1, blend565(bg_col, col, cov));
        }
    }
}

static void render_adsr_graphic_va(unsigned cx, unsigned cy, unsigned w, unsigned h,
                                   const char *title, int atk, int dec, int sus, int rel,
                                   int eg_depth, const char *extra_badge,
                                   uint16_t line_pos_col, uint16_t fill_pos_col, float scan_pos) {
    if (!ui_band_overlaps(cy, h)) return;
    const uint16_t va_amber = line_pos_col;
    const uint16_t va_red   = 0xF228;
    const uint16_t va_grid  = 0x18E3;
    const uint16_t va_bg    = 0x0841;

    draw_fill(cx, cy, w, h, va_bg);
    draw_fill(cx, cy, w, 1, 0x3186);

    /* Subtle horizontal & vertical studio grid */
    for (unsigned gy = cy + 20; gy < cy + h - 6; gy += 16) {
        draw_fill(cx + 2, gy, w - 4, 1, va_grid);
    }
    for (unsigned gx = cx + 44; gx < cx + w - 10; gx += 44) {
        draw_fill(gx, cy + 16, 1, h - 20, va_grid);
    }

    int floor_y = (int)cy + (int)h - 10;
    int top_y   = (int)cy + 18;
    int act_h   = floor_y - top_y;

    bool no_rel = (rel < 0);
    bool no_dec = (dec < 0);
    if (title && title[0] != '\0') {
        draw_text_aa(cx + 6, cy + 2, title, &font_jb_11, 0x9CF3, va_bg);
    }
    if (extra_badge) {
        unsigned bw = aa_text_width(&font_jb_11, extra_badge);
        draw_text_aa(cx + w - 6U - bw, cy + 2, extra_badge, &font_jb_11, va_amber, va_bg);
    } else {
        char dep_str[20];
        uint16_t dcol = 0x9CF3;
        if (eg_depth > 0) {
            snprintf(dep_str, sizeof(dep_str), "DEPTH:+%d", eg_depth);
            dcol = va_amber;
        } else if (eg_depth < 0) {
            snprintf(dep_str, sizeof(dep_str), "DEPTH:%d INV", eg_depth);
            dcol = no_rel ? va_amber : va_red;
        } else {
            snprintf(dep_str, sizeof(dep_str), "DEPTH:0");
        }
        unsigned bw = aa_text_width(&font_jb_11, dep_str);
        draw_text_aa(cx + w - 6U - bw, cy + 2, dep_str, &font_jb_11, dcol, va_bg);
    }

    int a_max = no_rel ? 70 : (no_dec ? 68 : 46);
    int d_max = no_rel ? 70 : 46;
    int a_w = (atk == 0) ? 0 : (2 + (atk * a_max) / 127);
    int d_w = (no_dec || dec == 0) ? 0 : (2 + (dec * d_max) / 127);
    int s_w = no_rel ? 60 : (no_dec ? 64 : 54);
    int r_w = (no_rel || rel == 0) ? 0 : (2 + (rel * (no_dec ? 68 : 54)) / 127);

    int x0 = (int)cx + 9;
    int x1 = x0 + a_w;
    int x2 = x1 + d_w;
    int x3 = x2 + s_w;
    int x4 = x3 + r_w;

    if (eg_depth == 0) {
        draw_fill((unsigned)x0, (unsigned)floor_y, (unsigned)(x4 - x0), 2, 0x4A49);
        draw_aa_dot(x0, floor_y, 2.4f, 0xFFFF, va_bg);
        draw_aa_dot(x4, floor_y, 2.4f, 0xFFFF, va_bg);
        return;
    }

    bool inv = (eg_depth < 0);
    int abs_dep = inv ? -eg_depth : eg_depth;
    if (abs_dep > 63) abs_dep = 63;
    float peak_span = (float)(abs_dep * act_h) / 63.0f;
    uint16_t line_col = (inv && !no_rel && !no_dec) ? va_red : line_pos_col;
    uint16_t fill_tint_col = (inv && !no_rel && !no_dec) ? va_red : fill_pos_col;

    int base_y = inv ? top_y : floor_y;
    float s_y    = (no_dec || !inv)
                       ? ((float)floor_y - ((float)sus * peak_span) / 127.0f)
                       : ((float)top_y + ((float)sus * peak_span) / 127.0f);
    float peak_y = no_dec ? s_y : (inv ? ((float)top_y + peak_span) : ((float)floor_y - peak_span));
    float atk_span = no_dec ? (s_y - (float)base_y) : (inv ? peak_span : -peak_span);

    /* Precompute 1D vertical gradient LUT only for rows inside the active render band */
    uint16_t fill_lut[128];
    uint16_t grid_lut[128];
    int lut_y0 = ((int)ui_clip_top > (int)cy) ? (int)ui_clip_top : (int)cy;
    int lut_y1 = ((int)ui_clip_bot < (int)(cy + h)) ? (int)ui_clip_bot : (int)(cy + h);
    if (h <= 128U) {
        for (int py = lut_y0; py < lut_y1; py++) {
            float dist_from_base = (float)(inv ? (py - base_y) : (base_y - py));
            float frac = (peak_span > 1.0f) ? (dist_from_base / peak_span) : 0.5f;
            if (frac < 0.0f) frac = 0.0f;
            if (frac > 1.0f) frac = 1.0f;
            float grad_alpha = 0.04f + 0.32f * sqrtf(frac);
            int idx = py - (int)cy;
            fill_lut[idx] = blend565(va_bg, fill_tint_col, grad_alpha);
            grid_lut[idx] = blend565(va_grid, fill_tint_col, grad_alpha);
        }
    }

    /* Attack (curved segments; 0-attack vertical line drawn after Decay fill so it isn't overwritten) */
    if (a_w > 0) {
        for (int x = 0; x < a_w; x++) {
            float t0 = (float)x / (float)a_w;
            float t1 = (float)(x + 1) / (float)a_w;
            float y0 = (float)base_y + (t0 * (2.0f - t0)) * atk_span;
            float y1 = (float)base_y + (t1 * (2.0f - t1)) * atk_span;
            draw_aa_line_seg(x0 + x, y0, x0 + x + 1, y1, 2.0f, line_col, va_bg, va_grid, cx, cy, w, h, base_y, inv, fill_lut, grid_lut);
        }
    }
    /* Decay (exponential drop matching EPIC Web: fast initial drop easing into Sustain) */
    if (d_w > 0) {
        for (int x = 0; x < d_w; x++) {
            float t0 = (float)x / (float)d_w;
            float t1 = (float)(x + 1) / (float)d_w;
            float y0 = peak_y + (t0 * (2.0f - t0)) * (s_y - peak_y);
            float y1 = peak_y + (t1 * (2.0f - t1)) * (s_y - peak_y);
            draw_aa_line_seg(x1 + x, y0, x1 + x + 1, y1, 2.0f, line_col, va_bg, va_grid, cx, cy, w, h, base_y, inv, fill_lut, grid_lut);
        }
    }
    /* Sustain */
    draw_aa_line_seg(x2, s_y, x3, s_y, 2.0f, line_col, va_bg, va_grid, cx, cy, w, h, base_y, inv, fill_lut, grid_lut);
    /* Release */
    if (r_w > 0) {
        float rel_span = (float)base_y - s_y;
        for (int x = 0; x < r_w; x++) {
            float t0 = (float)x / (float)r_w;
            float t1 = (float)(x + 1) / (float)r_w;
            float y0 = s_y + (t0 * (2.0f - t0)) * rel_span;
            float y1 = s_y + (t1 * (2.0f - t1)) * rel_span;
            draw_aa_line_seg(x3 + x, y0, x3 + x + 1, y1, 2.0f, line_col, va_bg, va_grid, cx, cy, w, h, base_y, inv, fill_lut, grid_lut);
        }
    }

    /* Crisp vertical strokes for 0-time Attack / Decay / Release (drawn after fills) */
    if (a_w == 0) {
        int vy = (int)roundf(peak_y);
        int top_v = inv ? base_y : vy;
        int bot_v = inv ? vy : base_y;
        if (bot_v > top_v) draw_fill((unsigned)x0, (unsigned)top_v, 2, (unsigned)(bot_v - top_v), line_col);
    }
    if (d_w == 0) {
        int vy0 = (int)roundf(peak_y), vy1 = (int)roundf(s_y);
        int top_v = (vy0 < vy1) ? vy0 : vy1;
        int bot_v = (vy0 > vy1) ? vy0 : vy1;
        if (bot_v > top_v) draw_fill((unsigned)x1, (unsigned)top_v, 2, (unsigned)(bot_v - top_v), line_col);
    }
    if (!no_rel && r_w == 0) {
        int vy = (int)roundf(s_y);
        int top_v = inv ? base_y : vy;
        int bot_v = inv ? vy : base_y;
        if (bot_v > top_v) draw_fill((unsigned)x3, (unsigned)top_v, 2, (unsigned)(bot_v - top_v), line_col);
    }

    /* Smooth Round Vertex Node Dots */
    draw_aa_dot(x0, base_y,              2.4f, 0xFFFF, va_bg);
    if (!no_dec) {
        draw_aa_dot(x1, (int)roundf(peak_y), 2.4f, 0xFFFF, blend565(va_bg, line_col, 0.36f));
    }
    draw_aa_dot(x2, (int)roundf(s_y),    2.4f, 0xFFFF, blend565(va_bg, line_col, 0.25f));
    draw_aa_dot(x3, (int)roundf(s_y),    2.4f, 0xFFFF, blend565(va_bg, line_col, 0.25f));
    if (!no_rel) {
        draw_aa_dot(x4, base_y,          2.4f, 0xFFFF, va_bg);
    }

    if (scan_pos >= 0.0f && eg_depth != 0) {
        int px = x0;
        float py_f = (float)base_y;
        if (scan_pos < 1.0f) {
            float u = scan_pos;
            px = x0 + (int)roundf(u * (float)a_w);
            py_f = (a_w > 0) ? ((float)base_y + (u * (2.0f - u)) * atk_span) : peak_y;
        } else if (scan_pos < 2.0f) {
            float u = scan_pos - 1.0f;
            px = x1 + (int)roundf(u * (float)d_w);
            py_f = (d_w > 0) ? (peak_y + (u * (2.0f - u)) * (s_y - peak_y)) : s_y;
        } else if (scan_pos < 3.0f || no_rel) {
            float u = (scan_pos < 3.0f) ? (scan_pos - 2.0f) : 0.5f;
            px = x2 + (int)roundf(u * (float)s_w);
            py_f = s_y;
        } else {
            float u = scan_pos - 3.0f;
            if (u > 1.0f) u = 1.0f;
            px = x3 + (int)roundf(u * (float)r_w);
            py_f = (r_w > 0) ? (s_y + (u * (2.0f - u)) * ((float)base_y - s_y)) : s_y;
        }
        draw_fill((unsigned)px, (unsigned)top_y, 1, (unsigned)(floor_y - top_y + 1), 0x9CD3);
        draw_aa_dot(px, (int)roundf(py_f), 1.8f, 0xFFFF, line_col);
    }
}

static void render_glide_graphic(unsigned cx, unsigned cy, unsigned w, unsigned h, int glide_val, uint16_t line_col) {
    if (!ui_band_overlaps(cy, h)) return;
    const uint16_t va_grid = 0x18E3;
    const uint16_t va_bg   = 0x0841;

    draw_fill(cx, cy, w, h, va_bg);
    draw_fill(cx, cy, w, 1, 0x3186);

    for (unsigned gy = cy + 12; gy < cy + h - 6; gy += 16) {
        draw_fill(cx + 2, gy, w - 4, 1, va_grid);
    }
    for (unsigned gx = cx + 44; gx < cx + w - 10; gx += 44) {
        draw_fill(gx, cy + 6, 1, h - 12, va_grid);
    }

    int floor_y = (int)cy + (int)h - 10;
    int top_y   = (int)cy + 8;
    float span_y = (float)(floor_y - top_y);

    int x0    = (int)cx + 9;
    int x_end = (int)cx + (int)w - 9;
    int max_w = x_end - x0;
    int g_w   = (glide_val <= 0) ? 0 : (2 + (glide_val * (max_w - 2)) / 127);
    int x1    = x0 + g_w;

    uint16_t fill_lut[128];
    uint16_t grid_lut[128];
    int lut_y0 = ((int)ui_clip_top > (int)cy) ? (int)ui_clip_top : (int)cy;
    int lut_y1 = ((int)ui_clip_bot < (int)(cy + h)) ? (int)ui_clip_bot : (int)(cy + h);
    if (h <= 128U) {
        for (int py = lut_y0; py < lut_y1; py++) {
            float dist_from_base = (float)(floor_y - py);
            float frac = (span_y > 1.0f) ? (dist_from_base / span_y) : 0.5f;
            if (frac < 0.0f) frac = 0.0f;
            if (frac > 1.0f) frac = 1.0f;
            float grad_alpha = 0.04f + 0.32f * sqrtf(frac);
            int idx = py - (int)cy;
            fill_lut[idx] = blend565(va_bg, line_col, grad_alpha);
            grid_lut[idx] = blend565(va_grid, line_col, grad_alpha);
        }
    }

    if (g_w > 0) {
        for (int x = 0; x < g_w; x++) {
            float t0 = (float)x / (float)g_w;
            float t1 = (float)(x + 1) / (float)g_w;
            float y0 = (float)floor_y - (t0 * t0) * span_y;
            float y1 = (float)floor_y - (t1 * t1) * span_y;
            draw_aa_line_seg(x0 + x, y0, x0 + x + 1, y1, 2.0f, line_col, va_bg, va_grid, cx, cy, w, h, floor_y, false, fill_lut, grid_lut);
        }
    }
    if (g_w == 0) {
        draw_fill((unsigned)x0, (unsigned)top_y, 2, (unsigned)(floor_y - top_y), line_col);
    }

    draw_aa_dot(x0, floor_y, 2.4f, 0xFFFF, va_bg);
    draw_aa_dot(x1, top_y,   2.4f, 0xFFFF, blend565(va_bg, line_col, 0.36f));

    if (glide_val > 0 && g_w > 0 && latched_glide_prog >= 0.0f) {
        float gp = latched_glide_prog;
        if (gp > 1.0f) gp = 1.0f;
        int px = (latched_glide_dir < 0)
            ? (x1 - (int)roundf(gp * (float)g_w))
            : (x0 + (int)roundf(gp * (float)g_w));
        if (px >= x0 && px <= x1) {
            float tx = (float)(px - x0) / (float)g_w;
            int py_curve = (int)roundf((float)floor_y - (tx * tx) * span_y);
            draw_aa_dot(px, py_curve, 2.4f, 0xFFFF, line_col);
        }
    }
}

static void draw_text_aa_2x(unsigned x, unsigned y, const char *s, const AAFont *f, uint16_t fg, uint16_t bg) {
    if (!ui_band_overlaps(y, (unsigned)f->height * 2U)) return;
    int cx = (int)x;
    while (s && *s) {
        unsigned char c = (unsigned char)*s++;
        if (c < 32 || c > 126) c = '?';
        const AAGlyph *g = &f->glyphs[c - 32];
        const uint8_t *p = &f->data[g->offset];
        unsigned idx = 0;
        for (unsigned row = 0; row < g->h; row++) {
            unsigned py = y + row * 2U;
            if (py >= 239U) { idx += g->w; continue; }
            for (unsigned col = 0; col < g->w; col++) {
                uint8_t byte = p[idx >> 1];
                uint8_t q = (idx & 1U) ? (byte & 0x0FU) : (byte >> 4);
                idx++;
                if (q <= 1U) continue;
                int px = cx + (int)(col * 2U);
                if (px < 0 || px >= 239) continue;
                uint16_t col565 = (q >= 12U) ? fg : blend565(bg, fg, (float)q / 15.0f);
                draw_fill((unsigned)px, py, 2, 2, col565);
            }
        }
        cx += (int)g->adv * 2;
    }
}

static float lfo_wave_eval(int wave, float f, int seg_idx) {
    switch (wave % 6) {
        case 0: /* TRI */
            if (f < 0.25f) return 4.0f * f;
            if (f < 0.75f) return 2.0f - 4.0f * f;
            return 4.0f * f - 4.0f;
        case 1: /* SIN */
            return sinf(f * 6.2831853f);
        case 2: /* SAW UP */
            return -1.0f + 2.0f * f;
        case 3: /* SAW DN */
            return 1.0f - 2.0f * f;
        case 4: /* SQR */
            return (f < 0.5f) ? 1.0f : -1.0f;
        default: { /* RND / S&H */
            unsigned h = ((unsigned)seg_idx * 2654435761U) ^ (((unsigned)seg_idx * 1597U) << 4);
            h ^= (h >> 13);
            h *= 1274126177U;
            return -1.0f + 2.0f * ((float)(h & 0xFFU) / 255.0f);
        }
    }
}

static float filter_eval_resp(int type, bool is_f2, float u, int cutoff, int reso) {
    if (type == 0) return 1.0f; /* OFF / bypass */
    float cu = 0.08f + ((float)clamp_val(cutoff, 0, 127) / 127.0f) * 0.84f;
    float s = (!is_f2 && (type == 1 || type == 2)) ? 13.0f : 8.5f;
    float d = (u - cu) * s;
    float r = (float)clamp_val(reso, 0, 127) / 127.0f;
    float bump = r * 0.72f / (1.0f + d * d * 2.2f);
    float val = 1.0f;
    if (!is_f2) {
        if (type == 1 || type == 3) { /* LP */
            val = (d <= 0.0f) ? 1.0f : (1.0f / (1.0f + d * d));
            val += bump;
        } else { /* HP (2, 4) */
            val = (d >= 0.0f) ? 1.0f : (1.0f / (1.0f + d * d));
            val += bump;
        }
    } else {
        if (type == 1) { /* LP12 */
            val = ((d <= 0.0f) ? 1.0f : (1.0f / (1.0f + d * d))) + bump;
        } else if (type == 2) { /* HP12 */
            val = ((d >= 0.0f) ? 1.0f : (1.0f / (1.0f + d * d))) + bump;
        } else if (type == 3) { /* BP12 */
            val = (1.0f / (1.0f + d * d)) * (1.0f + r * 0.72f);
        } else { /* NOTCH (4) */
            val = 1.0f - (0.90f / (1.0f + d * d * (2.5f + r * 3.0f)));
        }
    }
    if (val < 0.0f) val = 0.0f;
    if (val > 1.75f) val = 1.75f;
    return val;
}

static void render_dual_filter_va(unsigned cx, unsigned cy, unsigned w, unsigned h) {
    if (!ui_band_overlaps(cy, h)) return;
    const uint16_t va_bg     = 0x0841;
    const uint16_t va_grid   = 0x18E3;
    const uint16_t va_red    = 0xF228;
    const uint16_t va_purple = 0xAABE;
    const uint16_t va_amber  = 0xFBE0;
    const uint16_t va_cyan   = 0x079F;
    draw_fill(cx, cy, w, h, va_bg);
    draw_fill(cx, cy, w, 1, 0x3186);

    for (unsigned gy = cy + 20U; gy < cy + h - 6U; gy += 16U) {
        draw_fill(cx + 2U, gy, w - 4U, 1, va_grid);
    }
    for (unsigned gx = cx + 44U; gx < cx + w - 10U; gx += 44U) {
        draw_fill(gx, cy + 20U, 1, h - 24U, va_grid);
    }

    char b1[20], b2[24];
    snprintf(b1, sizeof(b1), "F1:%s", flt_types[flt_type % 5]);
    draw_text_aa(cx + 8U, cy + 4U, b1, &font_jb_11, (flt_type > 0) ? va_red : 0x7BEF, va_bg);
    if (flt2_type > 0) {
        snprintf(b2, sizeof(b2), "F2:%s %s", flt2_types[flt2_type % 5], flt_routing ? "PAR" : "SER");
    } else {
        snprintf(b2, sizeof(b2), "F2:OFF");
    }
    unsigned bw2 = aa_text_width(&font_jb_11, b2);
    draw_text_aa(cx + w - 8U - bw2, cy + 4U, b2, &font_jb_11, (flt2_type > 0) ? va_amber : 0x7BEF, va_bg);

    int x0 = (int)cx + 10;
    int plot_w = (int)w - 20;
    int floor_y = (int)cy + (int)h - 10;
    int base_y = (int)cy + 58;
    float pass_h = (float)(floor_y - base_y);

    uint16_t f1_fill_lut[116], f1_grid_lut[116];
    uint16_t f2_fill_lut[116], f2_grid_lut[116];
    uint16_t both_fill_lut[116], both_grid_lut[116];
    int lut_y0 = ((int)ui_clip_top > (int)cy) ? (int)ui_clip_top : (int)cy;
    int lut_y1 = ((int)ui_clip_bot < (int)(cy + h)) ? (int)ui_clip_bot : (int)(cy + h);
    uint16_t f1_line_col = (flt_type > 0) ? va_red : 0x4A49;
    uint16_t f1_fill_col = (flt_type > 0) ? va_purple : 0x4A49;
    if (h <= 116U) {
        for (int py = lut_y0; py < lut_y1; py++) {
            float frac = (pass_h > 1.0f) ? ((float)(floor_y - py) / pass_h) : 0.5f;
            if (frac < 0.0f) frac = 0.0f;
            if (frac > 1.0f) frac = 1.0f;
            float alpha = 0.05f + 0.28f * sqrtf(frac);
            int idx = py - (int)cy;
            f1_fill_lut[idx]   = blend565(va_bg,   f1_fill_col, alpha);
            f1_grid_lut[idx]   = blend565(va_grid, f1_fill_col, alpha);
            f2_fill_lut[idx]   = blend565(va_bg,   va_cyan,     alpha);
            f2_grid_lut[idx]   = blend565(va_grid, va_cyan,     alpha);
            both_fill_lut[idx] = blend565(f1_fill_lut[idx], va_cyan, alpha);
            both_grid_lut[idx] = blend565(f1_grid_lut[idx], va_cyan, alpha);
        }
    }

    int eff_c2 = flt_link ? clamp_val(flt_cutoff + (flt2_cutoff - 64), 0, 127) : flt2_cutoff;
    int clip_lo = ((int)ui_clip_top > (int)cy) ? (int)ui_clip_top : (int)cy;
    int clip_hi = ((int)ui_clip_bot < floor_y) ? (int)ui_clip_bot : floor_y;

    /* Translucent layered fills (Violet for F1, Cyan for F2, blended where they overlap) */
    for (int px = 0; px <= plot_w; px++) {
        float u = (float)px / (float)plot_w;
        int iy1 = (int)roundf((float)floor_y - filter_eval_resp(flt_type, false, u, flt_cutoff, flt_reso) * pass_h);
        int iy2 = (flt2_type > 0)
            ? (int)roundf((float)floor_y - filter_eval_resp(flt2_type, true, u, eff_c2, flt2_reso) * pass_h)
            : floor_y + 10;
        int top_all = (iy1 < iy2) ? iy1 : iy2;
        if (top_all < clip_lo) top_all = clip_lo;
        int col_x = x0 + px;
        bool on_vgrid = (col_x >= (int)cx + 44 && col_x < (int)(cx + w) - 10 && ((col_x - ((int)cx + 44)) % 44) == 0);
        for (int py = top_all; py < clip_hi; py++) {
            bool in1 = (py >= iy1);
            bool in2 = (flt2_type > 0 && py >= iy2);
            if (!in1 && !in2) continue;
            bool on_hgrid = (py >= (int)cy + 20 && py < (int)(cy + h) - 6 && ((py - ((int)cy + 20)) & 15) == 0);
            int idx = py - (int)cy;
            uint16_t c;
            if (in1 && in2) c = (on_vgrid || on_hgrid) ? both_grid_lut[idx] : both_fill_lut[idx];
            else if (in1)   c = (on_vgrid || on_hgrid) ? f1_grid_lut[idx]   : f1_fill_lut[idx];
            else            c = (on_vgrid || on_hgrid) ? f2_grid_lut[idx]   : f2_fill_lut[idx];
            draw_fill((unsigned)col_x, (unsigned)py, 1, 1, c);
        }
    }

    float prev_y1 = (float)floor_y - filter_eval_resp(flt_type, false, 0.0f, flt_cutoff, flt_reso) * pass_h;
    for (int px = 0; px < plot_w; px++) {
        float u = (float)(px + 1) / (float)plot_w;
        float cur_y1 = (float)floor_y - filter_eval_resp(flt_type, false, u, flt_cutoff, flt_reso) * pass_h;
        draw_aa_line_seg(x0 + px, prev_y1, x0 + px + 1, cur_y1, 2.0f, f1_line_col, va_bg, va_grid,
                         cx, cy, w, h, floor_y, false, NULL, NULL);
        prev_y1 = cur_y1;
    }

    if (flt2_type > 0) {
        float prev_y2 = (float)floor_y - filter_eval_resp(flt2_type, true, 0.0f, eff_c2, flt2_reso) * pass_h;
        for (int px = 0; px < plot_w; px++) {
            float u = (float)(px + 1) / (float)plot_w;
            float cur_y2 = (float)floor_y - filter_eval_resp(flt2_type, true, u, eff_c2, flt2_reso) * pass_h;
            draw_aa_line_seg(x0 + px, prev_y2, x0 + px + 1, cur_y2, 2.0f, va_amber, va_bg, va_grid,
                             cx, cy, w, h, floor_y, false, NULL, NULL);
            prev_y2 = cur_y2;
        }
        float cu2 = 0.08f + ((float)eff_c2 / 127.0f) * 0.84f;
        int nx2 = x0 + (int)roundf(cu2 * (float)plot_w);
        int ny2 = (int)roundf((float)floor_y - filter_eval_resp(flt2_type, true, cu2, eff_c2, flt2_reso) * pass_h);
        draw_aa_dot(nx2, ny2, 2.4f, 0xFFFF, va_amber);
    }

    if (flt_type > 0) {
        float cu1 = 0.08f + ((float)flt_cutoff / 127.0f) * 0.84f;
        int nx1 = x0 + (int)roundf(cu1 * (float)plot_w);
        int ny1 = (int)roundf((float)floor_y - filter_eval_resp(flt_type, false, cu1, flt_cutoff, flt_reso) * pass_h);
        draw_aa_dot(nx1, ny1, 2.4f, 0xFFFF, va_red);
    }
}

static void render_drive_va(unsigned cx, unsigned cy, unsigned w, unsigned h) {
    if (!ui_band_overlaps(cy, h)) return;
    const uint16_t va_bg = 0x0841, va_grid = 0x18E3, va_amber = 0xFBE0, va_cyan = 0x079F;
    draw_fill(cx, cy, w, h, va_bg);
    draw_fill(cx, cy, w, 1, 0x3186);

    int x0 = (int)cx + 12, plot_w = (int)w - 24;
    int mid_y = (int)cy + 65;
    draw_fill(cx + 4U, (unsigned)mid_y, w - 8U, 1, va_grid);
    draw_fill(cx + w / 2U, cy + 20U, 1, h - 24U, va_grid);

    char b1[20], b2[20];
    snprintf(b1, sizeof(b1), "DRV:%s", drive_curves[drive_curve % 5]);
    draw_text_aa(cx + 8U, cy + 4U, b1, &font_jb_11, (drive_curve > 0) ? va_amber : 0x7BEF, va_bg);
    if (flt_fm_amt > 0) snprintf(b2, sizeof(b2), "FM:%s", flt_fm_sources[flt_fm_src % 4]);
    else snprintf(b2, sizeof(b2), "FM:OFF");
    unsigned bw2 = aa_text_width(&font_jb_11, b2);
    draw_text_aa(cx + w - 8U - bw2, cy + 4U, b2, &font_jb_11, (flt_fm_amt > 0) ? va_cyan : 0x7BEF, va_bg);

    uint16_t fill_lut[116], grid_lut[116];
    for (int i = 0; i < (int)h && i < 116; i++) {
        fill_lut[i] = va_bg;
        grid_lut[i] = va_grid;
    }
    float gain = 1.0f + ((float)drive_amt / 127.0f) * 4.5f;
    float amp_span = 38.0f;
    uint16_t col = (drive_curve > 0 && drive_amt > 0) ? va_amber : 0x4A49;
    float prev_y = (float)mid_y;
    for (int px = 0; px <= plot_w; px++) {
        float x = ((float)px / (float)plot_w) * 2.0f - 1.0f;
        float gx = x * gain;
        float y = x;
        switch (drive_curve % 5) {
            case 0: y = x; break;
            case 1: y = gx / (1.0f + fabsf(gx)); break; /* TANH-like */
            case 2: y = (gx >= 0.0f) ? (gx / (1.0f + gx)) : (gx / (1.0f - 2.0f * gx)); break; /* DIODE */
            case 3: y = sinf(gx * 1.5707963f); break; /* SINE FOLD */
            case 4: y = gx / (1.0f + 0.7f * gx * gx); break; /* MOOG FB */
        }
        if (y > 1.0f) y = 1.0f;
        if (y < -1.0f) y = -1.0f;
        float cur_y = (float)mid_y - y * amp_span;
        if (px > 0) {
            draw_aa_line_seg(x0 + px - 1, prev_y, x0 + px, cur_y, 2.0f, col, va_bg, va_grid,
                             cx, cy, w, h, mid_y, false, fill_lut, grid_lut);
        }
        prev_y = cur_y;
    }
}

static void render_keytrack_va(unsigned cx, unsigned cy, unsigned w, unsigned h) {
    if (!ui_band_overlaps(cy, h)) return;
    const uint16_t va_bg = 0x0841, va_grid = 0x18E3, va_purple = 0xAABE;
    draw_fill(cx, cy, w, h, va_bg);
    draw_fill(cx, cy, w, 1, 0x3186);

    int x0 = (int)cx + 12, plot_w = (int)w - 24;
    int top_y = (int)cy + 6;
    int floor_y = (int)cy + (int)h - 14;
    int mid_y = (top_y + floor_y) / 2;

    const char *octs[] = {"A1", "A2", "A3", "A4", "A5", "A6", "A7"};
    for (int i = 0; i < 7; i++) {
        unsigned ox = (unsigned)(x0 + (i * plot_w) / 6);
        draw_fill(ox, (unsigned)top_y, 1, (unsigned)(floor_y - top_y), va_grid);
        draw_text_aa(ox - 5U, cy + h - 13U, octs[i], &font_jb_11, (i == 3) ? 0xFBE0 : 0x7BEF, va_bg);
    }
    draw_fill(cx + 4U, (unsigned)mid_y, w - 8U, 1, va_grid);

    int curve_val = (int)key_trk_exp - 64;

    if (!key_trk_sw) {
        draw_fill((unsigned)x0, (unsigned)mid_y, (unsigned)plot_w, 2, 0x4A49);
        return;
    }

    uint16_t fill_lut[116], grid_lut[116];
    int lut_y0 = ((int)ui_clip_top > (int)cy) ? (int)ui_clip_top : (int)cy;
    int lut_y1 = ((int)ui_clip_bot < (int)(cy + h)) ? (int)ui_clip_bot : (int)(cy + h);
    float total_span = (float)(floor_y - top_y);
    if (h <= 116U) {
        for (int py = lut_y0; py < lut_y1; py++) {
            float frac = (total_span > 1.0f) ? ((float)(floor_y - py) / total_span) : 0.5f;
            if (frac < 0.0f) frac = 0.0f;
            if (frac > 1.0f) frac = 1.0f;
            float alpha = 0.04f + 0.30f * sqrtf(frac);
            fill_lut[py - (int)cy] = blend565(va_bg,   va_purple, alpha);
            grid_lut[py - (int)cy] = blend565(va_grid, va_purple, alpha);
        }
    }

    float exp_offset = ((float)key_trk_exp - 64.0f) / 64.0f;
    float dep_scale = (float)key_trk_dep / 64.0f;
    float prev_y = (float)mid_y;
    for (int px = 0; px <= plot_w; px++) {
        float note = 33.0f + ((float)px / (float)plot_w) * 72.0f;
        float note_offset = note - 69.0f;
        float exp_weight = exp2f((note_offset * (1.0f / 36.0f)) * exp_offset);
        float octaves = (note_offset * (1.0f / 12.0f)) * dep_scale * exp_weight;
        float cur_y = (float)mid_y - octaves * 3.8f;
        if (cur_y < (float)top_y) cur_y = (float)top_y;
        if (cur_y > (float)floor_y) cur_y = (float)floor_y;
        if (px > 0) {
            draw_aa_line_seg(x0 + px - 1, prev_y, x0 + px, cur_y, 2.0f, va_purple, va_bg, va_grid,
                             cx, cy, w, h, floor_y, false, fill_lut, grid_lut);
        }
        prev_y = cur_y;
    }
    draw_aa_dot(x0 + plot_w / 2, mid_y, 2.4f, 0xFFFF, va_purple);
}

static void draw_echo_hemi(int cx, int base_y, float rx, float ry, uint16_t col, int side_mask, int thick, unsigned box_y, unsigned box_h) {
    /* Upper hemisphere (indices 16..32 where sin <= 0 -> y <= base_y).
     * side_mask: 0 = full upper arch, -1 = left quadrant (16..24), +1 = right quadrant (24..32) */
    static const int8_t c32[33] = {
        127, 125, 117, 106, 90, 71, 49, 25, 0, -25, -49, -71, -90, -106, -117, -125,
        -127, -125, -117, -106, -90, -71, -49, -25, 0, 25, 49, 71, 90, 106, 117, 125, 127
    };
    static const int8_t s32[33] = {
        0, 25, 49, 71, 90, 106, 117, 125, 127, 125, 117, 106, 90, 71, 49, 25,
        0, -25, -49, -71, -90, -106, -117, -125, -127, -125, -117, -106, -90, -71, -49, -25, 0
    };
    int clip_lo = ((int)ui_clip_top > (int)box_y + 18) ? (int)ui_clip_top : ((int)box_y + 18);
    int clip_hi = ((int)ui_clip_bot < (int)(box_y + box_h) - 2) ? (int)ui_clip_bot : ((int)(box_y + box_h) - 2);
    if (thick < 1) thick = 1;
    if (thick > 3) thick = 3;
    int half = thick / 2;
    int i_start = (side_mask > 0) ? 24 : 16;
    int i_end   = (side_mask < 0) ? 24 : 32;
    for (int i = i_start; i < i_end; i++) {
        int x1 = cx + (int)roundf(((float)c32[i] * (1.0f / 127.0f)) * rx);
        int y1 = base_y + (int)roundf(((float)s32[i] * (1.0f / 127.0f)) * ry);
        int x2 = cx + (int)roundf(((float)c32[i + 1] * (1.0f / 127.0f)) * rx);
        int y2 = base_y + (int)roundf(((float)s32[i + 1] * (1.0f / 127.0f)) * ry);
        int dx = x2 - x1, dy = y2 - y1;
        int steps = (dx < 0 ? -dx : dx);
        int ady = (dy < 0 ? -dy : dy);
        if (ady > steps) steps = ady;
        if (steps < 1) steps = 1;
        for (int s = 0; s <= steps; s++) {
            int px = x1 + (dx * s) / steps - half;
            int py = y1 + (dy * s) / steps - half;
            int px1 = px + thick;
            int py1 = py + thick;
            if (px < 10) px = 10;
            if (px1 > 230) px1 = 230;
            if (py < clip_lo) py = clip_lo;
            if (py1 > clip_hi) py1 = clip_hi;
            if (px1 > px && py1 > py) {
                draw_fill((unsigned)px, (unsigned)py, (unsigned)(px1 - px), (unsigned)(py1 - py), col);
            }
        }
    }
}

static void render_delay_va(unsigned cx, unsigned cy, unsigned w, unsigned h) {
    if (!ui_band_overlaps(cy, h)) return;
    const uint16_t va_bg = 0x0841, va_grid = 0x18E3, va_cyan = 0x079F, va_amber = 0xFBE0;
    draw_fill(cx, cy, w, h, va_bg);
    draw_fill(cx, cy, w, 1, 0x3186);

    int mid_x = (int)(cx + w / 2U);
    int base_y = (int)cy + (int)h - 10;
    draw_fill(cx + 12U, (unsigned)base_y, w - 24U, 1, va_grid);
    draw_fill((unsigned)mid_x, cy + 20U, 1, (unsigned)(base_y - ((int)cy + 20)), va_grid);

    static const char *delay_mode_full[6] = {"SINGLE", "PING PONG", "DUAL TAP", "SPACE 1", "SPACE 2", "SPACE 3"};
    char b2[16];
    draw_text_aa(cx + 8U, cy + 4U, DelaySw_LCD ? delay_mode_full[DelayMode_LCD % 6] : "OFF", &font_jb_11, DelaySw_LCD ? va_cyan : 0x7BEF, va_bg);
    snprintf(b2, sizeof(b2), "MIX:%d", DelayMix_LCD);
    unsigned bw2 = aa_text_width(&font_jb_11, b2);
    draw_text_aa(cx + w - 8U - bw2, cy + 4U, b2, &font_jb_11, 0x9CF3, va_bg);

    int num_taps = 2 + ((int)DelayFb_LCD * 4) / 127; /* 2..6 receding upper-hemisphere arches */
    int thick    = 1 + ((int)DelayFb_LCD >= 42 ? 1 : 0) + ((int)DelayFb_LCD >= 85 ? 1 : 0);
    float time_norm = (float)DelayTime_LCD / 127.0f;
    float fb_norm   = 0.35f + ((float)DelayFb_LCD / 127.0f) * 0.60f;
    float mix_norm  = 0.30f + ((float)DelayMix_LCD / 127.0f) * 0.70f;
    float rx_max    = 56.0f + time_norm * 42.0f;
    float ry_max    = 46.0f + time_norm * 34.0f;
    float spread    = (DelayMode_LCD == 1 || DelayMode_LCD == 2) ? (((float)DelayXpand_LCD / 127.0f) * 26.0f) : 0.0f;
    float wow_amt   = (DelayMode_LCD >= 3) ? (((float)DelayWow_LCD / 127.0f) * 4.5f) : 0.0f;
    float pulse_pos = latched_dly_u * (float)(num_taps + 1);

    for (int tap = num_taps; tap >= 1; tap--) {
        float frac = (float)tap / 6.0f;
        float rx = 14.0f + frac * (rx_max - 14.0f);
        float ry = 12.0f + frac * (ry_max - 12.0f);
        if (wow_amt > 0.1f) {
            float wob = sinf((float)tap * 1.9f + latched_dly_u * 6.2831853f) * wow_amt;
            rx += wob;
            ry += wob * 0.8f;
        }
        float alpha = mix_norm;
        for (int k = 1; k < tap; k++) alpha *= fb_norm;
        float dist_to_pulse = fabsf(pulse_pos - (float)tap);
        if (DelaySw_LCD && dist_to_pulse < 0.7f) alpha += (1.0f - dist_to_pulse / 0.7f) * 0.45f;
        if (alpha > 1.0f) alpha = 1.0f;

        if (!DelaySw_LCD) {
            draw_echo_hemi(mid_x, base_y, rx, ry, 0x3186, 0, thick, cy, h);
        } else if (DelayMode_LCD == 1) { /* PING PONG: unaltered L/R quadrants pushed outward with top horizontal bridge */
            int side = (tap & 1) ? -1 : 1;
            uint16_t base_c = (side < 0) ? va_cyan : va_amber;
            uint16_t col = blend565(va_bg, base_c, alpha);
            float rx_pp = rx * 0.74f;
            float ry_pp = ry * 0.90f;
            int sp = (int)roundf(spread);
            draw_echo_hemi(mid_x + side * sp, base_y, rx_pp, ry_pp, col, side, thick, cy, h);
            if (sp > 0) {
                int half = thick / 2;
                int clip_lo = ((int)ui_clip_top > (int)cy + 18) ? (int)ui_clip_top : ((int)cy + 18);
                int clip_hi = ((int)ui_clip_bot < (int)(cy + h) - 2) ? (int)ui_clip_bot : ((int)(cy + h) - 2);
                int bx0 = (side < 0) ? (mid_x - sp) : mid_x;
                int bx1 = (side < 0) ? mid_x : (mid_x + sp);
                int by0 = base_y - (int)roundf(ry_pp) - half;
                int by1 = by0 + thick;
                if (bx0 < 10) bx0 = 10;
                if (bx1 > 230) bx1 = 230;
                if (by0 < clip_lo) by0 = clip_lo;
                if (by1 > clip_hi) by1 = clip_hi;
                if (bx1 > bx0 && by1 > by0) {
                    draw_fill((unsigned)bx0, (unsigned)by0, (unsigned)(bx1 - bx0), (unsigned)(by1 - by0), col);
                }
            }
        } else if (DelayMode_LCD == 2) { /* DUAL TAP: offset L/R arches */
            draw_echo_hemi(mid_x - (int)spread, base_y, rx * 0.74f, ry * 0.90f, blend565(va_bg, va_cyan, alpha), 0, thick, cy, h);
            draw_echo_hemi(mid_x + (int)spread, base_y, rx * 0.74f, ry * 0.90f, blend565(va_bg, va_amber, alpha), 0, thick, cy, h);
        } else {
            uint16_t base_c = (DelayMode_LCD >= 3 && (tap & 1)) ? va_amber : va_cyan;
            draw_echo_hemi(mid_x, base_y, rx, ry, blend565(va_bg, base_c, alpha), 0, thick, cy, h);
        }
    }

    /* Dry center node at bottom horizon */
    draw_aa_dot(mid_x, base_y, 2.8f, DelaySw_LCD ? 0xFFFF : 0x4A49, va_bg);

    /* Live Echo Pulse traveling outward across the upper hemisphere */
    if (DelaySw_LCD && pulse_pos > 0.15f && pulse_pos <= (float)num_taps + 0.3f) {
        float p_frac = pulse_pos / 6.0f;
        float p_max_frac = (float)num_taps / 6.0f;
        if (p_frac > p_max_frac) p_frac = p_max_frac;
        float prx = 14.0f + p_frac * (rx_max - 14.0f);
        float pry = 12.0f + p_frac * (ry_max - 12.0f);
        if (DelayMode_LCD == 1) {
            int cur_tap = (int)pulse_pos;
            if (cur_tap < 1) cur_tap = 1;
            int side = (cur_tap & 1) ? -1 : 1;
            int sp = (int)roundf(spread);
            /* 45 deg up into the active L or R quadrant */
            int px = mid_x + side * sp + (int)roundf((float)side * (prx * 0.74f) * 0.707f);
            int py = base_y - (int)roundf((pry * 0.90f) * 0.707f);
            draw_aa_dot(px, py, 2.5f, 0xFFFF, (side < 0) ? va_cyan : va_amber);
        } else if (DelayMode_LCD == 2) {
            draw_aa_dot(mid_x - (int)spread - (int)(prx * 0.74f * 0.707f), base_y - (int)(pry * 0.90f * 0.707f), 2.2f, 0xFFFF, va_cyan);
            draw_aa_dot(mid_x + (int)spread + (int)(prx * 0.74f * 0.707f), base_y - (int)(pry * 0.90f * 0.707f), 2.2f, 0xFFFF, va_amber);
        } else {
            float ang = 3.14159265f * (1.0f - latched_dly_u); /* sweeps left -> top -> right along upper dome */
            int px = mid_x + (int)roundf(sinf(ang + 1.5707963f) * prx);
            int py = base_y - (int)roundf(sinf(ang) * pry);
            draw_aa_dot(px, py, 2.4f, 0xFFFF, va_cyan);
        }
    }
}

static void render_reverb_va(unsigned cx, unsigned cy, unsigned w, unsigned h) {
    if (!ui_band_overlaps(cy, h)) return;
    const uint16_t va_bg = 0x0841, va_grid = 0x18E3, va_purple = 0xAABE;
    draw_fill(cx, cy, w, h, va_bg);
    draw_fill(cx, cy, w, 1, 0x3186);

    for (unsigned gy = cy + 22U; gy < cy + h - 8U; gy += 22U) draw_fill(cx + 2U, gy, w - 4U, 1, va_grid);
    for (unsigned gx = cx + 44U; gx < cx + w - 10U; gx += 44U) draw_fill(gx, cy + 20U, 1, h - 24U, va_grid);

    char b2[16];
    draw_text_aa(cx + 8U, cy + 4U, ReverbSw_LCD ? reverb_mode_names[ReverbMode_LCD % 6] : "OFF", &font_jb_11, ReverbSw_LCD ? va_purple : 0x7BEF, va_bg);
    snprintf(b2, sizeof(b2), "MIX:%d", ReverbMix_LCD);
    unsigned bw2 = aa_text_width(&font_jb_11, b2);
    draw_text_aa(cx + w - 8U - bw2, cy + 4U, b2, &font_jb_11, 0x9CF3, va_bg);

    int x0 = (int)cx + 12, plot_w = (int)w - 24;
    int floor_y = (int)cy + (int)h - 10;
    int max_h = (int)h - 36;
    uint16_t col = ReverbSw_LCD ? va_purple : 0x4A49;

    uint16_t fill_lut[116], grid_lut[116];
    int lut_y0 = ((int)ui_clip_top > (int)cy) ? (int)ui_clip_top : (int)cy;
    int lut_y1 = ((int)ui_clip_bot < (int)(cy + h)) ? (int)ui_clip_bot : (int)(cy + h);
    if (h <= 116U) {
        for (int py = lut_y0; py < lut_y1; py++) {
            float frac = (max_h > 1) ? ((float)(floor_y - py) / (float)max_h) : 0.5f;
            if (frac < 0.0f) frac = 0.0f;
            if (frac > 1.0f) frac = 1.0f;
            float alpha = 0.05f + 0.30f * sqrtf(frac);
            fill_lut[py - (int)cy] = blend565(va_bg, col, alpha);
            grid_lut[py - (int)cy] = blend565(va_grid, col, alpha);
        }
    }

    float decay_k = 1.2f + ((float)(127 - ReverbDecay_LCD) / 127.0f) * 4.5f;
    float damp_scale = 1.0f - ((float)ReverbDamp_LCD / 127.0f) * 0.45f;
    float mix_scale = 0.35f + ((float)ReverbMix_LCD / 127.0f) * 0.65f;
    float prev_y = (float)floor_y - (float)max_h * mix_scale;
    for (int px = 0; px < plot_w; px++) {
        float u = (float)(px + 1) / (float)plot_w;
        float env = expf(-u * decay_k) * (1.0f - u * (1.0f - damp_scale));
        float cur_y = (float)floor_y - env * (float)max_h * mix_scale;
        draw_aa_line_seg(x0 + px, prev_y, x0 + px + 1, cur_y, 2.0f, col, va_bg, va_grid,
                         cx, cy, w, h, floor_y, false, fill_lut, grid_lut);
        prev_y = cur_y;
    }
    draw_aa_dot(x0, (int)roundf((float)floor_y - (float)max_h * mix_scale), 2.4f, 0xFFFF, col);
}

static void render_chorus_va(unsigned cx, unsigned cy, unsigned w, unsigned h) {
    if (!ui_band_overlaps(cy, h)) return;
    const uint16_t va_bg = 0x0841, va_grid = 0x18E3, va_green = 0x3687, va_cyan = 0x079F;
    draw_fill(cx, cy, w, h, va_bg);
    draw_fill(cx, cy, w, 1, 0x3186);

    int mid_y = (int)cy + 65;
    draw_fill(cx + 4U, (unsigned)mid_y, w - 8U, 1, va_grid);
    for (unsigned gx = cx + 44U; gx < cx + w - 10U; gx += 44U) draw_fill(gx, cy + 20U, 1, h - 24U, va_grid);

    char b2[16];
    draw_text_aa(cx + 8U, cy + 4U, ChorusSw_LCD ? "ON" : "OFF", &font_jb_11, ChorusSw_LCD ? va_green : 0x7BEF, va_bg);
    snprintf(b2, sizeof(b2), "MIX:%d", ChorusMix_LCD);
    unsigned bw2 = aa_text_width(&font_jb_11, b2);
    draw_text_aa(cx + w - 8U - bw2, cy + 4U, b2, &font_jb_11, 0x9CF3, va_bg);

    int x0 = (int)cx + 10, plot_w = (int)w - 20;
    float amp = 6.0f + ((float)ChorusDepth_LCD / 127.0f) * 30.0f;
    float cyc = 1.5f + ((float)ChorusRate_LCD / 127.0f) * 4.5f;
    uint16_t c1 = ChorusSw_LCD ? va_green : 0x4A49;
    uint16_t c2 = ChorusSw_LCD ? va_cyan : 0x3186;
    float prev_y1 = (float)mid_y;
    float prev_y2 = (float)mid_y - sinf(2.1f) * amp;
    for (int px = 0; px < plot_w; px++) {
        float u = (float)(px + 1) / (float)plot_w;
        float cur_y1 = (float)mid_y - sinf(u * cyc * 6.2831853f) * amp;
        float cur_y2 = (float)mid_y - sinf(u * cyc * 6.2831853f + 2.1f) * amp;
        draw_aa_line_seg(x0 + px, prev_y2, x0 + px + 1, cur_y2, 1.8f, c2, va_bg, va_grid, cx, cy, w, h, mid_y, false, NULL, NULL);
        draw_aa_line_seg(x0 + px, prev_y1, x0 + px + 1, cur_y1, 2.0f, c1, va_bg, va_grid, cx, cy, w, h, mid_y, false, NULL, NULL);
        prev_y1 = cur_y1;
        prev_y2 = cur_y2;
    }
}

static void render_phaser_va(unsigned cx, unsigned cy, unsigned w, unsigned h) {
    if (!ui_band_overlaps(cy, h)) return;
    const uint16_t va_bg = 0x0841, va_grid = 0x18E3, va_amber = 0xFBE0;
    draw_fill(cx, cy, w, h, va_bg);
    draw_fill(cx, cy, w, 1, 0x3186);

    for (unsigned gy = cy + 22U; gy < cy + h - 8U; gy += 22U) draw_fill(cx + 2U, gy, w - 4U, 1, va_grid);
    for (unsigned gx = cx + 44U; gx < cx + w - 10U; gx += 44U) draw_fill(gx, cy + 20U, 1, h - 24U, va_grid);

    char b2[16];
    draw_text_aa(cx + 8U, cy + 4U, PhaserSw_LCD ? phaser_stage_names[PhaserStages_LCD % 3] : "OFF", &font_jb_11, PhaserSw_LCD ? va_amber : 0x7BEF, va_bg);
    snprintf(b2, sizeof(b2), "MIX:%d", PhaserMix_LCD);
    unsigned bw2 = aa_text_width(&font_jb_11, b2);
    draw_text_aa(cx + w - 8U - bw2, cy + 4U, b2, &font_jb_11, 0x9CF3, va_bg);

    int x0 = (int)cx + 10, plot_w = (int)w - 20;
    int floor_y = (int)cy + (int)h - 10;
    int top_y = (int)cy + 26;
    float span = (float)(floor_y - top_y);
    uint16_t col = PhaserSw_LCD ? va_amber : 0x4A49;

    uint16_t fill_lut[116], grid_lut[116];
    int lut_y0 = ((int)ui_clip_top > (int)cy) ? (int)ui_clip_top : (int)cy;
    int lut_y1 = ((int)ui_clip_bot < (int)(cy + h)) ? (int)ui_clip_bot : (int)(cy + h);
    if (h <= 116U) {
        for (int py = lut_y0; py < lut_y1; py++) {
            float frac = (span > 1.0f) ? ((float)(floor_y - py) / span) : 0.5f;
            if (frac < 0.0f) frac = 0.0f;
            if (frac > 1.0f) frac = 1.0f;
            float alpha = 0.04f + 0.28f * sqrtf(frac);
            fill_lut[py - (int)cy] = blend565(va_bg, col, alpha);
            grid_lut[py - (int)cy] = blend565(va_grid, col, alpha);
        }
    }

    int notches = 2 * (1 + (int)(PhaserStages_LCD % 3)); /* 2, 4, or 6 sharp comb notches (4/8/12 stages) */
    float dep = 0.12f + ((float)PhaserDepth_LCD / 127.0f) * 0.62f;
    float fb = (float)PhaserFb_LCD / 127.0f;
    uint16_t line_col = PhaserSw_LCD ? blend565(va_amber, 0xF6D7, fb) : 0x4A49;
    float sharpness = 14.0f + fb * 18.0f;
    float sweep = PhaserSw_LCD
        ? (sinf(latched_phs_u * 6.2831853f) * (0.25f + 0.45f * ((float)PhaserDepth_LCD / 127.0f)))
        : 0.0f;

    float prev_y = (float)floor_y - 0.74f * span;
    for (int px = 0; px < plot_w; px++) {
        float u = (float)(px + 1) / (float)plot_w;
        float ph = u * (float)notches - sweep;
        float frac = ph - floorf(ph);
        float d = fabsf(frac - 0.5f) * 2.0f;
        float notch_dip = 1.0f / (1.0f + sharpness * d * d);
        float notch_val = 0.74f + fb * 0.16f * (1.0f - notch_dip) - dep * notch_dip;
        if (notch_val < 0.06f) notch_val = 0.06f;
        if (notch_val > 0.94f) notch_val = 0.94f;
        float cur_y = (float)floor_y - notch_val * span;
        if (px == 0) prev_y = cur_y;
        draw_aa_line_seg(x0 + px, prev_y, x0 + px + 1, cur_y, 2.0f, line_col, va_bg, va_grid,
                         cx, cy, w, h, floor_y, false, fill_lut, grid_lut);
        prev_y = cur_y;
    }
}

static void render_ringmod_va(unsigned cx, unsigned cy, unsigned w, unsigned h) {
    if (!ui_band_overlaps(cy, h)) return;
    const uint16_t va_bg = 0x0841, va_grid = 0x18E3, va_red = 0xF228;
    draw_fill(cx, cy, w, h, va_bg);
    draw_fill(cx, cy, w, 1, 0x3186);

    int mid_y = (int)cy + 65;
    draw_fill(cx + 4U, (unsigned)mid_y, w - 8U, 1, va_grid);
    for (unsigned gx = cx + 44U; gx < cx + w - 10U; gx += 44U) draw_fill(gx, cy + 20U, 1, h - 24U, va_grid);

    char b2[16];
    draw_text_aa(cx + 8U, cy + 4U, RingModSw_LCD ? "ON" : "OFF", &font_jb_11, RingModSw_LCD ? va_red : 0x7BEF, va_bg);
    snprintf(b2, sizeof(b2), "MIX:%d", RingModMix_LCD);
    unsigned bw2 = aa_text_width(&font_jb_11, b2);
    draw_text_aa(cx + w - 8U - bw2, cy + 4U, b2, &font_jb_11, 0x9CF3, va_bg);

    int x0 = (int)cx + 10, plot_w = (int)w - 20;
    float amp = 14.0f + ((float)RingModMix_LCD / 127.0f) * 24.0f;
    float f_car = 3.0f + ((float)RingModFreq_LCD / 127.0f) * 14.0f;
    uint16_t col = RingModSw_LCD ? va_red : 0x4A49;
    float prev_y = (float)mid_y;
    for (int px = 0; px < plot_w; px++) {
        float u = (float)(px + 1) / (float)plot_w;
        float mod = sinf(u * 2.0f * 6.2831853f);
        float cur_y = (float)mid_y - sinf(u * f_car * 6.2831853f) * mod * amp;
        draw_aa_line_seg(x0 + px, prev_y, x0 + px + 1, cur_y, 1.8f, col, va_bg, va_grid, cx, cy, w, h, mid_y, false, NULL, NULL);
        prev_y = cur_y;
    }
}

static void render_pan_ad_va(unsigned cx, unsigned cy, unsigned w, unsigned h,
                             int x0, int bar_w, int atk, int dec, float env_pos,
                             bool invert_v, uint16_t line_col, uint16_t fill_col, uint16_t va_bg, uint16_t va_grid) {
    int top_y = (int)cy + 58;
    int floor_y = (int)cy + (int)h - 8;
    int act_h = floor_y - top_y;
    if (act_h <= 4) return;
    bool flip_h = (PanPol_LCD == 1) || (PanPol_LCD == 2 && latched_pan_dir < 0);
    int a_raw = 4 + atk;
    int d_raw = 4 + dec;
    int a_w = (atk == 0) ? 0 : ((a_raw * bar_w) / (a_raw + d_raw));
    int d_w = bar_w - a_w;
    if (dec == 0 && a_w > bar_w - 2) { a_w = bar_w - 2; d_w = 2; }

    int base_y = invert_v ? top_y : floor_y;
    float peak_y = invert_v ? (float)floor_y : (float)top_y;
    float atk_span = invert_v ? (float)act_h : -(float)act_h;

    uint16_t fill_lut[116], grid_lut[116];
    int lut_y0 = ((int)ui_clip_top > (int)cy) ? (int)ui_clip_top : (int)cy;
    int lut_y1 = ((int)ui_clip_bot < (int)(cy + h)) ? (int)ui_clip_bot : (int)(cy + h);
    if (h <= 116U) {
        for (int py = lut_y0; py < lut_y1; py++) {
            float dist = invert_v ? (float)(py - top_y) : (float)(floor_y - py);
            float frac = dist / (float)act_h;
            if (frac < 0.0f) frac = 0.0f;
            if (frac > 1.0f) frac = 1.0f;
            float alpha = 0.04f + 0.30f * sqrtf(frac);
            fill_lut[py - (int)cy] = blend565(va_bg, fill_col, alpha);
            grid_lut[py - (int)cy] = blend565(va_grid, fill_col, alpha);
        }
    }

    for (int px = 0; px < bar_w; px++) {
        int x_l = flip_h ? (x0 + bar_w - px - 1) : (x0 + px);
        int x_r = flip_h ? (x0 + bar_w - px)     : (x0 + px + 1);
        float y_a, y_b;
        if (px < a_w) {
            float t0 = (float)px / (float)a_w;
            float t1 = (float)(px + 1) / (float)a_w;
            y_a = (float)base_y + (t0 * (2.0f - t0)) * atk_span;
            y_b = (float)base_y + (t1 * (2.0f - t1)) * atk_span;
        } else {
            float t0 = (d_w > 0) ? ((float)(px - a_w) / (float)d_w) : 1.0f;
            float t1 = (d_w > 0) ? ((float)(px - a_w + 1) / (float)d_w) : 1.0f;
            y_a = peak_y + (t0 * (2.0f - t0)) * ((float)base_y - peak_y);
            y_b = peak_y + (t1 * (2.0f - t1)) * ((float)base_y - peak_y);
        }
        if (flip_h) { float tmp = y_a; y_a = y_b; y_b = tmp; }
        draw_aa_line_seg(x_l, y_a, x_r, y_b, 2.0f, line_col, va_bg, va_grid,
                         cx, cy, w, h, base_y, invert_v, fill_lut, grid_lut);
    }
    if (a_w == 0) {
        int ax = flip_h ? (x0 + bar_w) : x0;
        draw_aa_line_seg(ax, (float)base_y, ax, peak_y, 2.0f, line_col, va_bg, va_grid,
                         cx, cy, w, h, base_y, invert_v, fill_lut, grid_lut);
    }
    if (env_pos >= 0.0f) {
        float p = env_pos;
        float u_off, ny;
        if (p < 1.0f) {
            u_off = p * (float)a_w;
            ny = (float)base_y + (p * (2.0f - p)) * atk_span;
        } else {
            float t = p - 1.0f;
            if (t > 1.0f) t = 1.0f;
            u_off = (float)a_w + t * (float)d_w;
            ny = peak_y + (t * (2.0f - t)) * ((float)base_y - peak_y);
        }
        int nx = flip_h ? (x0 + bar_w - (int)roundf(u_off)) : (x0 + (int)roundf(u_off));
        draw_fill((unsigned)nx, (unsigned)top_y, 1, (unsigned)act_h, 0x4A49);
        draw_aa_dot(nx, (int)roundf(ny), 3.0f, 0xFFFF, line_col);
    }
}

static void render_pan_lfo_va(unsigned cx, unsigned cy, unsigned w, unsigned h,
                              int x0, int bar_w, int wave, int speed, float lfo_u,
                              uint16_t col, uint16_t va_bg, uint16_t va_grid) {
    int mid_y = (int)cy + 84;
    int floor_y = (int)cy + (int)h - 8;
    float amp = 6.0f + ((float)PanDepth_LCD / 127.0f) * 16.0f;
    float top_y = (float)mid_y - amp;
    float span = (float)floor_y - top_y;
    bool flip_dir = (PanPol_LCD == 1) || (PanPol_LCD == 2 && latched_pan_dir < 0);
    draw_fill((unsigned)x0, (unsigned)mid_y, (unsigned)bar_w, 1, va_grid);

    uint16_t fill_lut[116], grid_lut[116];
    int lut_y0 = ((int)ui_clip_top > (int)cy) ? (int)ui_clip_top : (int)cy;
    int lut_y1 = ((int)ui_clip_bot < (int)(cy + h)) ? (int)ui_clip_bot : (int)(cy + h);
    if (h <= 116U) {
        for (int py = lut_y0; py < lut_y1; py++) {
            float frac = (span > 1.0f) ? ((float)(floor_y - py) / span) : 0.5f;
            if (frac < 0.0f) frac = 0.0f;
            if (frac > 1.0f) frac = 1.0f;
            float alpha = 0.04f + 0.30f * sqrtf(frac);
            fill_lut[py - (int)cy] = blend565(va_bg, col, alpha);
            grid_lut[py - (int)cy] = blend565(va_grid, col, alpha);
        }
    }

    float u0_eval = flip_dir ? 1.0f : 0.0f;
    float prev_y = (float)mid_y - lfo_wave_eval(wave, u0_eval, flip_dir ? 5 : 0) * amp;
    for (int px = 0; px < bar_w; px++) {
        float u1 = (float)(px + 1) / (float)bar_w;
        float u_eval = flip_dir ? (1.0f - u1) : u1;
        int seg = (int)(u_eval * 6.0f);
        if (seg >= 6) seg = 5;
        float cur_y = (float)mid_y - lfo_wave_eval(wave, u_eval, seg) * amp;
        draw_aa_line_seg(x0 + px, prev_y, x0 + px + 1, cur_y, 2.0f, col, va_bg, va_grid,
                         cx, cy, w, h, floor_y, false, fill_lut, grid_lut);
        prev_y = cur_y;
    }

    if (lfo_ui_speed_hz(speed) <= 7.5f) {
        float u = lfo_u;
        if (u < 0.0f) u = 0.0f;
        if (u > 1.0f) u = 1.0f;
        float u_pos = flip_dir ? (1.0f - u) : u;
        int seg = (int)(u * 6.0f);
        if (seg >= 6) seg = 5;
        int nx = x0 + (int)roundf(u_pos * (float)bar_w);
        int ny = mid_y - (int)roundf(lfo_wave_eval(wave, u, seg) * amp);
        int trk_y0 = mid_y - (int)ceilf(amp) - 2;
        int trk_h  = (int)ceilf(amp) * 2 + 5;
        draw_fill((unsigned)nx, (unsigned)trk_y0, 1, (unsigned)trk_h, 0x4A49);
        draw_aa_dot(nx, ny, 3.0f, 0xFFFF, col);
    }
}

static void draw_iso_die_pips(int cx_d, int cy_d, float ux, float uy, float vx, float vy, int val, uint16_t pip_col) {
    /* Draws 1..6 pips on an isometric parallelogram face with basis vectors (ux,uy) and (vx,vy) */
    static const int8_t pip_uv[6][6][2] = {
        {{ 0,  0}, {0,0}, {0,0}, {0,0}, {0,0}, {0,0}},                                     /* 1 */
        {{-1, -1}, { 1,  1}, {0,0}, {0,0}, {0,0}, {0,0}},                                  /* 2 */
        {{-1, -1}, { 0,  0}, { 1,  1}, {0,0}, {0,0}, {0,0}},                               /* 3 */
        {{-1, -1}, { 1, -1}, {-1,  1}, { 1,  1}, {0,0}, {0,0}},                            /* 4 */
        {{-1, -1}, { 1, -1}, { 0,  0}, {-1,  1}, { 1,  1}, {0,0}},                         /* 5 */
        {{-1, -1}, { 1, -1}, {-1,  0}, { 1,  0}, {-1,  1}, { 1,  1}}                       /* 6 */
    };
    if (val < 1 || val > 6) return;
    for (int i = 0; i < val; i++) {
        float fu = (float)pip_uv[val - 1][i][0] * 0.52f;
        float fv = (float)pip_uv[val - 1][i][1] * 0.52f;
        int px = cx_d + (int)roundf(fu * ux + fv * vx);
        int py = cy_d + (int)roundf(fu * uy + fv * vy);
        draw_fill((unsigned)(px - 1), (unsigned)(py - 1), 2U, 2U, pip_col);
    }
}

static void draw_iso_die(int cx_d, int cy_d, int f_top, int f_left, int f_right,
                         uint16_t top_col, uint16_t left_col, uint16_t right_col, uint16_t pip_col) {
    /* Isometric 3-face rolling die (half-width=11, diamond half-h=6, side_h=12) */
    const int hw = 11, hh = 6, sh = 12;
    /* Top face: (cx_d, cy_d - 2*hh) .. (cx_d +/- hw, cy_d - hh) .. (cx_d, cy_d) */
    for (int dy = -hh; dy <= hh; dy++) {
        int span = hw - ((dy < 0 ? -dy : dy) * hw) / hh;
        if (span > 0) draw_fill((unsigned)(cx_d - span), (unsigned)(cy_d - hh + dy), (unsigned)(span * 2), 1U, top_col);
    }
    /* Left & Right vertical-ish faces */
    for (int dx = 0; dx < hw; dx++) {
        int y_top = cy_d - hh + (dx * hh) / hw;
        draw_fill((unsigned)(cx_d - hw + dx), (unsigned)y_top, 1U, (unsigned)sh, left_col);
        int y_top_r = cy_d - (dx * hh) / hw;
        draw_fill((unsigned)(cx_d + dx), (unsigned)y_top_r, 1U, (unsigned)sh, right_col);
    }
    /* Pips on all 3 visible faces */
    draw_iso_die_pips(cx_d, cy_d - hh,      5.0f,  2.8f, -5.0f,  2.8f, f_top,   pip_col);
    draw_iso_die_pips(cx_d - hw / 2, cy_d + sh / 2 - hh / 2, 4.8f,  2.6f,  0.0f,  5.0f, f_left,  pip_col);
    draw_iso_die_pips(cx_d + hw / 2, cy_d + sh / 2 - hh / 2, 4.8f, -2.6f,  0.0f,  5.0f, f_right, pip_col);
}

static void render_pan_keyboard_va(int x0, int bar_w, int floor_y, int num_w, int kw, bool ramp_height, bool flip_h,
                                   uint16_t col_a, uint16_t col_b, uint16_t va_bg) {
    static const uint8_t has_sharp[7] = {1, 1, 0, 1, 1, 1, 0};
    int kx0 = x0 + (bar_w - num_w * kw) / 2;
    for (int k = 0; k < num_w; k++) {
        float t = (float)k / (float)(num_w - 1);
        float ht_frac = ramp_height ? (flip_h ? (1.0f - t) : t) : 1.0f;
        int kh = ramp_height ? (8 + (int)roundf(ht_frac * 26.0f)) : 28;
        int ky = floor_y - kh;
        uint16_t kcol = ramp_height ? blend565(col_b, col_a, ht_frac) : col_a;
        draw_fill((unsigned)(kx0 + k * kw), (unsigned)ky, (unsigned)(kw - 1), (unsigned)kh, kcol);
    }
    for (int k = 0; k < num_w - 1; k++) {
        if (!has_sharp[k % 7]) continue;
        float t = ((float)k + 0.5f) / (float)(num_w - 1);
        float ht_frac = ramp_height ? (flip_h ? (1.0f - t) : t) : 1.0f;
        int wh = ramp_height ? (8 + (int)roundf(ht_frac * 26.0f)) : 28;
        int bh = (wh * 60) / 100;
        if (bh < 5) bh = 5;
        int bx = kx0 + k * kw + kw - 4;
        int by = floor_y - wh;
        draw_fill((unsigned)bx, (unsigned)by, 7U, (unsigned)bh, va_bg);
        draw_fill((unsigned)(bx + 1), (unsigned)(by + 1), 5U, (unsigned)(bh - 2), 0x18E3);
    }
}

static void render_panner_va(unsigned cx, unsigned cy, unsigned w, unsigned h) {
    if (!ui_band_overlaps(cy, h)) return;
    const uint16_t va_bg = 0x0841, va_grid = 0x18E3, va_blue = 0x539B, va_cyan = 0x079F, va_red = 0xF228, va_green = 0x3687, va_amber = 0xFBE0, va_purple = 0xAABE;
    draw_fill(cx, cy, w, h, va_bg);
    draw_fill(cx, cy, w, 1, 0x3186);

    char b2[16];
    draw_text_aa(cx + 8U, cy + 4U, (PanMode_LCD > 0) ? pan_mode_names[PanMode_LCD % 17] : "OFF", &font_jb_11, (PanMode_LCD > 0) ? va_blue : 0x7BEF, va_bg);
    snprintf(b2, sizeof(b2), "DEP:%d", PanDepth_LCD);
    unsigned bw2 = aa_text_width(&font_jb_11, b2);
    draw_text_aa(cx + w - 8U - bw2, cy + 4U, b2, &font_jb_11, 0x9CF3, va_bg);
    if (PanPol_LCD == 1 || PanPol_LCD == 2) {
        const char *ptag = (PanPol_LCD == 1) ? "INV" : "ALT";
        uint16_t pcol = (PanMode_LCD > 0) ? ((PanPol_LCD == 1) ? va_red : va_cyan) : 0x7BEF;
        unsigned iw = aa_text_width(&font_jb_11, ptag);
        draw_text_aa(cx + w - 14U - bw2 - iw, cy + 4U, ptag, &font_jb_11, pcol, va_bg);
    }

    int x0 = (int)cx + 16, bar_w = (int)w - 32;
    int bar_y = (int)cy + 42;
    draw_text_aa((unsigned)x0, (unsigned)(bar_y - 14), "L", &font_jb_11, 0x9CF3, va_bg);
    draw_text_aa((unsigned)(x0 + bar_w / 2 - 3), (unsigned)(bar_y - 14), "C", &font_jb_11, 0x9CF3, va_bg);
    draw_text_aa((unsigned)(x0 + bar_w - 6), (unsigned)(bar_y - 14), "R", &font_jb_11, 0x9CF3, va_bg);
    draw_fill((unsigned)x0, (unsigned)bar_y, (unsigned)bar_w, 6, va_grid);
    draw_fill((unsigned)(x0 + bar_w / 2), (unsigned)(bar_y - 2), 1, 10, 0x4A49);

    int ctr_x = x0 + ((int)PanCenter_LCD * bar_w) / 127;
    int half_sw = ((int)PanDepth_LCD * (bar_w / 2)) / 127;
    int sw_l = ctr_x - half_sw; if (sw_l < x0) sw_l = x0;
    int sw_r = ctr_x + half_sw; if (sw_r > x0 + bar_w) sw_r = x0 + bar_w;
    if (PanMode_LCD > 0 && sw_r > sw_l) {
        draw_fill((unsigned)sw_l, (unsigned)bar_y, (unsigned)(sw_r - sw_l), 6, va_blue);
    }
    draw_aa_dot(ctr_x, bar_y + 3, 2.5f, 0xFFFF, va_blue);
    if (PanMode_LCD > 0 && latched_pan_pos >= -1.0f) {
        int pan_x = x0 + (int)roundf(((latched_pan_pos + 1.0f) * 0.5f) * (float)bar_w);
        if (pan_x < x0) pan_x = x0;
        if (pan_x > x0 + bar_w) pan_x = x0 + bar_w;
        draw_fill((unsigned)pan_x, (unsigned)(bar_y - 4), 1, 14, 0xFFFF);
        draw_aa_dot(pan_x, bar_y + 3, 3.0f, 0xFFFF, va_cyan);
    }

    if (PanMode_LCD == 2 || PanMode_LCD == 3) {
        render_pan_ad_va(cx, cy, w, h, x0, bar_w, flt_atk, flt_dec, latched_flt_pos, false, va_red, va_purple, va_bg, va_grid);
    } else if (PanMode_LCD == 4 || PanMode_LCD == 5) {
        render_pan_ad_va(cx, cy, w, h, x0, bar_w, amp_atk, amp_dec, latched_amp_pos, false, 0xF624, va_cyan, va_bg, va_grid);
    } else if (PanMode_LCD == 6) {
        render_pan_lfo_va(cx, cy, w, h, x0, bar_w, flt_lfo_wave, flt_lfo_speed, latched_flt_lfo_u, va_red, va_bg, va_grid);
    } else if (PanMode_LCD == 7) {
        render_pan_lfo_va(cx, cy, w, h, x0, bar_w, amp_lfo_wave, amp_lfo_rate, latched_trem_lfo_u, va_amber, va_bg, va_grid);
    } else if (PanMode_LCD == 8) {
        render_pan_lfo_va(cx, cy, w, h, x0, bar_w, vibr_wave, vibr_speed, latched_vibr_lfo_u, va_green, va_bg, va_grid);
    } else if (PanMode_LCD == 9) {
        render_pan_lfo_va(cx, cy, w, h, x0, bar_w, 0, PanRate_LCD, latched_pan_lfo_u, va_green, va_bg, va_grid);
    } else if (PanMode_LCD == 10) {
        render_pan_lfo_va(cx, cy, w, h, x0, bar_w, 1, PanRate_LCD, latched_pan_lfo_u, va_cyan, va_bg, va_grid);
    } else if (PanMode_LCD == 11) {
        render_pan_lfo_va(cx, cy, w, h, x0, bar_w, 2, PanRate_LCD, latched_pan_lfo_u, va_blue, va_bg, va_grid);
    } else if (PanMode_LCD == 12) {
        render_pan_lfo_va(cx, cy, w, h, x0, bar_w, 4, PanRate_LCD, latched_pan_lfo_u, va_amber, va_bg, va_grid);
    } else if (PanMode_LCD == 13) {
        /* RAND NOTE: mini keyboard flanked by two shaded white 3D dice that tumble on each note */
        int floor_y = (int)cy + (int)h - 10;
        render_pan_keyboard_va(x0, bar_w, floor_y, 12, 10, false, false, 0x9CF3, 0x9CF3, va_bg);
        uint32_t seed = latched_dice_seed;
        int f1_t = 1 + (int)((seed >> 0) % 6U);
        int f1_l = 1 + (int)((seed >> 4) % 6U);
        int f1_r = 1 + (int)((seed >> 8) % 6U);
        int f2_t = 1 + (int)((seed >> 12) % 6U);
        int f2_l = 1 + (int)((seed >> 16) % 6U);
        int f2_r = 1 + (int)((seed >> 20) % 6U);
        draw_iso_die((int)cx + 22, floor_y - 16 + latched_dice_hop1, f1_t, f1_l, f1_r, 0xFFFF, 0xBDF7, 0x7BEF, 0x0841);
        draw_iso_die((int)cx + (int)w - 22, floor_y - 16 + latched_dice_hop2, f2_t, f2_l, f2_r, 0xFFFF, 0xBDF7, 0x7BEF, 0x0841);
    } else if (PanMode_LCD == 14) {
        /* ALT VOICE: large centered voice-tracking pips matching header tracker (green -> yellow -> red) */
        int n_voices = (int)latched_max_voices;
        if (n_voices < 1) n_voices = 1;
        if (n_voices > 6) n_voices = 6;
        int n_act = (int)latched_active_voices;
        if (n_act > n_voices) n_act = n_voices;
        int spacing = 26;
        int total_w = (n_voices - 1) * spacing;
        int px0 = x0 + bar_w / 2 - total_w / 2;
        int py_c = (int)cy + 84;
        uint16_t lit_col = (n_act >= n_voices) ? va_red : ((n_act == n_voices - 1 && n_voices > 1) ? 0xFFE0 : 0x2FE6);
        for (int i = 0; i < n_voices; i++) {
            int px = px0 + i * spacing;
            uint16_t pcol = (i < n_act) ? lit_col : 0x4A49;
            draw_aa_dot(px, py_c, 7.5f, pcol, va_bg);
        }
    } else if (PanMode_LCD == 15) {
        /* KEYTRACK: ramped mini keyboard (short left -> tall right, flipped on INV / ALT-neg) */
        int floor_y = (int)cy + (int)h - 10;
        bool flip_dir = (PanPol_LCD == 1) || (PanPol_LCD == 2 && latched_pan_dir < 0);
        render_pan_keyboard_va(x0, bar_w, floor_y, 14, 12, true, flip_dir, va_cyan, va_blue, va_bg);
    } else if (PanMode_LCD == 16) {
        /* PITCH CROSS: Pitch EG AD curve (flipped vertically when pitch_pdp < 0), or Minimoog-style ribbed pitch wheel with center dent */
        if (pitch_pdp != 0) {
            render_pan_ad_va(cx, cy, w, h, x0, bar_w, pitch_atk, pitch_dec, latched_pitch_pos, (pitch_pdp < 0), va_amber, va_amber, va_bg, va_grid);
        } else {
            /* Side-view solid Minimoog pitch wheel sunk 25% below bezel so pivot is hidden, enlarged to same height & wider */
            int mid_x = (int)(cx + w / 2U);
            int base_y = (int)cy + (int)h - 10;
            bool flip_dir = (PanPol_LCD == 1) || (PanPol_LCD == 2 && latched_pan_dir < 0);
            float wv = latched_pitch_wheel * (flip_dir ? -1.0f : 1.0f);
            if (wv < -1.0f) wv = -1.0f;
            if (wv > 1.0f) wv = 1.0f;
            float ang = wv * 0.94f; /* wheel rotation +/- 54 deg (+30% travel) */

            const int r_wheel = 51;
            const int sink = 13; /* ~25% below panel plane -> 38px exposed height, ~98px wide */
            int wheel_cy = base_y + sink;
            const int r_max = r_wheel + 2;
            int clip_lo = ((int)ui_clip_top > (int)cy + 18) ? (int)ui_clip_top : ((int)cy + 18);
            int clip_hi = ((int)ui_clip_bot < base_y) ? (int)ui_clip_bot : base_y;
            float dent_cx = (float)mid_x + sinf(ang) * ((float)r_wheel + 4.5f);
            float dent_cy = (float)wheel_cy - sinf(1.5707963f - ang) * ((float)r_wheel + 4.5f);
            const float dent_r = 9.0f;

            /* Solid dark wheel body with ~6 scalloped concave dents + sharp fins, half-depth thumb indent, and split-hoof recess */
            for (int py = wheel_cy - r_max; py < base_y; py++) {
                if (py < clip_lo || py >= clip_hi) continue;
                int dy = wheel_cy - py;
                int max_dx = (int)sqrtf((float)(r_max * r_max - dy * dy));
                for (int px = mid_x - max_dx; px <= mid_x + max_dx; px++) {
                    float d_dent = sqrtf((float)((px - (int)dent_cx) * (px - (int)dent_cx) + (py - (int)dent_cy) * (py - (int)dent_cy)));
                    if (d_dent < dent_r - 1.2f) continue; /* carved half-depth thumb indent */
                    float d_cen = sqrtf((float)((px - mid_x) * (px - mid_x) + dy * dy));
                    float theta = ui_atan2f((float)(px - mid_x), (float)dy);
                    float rel_ang = theta - ang;
                    float abs_ra = fabsf(rel_ang);
                    float r_edge = (float)r_wheel;
                    if (abs_ra > 0.19f) {
                        float tp = (abs_ra - 0.19f) * 5.8f; /* ~6 concave dents per side */
                        float tf = tp - floorf(tp);
                        float u = (tf - 0.5f) * 2.0f;
                        r_edge = (float)r_wheel - 1.5f + 2.0f * (u * u); /* shallow concave scoop with sharp fins */
                    }
                    if (d_cen > r_edge) continue;

                    /* Split-hoof recess around hidden pivot (split width = 8px) */
                    float abs_xp = d_cen * fabsf(sinf(rel_ang));
                    bool in_hoof = (d_cen > 16.0f && d_cen < 40.0f && abs_xp > 4.0f && abs_ra < 1.15f);
                    bool hoof_rim = (!in_hoof && d_cen >= 15.0f && d_cen <= 41.0f && abs_xp >= 3.0f && abs_ra < 1.19f &&
                                     (d_cen < 16.1f || d_cen > 39.9f || abs_xp < 4.1f));

                    uint16_t col;
                    if (d_dent < dent_r + 0.8f) {
                        col = 0xD229; /* warm bronze/amber highlight inside thumb dent */
                    } else if (d_cen > r_edge - 1.6f) {
                        col = 0xDEDB; /* bright scalloped edge */
                    } else if (in_hoof) {
                        col = 0x0841; /* recessed split-hoof lobe */
                    } else if (hoof_rim) {
                        col = 0x5AEB; /* beveled hoof outline */
                    } else {
                        col = (py < base_y - 18) ? 0x2945 : 0x18E3; /* shaded solid black/charcoal body */
                    }
                    draw_fill((unsigned)px, (unsigned)py, 1U, 1U, col);
                }
            }

            /* Panel bezel slot at bottom & 12-o'clock center reference mark */
            draw_fill((unsigned)(mid_x - 56), (unsigned)base_y, 112U, 4U, 0x0000);
            draw_fill((unsigned)(mid_x - 58), (unsigned)base_y, 116U, 1U, 0x7BEF);
            draw_fill((unsigned)mid_x, (unsigned)(wheel_cy - r_wheel - 5), 1U, 3U, 0x9CF3);
        }
    } else {
        int mid_y = (int)cy + 84;
        float amp = 6.0f + ((float)PanDepth_LCD / 127.0f) * 16.0f;
        float cyc = 1.0f + ((float)PanRate_LCD / 127.0f) * 5.0f;
        if (PanPol_LCD == 2) {
        uint16_t c_norm = (PanMode_LCD > 0) ? va_cyan : 0x4A49;
        uint16_t c_inv  = (PanMode_LCD > 0) ? va_red  : 0x3186;
        float prev_y1 = (float)mid_y, prev_y2 = (float)mid_y;
        for (int px = 0; px < bar_w; px++) {
            float u = (float)(px + 1) / (float)bar_w;
            float s = sinf(u * cyc * 6.2831853f) * amp;
            float cur_y1 = (float)mid_y - s;
            float cur_y2 = (float)mid_y + s;
            draw_aa_line_seg(x0 + px, prev_y2, x0 + px + 1, cur_y2, 1.6f, c_inv,  va_bg, va_grid, cx, cy, w, h, mid_y, false, NULL, NULL);
            draw_aa_line_seg(x0 + px, prev_y1, x0 + px + 1, cur_y1, 1.8f, c_norm, va_bg, va_grid, cx, cy, w, h, mid_y, false, NULL, NULL);
            prev_y1 = cur_y1;
            prev_y2 = cur_y2;
        }
    } else {
        float pol_sign = (PanPol_LCD == 1) ? -1.0f : 1.0f;
        uint16_t wcol = (PanMode_LCD > 0) ? ((PanPol_LCD == 1) ? va_red : va_cyan) : 0x4A49;
        float prev_y = (float)mid_y;
        for (int px = 0; px < bar_w; px++) {
            float u = (float)(px + 1) / (float)bar_w;
            float cur_y = (float)mid_y - sinf(u * cyc * 6.2831853f) * amp * pol_sign;
            draw_aa_line_seg(x0 + px, prev_y, x0 + px + 1, cur_y, 1.8f, wcol, va_bg, va_grid, cx, cy, w, h, mid_y, false, NULL, NULL);
            prev_y = cur_y;
        }
        }
    }
}

static const char *lfo_wave_short[6] = {"TRIAN", "SINE", "SAW UP", "SAW DN", "SQUAR", "RANDM"};

static void render_lfo_wave_va(unsigned cx, unsigned cy, unsigned w, unsigned h,
                               int wave, int speed, int depth, uint16_t accent_col, float anim_u,
                               float speed_mod, float depth_mod) {
    if (!ui_band_overlaps(cy, h)) return;
    const uint16_t va_bg   = 0x0841;
    const uint16_t va_grid = 0x18E3;
    draw_fill(cx, cy, w, h, va_bg);
    draw_fill(cx, cy, w, 1, 0x3186);

    float hz = lfo_ui_speed_hz(speed) * speed_mod;
    if (hz < 0.01f) hz = 0.01f;
    float cycles = lfo_ui_cycles_f(hz);

    for (unsigned gy = cy + 28U; gy < cy + h - 8U; gy += 34U) {
        draw_fill(cx + 2U, gy, w - 4U, 1, va_grid);
    }
    for (unsigned gx = cx + 44U; gx < cx + w - 10U; gx += 44U) {
        draw_fill(gx, cy + 20U, 1, h - 24U, va_grid);
    }

    draw_text_aa(cx + 10U, cy + 5U, lfo_wave_short[wave % 6], &font_jb_11, accent_col, va_bg);
    char hz_str[16];
    if (hz < 10.0f) snprintf(hz_str, sizeof(hz_str), "%.2f Hz", hz);
    else snprintf(hz_str, sizeof(hz_str), "%.1f Hz", hz);
    unsigned hw = aa_text_width(&font_jb_11, hz_str);
    draw_text_aa(cx + w - 10U - hw, cy + 5U, hz_str, &font_jb_11, 0x9CF3, va_bg);

    int x0 = (int)cx + 10;
    int plot_w = (int)w - 20;
    int mid_y = (int)cy + 65;
    float eff_depth = (float)clamp_val(depth, 0, 127) * depth_mod;
    if (eff_depth < 0.0f) eff_depth = 0.0f;
    if (eff_depth > 127.0f) eff_depth = 127.0f;
    float amp_span = 4.0f + (eff_depth / 127.0f) * 36.0f;
    uint16_t trace_col = (eff_depth > 0.5f) ? accent_col : 0x4A49;

    uint16_t fill_lut[116];
    uint16_t grid_lut[116];
    for (int i = 0; i < (int)h && i < 116; i++) {
        fill_lut[i] = va_bg;
        grid_lut[i] = va_grid;
    }

    int rnd_steps = (int)(cycles * 6.0f + 0.5f);
    if (rnd_steps < 6) rnd_steps = 6;
    float prev_y = (float)mid_y - lfo_wave_eval(wave, 0.0f, 0) * amp_span;
    for (int px = 0; px < plot_w; px++) {
        float t1 = (float)(px + 1) / (float)plot_w;
        float cyc_pos = t1 * cycles;
        float f = cyc_pos - floorf(cyc_pos);
        int seg = (int)(t1 * (float)rnd_steps);
        float cur_y = (float)mid_y - lfo_wave_eval(wave, f, seg) * amp_span;
        draw_aa_line_seg(x0 + px, prev_y, x0 + px + 1, cur_y, 2.0f, trace_col, va_bg, va_grid,
                         cx, cy, w, h, mid_y, false, fill_lut, grid_lut);
        prev_y = cur_y;
    }

    if (hz <= 7.5f && plot_w > 0) {
        float u = anim_u;
        if (u < 0.0f) u = 0.0f;
        if (u > 1.0f) u = 1.0f;
        float cyc_pos = u * cycles;
        float f = cyc_pos - floorf(cyc_pos);
        int seg = (int)(u * (float)rnd_steps);
        int nx = x0 + (int)roundf(u * (float)plot_w);
        int ny = (int)roundf((float)mid_y - lfo_wave_eval(wave, f, seg) * amp_span);
        draw_aa_dot(nx, ny, 2.6f, 0xFFFF, va_bg);
    }
}

void bpsynth_ui_draw_splash_credits(void (*fill_fn)(unsigned x, unsigned y, unsigned w, unsigned h, uint16_t col)) {
    draw_fill = fill_fn;
#if !defined(FM1_HOST_TEST) || defined(FM1_OPEN_WEB)
    bpsynth_get_paint_clip(&ui_paint_rendering, &ui_clip_top, &ui_clip_bot);
#else
    ui_paint_rendering = 1;
    ui_clip_top = 0;
    ui_clip_bot = 240;
#endif
    draw_text_aa_2x(55U, 182U, "Created by",     &font_jb_11, 0xDD5F, 0x0000);
    draw_text_aa_2x(28U, 209U, "Blaine Perkins", &font_sg_14, 0xDD5F, 0x0000);
}

void bpsynth_ui_render(void (*fill_fn)(unsigned x, unsigned y, unsigned w, unsigned h, uint16_t col),
                       void (*text_fn)(unsigned x, unsigned y, const char *s, unsigned scale, uint16_t col, uint16_t bg)) {
    draw_fill = fill_fn;
    raw_draw_text = text_fn;

    uint32_t now = HAL_GetTick();

#if !defined(FM1_HOST_TEST) || defined(FM1_OPEN_WEB)
    bpsynth_get_paint_clip(&ui_paint_rendering, &ui_clip_top, &ui_clip_bot);
#else
    ui_paint_rendering = 1;
    ui_clip_top = 0;
    ui_clip_bot = 240;
#endif

    if (!ui_paint_rendering) {
        ui_dirty = false;
        screen_dirty = false;
        was_popup_visible = (active_popup != POPUP_NONE && (int32_t)(popup_until - now) > 0);
        was_toast_visible = (toast_msg && toast_msg[0] && (int32_t)(toast_until - now) > 0);
        last_cursor_blink = (now / 350U) & 1U;
        last_seq_step_drawn = seq_step;
        last_seq_keys_held_drawn = seq_keys_held;
        last_seq_kb_note_drawn = last_kb_note;
        last_gater_step_drawn = gater_step;
        last_arp_anim_ms = now;
        last_pwm_anim_ms = now;
        latched_pwm_disp = get_live_pwm_disp();
        last_pwm_duty_drawn = latched_pwm_disp;
        last_glide_anim_ms = now;
        latched_glide_prog = ui_live_glide_prog;
        latched_glide_dir = ui_live_glide_dir;
        last_glide_prog_drawn = (portamento > 0 && latched_glide_prog >= 0.0f) ? (int)roundf(latched_glide_prog * 200.0f) : -1;
        last_env_anim_ms = now;
        latched_amp_pos = ui_live_amp_pos;
        latched_flt_pos = ui_live_flt_pos;
        latched_pitch_pos = ui_live_pitch_pos;
        latched_vibr_asr_pos = ui_live_vibr_asr_pos;
        latched_trem_asr_pos = ui_live_trem_asr_pos;
        latched_flt_asr_pos = ui_live_flt_asr_pos;
        {
            float apos = (env_tab == 0) ? latched_amp_pos : ((env_tab == 1) ? latched_flt_pos : latched_pitch_pos);
            last_env_pos_drawn = (apos >= 0.0f) ? (int)roundf(apos * 200.0f) : -1;
            float lapos = (lfo_tab == 0) ? latched_vibr_asr_pos : ((lfo_tab == 1) ? latched_trem_asr_pos : latched_flt_asr_pos);
            last_lfo_env_pos_drawn = (lapos >= 0.0f) ? (int)roundf(lapos * 200.0f) : -1;
        }
        latched_max_voices = ui_live_max_voices;
        latched_active_voices = ui_live_active_voices;
        last_max_voices_drawn = latched_max_voices;
        last_active_voices_drawn = latched_active_voices;
        {
            uint32_t dt_ms = now - last_lfo_anim_ms;
            if (dt_ms > 250U) dt_ms = 40U;
            last_lfo_anim_ms = now;
            int spd = (lfo_tab == 0) ? vibr_speed : ((lfo_tab == 1) ? amp_lfo_rate : flt_lfo_speed);
            latched_lfo_speed_mod = (lfo_tab == 0) ? ui_live_vibr_speed_mod : ((lfo_tab == 1) ? ui_live_trem_speed_mod : ui_live_flt_speed_mod);
            latched_lfo_depth_mod = (lfo_tab == 0) ? ui_live_vibr_depth_mod : ((lfo_tab == 1) ? ui_live_trem_depth_mod : ui_live_flt_depth_mod);
            float hz = lfo_ui_speed_hz(spd) * latched_lfo_speed_mod;
            if (hz < 0.01f) hz = 0.01f;
            float cycles = lfo_ui_cycles_f(hz);
            latched_lfo_u += ((float)dt_ms * 0.001f * hz) / cycles;
            latched_lfo_u -= floorf(latched_lfo_u);
        }
        {
            uint32_t dt_dly = now - last_dly_anim_ms;
            if (dt_dly > 250U) dt_dly = 40U;
            last_dly_anim_ms = now;
            float delay_s = 0.14f + ((float)DelayTime_LCD / 127.0f) * 0.90f;
            float num_taps_f = 2.0f + ((float)DelayFb_LCD * 4.0f) / 127.0f;
            float sweep_s = delay_s * (num_taps_f * 0.45f);
            if (sweep_s < 0.25f) sweep_s = 0.25f;
            latched_dly_u += ((float)dt_dly * 0.001f) / sweep_s;
            latched_dly_u -= floorf(latched_dly_u);
        }
        {
            last_phs_anim_ms = now;
            float u = phaser_lfoPhase * (1.0f / 6.2831853f);
            if (u < 0.0f) u = 0.0f;
            if (u >= 1.0f) u -= floorf(u);
            latched_phs_u = u;
        }
        {
            last_pan_anim_ms = now;
            latched_pan_pos = ui_live_pan_pos;
            latched_pan_dir = ui_live_pan_dir;
            latched_pan_lfo_u = ui_live_pan_lfo_phase;
            latched_flt_lfo_u = ui_live_flt_lfo_phase;
            latched_vibr_lfo_u = ui_live_vibr_lfo_phase;
            latched_trem_lfo_u = ui_live_trem_lfo_phase;
            latched_pitch_wheel = pitch_wheel_val;
            last_pan_pos_drawn = (latched_pan_pos >= -1.0f) ? (int)roundf(latched_pan_pos * 100.0f) : -999;
            float env_src = (PanMode_LCD == 4 || PanMode_LCD == 5) ? latched_amp_pos
                          : ((PanMode_LCD == 16 && pitch_pdp != 0) ? latched_pitch_pos : latched_flt_pos);
            last_pan_flt_drawn = (env_src >= 0.0f) ? (int)roundf(env_src * 200.0f) : -1;
            last_pan_wheel_drawn = (PanMode_LCD == 16 && pitch_pdp == 0) ? (int)roundf(latched_pitch_wheel * 100.0f) : -999;
            if (ui_live_note_roll_cnt != last_dice_roll_cnt) {
                last_dice_roll_cnt = ui_live_note_roll_cnt;
                dice_anim_until_ms = now + 300U;
            }
            last_dice_anim_ms = now;
            bool dice_rolling = (now < dice_anim_until_ms);
            uint32_t step_idx = now / 50U;
            latched_dice_seed = last_dice_roll_cnt * 2654435761U + (dice_rolling ? (step_idx * 1013904223U) : 0U);
            latched_dice_hop1 = dice_rolling ? ((step_idx & 1U) ? -6 : -2) : 0;
            latched_dice_hop2 = dice_rolling ? ((step_idx & 1U) ? -2 : -6) : 0;
        }
        draw_fill(0, 0, 240, 240, COL_BG);
        return;
    }

    /* 1. Clear Screen */
    draw_fill(0, 0, 240, 240, COL_BG);

    /* SAVE / RENAME OVERLAY (Full-Screen VA Theme) */
    if (save_dialog_open) {
        const uint16_t va_bg    = 0x0841;
        const uint16_t va_card  = 0x1082;
        const uint16_t va_cyan  = 0x079F;
        const uint16_t va_amber = 0xFBE0;
        const uint16_t va_red   = 0xF228;
        const uint16_t va_green = 0x2FE6;

        /* 1. Top Header (y = 0..24 so top-right pill matches 22px ENV/LFO pills) */
        draw_fill(0U, 0U, 240U, 24U, va_bg);
        draw_fill(0U, 24U, 240U, 1U, 0x2104);

        char src_str[24];
        snprintf(src_str, sizeof(src_str), "SOURCE %c:%03d", (activePresetBank == 1) ? 'U' : 'P', activePresetSlot + 1);
        const AAFont *sf = (aa_text_width(&font_sg_14, src_str) + 6U <= 118U) ? &font_sg_14 : &font_jb_11;
        draw_text_aa(4U, (24U - sf->height) / 2U, src_str, sf, 0x6E5D, va_bg);

        bool is_overwrite = (activePresetBank == 1 && save_target_slot == activePresetSlot + 1);
        draw_pill_tab(118U, 1U, 118U, 22U, is_overwrite ? "OVERWRITE" : "SAVE AS COPY", true, is_overwrite ? va_red : va_cyan);

        /* 2. Focal Area (full screen below header: y = 25..239) */
        draw_fill(0U, 25U, 240U, 215U, va_bg);

        /* Name Input Card + Category Pill */
        const char *pn_lbl = "PRESET NAME";
        unsigned pnw = aa_text_width(&font_jb_11, pn_lbl);
        draw_text_aa(10U + (166U - pnw) / 2U, 30U, pn_lbl, &font_jb_11, 0x9CF3, va_bg);
        draw_round_box(10U, 46U, 166U, 40U, va_card, va_cyan, true);
        draw_text_11x18(16U, 55U, save_name, 0xFFFF, va_card);

        if ((now / 350U) % 2U == 0U) {
            unsigned cursor_x = 16U + (unsigned)save_cursor * 12U;
            draw_fill(cursor_x, 77U, 11U, 2U, va_amber);
        }

        uint16_t cat_col = get_category_color(save_category);
        draw_pill_tab(182U, 55U, 48U, 22U, cat_abbreviations[save_category], true, cat_col);

        /* Target Slot Card */
        const char *slot_lbl = is_overwrite ? "SAVE TO SLOT" : "COPY TO SLOT";
        unsigned slw = aa_text_width(&font_jb_11, slot_lbl);
        draw_text_aa(10U + (220U - slw) / 2U, 94U, slot_lbl, &font_jb_11, 0x9CF3, va_bg);
        draw_round_box(10U, 110U, 220U, 36U, va_card, is_overwrite ? va_red : 0x3186, true);

        char target_str[20];
        snprintf(target_str, sizeof(target_str), "U:%03d", save_target_slot);
        draw_text_aa(18U, 119U, target_str, &font_sg_16, va_amber, va_card);

        const char *existing_name = user_preset_names[save_target_slot - 1];
        const char *estart = existing_name;
        while (*estart == ' ') estart++;
        char clean_exist[14];
        strncpy(clean_exist, estart, 12);
        clean_exist[12] = '\0';
        int elen = (int)strlen(clean_exist);
        while (elen > 0 && clean_exist[elen - 1] == ' ') clean_exist[--elen] = '\0';

        bool has_exist = (elen > 0);
        const char *slot_preview = has_exist ? clean_exist : "<EMPTY>";
        const AAFont *spf = (aa_text_width(&font_sg_16, slot_preview) <= 144U) ? &font_sg_16 : &font_sg_14;
        unsigned spy = 110U + (36U - spf->height) / 2U;
        if (spy > 110U) spy -= 1U;
        draw_text_aa(78U, spy, slot_preview, spf, has_exist ? 0xFFFF : 0x7BEF, va_card);

        /* Red Overwrite Warning Pill (FILTER-pill style: U:### in White, Rest in Black) / Empty Slot Pill */
        if (has_exist) {
            draw_pill_tab(10U, 154U, 220U, 26U, "", true, va_red);
            const char *suffix = " WILL BE OVERWRITTEN";
            const AAFont *wf = ((aa_text_width(&font_sg_14, target_str) + aa_text_width(&font_sg_14, suffix)) <= 204U)
                                 ? &font_sg_14 : &font_jb_11;
            unsigned nw = aa_text_width(wf, target_str);
            unsigned sw = aa_text_width(wf, suffix);
            unsigned wx = 10U + (220U - (nw + sw)) / 2U;
            unsigned wy = 154U + (26U - wf->height) / 2U;
            if (wy >= 156U) wy -= 2U;
            uint16_t top_c = blend565(va_red, 0xFFFF, 0.22f);
            uint16_t bot_c = blend565(0x0000, va_red, 0.25f);
            draw_text_aa_impl(wx, wy, target_str, wf, 0xFFFF, 154U, 26U, top_c, va_red, bot_c);
            draw_text_aa_impl(wx + nw, wy, suffix, wf, 0x0000, 154U, 26U, top_c, va_red, bot_c);
        } else {
            draw_pill_tab(10U, 154U, 220U, 26U, "EMPTY SLOT - SAFE", false, va_green);
        }

        /* Large Action Footer (separate centered rows) */
        const char *save_lbl = "[SAVE] WRITE";
        unsigned sw_act = aa_text_width(&font_sg_16, save_lbl);
        draw_text_aa((240U - sw_act) / 2U, 190U, save_lbl, &font_sg_16, va_green, va_bg);

        const char *cancel_lbl = "[HOME] CANCEL";
        unsigned cw = aa_text_width(&font_sg_16, cancel_lbl);
        draw_text_aa((240U - cw) / 2U, 214U, cancel_lbl, &font_sg_16, 0x9CF3, va_bg);

        /* 4. Confirm Modal Overlay (covers action footer) */
        if (save_confirm_prompt) {
            draw_round_box(8U, 60U, 224U, 174U, va_bg, va_red, true);
            const char *q_lbl = "OVERWRITE?";
            unsigned qw = aa_text_width(&font_sg_16, q_lbl);
            draw_text_aa(8U + (224U - qw) / 2U, 78U, q_lbl, &font_sg_16, va_red, va_bg);

            char slot_txt[12];
            snprintf(slot_txt, sizeof(slot_txt), "U:%03d", save_target_slot);
            unsigned stw = aa_text_width(&font_sg_16, slot_txt);
            draw_text_aa(8U + (224U - stw) / 2U, 112U, slot_txt, &font_sg_16, 0xFFFF, va_bg);

            const char *c1 = "[SAVE] CONFIRM WRITE";
            const char *c2 = "[HOME] CANCEL";
            unsigned c1w = aa_text_width(&font_sg_16, c1);
            unsigned c2w = aa_text_width(&font_sg_16, c2);
            draw_text_aa(8U + (224U - c1w) / 2U, 148U, c1, &font_sg_16, va_green, va_bg);
            draw_text_aa(8U + (224U - c2w) / 2U, 186U, c2, &font_sg_16, 0x9CF3, va_bg);
        }
        return;
    }

    /* 2. Top Header */
    if (current_page == BPSYNTH_PAGE_ENV || current_page == BPSYNTH_PAGE_ENGINE ||
        current_page == BPSYNTH_PAGE_LFO || current_page == BPSYNTH_PAGE_FILTER ||
        current_page == BPSYNTH_PAGE_FX || current_page == BPSYNTH_PAGE_SEQ ||
        current_page == BPSYNTH_PAGE_GATER || current_page == BPSYNTH_PAGE_ARP ||
        current_page == BPSYNTH_PAGE_HOME || current_page == BPSYNTH_PAGE_GLO) {
        const uint16_t hdr_bg = 0x0841;
        draw_fill(0, 0, 240, 17, hdr_bg);
        draw_fill(0, 17, 240, 1, 0x2104);

        char top_left[16];
        strcpy(top_left, activePresetBank == 1 ? "U:" : "P:");
        if (activePresetSlot + 1 < 10) strcat(top_left, "00");
        else if (activePresetSlot + 1 < 100) strcat(top_left, "0");
        char pnum_str[8];
        int_to_str(pnum_str, activePresetSlot + 1);
        strcat(top_left, pnum_str);
        draw_text_aa(2, 1, top_left, &font_jb_11, 0x6E5D, hdr_bg);

        const char *pstart = psMemCopy;
        while (*pstart == ' ') pstart++;
        char name_trim[16];
        strncpy(name_trim, pstart, 15);
        name_trim[15] = '\0';
        int nlen = (int)strlen(name_trim);
        while (nlen > 0 && name_trim[nlen - 1] == ' ') name_trim[--nlen] = '\0';

        int max_v = latched_max_voices;
        if (max_v < 1) max_v = 1;
        if (max_v > 6) max_v = 6;
        int act_v = latched_active_voices;
        if (act_v < 0) act_v = 0;
        if (act_v > max_v) act_v = max_v;

        uint16_t pip_active_col = 0x2FE6; /* Green: voices available */
        if (act_v >= max_v) {
            pip_active_col = 0xF228;      /* Red: all voices used */
        } else if (max_v >= 2 && act_v == max_v - 1) {
            pip_active_col = 0xFFE0;      /* Yellow: 1 voice left */
        }

        for (int i = 0; i < max_v; i++) {
            int px = 231 - (max_v - 1 - i) * 9;
            uint16_t pcol = (i < act_v) ? pip_active_col : 0x4A49;
            draw_aa_dot(px, 8, 2.6f, pcol, hdr_bg);
        }

        unsigned pips_left = (unsigned)(231 - (max_v - 1) * 9 - 8);
        unsigned name_w = aa_text_width(&font_jb_11, name_trim);
        int name_x = 120 - (int)(name_w / 2U);
        if (name_x < 84) name_x = 84;
        if (name_x + (int)name_w > (int)pips_left) name_x = (int)pips_left - (int)name_w;
        draw_text_aa((unsigned)name_x, 1, name_trim, &font_jb_11, 0xFFFF, hdr_bg);
    } else {
        draw_fill(0, 0, 240, 24, COL_PANEL);
        draw_fill(0, 24, 240, 1, COL_BORDER);

        char top_left[16];
        strcpy(top_left, activePresetBank == 1 ? "U:" : "P:");
        if (activePresetSlot + 1 < 10) strcat(top_left, "00");
        else if (activePresetSlot + 1 < 100) strcat(top_left, "0");
        char pnum_str[8];
        int_to_str(pnum_str, activePresetSlot + 1);
        strcat(top_left, pnum_str);
        draw_text_7x10(8, 7, top_left, COL_ACCENT, COL_PANEL);

        /* Preset Name at top in Font11x18 (shifted left by 1 char / 12px to clear MONO 3-OSC) */
        unsigned name_w = (unsigned)strlen(psMemCopy) * 12;
        int center_name_x = ((240 - (int)name_w) / 2) - 12;
        if (center_name_x < 52) center_name_x = 52;
        draw_text_11x18(center_name_x, 3, psMemCopy, COL_TEXT, COL_PANEL);

        /* Engine Type right-aligned */
        const char *eng = get_engine_name(engineMode);
        unsigned eng_len = strlen(eng);
        unsigned eng_x = 232 - (eng_len * 6);
        draw_text(eng_x, 7, eng, 1, COL_AMBER, COL_PANEL);
    }

    /* Toast Notification */
    if (now < toast_until && toast_msg) {
        draw_fill(40, 80, 160, 30, COL_GREEN);
        draw_text(50, 90, toast_msg, 1, COL_BG, COL_GREEN);
    }

    /* 3. Page Content */
    if (current_page == BPSYNTH_PAGE_HOME) {
        const uint16_t va_amber = 0xFBE0;
        const uint16_t va_cyan  = 0x079F;
        const uint16_t va_bg     = 0x0841;
        const uint16_t act_bg    = blend565(va_bg, va_cyan, 0.22f);
        const uint16_t inact_bdr = 0x18E3;
        int decade = activePresetSlot / 10;

        draw_fill(0U, 18U, 240U, 222U, va_bg);

        for (int i = 0; i < 10; i++) {
            unsigned bx = 4U;
            unsigned by = 19U + (unsigned)i * 22U;
            int slot = decade * 10 + i;

            if (slot > 127) {
                draw_round_box(bx, by, 232U, 21U, va_bg, 0x1082, true);
                continue;
            }

            bool is_active = (slot == activePresetSlot);
            const char *s_name = (activePresetBank == 1) ? user_preset_names[slot] : factory_presets[slot].name;
            uint8_t s_cat = (activePresetBank == 1) ? user_preset_categories[slot] : factory_presets[slot].category;
            uint8_t cat_idx = (s_cat < CAT_COUNT) ? s_cat : CAT_INIT;
            uint16_t cat_col = get_category_color(cat_idx);

            char num_str[8];
            snprintf(num_str, sizeof(num_str), "%c:%03d", (activePresetBank == 1) ? 'U' : 'P', slot + 1);

            const char *nstart = s_name;
            while (*nstart == ' ') nstart++;
            char clean_name[14];
            strncpy(clean_name, nstart, 12);
            clean_name[12] = '\0';
            int nlen = (int)strlen(clean_name);
            while (nlen > 0 && clean_name[nlen - 1] == ' ') clean_name[--nlen] = '\0';

            uint16_t row_bg  = is_active ? act_bg : va_bg;
            uint16_t row_bdr = is_active ? va_cyan : inact_bdr;
            draw_round_box(bx, by, 232U, 21U, row_bg, row_bdr, true);

            /* Left: P/U:### Badge */
            if (is_active) {
                draw_round_box(bx + 3U, by + 3U, 42U, 15U, va_cyan, va_cyan, true);
                draw_text_aa(bx + 6U, by + 4U, num_str, &font_jb_11, 0x0000, va_cyan);
            } else {
                draw_text_aa(bx + 6U, by + 4U, num_str, &font_jb_11, 0x6E5D, row_bg);
            }

            /* Middle: Largest legible AA preset name */
            const AAFont *nf = (aa_text_width(&font_sg_16, clean_name) <= 133U)
                                 ? &font_sg_16
                                 : ((aa_text_width(&font_sg_14, clean_name) <= 133U) ? &font_sg_14 : &font_jb_11);
            unsigned ny = by + (21U - nf->height) / 2U;
            if (ny > by) ny -= 1U;
            draw_text_aa(bx + 49U, ny, clean_name, nf, is_active ? 0xFFFF : 0xBDF7, row_bg);

            /* Right: VA Stadium Category Pill (centered text) */
            draw_pill_tab(bx + 185U, by + 2U, 44U, 17U, cat_abbreviations[cat_idx], is_active, cat_col);
        }

        /* Floating VA HUD Popup for K1/K2/K3/K4 adjustments */
        if (now < popup_until && active_popup == POPUP_SLIDER) {
            draw_round_box(25U, 84U, 190U, 52U, va_bg, va_cyan, true);
            draw_text_aa(35U, 90U, popup_title, &font_jb_11, va_amber, va_bg);

            if (popup_sub && popup_sub[0]) {
                unsigned sw = aa_text_width(&font_jb_11, popup_sub);
                draw_text_aa(205U - sw, 90U, popup_sub, &font_jb_11, va_cyan, va_bg);
            } else {
                char val_str[16];
                snprintf(val_str, sizeof(val_str), "%d", popup_param_val);
                unsigned vw = aa_text_width(&font_jb_11, val_str);
                draw_text_aa(205U - vw, 90U, val_str, &font_jb_11, va_cyan, va_bg);
            }

            draw_round_box(35U, 111U, 170U, 14U, 0x18E3, 0x3186, true);
            int bar_w = (popup_param_val * 166) / 127;
            if (bar_w > 166) bar_w = 166;
            if (bar_w < 0) bar_w = 0;
            if (bar_w > 0) draw_fill(37U, 113U, (unsigned)bar_w, 10U, va_cyan);
        }
        return;
    }

    if (current_page == BPSYNTH_PAGE_ENGINE) {
        /* Tab Bar */
        if (engineMode == 1) {
            const char *ctabs[5] = {"OSC", "PWM", "SYNC", (classic_playMode == 0) ? "SUB" : "OSC3", "MOD"};
            const unsigned ctabs_x[5] = {3U, 50U, 97U, 144U, 191U};
            for (int t = 0; t < 5; t++) {
                draw_pill_tab(ctabs_x[t], 20U, 46U, 22U, ctabs[t], (engine_tab == t), 0x539B);
            }
        } else if (engineMode == 0) {
            const char *stabs[3] = {"OSC", "PWM", "VOICE"};
            const unsigned stabs_x[3] = {8U, 84U, 160U};
            const unsigned stabs_w[3] = {72U, 72U, 72U};
            for (int t = 0; t < 3; t++) {
                draw_pill_tab(stabs_x[t], 20U, stabs_w[t], 22U, stabs[t], (engine_tab == t), 0x539B);
            }
        } else {
            const char *ftabs[2] = {"FM", "VOICE"};
            const unsigned ftabs_x[2] = {8U, 122U};
            for (int t = 0; t < 2; t++) {
                draw_pill_tab(ftabs_x[t], 20U, 110U, 22U, ftabs[t], (engine_tab == t), 0x539B);
            }
        }

        /* Active Popup */
        if (now < popup_until && (active_popup == POPUP_PWM || active_popup == POPUP_WAVE || active_popup == POPUP_DETUNE || active_popup == POPUP_SPREAD)) {
            if (active_popup == POPUP_PWM) {
                bool is_rate = (strcmp(popup_title, "PW LFO RATE") == 0);
                if (is_rate) {
                    draw_fill(18, 48, 204, 84, COL_PANEL);
                    draw_fill(18, 48, 204, 2, COL_ACCENT);
                    draw_fill(18, 130, 204, 2, COL_ACCENT);

                    draw_text(26, 54, popup_title, 1, COL_TEXT, COL_PANEL);
                    draw_text(138, 54, popup_sub, 1, COL_ACCENT, COL_PANEL);

                    render_lfo_sine_graphic(26, 68, 188, 54, popup_param_val);
                } else {
                    bool has_pulse = false, has_wave = false;
                    get_engine_pwm_targets(&has_pulse, &has_wave);

                    int duty_idx = 63;
                    if (strcmp(popup_title, "PW SHAPE") == 0) {
                        duty_idx = (pwm_wav > 0) ? (pwm_wav - 1) : 63;
                    } else if (strcmp(popup_title, "PW DEPTH") == 0) {
                        duty_idx = (pwm_depth > 0) ? ((pwm_depth * 126) / 127) : 63;
                    }

                    uint16_t sub_col = (pwm_wav > 0) ? COL_AMBER : ((pwm_depth > 0) ? COL_ACCENT : COL_LAVENDER);

                    if (has_pulse && has_wave) {
                        /* DUAL STACKED GRAPHICS: Both Pulse & Waveshaper used in engine */
                        draw_fill(16, 44, 208, 108, COL_PANEL);
                        draw_fill(16, 44, 208, 2, COL_ACCENT);
                        draw_fill(16, 150, 208, 2, COL_ACCENT);

                        draw_text(24, 49, popup_title, 1, COL_TEXT, COL_PANEL);
                        draw_text(126, 49, popup_sub, 1, sub_col, COL_PANEL);

                        /* Top: Pulse */
                        draw_text(20, 72, "PULSE", 1, COL_DIM, COL_PANEL);
                        render_pulse_wave(60, 62, 156, 34, duty_idx, COL_ACCENT);

                        /* Divider */
                        draw_fill(20, 101, 200, 1, COL_BORDER);

                        /* Bottom: Waveshaper */
                        draw_text(20, 118, "WSHPR", 1, COL_DIM, COL_PANEL);
                        render_waveshaper_wave(60, 107, 156, 34, duty_idx, COL_AMBER);
                    } else if (has_wave) {
                        /* WAVESHAPER ONLY */
                        draw_fill(18, 48, 204, 84, COL_PANEL);
                        draw_fill(18, 48, 204, 2, COL_ACCENT);
                        draw_fill(18, 130, 204, 2, COL_ACCENT);

                        draw_text(26, 54, popup_title, 1, COL_TEXT, COL_PANEL);
                        draw_text(126, 54, popup_sub, 1, sub_col, COL_PANEL);

                        render_waveshaper_wave(26, 68, 188, 54, duty_idx, COL_AMBER);
                    } else {
                        /* PULSE ONLY */
                        draw_fill(18, 48, 204, 84, COL_PANEL);
                        draw_fill(18, 48, 204, 2, COL_ACCENT);
                        draw_fill(18, 130, 204, 2, COL_ACCENT);

                        draw_text(26, 54, popup_title, 1, COL_TEXT, COL_PANEL);
                        draw_text(126, 54, popup_sub, 1, sub_col, COL_PANEL);

                        render_pulse_wave(26, 68, 188, 54, duty_idx, COL_ACCENT);
                    }
                }
            } else {
                draw_fill(20, 50, 200, 75, COL_PANEL);
                draw_fill(20, 50, 200, 2, COL_ACCENT);
                draw_fill(20, 123, 200, 2, COL_ACCENT);

                draw_text(30, 56, popup_title, 1, COL_TEXT, COL_PANEL);
                draw_text(130, 56, popup_sub, 1, COL_AMBER, COL_PANEL);

                if (active_popup == POPUP_WAVE) {
                    render_wave_graphic(30, 72, 180, 42, popup_param_val, pwm_wav);
                } else if (active_popup == POPUP_DETUNE) {
                    render_detune_graphic(30, 72, 180, 42, popup_param_val);
                } else if (active_popup == POPUP_SPREAD) {
                    render_spread_graphic(30, 72, 180, 42, popup_param_val);
                }
            }
        } else {
            /* Engine Overview Hero Graphic in upper zone */
            if (engineMode == 0) {
                if (ui_band_overlaps(44, 115)) {
                    static const uint16_t super_cols[3] = { 0x079F, 0xF228, 0xFBE0 };
                    draw_fill(8, 44, 224, 115, 0x0841);
                    draw_fill(8, 44, 224, 1, 0x3186);
                    if (engine_tab == 1) {
                        bool has_p = false, has_w = false;
                        get_engine_pwm_targets(&has_p, &has_w);
                        unsigned tw = aa_text_width(&font_jb_11, "SUPER OSC");
                        draw_text_aa(120U - tw / 2U, 48U, "SUPER OSC", &font_jb_11, 0x9CF3, 0x0841);
                        if (!has_p && !has_w) {
                            render_wave_graphic_col(14, 64, 212, 86, 0, pwm_wav, 0x4A49, 0x0841, 0x18E3);
                        } else {
                            int pwm_disp = (pwm_wav > 0) ? pwm_wav : latched_pwm_disp;
                            render_wave_graphic_col(14, 64, 212, 86, super_wave, pwm_disp, super_cols[super_wave % 3], 0x0841, 0x18E3);
                        }
                    } else if (engine_tab == 2) {
                        render_voice_routing_graphic(8, 44, 224, 115, legato, paraphonic_mode);
                    } else if (super_focus_mode == SUPER_FOCUS_DETUNE) {
                        render_super_detune_graphic(14, 50, 212, 103, super_spread, get_super_osc_count());
                    } else if (super_focus_mode == SUPER_FOCUS_GLIDE) {
                        render_glide_graphic(8, 44, 224, 115, portamento, 0x34DF);
                    } else {
                        unsigned tw = aa_text_width(&font_jb_11, "SUPER OSC");
                        draw_text_aa(120U - tw / 2U, 48U, "SUPER OSC", &font_jb_11, 0x9CF3, 0x0841);
                        int pwm_disp = (pwm_wav > 0) ? pwm_wav : latched_pwm_disp;
                        render_wave_graphic_col(14, 64, 212, 86, super_wave, pwm_disp, super_cols[super_wave % 3], 0x0841, 0x18E3);
                    }
                }
            } else if (engineMode == 1) {
                if (ui_band_overlaps(44, 115)) {
                    static const uint16_t wave_cols[5] = { 0x079F, 0xF228, 0xFBE0, 0xFBE0, 0x570E };
                    draw_fill(8, 44, 224, 115, 0x0841);
                    draw_fill(8, 44, 224, 1, 0x3186);
                    int w1 = (classic_playMode == 0) ? poly2_wave1 : mono_wave1;
                    int w2 = (classic_playMode == 0) ? poly2_wave2 : mono_wave2;
                    int pwm_disp = (pwm_wav > 0) ? pwm_wav : latched_pwm_disp;
                    if (engine_tab == 0 && classic_focus_mode == SUPER_FOCUS_GLIDE) {
                        render_glide_graphic(8, 44, 224, 115, portamento, 0x34DF);
                    } else {
                        const char *tstr = (classic_playMode == 0) ? "CLASSIC POLY" : "CLASSIC MONO";
                        unsigned tw = aa_text_width(&font_jb_11, tstr);
                        draw_text_aa(120U - tw / 2U, 48U, tstr, &font_jb_11, 0x9CF3, 0x0841);
                        if (engine_tab == 3) {
                            if (classic_playMode == 0) {
                                int swave = (sub_wave % 2 == 0) ? 1 : 4;
                                uint16_t scol = (sub_vol > 0) ? ((sub_wave % 2 == 0) ? 0x539B : 0x570E) : 0x4A49;
                                render_wave_graphic_col(14, 64, 212, 86, swave, 64, scol, 0x0841, 0x18E3);
                            } else {
                                render_wave_graphic_col(14, 64, 212, 86, mono_wave3, pwm_disp, wave_cols[mono_wave3 % 5], 0x0841, 0x18E3);
                            }
                        } else {
                            uint16_t c2 = wave_cols[w2 % 5];
                            if (engine_tab == 2 && mono_sync) c2 = 0xF228;
                            else if (engine_tab == 4 && fm_depth > 0) c2 = 0xFBE0;
                            render_wave_graphic_col(14, 64, 102, 86, w1, pwm_disp, wave_cols[w1 % 5], 0x0841, 0x18E3);
                            render_wave_graphic_col(124, 64, 102, 86, w2, pwm_disp, c2, 0x0841, 0x18E3);
                        }
                    }
                }
            } else {
                if (ui_band_overlaps(44, 115)) {
                    draw_fill(8, 44, 224, 115, 0x0841);
                    draw_fill(8, 44, 224, 1, 0x3186);
                    if (engine_tab == 1) {
                        if (fm_voice_glide_focus) {
                            render_glide_graphic(8, 44, 224, 115, portamento, 0x34DF);
                        } else {
                            render_voice_routing_graphic(8, 44, 224, 115, legato, paraphonic_mode);
                        }
                    } else {
                        unsigned tw = aa_text_width(&font_jb_11, "FM BASIC");
                        draw_text_aa(120U - tw / 2U, 48U, "FM BASIC", &font_jb_11, 0x9CF3, 0x0841);
                        const char *tname = get_fm_template_name(fm_template);
                        draw_text_aa(16U, 96U, tname, &font_sg_16, 0xFFFF, 0x0841);
                        render_fm_alg_diagram(116U, 66U, 110U, 86U, fm_template, fm_index, fm_feedback, fm_ratio);
                    }
                }
            }
        }
        {
            /* Parameter Knobs depending on Engine and Tab */
            if (engineMode == 1) { /* CLASSIC MODE (POLY / MONO) */
                draw_fill(0, 159, 240, 81, 0x2945);
                if (engine_tab == 0) { /* 1.OSC */
                    int w1 = (classic_playMode == 0) ? poly2_wave1 : mono_wave1;
                    int w2 = (classic_playMode == 0) ? poly2_wave2 : mono_wave2;
                    int det = (classic_playMode == 0) ? poly2_detune : mono_detune;
                    draw_staggered_knob(0, "OSC 1",  w1, 0, 4, get_wave_name(w1), 0x539B);
                    draw_staggered_knob(1, "OSC 2",  w2, 0, 4, get_wave_name(w2), 0x539B);
                    draw_staggered_knob(2, "DETUNE", det, 0, 127, 0, 0x539B);
                    draw_staggered_knob(3, "GLIDE",  portamento, 0, 127, 0, 0x539B);
                } else if (engine_tab == 1) { /* 2.PWM */
                    bool has_p = false, has_w = false;
                    get_engine_pwm_targets(&has_p, &has_w);
                    bool no_pulse = (!has_p && !has_w);
                    bool eg_follow = (pwm_wav == 0 && pwm_depth == 0);
                    bool manual = (pwm_wav > 0);
                    uint16_t c_shp = no_pulse ? 0x4A49 : 0x539B;
                    uint16_t l_shp = no_pulse ? 0x7BEF : 0xFFFF;
                    uint16_t c_dp  = (no_pulse || manual) ? 0x4A49 : 0x539B;
                    uint16_t l_dp  = (no_pulse || manual) ? 0x7BEF : 0xFFFF;
                    uint16_t c_rat = (no_pulse || manual || eg_follow) ? 0x4A49 : 0x539B;
                    uint16_t l_rat = (no_pulse || manual || eg_follow) ? 0x7BEF : 0xFFFF;
                    draw_staggered_knob_at(27,  "SHAPE", pwm_wav,   0, 127, no_pulse ? "OFF" : 0, c_shp, l_shp, no_pulse ? 0x7BEF : 0x539B);
                    draw_staggered_knob_at(89,  "DEPTH", pwm_depth, 0, 127, no_pulse ? "OFF" : (manual ? "MANUAL" : (eg_follow ? "EG MOD" : 0)), c_dp, l_dp, (no_pulse || manual) ? 0x7BEF : 0x539B);
                    draw_staggered_knob_at(151, "RATE",  pwm_rate,  0, 127, (no_pulse || manual || eg_follow) ? "OFF" : 0, c_rat, l_rat, (no_pulse || manual || eg_follow) ? 0x7BEF : 0x539B);
                    draw_staggered_knob(3, "PHASE", pwm_phase_mode, 0, 4, pwm_phase_names[pwm_phase_mode % 5], 0x539B);
                } else if (engine_tab == 2) { /* 3.SYNC */
                    if (classic_playMode == 0) {
                        draw_staggered_knob(0, "OSC1 T", poly2_off1, -24, 24, 0, 0x539B);
                        draw_staggered_knob(1, "OSC2 T", poly2_off2, -24, 24, 0, 0x539B);
                    } else {
                        int st1 = (mono_tune1 >= 0) ? ((mono_tune1 * 24 + 31) / 63) : -(((-mono_tune1) * 24 + 31) / 63);
                        int st2 = (mono_tune2 >= 0) ? ((mono_tune2 * 24 + 31) / 63) : -(((-mono_tune2) * 24 + 31) / 63);
                        draw_staggered_knob(0, "OSC1 T", st1, -24, 24, 0, 0x539B);
                        draw_staggered_knob(1, "OSC2 T", st2, -24, 24, 0, 0x539B);
                    }
                    draw_staggered_knob(2, "SYNC", mono_sync, 0, 1, mono_sync ? "ON" : "OFF", mono_sync ? 0xF228 : 0x539B);
                    char sync_tag[12];
                    if (mono_pdp > 0) snprintf(sync_tag, sizeof(sync_tag), "+%d", mono_pdp);
                    else snprintf(sync_tag, sizeof(sync_tag), "%d", mono_pdp);
                    draw_staggered_knob_at(213, "SYNC EG", mono_pdp + 63, 0, 126, !mono_sync ? "OFF" : sync_tag,
                                           mono_sync ? 0xFBE0 : 0x4A49, mono_sync ? 0xFFFF : 0x7BEF, mono_sync ? 0xFBE0 : 0x7BEF);
                } else if (engine_tab == 3) { /* 4.SUB / VCO3 & VOICE MODE */
                    if (classic_playMode == 0) {
                        static const char *sub_combo_names[4] = {"SQR-1", "SQR-2", "TRI-1", "TRI-2"};
                        int sub_idx = ((sub_wave & 1) << 1) | (sub_oct & 1);
                        draw_staggered_knob(0, "VOL",    sub_vol, 0, 127, (sub_vol == 0) ? "OFF" : 0, 0x539B);
                        draw_staggered_knob(1, "SUB",    sub_idx, 0, 3,   sub_combo_names[sub_idx], 0x539B);
                        draw_staggered_knob(2, "RETRIG", legato,  0, 1,   legato ? "LEGATO" : "MULTI", 0x539B);
                        draw_staggered_knob(3, "VOICE",  paraphonic_mode, 0, 1, paraphonic_mode ? "PARA" : "POLY", 0x539B);
                    } else {
                        int st1 = (mono_tune1 >= 0) ? ((mono_tune1 * 24 + 31) / 63) : -(((-mono_tune1) * 24 + 31) / 63);
                        draw_staggered_knob(0, "OSC 3",  mono_wave3, 0, 4, get_wave_name(mono_wave3), 0x539B);
                        draw_staggered_knob(1, "OSC1 T", st1, -24, 24, 0, 0x539B);
                        draw_staggered_knob(2, "RETRIG", legato, 0, 1, legato ? "LEGATO" : "MULTI", 0x539B);
                        draw_staggered_knob_at(213, "VOICE", 0, 0, 1, "MONO", 0x4A49, 0x7BEF, 0x7BEF);
                    }
                } else if (engine_tab == 4) { /* 5.MOD / DRIFT */
                    int o2t = (classic_playMode == 0) ? poly2_off2 : ((mono_tune2 >= 0) ? ((mono_tune2 * 24 + 31) / 63) : -(((-mono_tune2) * 24 + 31) / 63));
                    draw_staggered_knob(0, "X-FM",   fm_depth, 0, 127, (fm_depth == 0) ? "OFF" : 0, 0x539B);
                    draw_staggered_knob(1, "FM EG",  fm_env_mod + 63, 0, 126, 0, 0x539B);
                    draw_staggered_knob(2, "DRIFT",  analog_drift, 0, 127, (analog_drift == 0) ? "OFF" : 0, 0x539B);
                    draw_staggered_knob(3, "OSC2 T", o2t, -24, 24, 0, 0x539B);
                }

            } else if (engineMode == 0) { /* SUPER OSC */
                if (engine_tab == 0) {
                    static const char *super_wave_short[3] = {"SAW", "PULSE", "WAVE"};
                    int osc_cnt = get_super_osc_count();
                    const char *osc_str = (osc_cnt == 3) ? "3 OSC" : ((osc_cnt == 4) ? "4 OSC" : "5 OSC");
                    draw_fill(0, 159, 240, 81, 0x2945);
                    draw_staggered_knob(0, "WAVE",   super_wave, 0, 2, super_wave_short[super_wave % 3], 0x539B);
                    draw_staggered_knob(1, "GLIDE",  portamento, 0, 127, 0, 0x539B);
                    draw_staggered_knob(2, "DETUNE", super_spread, 0, 127, 0, 0x539B);
                    draw_staggered_knob(3, "OSCS",   super_stereo_width, 0, 127, osc_str, 0x539B);
                } else if (engine_tab == 1) {
                    static const char *super_wave_short[3] = {"SAW", "PULSE", "WAVE"};
                    bool has_p = false, has_w = false;
                    get_engine_pwm_targets(&has_p, &has_w);
                    bool no_pulse = (!has_p && !has_w);
                    bool eg_follow = (pwm_wav == 0 && pwm_depth == 0);
                    bool manual = (pwm_wav > 0);
                    draw_fill(0, 159, 240, 81, 0x2945);
                    uint16_t c_shp = no_pulse ? 0x4A49 : 0x539B;
                    uint16_t l_shp = no_pulse ? 0x7BEF : 0xFFFF;
                    uint16_t c_dp  = (no_pulse || manual) ? 0x4A49 : 0x539B;
                    uint16_t l_dp  = (no_pulse || manual) ? 0x7BEF : 0xFFFF;
                    uint16_t c_rat = (no_pulse || manual || eg_follow) ? 0x4A49 : 0x539B;
                    uint16_t l_rat = (no_pulse || manual || eg_follow) ? 0x7BEF : 0xFFFF;
                    draw_staggered_knob_at(27,  "SHAPE", pwm_wav,   0, 127, no_pulse ? "OFF" : 0, c_shp, l_shp, no_pulse ? 0x7BEF : 0x539B);
                    draw_staggered_knob_at(89,  "DEPTH", pwm_depth, 0, 127, no_pulse ? "OFF" : (manual ? "MANUAL" : (eg_follow ? "EG MOD" : 0)), c_dp, l_dp, (no_pulse || manual) ? 0x7BEF : 0x539B);
                    draw_staggered_knob_at(151, "RATE",  pwm_rate,  0, 127, (no_pulse || manual || eg_follow) ? "OFF" : 0, c_rat, l_rat, (no_pulse || manual || eg_follow) ? 0x7BEF : 0x539B);
                    draw_staggered_knob(3, "PHASE", pwm_phase_mode, 0, 4, pwm_phase_names[pwm_phase_mode % 5], 0x539B);
                } else if (engine_tab == 2) {
                    draw_fill(0, 159, 240, 81, 0x2945);
                    draw_staggered_knob_at(70,  "RETRIG", legato, 0, 1, legato ? "LEGATO" : "MULTI", 0x539B, 0xFFFF, 0x539B);
                    draw_staggered_knob_at(170, "VOICE",  paraphonic_mode, 0, 1, paraphonic_mode ? "PARA" : "POLY", 0x539B, 0xFFFF, 0x539B);
                }
            } else if (engineMode == 2) { /* FM BASIC */
                draw_fill(0, 159, 240, 81, 0x2945);
                if (engine_tab == 0) {
                    draw_staggered_knob(0, "INDEX",  fm_index, 0, 127, 0, 0x539B);
                    draw_staggered_knob(1, "ENV DP", fm_envdep + 63, 0, 126, 0, 0x539B);
                    draw_staggered_knob(2, "FDBK",   fm_feedback, 0, 127, 0, 0x539B);
                    draw_staggered_knob(3, "RATIO",  fm_ratio + 63, 0, 126, 0, 0x539B);
                } else if (engine_tab == 1) {
                    draw_staggered_knob_at(46,  "GLIDE",  portamento, 0, 127, 0, 0x539B, 0xFFFF, 0x539B);
                    draw_staggered_knob_at(120, "RETRIG", legato, 0, 1, legato ? "LEGATO" : "MULTI", 0x539B, 0xFFFF, 0x539B);
                    draw_staggered_knob_at(194, "VOICE",  paraphonic_mode, 0, 1, paraphonic_mode ? "PARA" : "POLY", 0x539B, 0xFFFF, 0x539B);
                }
            }
        }
    }

    if (current_page == BPSYNTH_PAGE_FILTER) {
        const uint16_t va_red    = 0xF228;
        const uint16_t va_cyan   = 0x079F;
        const uint16_t va_amber  = 0xFBE0;
        const uint16_t va_purple = 0xAABE;

        /* Rounded Pill Tabs (4 Tabs: FLT1, FLT2, DRIVE, KTRK) */
        const char *ftabs[4] = {"FLT1", "FLT2", "DRIVE", "KTRK"};
        const uint16_t ftabs_col[4] = {va_red, va_cyan, va_amber, va_purple};
        const unsigned ftabs_x[4] = {8U, 65U, 122U, 181U};
        const unsigned ftabs_w[4] = {53U, 53U, 55U, 51U};
        for (int t = 0; t < 4; t++) {
            draw_pill_tab(ftabs_x[t], 20U, ftabs_w[t], 22U, ftabs[t], (filter_tab == t), ftabs_col[t]);
        }

        if (filter_tab == 0) {
            render_dual_filter_va(8, 44, 224, 115);
            draw_fill(0, 159, 240, 81, 0x2945);
            char eg_tag[12];
            if (flt_eg_depth > 0) snprintf(eg_tag, sizeof(eg_tag), "+%d", flt_eg_depth);
            else snprintf(eg_tag, sizeof(eg_tag), "%d", flt_eg_depth);
            draw_staggered_knob(0, "CUTOFF", flt_cutoff, 0, 127, 0, va_red);
            draw_staggered_knob(1, "RESO",   flt_reso,   0, 127, 0, va_red);
            draw_staggered_knob(2, "EG DEP", flt_eg_depth + 63, 0, 126, eg_tag, va_red);
            draw_staggered_knob(3, "LINK",   flt_link,   0, 1,   flt_link ? "ON" : "OFF", va_red);
        } else if (filter_tab == 1) {
            render_dual_filter_va(8, 44, 224, 115);
            draw_fill(0, 159, 240, 81, 0x2945);
            const char *cut_label = flt_link ? "SPREAD" : "CUT 2";
            draw_staggered_knob(0, cut_label, flt2_cutoff, 0, 127, 0, va_cyan);
            draw_staggered_knob(1, "RESO 2",  flt2_reso,   0, 127, 0, va_cyan);
            draw_staggered_knob(2, "TYPE",    flt2_type,   0, 4,   flt2_types[flt2_type % 5], va_cyan);
            draw_staggered_knob(3, "ROUTE",   flt_routing, 0, 1,   flt_routing ? "PARAL" : "SERIL", va_cyan);
        } else if (filter_tab == 2) {
            render_drive_va(8, 44, 224, 115);
            draw_fill(0, 159, 240, 81, 0x2945);
            draw_staggered_knob(0, "DRIVE",  drive_amt,   0, 127, 0, va_amber);
            draw_staggered_knob(1, "CURVE",  drive_curve, 0, 4,   drive_curves[drive_curve % 5], va_amber);
            draw_staggered_knob(2, "FLT FM", flt_fm_amt,  0, 127, 0, va_amber);
            draw_staggered_knob(3, "FM SRC", flt_fm_src,  0, 3,   flt_fm_sources[flt_fm_src % 4], va_amber);
        } else {
            render_keytrack_va(8, 44, 224, 115);
            draw_fill(0, 159, 240, 81, 0x2945);
            int curve_val = (int)key_trk_exp - 64;
            char c_tag[12];
            if (curve_val > 0) snprintf(c_tag, sizeof(c_tag), "+%d", curve_val);
            else snprintf(c_tag, sizeof(c_tag), "%d", curve_val);
            draw_staggered_knob(0, "TRACK",  key_trk_sw,  0, 1,   key_trk_sw ? "ON" : "OFF", va_purple);
            draw_staggered_knob_at(89,  "DEPTH", key_trk_dep, 0, 127, 0, key_trk_sw ? va_purple : 0x4A49, key_trk_sw ? 0xFFFF : 0x7BEF, key_trk_sw ? va_purple : 0x7BEF);
            draw_staggered_knob_at(151, "CURVE", key_trk_exp, 0, 128, c_tag, key_trk_sw ? va_purple : 0x4A49, key_trk_sw ? 0xFFFF : 0x7BEF, key_trk_sw ? va_purple : 0x7BEF);
            draw_staggered_knob(3, "CUTOFF", flt_cutoff,  0, 127, 0, va_purple);
        }
        return;
    }

    if (current_page == BPSYNTH_PAGE_ENV) {
        const uint16_t va_cyan   = 0x079F; /* #00f0ff Turquoise Blue */
        const uint16_t va_purple = 0xAABE; /* #a855f7 Filter Purple */
        const uint16_t va_amber  = 0xFBE0; /* Vintage Amber #f59e0b */
        const uint16_t va_red    = 0xF228; /* Warm Red-Orange #ef4444 */

        /* Rounded Pill Tabs (3 Tabs: AMP, FILTER, PITCH) */
        const char *etabs[3] = {"AMP", "FILTER", "PITCH"};
        const uint16_t etabs_col[3] = {va_cyan, va_red, va_amber};
        const unsigned etabs_x[3] = {8U, 72U, 158U};
        const unsigned etabs_w[3] = {60U, 82U, 74U};
        for (int t = 0; t < 3; t++) {
            draw_pill_tab(etabs_x[t], 20U, etabs_w[t], 22U, etabs[t], (env_tab == t), etabs_col[t]);
        }

        if (env_tab == 0) {
            char vel_badge[24];
            snprintf(vel_badge, sizeof(vel_badge), "VEL:%d %s", amp_velocity, legato ? "LEG" : "RET");
            render_adsr_graphic_va(8, 44, 224, 115, "", amp_atk, amp_dec, amp_sus, amp_rel, 63, vel_badge, 0xF624, va_cyan, latched_amp_pos);
            draw_fill(0, 159, 240, 81, 0x2945);

            draw_staggered_knob(0, "ATTACK",  amp_atk, 0, 127, 0, va_cyan);
            draw_staggered_knob(1, "DECAY",   amp_dec, 0, 127, 0, va_cyan);
            draw_staggered_knob(2, "SUSTAIN", amp_sus, 0, 127, 0, va_cyan);
            draw_staggered_knob(3, "RELEASE", amp_rel, 0, 127, 0, va_cyan);
        } else if (env_tab == 1) {
            char feg_title[28];
            if (paraphonic_mode) snprintf(feg_title, sizeof(feg_title), "VEL:%d %s", flt_vel, legato ? "P-LEG" : "P-RET");
            else snprintf(feg_title, sizeof(feg_title), "VEL:%d", flt_vel);
            uint16_t kcol = va_red;
            render_adsr_graphic_va(8, 44, 224, 115, feg_title, flt_atk, flt_dec, flt_sus, flt_rel, flt_eg_depth, 0, va_red, va_purple, latched_flt_pos);
            draw_fill(0, 159, 240, 81, 0x2945);

            draw_staggered_knob(0, "ATTACK",  flt_atk, 0, 127, 0, kcol);
            draw_staggered_knob(1, "DECAY",   flt_dec, 0, 127, 0, kcol);
            draw_staggered_knob(2, "SUSTAIN", flt_sus, 0, 127, 0, kcol);
            draw_staggered_knob(3, "RELEASE", flt_rel, 0, 127, 0, kcol);
        } else if (env_tab == 2) {
            uint16_t kcol = va_amber;
            render_adsr_graphic_va(8, 44, 224, 115, "", pitch_atk, pitch_dec, pitch_sus, -1, pitch_pdp, 0, va_amber, va_amber, latched_pitch_pos);
            draw_fill(0, 159, 240, 81, 0x2945);

            char pdp_tag[12];
            if (pitch_pdp > 0) snprintf(pdp_tag, sizeof(pdp_tag), "+%d", pitch_pdp);
            else snprintf(pdp_tag, sizeof(pdp_tag), "%d", pitch_pdp);

            draw_staggered_knob(0, "ATTACK",  pitch_atk, 0, 127, 0, kcol);
            draw_staggered_knob(1, "DECAY",   pitch_dec, 0, 127, 0, kcol);
            draw_staggered_knob(2, "SUSTAIN", pitch_sus, 0, 127, 0, kcol);
            draw_staggered_knob(3, "DEPTH",   pitch_pdp + 63, 0, 126, pdp_tag, kcol);
        }
        return;
    }

    if (current_page == BPSYNTH_PAGE_LFO) {
        const uint16_t va_green  = 0x3687; /* Vibrato Green */
        const uint16_t va_amber  = 0xFBE0; /* Tremolo Amber */
        const uint16_t va_red    = 0xF228; /* Filter Red */
        const uint16_t va_cyan   = 0x079F;
        const uint16_t va_coral  = 0xF624;
        const uint16_t va_purple = 0xAABE;

        /* Rounded Pill Tabs (3 Tabs: VIBR, TREM, FILTER) */
        const char *ltabs[3] = {"VIBR", "TREM", "FILTER"};
        const uint16_t ltabs_col[3] = {va_green, va_amber, va_red};
        const unsigned ltabs_x[3] = {8U, 82U, 156U};
        const unsigned ltabs_w[3] = {70U, 70U, 76U};
        for (int t = 0; t < 3; t++) {
            draw_pill_tab(ltabs_x[t], 20U, ltabs_w[t], 22U, ltabs[t], (lfo_tab == t), ltabs_col[t]);
        }

        if (lfo_tab == 0) { /* VIBRATO */
            if (lfo_subtab == 0) {
                render_lfo_wave_va(8, 44, 224, 115, vibr_wave, vibr_speed, vibr_depth, va_green, latched_lfo_u, latched_lfo_speed_mod, latched_lfo_depth_mod);
                draw_fill(0, 159, 240, 81, 0x2945);
                draw_staggered_knob(0, "WAVE",    vibr_wave, 0, 5, lfo_wave_short[vibr_wave % 6], va_green);
                draw_staggered_knob(1, "SPEED",   vibr_speed, 0, 127, 0, va_green);
                draw_staggered_knob(2, "DEPTH",   vibr_depth, 0, 127, 0, va_green);
                draw_staggered_knob(3, "BEND RG", pitch_bend_range, 1, 24, 0, va_green);
            } else {
                const char *badge = vibr_inv ? "INV: ON" : "INV: OFF";
                render_adsr_graphic_va(8, 44, 224, 115, vibr_des_names[vibr_des % 3], vibr_atk, -1, vibr_sus, vibr_rel, vibr_inv ? -63 : 63, badge, va_amber, va_green, latched_vibr_asr_pos);
                draw_fill(0, 159, 240, 81, 0x2945);
                draw_staggered_knob(0, "ATTACK",  vibr_atk, 0, 127, 0, va_amber);
                draw_staggered_knob(1, "SUSTAIN", vibr_sus, 0, 127, 0, va_amber);
                draw_staggered_knob(2, "RELEASE", vibr_rel, 0, 127, 0, va_amber);
                draw_staggered_knob(3, "DEST",    vibr_des, 0, 2, vibr_des_names[vibr_des % 3], va_amber);
            }
        } else if (lfo_tab == 1) { /* TREMOLO */
            if (lfo_subtab == 0) {
                render_lfo_wave_va(8, 44, 224, 115, amp_lfo_wave, amp_lfo_rate, amp_lfo_depth, va_amber, latched_lfo_u, latched_lfo_speed_mod, latched_lfo_depth_mod);
                draw_fill(0, 159, 240, 81, 0x2945);
                draw_staggered_knob(0, "WAVE",   amp_lfo_wave, 0, 5, lfo_wave_short[amp_lfo_wave % 6], va_amber);
                draw_staggered_knob(1, "SPEED",  amp_lfo_rate, 0, 127, 0, va_amber);
                draw_staggered_knob(2, "DEPTH",  amp_lfo_depth, 0, 127, 0, va_amber);
                draw_staggered_knob(3, "VOLUME", amp_volume, 0, 127, 0, va_amber);
            } else {
                const char *badge = trem_inv ? "INV: ON" : "INV: OFF";
                render_adsr_graphic_va(8, 44, 224, 115, trem_des_names[trem_des % 3], trem_atk, -1, trem_sus, trem_rel, trem_inv ? -63 : 63, badge, va_cyan, va_coral, latched_trem_asr_pos);
                draw_fill(0, 159, 240, 81, 0x2945);
                draw_staggered_knob(0, "ATTACK",  trem_atk, 0, 127, 0, va_cyan);
                draw_staggered_knob(1, "SUSTAIN", trem_sus, 0, 127, 0, va_cyan);
                draw_staggered_knob(2, "RELEASE", trem_rel, 0, 127, 0, va_cyan);
                draw_staggered_knob(3, "DEST",    trem_des, 0, 2, trem_des_names[trem_des % 3], va_cyan);
            }
        } else if (lfo_tab == 2) { /* FILTER LFO */
            if (lfo_subtab == 0) {
                render_lfo_wave_va(8, 44, 224, 115, flt_lfo_wave, flt_lfo_speed, flt_lfo_depth, va_red, latched_lfo_u, latched_lfo_speed_mod, latched_lfo_depth_mod);
                draw_fill(0, 159, 240, 81, 0x2945);
                draw_staggered_knob(0, "WAVE",   flt_lfo_wave, 0, 5, lfo_wave_short[flt_lfo_wave % 6], va_red);
                draw_staggered_knob(1, "SPEED",  flt_lfo_speed, 0, 127, 0, va_red);
                draw_staggered_knob(2, "DEPTH",  flt_lfo_depth, 0, 127, 0, va_red);
                draw_staggered_knob(3, "CUTOFF", flt_cutoff, 0, 127, 0, va_red);
            } else {
                const char *badge = flt_lfo_inv ? "INV: ON" : "INV: OFF";
                render_adsr_graphic_va(8, 44, 224, 115, flt_lfo_des_names[flt_lfo_des % 3], flt_lfo_atk, -1, flt_lfo_sus, flt_lfo_rel, flt_lfo_inv ? -63 : 63, badge, va_purple, va_red, latched_flt_asr_pos);
                draw_fill(0, 159, 240, 81, 0x2945);
                draw_staggered_knob(0, "ATTACK",  flt_lfo_atk, 0, 127, 0, va_purple);
                draw_staggered_knob(1, "SUSTAIN", flt_lfo_sus, 0, 127, 0, va_purple);
                draw_staggered_knob(2, "RELEASE", flt_lfo_rel, 0, 127, 0, va_purple);
                draw_staggered_knob(3, "DEST",    flt_lfo_des, 0, 2, flt_lfo_des_names[flt_lfo_des % 3], va_purple);
            }
        }
        return;
    }

    if (current_page == BPSYNTH_PAGE_FX) {
        const uint16_t va_cyan   = 0x079F;
        const uint16_t va_purple = 0xAABE;
        const uint16_t va_green  = 0x3687;
        const uint16_t va_amber  = 0xFBE0;
        const uint16_t va_red    = 0xF228;
        const uint16_t va_blue   = 0x539B;

        const char *fxtabs[6] = {"DELAY", "REVERB", "CHORUS", "PHASER", "RINGmod", "PAN"};
        const uint16_t fxtabs_col[6] = {va_cyan, va_purple, va_green, va_amber, va_red, va_blue};
        uint8_t fx_switches[6] = {DelaySw_LCD, ReverbSw_LCD, ChorusSw_LCD, PhaserSw_LCD, RingModSw_LCD, (PanMode_LCD > 0) ? 1 : 0};
        const unsigned fxtabs_x[6] = {8U, 82U, 160U, 8U, 86U, 176U};
        const unsigned fxtabs_w[6] = {70U, 74U, 72U, 74U, 86U, 56U};

        int bank_start = (fx_tab < 3) ? 0 : 3;
        for (int i = 0; i < 3; i++) {
            int t = bank_start + i;
            bool active = (fx_tab == t);
            draw_pill_tab_ex(fxtabs_x[t], 20U, fxtabs_w[t], 22U, fxtabs[t], active, fx_switches[t] != 0, fxtabs_col[t]);
        }

        if (fx_tab == 0) {
            render_delay_va(8, 44, 224, 115);
            draw_fill(0, 159, 240, 81, 0x2945);
            draw_staggered_knob(0, "MODE",   DelayMode_LCD + 1, 1, 6, 0, va_cyan);
            draw_staggered_knob(1, "TIME",   DelayTime_LCD, 0, 127, 0, va_cyan);
            draw_staggered_knob(2, "FEEDBK", DelayFb_LCD,   0, 127, 0, va_cyan);
            if (DelayMode_LCD < 3) draw_staggered_knob(3, "XPAND", DelayXpand_LCD, 0, 127, 0, va_cyan);
            else                   draw_staggered_knob(3, "WOW",   DelayWow_LCD,   0, 127, 0, va_cyan);
        } else if (fx_tab == 1) {
            render_reverb_va(8, 44, 224, 115);
            draw_fill(0, 159, 240, 81, 0x2945);
            draw_staggered_knob(0, "MODE",  ReverbMode_LCD + 1, 1, 6, 0, va_purple);
            draw_staggered_knob(1, "DECAY", ReverbDecay_LCD, 0, 127, 0, va_purple);
            draw_staggered_knob(2, "DAMP",  ReverbDamp_LCD,  0, 127, 0, va_purple);
            draw_staggered_knob(3, "MIX",   ReverbMix_LCD,   0, 127, 0, va_purple);
        } else if (fx_tab == 2) {
            render_chorus_va(8, 44, 224, 115);
            draw_fill(0, 159, 240, 81, 0x2945);
            draw_staggered_knob_at(46,  "RATE",  ChorusRate_LCD,  0, 127, 0, va_green, 0xFFFF, va_green);
            draw_staggered_knob_at(120, "DEPTH", ChorusDepth_LCD, 0, 127, 0, va_green, 0xFFFF, va_green);
            draw_staggered_knob_at(194, "MIX",   ChorusMix_LCD,   0, 127, 0, va_green, 0xFFFF, va_green);
        } else if (fx_tab == 3) {
            render_phaser_va(8, 44, 224, 115);
            draw_fill(0, 159, 240, 81, 0x2945);
            static const char *phaser_stage_short[3] = {"4", "8", "12"};
            draw_staggered_knob(0, "STAGES", PhaserStages_LCD, 0, 2, phaser_stage_short[PhaserStages_LCD % 3], va_amber);
            draw_staggered_knob(1, "RATE",   PhaserRate_LCD,   0, 127, 0, va_amber);
            draw_staggered_knob(2, "DEPTH",  PhaserDepth_LCD,  0, 127, 0, va_amber);
            draw_staggered_knob(3, "FEEDBK", PhaserFb_LCD,     0, 127, 0, va_amber);
        } else if (fx_tab == 4) {
            render_ringmod_va(8, 44, 224, 115);
            draw_fill(0, 159, 240, 81, 0x2945);
            char rm_dep_tag[12];
            int st = (((int)RingModDepth_LCD - 64) * 48) / 64;
            if (st > 0) snprintf(rm_dep_tag, sizeof(rm_dep_tag), "+%dst", st);
            else snprintf(rm_dep_tag, sizeof(rm_dep_tag), "%dst", st);
            draw_staggered_knob(0, "FREQ",    RingModFreq_LCD,  0, 127, 0, va_red);
            draw_staggered_knob(1, "P-EG DP", RingModDepth_LCD, 0, 127, rm_dep_tag, va_red);
            draw_staggered_knob(2, "LFO DP",  RingModLfo_LCD,   0, 127, 0, va_red);
            draw_staggered_knob(3, "KEY TRK", RingModTrk_LCD,   0, 1,   RingModTrk_LCD ? "ON" : "OFF", va_red);
        } else {
            render_panner_va(8, 44, 224, 115);
            draw_fill(0, 159, 240, 81, 0x2945);
            char pan_ctr_tag[12];
            int cval = (int)PanCenter_LCD - 64;
            if (cval > 0) snprintf(pan_ctr_tag, sizeof(pan_ctr_tag), "R%d", cval);
            else if (cval < 0) snprintf(pan_ctr_tag, sizeof(pan_ctr_tag), "L%d", -cval);
            else snprintf(pan_ctr_tag, sizeof(pan_ctr_tag), "CTR");
            draw_staggered_knob(0, "MODE",    PanMode_LCD,   0, 16,  0, va_blue);
            draw_staggered_knob(1, "RATE",    PanRate_LCD,   0, 127, 0, va_blue);
            draw_staggered_knob(2, "CENTER",  PanCenter_LCD, 0, 127, pan_ctr_tag, va_blue);
            draw_staggered_knob(3, "ENV MOD", PanEnv_LCD,    0, 3,   pan_env_names[PanEnv_LCD % 4], va_blue);
        }
        return;
    }

    if (current_page == BPSYNTH_PAGE_ARP) {
        const uint16_t va_cyan  = 0x079F;
        const uint16_t va_coral = 0xF624;

        /* Header ON/OFF pill badge */
        if (ArpSw_LCD) {
            draw_round_box(50U, 3U, 24U, 12U, 0x97D1, 0x97D1, true);
            draw_text(56U, 6U, "ON", 1U, 0x0000, 0x97D1);
        } else {
            draw_round_box(50U, 3U, 24U, 12U, 0x2945, 0x2945, true);
            draw_text(53U, 6U, "OFF", 1U, 0x8410, 0x2945);
        }

        /* Single Unified Pill Header */
        draw_pill_tab_ex(24U, 20U, 192U, 22U, "ARPEGGIATOR", true, (ArpSw_LCD != 0), va_coral);

        /* Hero VA Graphic Area (expanded to match SEQ/GATER 156px height) */
        render_arp_va(8U, 44U, 224U, 156U);

        uint8_t safeNsz = (ArpNoteSize_LCD > 5) ? 5 : ArpNoteSize_LCD;
        uint8_t safeSc  = (seq_scale_idx <= 8) ? seq_scale_idx : 0;

        draw_seq_k_strip("K1:RATE",  arp_notesize_names[safeNsz], va_coral,
                         "K2:OCT",   ArpOctPlus_LCD ? "2 OCT" : "1 OCT", va_coral,
                         "K3:LATCH", ArpHold_LCD ? "ON" : "OFF", va_coral,
                         "K4:SCALE", arp_scale_names[safeSc], va_coral);
        return;
    }

    if (current_page == BPSYNTH_PAGE_SEQ) {
        /* 3 Pill Tabs (PATTERN, PLAY, GROOVE) + REC/PLAY pill badge in header */
        if (seq_rec_armed) {
            draw_round_box(50U, 3U, 26U, 12U, 0xF228, 0xF228, true);
            draw_text(54U, 6U, "REC", 1U, 0xFFFF, 0xF228);
        } else if (seq_play_mode > 0) {
            const char *mtxt = seq_play_mode_names[seq_play_mode & 3U];
            unsigned mw = (unsigned)strlen(mtxt) * 6U + 6U;
            draw_round_box(50U, 3U, mw, 12U, 0x97D1, 0x97D1, true);
            draw_text(53U, 6U, mtxt, 1U, 0x0000, 0x97D1);
        } else {
            draw_round_box(50U, 3U, 24U, 12U, 0x2945, 0x2945, true);
            draw_text(53U, 6U, "OFF", 1U, 0x8410, 0x2945);
        }

        const char *seqtabs[3] = {"PATTERN", "PLAY", "GROOVE"};
        const uint16_t seqcols[3] = {0x079F, 0x3687, 0xB016};
        const unsigned sx[3] = {8U, 94U, 156U};
        const unsigned sw[3] = {82U, 58U, 76U};
        for (int t = 0; t < 3; t++) {
            draw_pill_tab(sx[t], 20U, sw[t], 22U, seqtabs[t], (seq_tab == t), seqcols[t]);
        }

        /* 8x4 Step Card Matrix always visible across all 3 tabs */
        render_seq_grid(4U, 44U, 232U, 156U);

        if (seq_tab == 0) {
            uint8_t cur_note = customSeqPatterns[0].notes[seq_cursor & 31];
            uint8_t cur_len  = customSeqPatterns[0].gate_lengths[seq_cursor & 31] & 3;
            uint8_t cur_vel  = customSeqPatterns[0].velocities[seq_cursor & 31];
            char note_str[12], vel_str[8], steps_buf[12];
            if (cur_note == 0) snprintf(note_str, sizeof(note_str), "REST");
            else {
                static const char *nms[12] = {"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
                snprintf(note_str, sizeof(note_str), "%s%d", nms[cur_note % 12], (cur_note / 12) - 1);
            }
            snprintf(vel_str, sizeof(vel_str), "%d", cur_vel);
            snprintf(steps_buf, sizeof(steps_buf), "%d/32", seq_active_steps);
            draw_seq_k_strip("K1:NOTE", note_str, 0x079F,
                             "K2:GATE", seq_gate_len_names[cur_len], 0x079F,
                             "K3:VEL",  vel_str, 0x079F,
                             "K4:LEN",  steps_buf, 0x079F);
        } else if (seq_tab == 1) {
            uint8_t sz = customSeqPatterns[0].noteSize;
            draw_seq_k_strip("K1:PLAY",  seq_play_mode_names[seq_play_mode], 0x3687,
                             "K2:RATE",  arp_notesize_names[sz], 0x3687,
                             "K3:LOOP",  seq_loop_mode_names[seq_loop_mode], 0x3687,
                             "K4:SCALE", seq_scale_names[seq_scale_idx], 0x3687);
        } else {
            uint16_t bpm = 40 + ((uint16_t)ArpTempo_LCD * 200) / 127;
            char bpm_str[12], sw_str[12], bl_name[24];
            snprintf(bpm_str, sizeof(bpm_str), "%d", bpm);
            snprintf(sw_str, sizeof(sw_str), "%d%%", 50 + seq_swing / 2);
            seq_format_beat_loop_name(seq_beat_loop, bl_name, sizeof(bl_name));
            draw_seq_k_strip("K1:BPM",   bpm_str, 0xB016,
                             "K2:SWING", sw_str,  0xB016,
                             "K3:BEAT",  bl_name, 0xB016,
                             "K4:LOAD",  "TMPL",  0xB016);
        }
        return;
    }

    if (current_page == BPSYNTH_PAGE_GATER) {
        /* Header ON/OFF pill badge */
        if (gaterSw_LCD) {
            draw_round_box(50U, 3U, 30U, 12U, 0x97D1, 0x97D1, true);
            draw_text(53U, 6U, "PLAY", 1U, 0x0000, 0x97D1);
        } else {
            draw_round_box(50U, 3U, 24U, 12U, 0x2945, 0x2945, true);
            draw_text(53U, 6U, "OFF", 1U, 0x8410, 0x2945);
        }

        /* 2 Pill Tabs (PATTERN, TIMING) */
        const char *gatertabs[2] = {"PATTERN", "TIMING"};
        const uint16_t gatercols[2] = {0xFCE0, 0xF841};
        const unsigned gx[2] = {24U, 130U};
        for (int t = 0; t < 2; t++) {
            draw_pill_tab(gx[t], 20U, 86U, 22U, gatertabs[t], (gater_tab == t), gatercols[t]);
        }

        /* 8x4 Step Card Matrix always visible across both tabs */
        render_gater_grid(4U, 44U, 232U, 156U);

        if (gater_tab == 0) {
            static const char *vol_names[] = {"OFF", "GHOST", "NORM", "ACCENT"};
            static const char *len_names[] = {"25%", "50%", "75%", "TIE"};
            uint8_t cur_v = gater_step_vol[gater_cursor & 31] & 3;
            uint8_t cur_l = gater_step_len[gater_cursor & 31] & 3;
            uint8_t safeNsz = (gaterNoteSize_LCD <= 5) ? gaterNoteSize_LCD : 3;
            char steps_buf[12];
            snprintf(steps_buf, sizeof(steps_buf), "%d/32", gater_active_steps);
            draw_seq_k_strip("K1:VOL",  vol_names[cur_v],           0xFCE0,
                             "K2:GATE", len_names[cur_l],           0xFCE0,
                             "K3:RATE", arp_notesize_names[safeNsz],0xFCE0,
                             "K4:LEN",  steps_buf,                  0xFCE0);
        } else {
            uint16_t bpm = 40 + ((uint16_t)ArpTempo_LCD * 200) / 127;
            char bpm_str[12], slew_str[8], dpth_str[8];
            snprintf(bpm_str,  sizeof(bpm_str),  "%d", bpm);
            snprintf(slew_str, sizeof(slew_str), "%d", gaterSlew_LCD);
            snprintf(dpth_str, sizeof(dpth_str), "%d", gaterDepth_LCD);
            uint8_t tidx = (gater_template_idx < 24) ? gater_template_idx : 0;
            draw_seq_k_strip("K1:BPM",  bpm_str,                    0xF841,
                             "K2:SLEW", slew_str,                   0xF841,
                             "K3:DPTH", dpth_str,                   0xF841,
                             "K4:TEMP", gater_template_names[tidx], 0xF841);
        }
        return;
    }

    if (current_page == BPSYNTH_PAGE_GLO) {
        const uint16_t va_bg    = 0x0841;
        const uint16_t va_cyan  = 0x079F;
        const uint16_t va_blue  = 0x539B;
        const uint16_t va_amber = 0xFBE0;
        const uint16_t va_green = 0x2FE6;
        const uint16_t va_red   = 0xF228;

        /* 3 Equal Pill Tabs (SYNTH, BT, ABOUT) */
        const char *gtabs[3] = {"SYNTH", "BT", "ABOUT"};
        const uint16_t gcols[3] = {va_cyan, va_blue, va_amber};
        const unsigned gx[3] = {8U, 84U, 160U};
        for (int t = 0; t < 3; t++) {
            draw_pill_tab(gx[t], 20U, 72U, 22U, gtabs[t], (glo_tab == t), gcols[t]);
        }

        if (glo_tab == 0) {
            /* 1. SYNTH TAB (156px focal card + K-strip) */
            static const char *const glide_full[3]  = {"LAST NOTE", "PER VOICE", "LEGATO"};
            static const char *const glide_short[3] = {"LAST", "VOICE", "LEGATO"};

            draw_round_box(8U, 44U, 224U, 156U, va_bg, 0x3186, true);

            char r1_ch[16];
            if (MidiRxCh_LCD == 0) strcpy(r1_ch, "OMNI");
            else snprintf(r1_ch, sizeof(r1_ch), "CH %d", MidiRxCh_LCD);

            const char *lbls[3] = {"MIDI RX", "CLK SYNC", "POLY GLIDE"};
            const char *vals[3] = {
                r1_ch,
                MidiSync_LCD ? "INT" : "AUTO",
                glide_full[poly_glide_mode % 3]
            };
            uint16_t vcols[3] = {
                0xFFFF,
                va_amber,
                va_cyan
            };

            for (int r = 0; r < 3; r++) {
                unsigned ry = 63U + (unsigned)r * 48U;
                if (r > 0) draw_fill(16U, ry - 15U, 208U, 1U, 0x18E3);
                draw_text_aa(18U, ry + 1U, lbls[r], &font_jb_11, 0x9CF3, va_bg);
                unsigned vw = aa_text_width(&font_sg_14, vals[r]);
                draw_text_aa(222U - vw, ry, vals[r], &font_sg_14, vcols[r], va_bg);
            }

            char ch_tag[8];
            if (MidiRxCh_LCD == 0) strcpy(ch_tag, "OMNI");
            else snprintf(ch_tag, sizeof(ch_tag), "%d", MidiRxCh_LCD);
            draw_seq_k_strip("K1:CH",   ch_tag, va_cyan,
                             "K2:CLK",  MidiSync_LCD ? "INT" : "AUTO", va_cyan,
                             "K3:GLD",  glide_short[poly_glide_mode % 3], va_cyan,
                             "", "", 0x0000);
        } else if (glo_tab == 1) {
            /* 2. BT TAB (VA Theme + Persistent 3 Pills) */
            static const char *const bt_states[9] = {
                "OFF", "IDLE", "WAITING FOR DEVICE", "SCANNING", "CONNECTING",
                "FINDING MIDI", "CONNECTED", "MIDI READY", "DISCONNECTING"
            };
            static const char *const bt_errors[6] = {
                "", "STACK BUSY", "TIMED OUT", "NOT BLE MIDI", "GATT FAILED", "LINK LOST"
            };

            draw_round_box(8U, 44U, 224U, 156U, va_bg, glo_bt.on ? va_blue : 0x3186, true);

            if (!glo_bt.ble_view) {
                const char *st_str = !glo_bt.on ? "BLUETOOTH OFF"
                    : !glo_bt.ready ? "RADIO AVAILABLE ON DEVICE"
                    : glo_bt.pending ? "APPLYING SETTINGS"
                    : !glo_bt.midi_role ? "MIDI OFF"
                    : (glo_bt.state == 0) ? "STARTING MIDI"
                    : (glo_bt.state <= 8) ? bt_states[glo_bt.state] : "UNKNOWN";
                char prog[40];
                if (glo_bt.on && glo_bt.ready && (glo_bt.pending || glo_bt.state == 3 || glo_bt.state == 4 || glo_bt.state == 5)) {
                    snprintf(prog, sizeof(prog), "%s %uS", st_str, (unsigned)glo_bt.seconds);
                    st_str = prog;
                }
                unsigned stw = aa_text_width(&font_jb_11, st_str);
                draw_text_aa(8U + (224U - stw) / 2U, 50U, st_str, &font_jb_11, glo_bt.on ? va_green : 0x7BEF, va_bg);
                draw_fill(16U, 66U, 208U, 1U, 0x18E3);

                const char *role_str = (glo_bt.midi_role == 2) ? "HOST" : ((glo_bt.midi_role == 1) ? "DEVICE" : "OFF");
                const char *aud_str  = !glo_bt.on || !glo_bt.audio_on ? "OFF"
                    : glo_bt.audio_playing ? "PLAYING"
                    : glo_bt.audio_connected ? "CONNECTED" : "WAITING";

                draw_text_aa(18U, 74U, "BLUETOOTH", &font_jb_11, 0x9CF3, va_bg);
                const char *v0 = glo_bt.on ? "ON" : "OFF";
                draw_text_aa(222U - aa_text_width(&font_sg_14, v0), 73U, v0, &font_sg_14, glo_bt.on ? va_blue : 0x7BEF, va_bg);

                draw_text_aa(18U, 98U, "BT AUDIO", &font_jb_11, 0x9CF3, va_bg);
                draw_text_aa(222U - aa_text_width(&font_sg_14, aud_str), 97U, aud_str, &font_sg_14,
                             (glo_bt.on && glo_bt.audio_on) ? (glo_bt.audio_playing ? va_green : va_blue) : 0x7BEF, va_bg);

                draw_text_aa(18U, 122U, "BLE ROLE", &font_jb_11, 0x9CF3, va_bg);
                draw_text_aa(222U - aa_text_width(&font_sg_14, role_str), 121U, role_str, &font_sg_14,
                             glo_bt.on ? va_blue : 0x7BEF, va_bg);

                draw_fill(16U, 144U, 208U, 1U, 0x18E3);

                const char *act_lbl = glo_bt.ble_action ? "> FORGET MIDI PAIRS" : "> MIDI DEVICE LIST";
                draw_text_aa(18U, 152U, act_lbl, &font_jb_11, va_cyan, va_bg);

                const char *err_lbl = (glo_bt.ble_forget == 1) ? "CONFIRM? [SAVE] YES / [HOME] NO"
                    : (glo_bt.ble_forget == 2 && !glo_bt.pending && !glo_bt.error) ? "FORGOT - RE-PAIR ON PEER"
                    : (glo_bt.ble_result == -2) ? "BUSY - RETRY"
                    : (glo_bt.ble_result == -3) ? "RADIO ON DEVICE ONLY"
                    : (glo_bt.ble_result != 0) ? "COMMAND UNAVAILABLE"
                    : (glo_bt.error <= 5) ? bt_errors[glo_bt.error] : "";
                if (err_lbl[0]) {
                    draw_text_aa(18U, 174U, err_lbl, &font_jb_11, va_amber, va_bg);
                }

                draw_seq_k_strip("K1:BT",   glo_bt.on ? "ON" : "OFF", va_blue,
                                 "K2:AUD",  glo_bt.audio_on ? "ON" : "OFF", va_blue,
                                 "K3:ROLE", (glo_bt.midi_role == 2) ? "HOST" : ((glo_bt.midi_role == 1) ? "DEV" : "OFF"), va_blue,
                                 "PRS:ACT", glo_bt.ble_action ? "FORGET" : "LIST", va_cyan);
            } else {
                draw_text_aa(16U, 50U, "BLE MIDI HOST", &font_jb_11, va_blue, va_bg);
                draw_fill(16U, 66U, 208U, 1U, 0x18E3);
                for (unsigned i = 0; i < 5U; i++) {
                    unsigned ry = 70U + i * 20U;
                    if (i < glo_bt.dev_count) {
                        bool sel = (i == glo_bt.ble_device);
                        draw_round_box(14U, ry, 212U, 18U, sel ? blend565(va_bg, va_blue, 0.25f) : va_bg,
                                       sel ? va_blue : 0x18E3, true);
                        draw_text_aa(20U, ry + 2U, glo_bt.dev_names[i][0] ? glo_bt.dev_names[i] : "MIDI DEVICE",
                                     &font_jb_11, sel ? 0xFFFF : 0x9CF3, sel ? blend565(va_bg, va_blue, 0.25f) : va_bg);
                    } else if (i == 0U) {
                        const char *empty_m = (glo_bt.state == 3) ? "SCANNING..." : "NO DEVICES - SELECT SCAN";
                        draw_text_aa(20U, ry + 2U, empty_m, &font_jb_11, 0x7BEF, va_bg);
                    }
                }
                static const char *const h_acts[4] = {"CONNECT", "SCAN", "DISCONN", "BACK"};
                draw_seq_k_strip("SEL:DEV", "", va_blue,
                                 "PRS:ACT", h_acts[glo_bt.ble_action & 3U], va_cyan,
                                 "SAVE",    "OK", va_green,
                                 "HOME",    "EXIT", 0x9CF3);
            }
        } else {
            /* 3. ABOUT TAB */
            draw_round_box(8U, 48U, 224U, 180U, va_bg, va_amber, true);

            const char *s_title = "EPIC SYNTH";
            unsigned stw = aa_text_width(&font_sg_16, s_title);
            draw_text_aa(8U + (224U - stw) / 2U, 72U, s_title, &font_sg_16, va_cyan, va_bg);

            draw_fill(36U, 102U, 168U, 1U, 0x3186);

            const char *v_str = "FIRMWARE " FM1_RELEASE_VERSION;
            unsigned vw = aa_text_width(&font_sg_16, v_str);
            draw_text_aa(8U + (224U - vw) / 2U, 120U, v_str, &font_sg_16, va_amber, va_bg);

            const char *c_lbl = "CREATED BY";
            unsigned clw = aa_text_width(&font_jb_11, c_lbl);
            draw_text_aa(8U + (224U - clw) / 2U, 158U, c_lbl, &font_jb_11, 0x9CF3, va_bg);

            const char *a_str = "BLAINE PERKINS";
            unsigned aw = aa_text_width(&font_sg_16, a_str);
            draw_text_aa(8U + (224U - aw) / 2U, 178U, a_str, &font_sg_16, 0xFFFF, va_bg);
        }
        return;
    }
}

void bpsynth_ui_set_bt_state(const bpsynth_bt_ui_t *bt) {
    if (bt) glo_bt = *bt;
}

void bpsynth_ui_render_glo(void (*fill_fn)(unsigned x, unsigned y, unsigned w, unsigned h, uint16_t col),
                           void (*text_fn)(unsigned x, unsigned y, const char *s, unsigned scale, uint16_t fg, uint16_t bg),
                           int subtab) {
    enum bpsynth_page saved = current_page;
    current_page = BPSYNTH_PAGE_GLO;
    glo_tab = subtab;
    bpsynth_ui_render(fill_fn, text_fn);
    current_page = saved;
}

void bpsynth_ui_glo_encoder(unsigned encoder_idx, int delta) {
    if (delta == 0) return;
    switch (encoder_idx) {
        case 2:
            MidiRxCh_LCD = (uint8_t)clamp_val((int)MidiRxCh_LCD + delta, 0, 16);
            global_settings_save();
            ui_dirty = true;
            break;
        case 3:
            MidiSync_LCD = (uint8_t)clamp_val((int)MidiSync_LCD + delta, 0, 1);
            global_settings_save();
            ui_dirty = true;
            break;
        case 4:
            poly_glide_mode = (uint8_t)clamp_val((int)poly_glide_mode + delta, 0, 2);
            global_settings_save();
            ui_dirty = true;
            break;
    }
}

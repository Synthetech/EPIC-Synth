#include "bpsynth_ui.h"
#include "bpsynth_fonts.h"
#include "synth_params.h"
#include "ModWheel.h"
#include "audio_engine.h"
#include "bpsynth_bridge.h"
#include "gater.h"
#include "arp.h"
#include "seq.h"
#include "midi_sysex.h"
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
static int home_tab = 0;
static int home_group = 0;
static int browser_cat_filter = 0;

#define BROWSER_CAT_COUNT 11
static const char *browser_cat_names[BROWSER_CAT_COUNT] = {
    "ALL", "KEYS", "LEAD", "GATER", "BASS", "PAD", "STRINGS", "PLUCK", "ARP", "FX", "INIT"
};
static const uint8_t browser_cat_map[BROWSER_CAT_COUNT] = {
    255, 8, 1, 7, 2, 3, 4, 5, 6, 9, 0
};
static const char *home_group_names[4] = {
    "1.CORE & MOD", "2.AMP ENVELOPE", "3.FX & SPACE", "4.FILTER & TONE"
};

static int engine_tab = 0;
static int filter_tab = 0;
static int env_tab = 0;
static int lfo_tab = 0;
static int lfo_subtab = 0;
static int fx_tab = 0;
static int arp_tab = 0;

static const char *arp_mode_names[9] = {
    "UP", "DOWN", "BOUNCE", "UP-QNT", "DOWN-QNT", "BNC-QNT", "UP-WALK", "DOWN-WALK", "BNC-WALK"
};
static const char *arp_notesize_names[6] = {
    "1/1", "1/2", "1/4", "1/8", "1/16", "1/32"
};
static const char *arp_scale_names[9] = {
    "OFF", "MAJ", "MIN", "PMJ", "PMN", "DOR", "PHR", "LYD", "MIX"
};

static const char *delay_mode_names[6] = {"SINGLE", "PING PONG", "DUAL TAP", "SPACE 1", "SPACE 2", "SPACE 3"};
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
static uint8_t last_gater_step_drawn = 0xFF;
static uint32_t last_arp_anim_ms = 0;
static unsigned ui_paint_rendering = 1, ui_clip_top = 0, ui_clip_bot = 240;

static inline bool ui_band_overlaps(unsigned y, unsigned h) {
    return !(y + h <= ui_clip_top || y >= ui_clip_bot);
}

void bpsynth_ui_mark_dirty(void) {
    ui_dirty = true;
}

bool bpsynth_ui_needs_redraw(uint32_t now) {
    if (ui_dirty || screen_dirty) return true;
    bool popup_vis = (active_popup != POPUP_NONE && (int32_t)(popup_until - now) > 0);
    if (popup_vis != was_popup_visible) return true;
    bool toast_vis = (toast_msg && toast_msg[0] && (int32_t)(toast_until - now) > 0);
    if (toast_vis != was_toast_visible) return true;
    if (save_dialog_open && ((now / 350U) & 1U) != last_cursor_blink) return true;
    if (current_page == BPSYNTH_PAGE_SEQ && seq_tab == 0 && seq_play_mode > 0 && seq_step != last_seq_step_drawn) return true;
    if (current_page == BPSYNTH_PAGE_GATER && gater_tab == 0 && gaterSw_LCD > 0 && gater_step != last_gater_step_drawn) return true;
    if (current_page == BPSYNTH_PAGE_ARP && ArpSw_LCD > 0 && (now - last_arp_anim_ms >= 150U)) return true;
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
    int step = delta * 2;
    // If at an odd extremity, step by 1 on the way back to immediately realign to the even grid
    if (current == max_val && delta < 0 && (max_val % 2 != 0)) {
        return max_val - 1;
    }
    if (current == min_val && delta > 0 && (min_val % 2 != 0)) {
        return min_val + 1;
    }
    int next_val = current + step;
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
    "INIT", "LEAD", "BASS", "PAD ", "STRG", "PLUK", "ARP ", "GATE", "KEYS", "FX  "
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
        case 2: return "WAVESHPR";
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
        case 1: return (classic_playMode == 1) ? "CLASSIC (M)" : "CLASSIC (P)";
        case 2: return "4-OP FM";
        default: return "CLASSIC";
    }
}

bool bpsynth_ui_is_save_open(void) {
    return save_dialog_open;
}

void bpsynth_ui_init(void) {
    current_page = BPSYNTH_PAGE_HOME;
    home_tab = 0;
    home_group = 0;
    browser_cat_filter = 0;
    engine_tab = 0;
    filter_tab = 0;
    save_dialog_open = false;
    save_confirm_prompt = false;
    active_popup = POPUP_NONE;
    ui_dirty = true;
}

void bpsynth_ui_button(unsigned button_idx, int is_down) {
    if (!is_down) return;
    ui_dirty = true;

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
        } else if (current_page == BPSYNTH_PAGE_HOME) {
            home_tab = (home_tab + 1) % 2;
        } else {
            current_page = BPSYNTH_PAGE_HOME;
            home_tab = 0;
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
            fx_tab = 0;
        }
        return;
    }

    if (button_idx == 3) { /* SCL / FILTER Button (5 Tabs: FLT1, FLT2, DRIVE, KEY TRK, EG) */
        if (current_page == BPSYNTH_PAGE_FILTER) {
            filter_tab = (filter_tab + 1) % 5;
        } else {
            current_page = BPSYNTH_PAGE_FILTER;
            filter_tab = 0;
        }
        return;
    }

    if (button_idx == 4) { /* ENV Button (3 Voice EGs) */
        if (current_page == BPSYNTH_PAGE_ENV) {
            env_tab = (env_tab + 1) % 3;
        } else {
            current_page = BPSYNTH_PAGE_ENV;
            env_tab = 0;
        }
        return;
    }

    if (button_idx == 5) { /* LFO Button (Method 1: Subtab Toggle) */
        if (current_page == BPSYNTH_PAGE_LFO) {
            lfo_subtab = !lfo_subtab; /* Flip Subtab A (CORE) <-> Subtab B (ASR ENV) */
        } else {
            current_page = BPSYNTH_PAGE_LFO;
            lfo_tab = 0;
            lfo_subtab = 0;
        }
        return;
    }

    if (button_idx == 6) { /* EDIT (Engine) Button */
        if (current_page == BPSYNTH_PAGE_ENGINE) {
            int max_tabs = (engineMode == 1) ? 5 : ((engineMode == 0) ? 3 : 2);
            engine_tab = (engine_tab + 1) % max_tabs;
        } else {
            current_page = BPSYNTH_PAGE_ENGINE;
            engine_tab = 0;
        }
        return;
    }

    if (button_idx == 10) { /* ARP Button */
        if (current_page == BPSYNTH_PAGE_ARP) {
            arp_tab = (arp_tab + 1) % 2;
        } else {
            current_page = BPSYNTH_PAGE_ARP;
            arp_tab = 0;
        }
        return;
    }

    if (button_idx == 11) { /* SEQ Button -> Cycles Sequencer & Gater */
        if (current_page == BPSYNTH_PAGE_SEQ) {
            seq_tab++;
            if (seq_tab >= 3) {
                current_page = BPSYNTH_PAGE_GATER;
                gater_tab = 0;
            }
        } else if (current_page == BPSYNTH_PAGE_GATER) {
            gater_tab++;
            if (gater_tab >= 2) {
                current_page = BPSYNTH_PAGE_SEQ;
                seq_tab = 0;
            }
        } else {
            current_page = BPSYNTH_PAGE_SEQ;
            seq_tab = 0;
        }
        return;
    }

    if (button_idx == 12) { /* PLAY Button -> Transport Toggle */
        if (current_page == BPSYNTH_PAGE_GATER) {
            gaterSw_LCD = !gaterSw_LCD;
            trigger_popup(POPUP_SLIDER, "GATER", gaterSw_LCD ? "RUNNING" : "STOPPED", gaterSw_LCD ? 127 : 0);
        } else {
            seq_play_mode = (seq_play_mode > 0) ? 0 : 3; /* 0=OFF, 3=FREE */
            trigger_popup(POPUP_SLIDER, "SEQUENCER", (seq_play_mode > 0) ? "PLAY (FREE)" : "STOPPED", (seq_play_mode > 0) ? 127 : 0);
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

void bpsynth_ui_encoder(unsigned encoder_idx, int delta) {
    ui_dirty = true;
    if (save_dialog_open) {
        if (save_confirm_prompt) {
            return;
        }
        switch (encoder_idx) {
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
        if (current_page == BPSYNTH_PAGE_HOME && home_tab == 1 && browser_cat_filter > 0) {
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
            /* Switch Engine Mode: 0=SUPER OSC, 1=CLASSIC, 2=4-OP FM */
            engineMode = clamp_val(engineMode + delta, 0, 2);
            engine_tab = 0;
            sanitize_synth_state();
            audio_all_notes_off();
            trigger_popup(POPUP_NONE, get_engine_name(engineMode), "ENGINE SWITCH", engineMode);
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
                flt_eg_depth = step_signed_bipolar(flt_eg_depth, delta, -63, 63);
            }
        } else if (current_page == BPSYNTH_PAGE_ENV) {
            if (env_tab == 0) {
                amp_velocity = clamp_val(amp_velocity + delta * 2, 0, 127);
            } else if (env_tab == 1) {
                /* SELECT Knob: EG DEPTH (-63..+63) */
                flt_eg_depth = step_signed_bipolar(flt_eg_depth, delta, -63, 63);
            } else if (env_tab == 2) {
                pitch_bend_range = clamp_val(pitch_bend_range + delta, 1, 24);
            }
        } else if (current_page == BPSYNTH_PAGE_LFO) {
            if (lfo_subtab == 0) { /* Subtab A: Waveform */
                if (lfo_tab == 0) flt_lfo_wave = clamp_val(flt_lfo_wave + delta, 0, 5);
                else if (lfo_tab == 1) amp_lfo_wave = clamp_val(amp_lfo_wave + delta, 0, 5);
                else if (lfo_tab == 2) vibr_wave = clamp_val(vibr_wave + delta, 0, 5);
            } else { /* Subtab B: Invert Toggle (CW = ON, CCW = OFF) */
                int new_inv = (delta > 0) ? 1 : 0;
                if (lfo_tab == 0) flt_lfo_inv = new_inv;
                else if (lfo_tab == 1) trem_inv = new_inv;
                else if (lfo_tab == 2) vibr_inv = new_inv;
            }
        } else if (current_page == BPSYNTH_PAGE_SEQ) {
            seq_cursor = (uint8_t)clamp_val((int)seq_cursor + delta, 0, 31);
        } else if (current_page == BPSYNTH_PAGE_GATER) {
            gater_cursor = (uint8_t)clamp_val((int)gater_cursor + delta, 0, 31);
        } else if (current_page == BPSYNTH_PAGE_ARP) {
            ArpSw_LCD = (delta > 0) ? 1 : 0;
            trigger_popup(POPUP_NONE, ArpSw_LCD ? "ARP: ON" : "ARP: OFF", "", ArpSw_LCD);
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
                if (delta > 0) {
                    if (PanMode_LCD == 0) {
                        PanMode_LCD = (last_pan_mode > 0) ? last_pan_mode : 1;
                        PanPol_LCD = 0;
                        trigger_popup(POPUP_NONE, "PANNER: ON (NORM)", "", 1);
                    } else {
                        PanPol_LCD = (uint8_t)clamp_val((int)PanPol_LCD + 1, 0, 2);
                        const char* pol_p[] = {"PAN POL: NORMAL", "PAN POL: INVERT", "PAN POL: ALTERNATE"};
                        trigger_popup(POPUP_NONE, pol_p[PanPol_LCD % 3], "", PanPol_LCD + 1);
                    }
                } else if (delta < 0) {
                    if (PanPol_LCD > 0) {
                        PanPol_LCD = (uint8_t)clamp_val((int)PanPol_LCD - 1, 0, 2);
                        const char* pol_p[] = {"PAN POL: NORMAL", "PAN POL: INVERT", "PAN POL: ALTERNATE"};
                        trigger_popup(POPUP_NONE, pol_p[PanPol_LCD % 3], "", PanPol_LCD + 1);
                    } else {
                        if (PanMode_LCD > 0) last_pan_mode = PanMode_LCD;
                        PanMode_LCD = 0;
                        trigger_popup(POPUP_NONE, "PANNER: OFF", "", 0);
                    }
                }
            }
        }
        return;
    }

    /* ALGORITHM Encoder (1) */
    if (encoder_idx == 1) {
        if (current_page == BPSYNTH_PAGE_HOME) {
            if (home_tab == 0) {
                home_group = clamp_val(home_group + delta, 0, 3);
            } else {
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
            }
        } else if (current_page == BPSYNTH_PAGE_ENGINE) {
            int max_tabs = (engineMode == 1) ? 5 : ((engineMode == 0) ? 3 : 2);
            engine_tab = clamp_val(engine_tab + delta, 0, max_tabs - 1);
        } else if (current_page == BPSYNTH_PAGE_FILTER) {
            filter_tab = clamp_val(filter_tab + delta, 0, 4);
        } else if (current_page == BPSYNTH_PAGE_ENV) {
            env_tab = clamp_val(env_tab + delta, 0, 2);
        } else if (current_page == BPSYNTH_PAGE_LFO) {
            lfo_tab = clamp_val(lfo_tab + delta, 0, 2);
        } else if (current_page == BPSYNTH_PAGE_SEQ) {
            seq_play_mode = (uint8_t)clamp_val((int)seq_play_mode + delta, 0, 3);
            trigger_popup(POPUP_SLIDER, "PLAY MODE", seq_play_mode_names[seq_play_mode], seq_play_mode * 42);
        } else if (current_page == BPSYNTH_PAGE_GATER) {
            gaterSw_LCD = (delta > 0) ? 1 : 0;
            trigger_popup(POPUP_NONE, gaterSw_LCD ? "GATER: ON" : "GATER: OFF", "", gaterSw_LCD);
        } else if (current_page == BPSYNTH_PAGE_ARP) {
            ArpTempo_LCD = clamp_val((int)ArpTempo_LCD + delta * 2, 0, 127);
            uint16_t bpm = 40 + ((uint16_t)ArpTempo_LCD * 200) / 127;
            char bpm_str[16];
            int_to_str(bpm_str, bpm);
            strcat(bpm_str, " BPM");
            trigger_popup(POPUP_SLIDER, "ARP TEMPO", bpm_str, ArpTempo_LCD);
        } else if (current_page == BPSYNTH_PAGE_FX) {
            if (fx_tab == 0) {
                DelayMix_LCD = clamp_val((int)DelayMix_LCD + delta * 2, 0, 127);
                trigger_popup(POPUP_SLIDER, "DELAY WET MIX", "", DelayMix_LCD);
            } else if (fx_tab == 1) {
                ReverbMix_LCD = clamp_val((int)ReverbMix_LCD + delta * 2, 0, 127);
                trigger_popup(POPUP_SLIDER, "REVERB WET MIX", "", ReverbMix_LCD);
            } else if (fx_tab == 2) {
                ChorusMix_LCD = clamp_val((int)ChorusMix_LCD + delta * 2, 0, 127);
                trigger_popup(POPUP_SLIDER, "CHORUS WET MIX", "", ChorusMix_LCD);
            } else if (fx_tab == 3) {
                PhaserMix_LCD = clamp_val((int)PhaserMix_LCD + delta * 2, 0, 127);
                trigger_popup(POPUP_SLIDER, "PHASER WET MIX", "", PhaserMix_LCD);
            } else if (fx_tab == 4) {
                RingModMix_LCD = clamp_val((int)RingModMix_LCD + delta * 2, 0, 127);
                trigger_popup(POPUP_SLIDER, "RINGMOD WET MIX", "", RingModMix_LCD);
            } else if (fx_tab == 5) {
                PanDepth_LCD = clamp_val((int)PanDepth_LCD + delta * 2, 0, 127);
                trigger_popup(POPUP_SLIDER, "PAN DEPTH", "", PanDepth_LCD);
            }
        }
        return;
    }

    /* Top Right Parameter Knobs (KNOB 1..4: index 2..5) */
    if (current_page == BPSYNTH_PAGE_HOME) {
        if (home_tab == 0) {
            if (home_group == 0) { /* 1.CORE & MOD */
                switch (encoder_idx) {
                    case 2: flt_cutoff = clamp_val((int)flt_cutoff + delta * 2, 0, 127); break;
                    case 3: flt_reso   = clamp_val((int)flt_reso + delta * 2, 0, 127); break;
                    case 4: mw1_val = (uint8_t)clamp_val((int)mw1_val + delta * 2, 0, 127); WheelMod_setup(ModWhlSel1_LCD, mw1_val); break;
                    case 5: mw2_val = (uint8_t)clamp_val((int)mw2_val + delta * 2, 0, 127); WheelMod_setup(ModWhlSel2_LCD, mw2_val); break;
                }
            } else if (home_group == 1) { /* 2.AMP ENVELOPE */
                switch (encoder_idx) {
                    case 2: amp_atk = clamp_val((int)amp_atk + delta * 2, 0, 127); break;
                    case 3: amp_dec = clamp_val((int)amp_dec + delta * 2, 0, 127); break;
                    case 4: amp_sus = clamp_val((int)amp_sus + delta * 2, 0, 127); break;
                    case 5: amp_rel = clamp_val((int)amp_rel + delta * 2, 0, 127); break;
                }
            } else if (home_group == 2) { /* 3.FX & SPACE */
                switch (encoder_idx) {
                    case 2:
                        ReverbMix_LCD = clamp_val((int)ReverbMix_LCD + delta * 2, 0, 127);
                                break;
                    case 3:
                        ReverbDecay_LCD = clamp_val((int)ReverbDecay_LCD + delta * 2, 0, 127);
                        break;
                    case 4:
                        DelayMix_LCD = clamp_val((int)DelayMix_LCD + delta * 2, 0, 127);
                                break;
                    case 5:
                        DelayTime_LCD = clamp_val((int)DelayTime_LCD + delta * 2, 0, 127);
                        break;
                }
            } else if (home_group == 3) { /* 4.FILTER & TONE */
                switch (encoder_idx) {
                    case 2: flt_cutoff   = clamp_val((int)flt_cutoff + delta * 2, 0, 127); break;
                    case 3: flt_reso     = clamp_val((int)flt_reso + delta * 2, 0, 127); break;
                    case 4: flt_eg_depth = step_signed_bipolar(flt_eg_depth, delta, -63, 63); break;
                    case 5: key_trk_dep  = clamp_val((int)key_trk_dep + delta * 2, 0, 127); break;
                }
            }
        } else { /* 2.BROWSER */
            switch (encoder_idx) {
                case 2:
                    flt_cutoff = clamp_val((int)flt_cutoff + delta * 2, 0, 127);
                    trigger_popup(POPUP_SLIDER, "CUTOFF", "", flt_cutoff);
                    break;
                case 3:
                    flt_reso = clamp_val((int)flt_reso + delta * 2, 0, 127);
                    trigger_popup(POPUP_SLIDER, "RESONANCE", "", flt_reso);
                    break;
                case 4:
                    mw1_val = (uint8_t)clamp_val((int)mw1_val + delta * 2, 0, 127);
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
        }
        return;
    }

    if (current_page == BPSYNTH_PAGE_ENGINE) {
        if (engineMode == 1) { /* CLASSIC MODE (POLY / MONO) */
            if (engine_tab == 0) { /* Tab 1: OSC 1 & 2 */
                switch (encoder_idx) {
                    case 2:
                        if (classic_playMode == 0) {
                            poly2_wave1 = clamp_val(poly2_wave1 + delta, 0, 4);
                            trigger_popup(POPUP_WAVE, "OSC 1 WAVE", get_wave_name(poly2_wave1), poly2_wave1);
                        } else {
                            mono_wave1 = clamp_val(mono_wave1 + delta, 0, 4);
                            trigger_popup(POPUP_WAVE, "OSC 1 WAVE", get_wave_name(mono_wave1), mono_wave1);
                        }
                        break;
                    case 3:
                        if (classic_playMode == 0) {
                            poly2_wave2 = clamp_val(poly2_wave2 + delta, 0, 4);
                            trigger_popup(POPUP_WAVE, "OSC 2 WAVE", get_wave_name(poly2_wave2), poly2_wave2);
                        } else {
                            mono_wave2 = clamp_val(mono_wave2 + delta, 0, 4);
                            trigger_popup(POPUP_WAVE, "OSC 2 WAVE", get_wave_name(mono_wave2), mono_wave2);
                        }
                        break;
                    case 4:
                        if (classic_playMode == 0) {
                            poly2_detune = clamp_val(poly2_detune + delta * 2, 0, 127);
                            trigger_popup(POPUP_DETUNE, "DETUNE", "CENTS", poly2_detune);
                        } else {
                            mono_detune = clamp_val(mono_detune + delta * 2, 0, 127);
                            trigger_popup(POPUP_DETUNE, "DETUNE", "CENTS", mono_detune);
                        }
                        break;
                    case 5:
                        portamento = clamp_val(portamento + delta * 2, 0, 127);
                        break;
                }
            } else if (engine_tab == 1) { /* Tab 2: PWM */
                switch (encoder_idx) {
                    case 2:
                        pwm_wav = clamp_val(pwm_wav + delta * 2, 0, 127);
                        trigger_popup(POPUP_PWM, "PW SHAPE", get_pwm_mode_sub(0), pwm_wav);
                        break;
                    case 3:
                        if (pwm_wav == 0) {
                            pwm_depth = clamp_val(pwm_depth + delta * 2, 0, 127);
                            trigger_popup(POPUP_PWM, "PW DEPTH", get_pwm_mode_sub(0), pwm_depth);
                        }
                        break;
                    case 4:
                        if (pwm_wav == 0 && pwm_depth > 0) {
                            pwm_rate = clamp_val(pwm_rate + delta * 2, 0, 127);
                            trigger_popup(POPUP_PWM, "PW LFO RATE", get_pwm_mode_sub(1), pwm_rate);
                        }
                        break;
                    case 5:
                        pwm_phase_mode = clamp_val(pwm_phase_mode + delta, 0, 4);
                        trigger_popup(POPUP_NONE, pwm_phase_names[pwm_phase_mode % 5], "PWM START PHASE", pwm_phase_mode * 31);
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
                        mono_pdp = step_signed_bipolar(mono_pdp, delta, -63, 63);
                        break;
                }
            } else if (engine_tab == 3) { /* Tab 4: SUB-OSC / OSC 3 & VOICE MODE */
                switch (encoder_idx) {
                    case 2:
                        if (classic_playMode == 0) {
                            sub_vol = clamp_val((int)sub_vol + delta * 2, 0, 127);
                        } else {
                            mono_wave3 = clamp_val(mono_wave3 + delta, 0, 4);
                            trigger_popup(POPUP_WAVE, "OSC 3 WAVE", get_wave_name(mono_wave3), mono_wave3);
                        }
                        break;
                    case 3:
                        if (classic_playMode == 0) {
                            sub_wave = clamp_val(sub_wave + delta, 0, 1);
                        } else {
                            int st1 = (mono_tune1 >= 0) ? ((mono_tune1 * 24 + 31) / 63) : -(((-mono_tune1) * 24 + 31) / 63);
                            st1 = clamp_val(st1 + delta, -24, 24);
                            mono_tune1 = (st1 >= 0) ? ((st1 * 63 + 12) / 24) : -(((-st1) * 63 + 11) / 24);
                        }
                        break;
                    case 4:
                        if (classic_playMode == 0) {
                            if (paraphonic_mode == 1) {
                                legato = clamp_val(legato + delta, 0, 1);
                                trigger_popup(POPUP_NONE, legato ? "LEGATO (SINGLE)" : "RETRIGGER (MULTI)", "VOICE RETRIG", legato);
                            } else {
                                sub_oct = clamp_val(sub_oct + delta, 0, 1);
                            }
                        } else {
                            int st2 = (mono_tune2 >= 0) ? ((mono_tune2 * 24 + 31) / 63) : -(((-mono_tune2) * 24 + 31) / 63);
                            st2 = clamp_val(st2 + delta, -24, 24);
                            mono_tune2 = (st2 >= 0) ? ((st2 * 63 + 12) / 24) : -(((-st2) * 63 + 11) / 24);
                        }
                        break;
                    case 5: /* Knob 4: Voice Mode Toggle: POLY (0) -> PARA (1) -> MONO (2) */
                        if (delta > 0) {
                            if (classic_playMode == 0 && paraphonic_mode == 0) {
                                paraphonic_mode = 1;
                                audio_all_notes_off();
                                trigger_popup(POPUP_NONE, "VOICE MODE", "PARA (6)", 1);
                            } else if (classic_playMode == 0 && paraphonic_mode == 1) {
                                paraphonic_mode = 0;
                                classic_playMode = 1;
                                audio_all_notes_off();
                                trigger_popup(POPUP_NONE, "VOICE MODE", "MONO (1)", 2);
                            }
                        } else if (delta < 0) {
                            if (classic_playMode == 1) {
                                classic_playMode = 0;
                                paraphonic_mode = 1;
                                audio_all_notes_off();
                                trigger_popup(POPUP_NONE, "VOICE MODE", "PARA (6)", 1);
                            } else if (classic_playMode == 0 && paraphonic_mode == 1) {
                                paraphonic_mode = 0;
                                audio_all_notes_off();
                                trigger_popup(POPUP_NONE, "VOICE MODE", "POLY (4)", 0);
                            }
                        }
                        break;
                }
            } else if (engine_tab == 4) { /* Tab 5: CROSS-FM & ANALOG DRIFT */
                switch (encoder_idx) {
                    case 2:
                        fm_depth = clamp_val((int)fm_depth + delta * 2, 0, 127);
                        break;
                    case 3:
                        fm_env_mod = step_signed_bipolar(fm_env_mod, delta, -63, 63);
                        break;
                    case 4:
                        analog_drift = clamp_val((int)analog_drift + delta * 2, 0, 127);
                        break;
                    case 5:
                        if (classic_playMode == 0) {
                            poly2_detune = clamp_val(poly2_detune + delta * 2, 0, 127);
                            trigger_popup(POPUP_DETUNE, "DETUNE SPREAD", "CENTS", poly2_detune);
                        } else {
                            mono_detune = clamp_val(mono_detune + delta * 2, 0, 127);
                            trigger_popup(POPUP_DETUNE, "DETUNE SPREAD", "CENTS", mono_detune);
                        }
                        break;
                }
            }

        } else if (engineMode == 0) { /* SUPER OSC */
            if (engine_tab == 0) {
                switch (encoder_idx) {
                    case 2:
                        super_wave = clamp_val(super_wave + delta, 0, 2);
                        trigger_popup(POPUP_WAVE, "SUPER WAVE", get_super_wave_name(super_wave), super_wave);
                        break;
                    case 3:
                        super_spread = clamp_val(super_spread + delta * 2, 0, 127);
                        trigger_popup(POPUP_DETUNE, "SUPER DETUNE", "DETUNE", super_spread);
                        break;
                    case 4:
                        portamento = clamp_val(portamento + delta * 2, 0, 127);
                        break;
                    case 5:
                        super_stereo_width = clamp_val(super_stereo_width + delta * 4, 0, 127);
                        int osc_cnt = get_super_osc_count();
                        const char* osc_str = (osc_cnt == 3) ? "3 OSC" : ((osc_cnt == 4) ? "4 OSC" : "5 OSC");
                        trigger_popup(POPUP_SLIDER, "OSC COUNT", osc_str, super_stereo_width);
                        break;
                }
            } else if (engine_tab == 1) {
                switch (encoder_idx) {
                    case 2:
                        pwm_wav = clamp_val(pwm_wav + delta * 2, 0, 127);
                        trigger_popup(POPUP_PWM, "PW SHAPE", get_pwm_mode_sub(0), pwm_wav);
                        break;
                    case 3:
                        if (pwm_wav == 0) {
                            pwm_depth = clamp_val(pwm_depth + delta * 2, 0, 127);
                            trigger_popup(POPUP_PWM, "PW DEPTH", get_pwm_mode_sub(0), pwm_depth);
                        }
                        break;
                    case 4:
                        if (pwm_wav == 0 && pwm_depth > 0) {
                            pwm_rate = clamp_val(pwm_rate + delta * 2, 0, 127);
                            trigger_popup(POPUP_PWM, "PW LFO RATE", get_pwm_mode_sub(1), pwm_rate);
                        }
                        break;
                }
            } else if (engine_tab == 2) { /* Tab 3: VOICE & PERFORMANCE */
                switch (encoder_idx) {
                    case 2:
                        portamento = clamp_val(portamento + delta * 2, 0, 127);
                        trigger_popup(POPUP_SLIDER, "GLIDE", "", portamento);
                        break;
                    case 3:
                        legato = clamp_val(legato + delta, 0, 1);
                        trigger_popup(POPUP_NONE, legato ? "LEGATO (SINGLE)" : "RETRIGGER (MULTI)", "VOICE RETRIG", legato);
                        break;
                    case 5:
                        paraphonic_mode = clamp_val(paraphonic_mode + delta, 0, 1);
                        audio_all_notes_off();
                        trigger_popup(POPUP_NONE, paraphonic_mode ? "PARA (6)" : "POLY (6)", "VOICE MODE", paraphonic_mode);
                        break;
                }
            }
        } else if (engineMode == 2) { /* 4-OP FM */
            if (engine_tab == 0) {
                switch (encoder_idx) {
                    case 2:
                        fm_template = clamp_val(fm_template + delta, 0, 5);
                        break;
                    case 3:
                        fm_index = clamp_val(fm_index + delta * 2, 0, 127);
                        break;
                    case 4:
                        fm_envdep = clamp_val(fm_envdep + delta * 2, -63, 63);
                        break;
                    case 5:
                        fm_feedback = clamp_val(fm_feedback + delta * 2, 0, 127);
                        break;
                }
            } else if (engine_tab == 1) {
                switch (encoder_idx) {
                    case 2:
                        fm_ratio = clamp_val(fm_ratio + delta * 2, -63, 63);
                        break;
                    case 3:
                        portamento = clamp_val(portamento + delta * 2, 0, 127);
                        break;
                    case 4:
                        legato = clamp_val(legato + delta, 0, 1);
                        trigger_popup(POPUP_NONE, legato ? "LEGATO (SINGLE)" : "RETRIGGER (MULTI)", "VOICE RETRIG", legato);
                        break;
                    case 5:
                        paraphonic_mode = clamp_val(paraphonic_mode + delta, 0, 1);
                        audio_all_notes_off();
                        trigger_popup(POPUP_NONE, paraphonic_mode ? "PARA (4)" : "POLY (4)", "VOICE MODE", paraphonic_mode);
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
                    flt_cutoff = clamp_val((int)flt_cutoff + delta * 2, 0, 127);
                    break;
                case 3: /* Knob 2: Resonance */
                    flt_reso = clamp_val((int)flt_reso + delta * 2, 0, 127);
                    break;
                case 4: /* Knob 3: EG Depth */
                    flt_eg_depth = step_signed_bipolar(flt_eg_depth, delta, -63, 63);
                    break;
                case 5: /* Knob 4: Filter Link (Toggle 0/1) */
                    flt_link = clamp_val(flt_link + delta, 0, 1);
                    trigger_popup(POPUP_NONE, flt_links[flt_link], "FILTER LINK", flt_link);
                    break;
            }
        } else if (filter_tab == 1) {
            switch (encoder_idx) {
                case 2: /* Knob 1: Cutoff 2 (or Spread if linked) */
                    flt2_cutoff = clamp_val((int)flt2_cutoff + delta * 2, 0, 127);
                    break;
                case 3: /* Knob 2: Resonance 2 */
                    flt2_reso = clamp_val((int)flt2_reso + delta * 2, 0, 127);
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
                    drive_amt = clamp_val((int)drive_amt + delta * 2, 0, 127);
                    break;
                case 3: /* Knob 2: Drive Curve (0=OFF, 1=TANH, 2=DIODE, 3=SINE, 4=MOOG FB) */
                    drive_curve = clamp_val(drive_curve + delta, 0, 4);
                    trigger_popup(POPUP_NONE, drive_curves[drive_curve], "DRIVE CURVE", drive_curve);
                    break;
                case 4: /* Knob 3: Filter FM Depth (0..127) */
                    flt_fm_amt = clamp_val((int)flt_fm_amt + delta * 2, 0, 127);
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
                    key_trk_dep = clamp_val((int)key_trk_dep + delta * 2, 0, 127);
                    break;
                case 4: /* Knob 3: Curve (-64..0..+64) */
                    {
                        int cur_curve = (int)key_trk_exp - 64;
                        cur_curve = step_signed_bipolar(cur_curve, delta, -64, 64);
                        key_trk_exp = cur_curve + 64;
                    }
                    break;
                case 5: /* Knob 4: Cutoff (0..127) */
                    flt_cutoff = clamp_val((int)flt_cutoff + delta * 2, 0, 127);
                    break;
            }
        } else if (filter_tab == 4) {
            switch (encoder_idx) {
                case 2: /* Knob 1: Attack */
                    flt_atk = clamp_val((int)flt_atk + delta * 2, 0, 127);
                    break;
                case 3: /* Knob 2: Decay */
                    flt_dec = clamp_val((int)flt_dec + delta * 2, 0, 127);
                    break;
                case 4: /* Knob 3: Sustain */
                    flt_sus = clamp_val((int)flt_sus + delta * 2, 0, 127);
                    break;
                case 5: /* Knob 4: Release */
                    flt_rel = clamp_val((int)flt_rel + delta * 2, 0, 127);
                    break;
            }
        }
        return;
    }

    if (current_page == BPSYNTH_PAGE_ENV) {
        if (env_tab == 0) { /* AMP EG */
            switch (encoder_idx) {
                case 2: amp_atk = clamp_val((int)amp_atk + delta * 2, 0, 127); break;
                case 3: amp_dec = clamp_val((int)amp_dec + delta * 2, 0, 127); break;
                case 4: amp_sus = clamp_val((int)amp_sus + delta * 2, 0, 127); break;
                case 5: amp_rel = clamp_val((int)amp_rel + delta * 2, 0, 127); break;
            }
        } else if (env_tab == 1) { /* FILTER EG */
            switch (encoder_idx) {
                case 2: flt_atk = clamp_val((int)flt_atk + delta * 2, 0, 127); break;
                case 3: flt_dec = clamp_val((int)flt_dec + delta * 2, 0, 127); break;
                case 4: flt_sus = clamp_val((int)flt_sus + delta * 2, 0, 127); break;
                case 5: flt_rel = clamp_val((int)flt_rel + delta * 2, 0, 127); break;
            }
        } else if (env_tab == 2) { /* PITCH EG */
            switch (encoder_idx) {
                case 2: pitch_atk = clamp_val((int)pitch_atk + delta * 2, 0, 127); break;
                case 3: pitch_dec = clamp_val((int)pitch_dec + delta * 2, 0, 127); break;
                case 4: pitch_sus = clamp_val((int)pitch_sus + delta * 2, 0, 127); break;
                case 5: pitch_pdp = step_signed_bipolar(pitch_pdp, delta, -63, 63); break;
            }
        }
        return;
    }

    if (current_page == BPSYNTH_PAGE_LFO) {
        if (lfo_subtab == 0) { /* Subtab A: CORE */
            if (lfo_tab == 0) {
                switch (encoder_idx) {
                    case 2: flt_lfo_wave  = clamp_val(flt_lfo_wave + delta, 0, 5); break;
                    case 3: flt_lfo_speed = clamp_val((int)flt_lfo_speed + delta * 2, 0, 127); break;
                    case 4: flt_lfo_depth = clamp_val((int)flt_lfo_depth + delta * 2, 0, 127); break;
                    case 5: flt_cutoff    = clamp_val((int)flt_cutoff + delta * 2, 0, 127); break;
                }
            } else if (lfo_tab == 1) {
                switch (encoder_idx) {
                    case 2: amp_lfo_wave  = clamp_val(amp_lfo_wave + delta, 0, 5); break;
                    case 3: amp_lfo_rate  = clamp_val((int)amp_lfo_rate + delta * 2, 0, 127); break;
                    case 4: amp_lfo_depth = clamp_val((int)amp_lfo_depth + delta * 2, 0, 127); break;
                    case 5: amp_volume    = clamp_val((int)amp_volume + delta * 2, 0, 127); break;
                }
            } else if (lfo_tab == 2) {
                switch (encoder_idx) {
                    case 2: vibr_wave        = clamp_val(vibr_wave + delta, 0, 5); break;
                    case 3: vibr_speed       = clamp_val((int)vibr_speed + delta * 2, 0, 127); break;
                    case 4: vibr_depth       = clamp_val((int)vibr_depth + delta * 2, 0, 127); break;
                    case 5: pitch_bend_range = clamp_val(pitch_bend_range + delta, 1, 24); break;
                }
            }
        } else { /* Subtab B: ASR ENV */
            if (lfo_tab == 0) {
                switch (encoder_idx) {
                    case 2: flt_lfo_atk = clamp_val((int)flt_lfo_atk + delta * 2, 0, 127); break;
                    case 3: flt_lfo_sus = clamp_val((int)flt_lfo_sus + delta * 2, 0, 127); break;
                    case 4: flt_lfo_rel = clamp_val((int)flt_lfo_rel + delta * 2, 0, 127); break;
                    case 5: flt_lfo_des = clamp_val((int)flt_lfo_des + delta, 0, 2); break;
                }
            } else if (lfo_tab == 1) {
                switch (encoder_idx) {
                    case 2: trem_atk = clamp_val((int)trem_atk + delta * 2, 0, 127); break;
                    case 3: trem_sus = clamp_val((int)trem_sus + delta * 2, 0, 127); break;
                    case 4: trem_rel = clamp_val((int)trem_rel + delta * 2, 0, 127); break;
                    case 5: trem_des = clamp_val((int)trem_des + delta, 0, 2); break;
                }
            } else if (lfo_tab == 2) {
                switch (encoder_idx) {
                    case 2: vibr_atk = clamp_val((int)vibr_atk + delta * 2, 0, 127); break;
                    case 3: vibr_sus = clamp_val((int)vibr_sus + delta * 2, 0, 127); break;
                    case 4: vibr_rel = clamp_val((int)vibr_rel + delta * 2, 0, 127); break;
                    case 5: vibr_des = clamp_val((int)vibr_des + delta, 0, 2); break;
                }
            }
        }
        return;
    }

    if (current_page == BPSYNTH_PAGE_FX) {
        if (fx_tab == 0) { /* 1.DELAY */
            switch (encoder_idx) {
                case 2: /* Knob 1 -> Mode */
                    DelayMode_LCD = clamp_val((int)DelayMode_LCD + delta, 0, 5);
                    trigger_popup(POPUP_SLIDER, "DELAY MODE", delay_mode_names[DelayMode_LCD % 6], DelayMode_LCD * 25);
                    break;
                case 3: /* Knob 2 -> Time */
                    DelayTime_LCD = clamp_val((int)DelayTime_LCD + delta * 2, 0, 127);
                    trigger_popup(POPUP_SLIDER, "DELAY TIME", "", DelayTime_LCD);
                    break;
                case 4: /* Knob 3 -> Feedback */
                    DelayFb_LCD = clamp_val((int)DelayFb_LCD + delta * 2, 0, 127);
                    trigger_popup(POPUP_SLIDER, "DELAY FEEDBACK", "", DelayFb_LCD);
                    break;
                case 5: /* Knob 4 -> Dedicated XPAND / WOW */
                    if (DelayMode_LCD < 3) {
                        DelayXpand_LCD = clamp_val((int)DelayXpand_LCD + delta * 2, 0, 127);
                        trigger_popup(POPUP_SLIDER, "DELAY XPAND", "", DelayXpand_LCD);
                    } else {
                        DelayWow_LCD = clamp_val((int)DelayWow_LCD + delta * 2, 0, 127);
                        trigger_popup(POPUP_SLIDER, "DELAY WOW/FLUTTER", "", DelayWow_LCD);
                    }
                    break;
            }
        } else if (fx_tab == 1) { /* 2.REVERB */
            switch (encoder_idx) {
                case 2: /* Knob 1 -> Mode */
                    ReverbMode_LCD = clamp_val((int)ReverbMode_LCD + delta, 0, 5);
                    trigger_popup(POPUP_SLIDER, "REVERB MODE", reverb_mode_names[ReverbMode_LCD % 6], ReverbMode_LCD * 25);
                    break;
                case 3: /* Knob 2 -> Decay */
                    ReverbDecay_LCD = clamp_val((int)ReverbDecay_LCD + delta * 2, 0, 127);
                    trigger_popup(POPUP_SLIDER, "REVERB DECAY", "", ReverbDecay_LCD);
                    break;
                case 4: /* Knob 3 -> Damp */
                    ReverbDamp_LCD = clamp_val((int)ReverbDamp_LCD + delta * 2, 0, 127);
                    trigger_popup(POPUP_SLIDER, "REVERB DAMP", "", ReverbDamp_LCD);
                    break;
                case 5: /* Knob 4 -> Mode cycle or predelay info */
                    break;
            }
        } else if (fx_tab == 2) { /* 3.CHORUS */
            switch (encoder_idx) {
                case 2: /* Knob 1 -> Rate */
                    ChorusRate_LCD = clamp_val((int)ChorusRate_LCD + delta * 2, 0, 127);
                    trigger_popup(POPUP_SLIDER, "CHORUS RATE", "", ChorusRate_LCD);
                    break;
                case 3: /* Knob 2 -> Depth */
                    ChorusDepth_LCD = clamp_val((int)ChorusDepth_LCD + delta * 2, 0, 127);
                    trigger_popup(POPUP_SLIDER, "CHORUS DEPTH", "", ChorusDepth_LCD);
                    break;
                case 4:
                case 5:
                    break;
            }
        } else if (fx_tab == 3) { /* 4.PHASER */
            switch (encoder_idx) {
                case 2: /* Knob 1 -> Stages */
                    PhaserStages_LCD = clamp_val((int)PhaserStages_LCD + delta, 0, 2);
                    trigger_popup(POPUP_SLIDER, "PHASER STAGES", phaser_stage_names[PhaserStages_LCD % 3], PhaserStages_LCD * 63);
                    break;
                case 3: /* Knob 2 -> Rate */
                    PhaserRate_LCD = clamp_val((int)PhaserRate_LCD + delta * 2, 0, 127);
                    trigger_popup(POPUP_SLIDER, "PHASER RATE", "", PhaserRate_LCD);
                    break;
                case 4: /* Knob 3 -> Depth */
                    PhaserDepth_LCD = clamp_val((int)PhaserDepth_LCD + delta * 2, 0, 127);
                    trigger_popup(POPUP_SLIDER, "PHASER DEPTH", "", PhaserDepth_LCD);
                    break;
                case 5: /* Knob 4 -> Feedback */
                    PhaserFb_LCD = clamp_val((int)PhaserFb_LCD + delta * 2, 0, 127);
                    trigger_popup(POPUP_SLIDER, "PHASER FEEDBACK", "", PhaserFb_LCD);
                    break;
            }
        } else if (fx_tab == 4) { /* 5.RINGMOD */
            switch (encoder_idx) {
                case 2: /* Knob 1 -> Frequency */
                    RingModFreq_LCD = clamp_val((int)RingModFreq_LCD + delta * 2, 0, 127);
                    trigger_popup(POPUP_SLIDER, "RINGMOD FREQ", "", RingModFreq_LCD);
                    break;
                case 3: /* Knob 2 -> Pitch EG Depth */
                    RingModDepth_LCD = clamp_val((int)RingModDepth_LCD + delta * 2, 0, 127);
                    trigger_popup(POPUP_SLIDER, "RINGMOD P-EG DP", "", RingModDepth_LCD);
                    break;
                case 4: /* Knob 3 -> LFO Depth */
                    RingModLfo_LCD = clamp_val((int)RingModLfo_LCD + delta * 2, 0, 127);
                    trigger_popup(POPUP_SLIDER, "RINGMOD LFO DP", "", RingModLfo_LCD);
                    break;
                case 5: /* Knob 4 -> KeyTrack (ON/OFF) */
                    RingModTrk_LCD = (delta > 0) ? 1 : 0;
                    trigger_popup(POPUP_NONE, RingModTrk_LCD ? "KEY TRACK: ON" : "KEY TRACK: OFF", "", RingModTrk_LCD);
                    break;
            }
        } else if (fx_tab == 5) { /* 6.PANNER */
            switch (encoder_idx) {
                case 2: /* Knob 1 -> Mode (0..15) */
                    PanMode_LCD = (uint8_t)clamp_val((int)PanMode_LCD + delta, 0, 16);
                    trigger_popup(POPUP_SLIDER, "PAN MODE", pan_mode_names[PanMode_LCD % 17], PanMode_LCD * 8);
                    break;
                case 3: /* Knob 2 -> Rate (0..127) */
                    PanRate_LCD = clamp_val((int)PanRate_LCD + delta * 2, 0, 127);
                    trigger_popup(POPUP_SLIDER, "PAN RATE", "", PanRate_LCD);
                    break;
                case 4: { /* Knob 3 -> Center (0..127, bipolar) */
                    PanCenter_LCD = clamp_val((int)PanCenter_LCD + delta * 2, 0, 127);
                    char pan_c_popup[12];
                    int cp = (int)PanCenter_LCD - 64;
                    if (cp > 0) {
                        strcpy(pan_c_popup, "R");
                        char n[8]; int_to_str(n, cp); strcat(pan_c_popup, n);
                    } else if (cp < 0) {
                        strcpy(pan_c_popup, "L");
                        char n[8]; int_to_str(n, -cp); strcat(pan_c_popup, n);
                    } else {
                        strcpy(pan_c_popup, "CENTER");
                    }
                    trigger_popup(POPUP_SLIDER, "PAN CENTER", pan_c_popup, PanCenter_LCD);
                    break;
                }
                case 5: /* Knob 4 -> Env Mod (0..3) */
                    PanEnv_LCD = (uint8_t)clamp_val((int)PanEnv_LCD + delta, 0, 3);
                    trigger_popup(POPUP_SLIDER, "PAN ENV MOD", pan_env_names[PanEnv_LCD % 4], PanEnv_LCD * 42);
                    break;
            }
        }
        return;
    }

    if (current_page == BPSYNTH_PAGE_ARP) {
        if (arp_tab == 0) { /* 1.PATTERN TAB */
            switch (encoder_idx) {
                case 2: /* Knob 1 -> MODE */
                    ArpMode_LCD = (uint8_t)clamp_val((int)ArpMode_LCD + delta, 0, 8);
                    trigger_popup(POPUP_SLIDER, "ARP MODE", arp_mode_names[ArpMode_LCD], ArpMode_LCD * 15);
                    break;
                case 3: /* Knob 2 -> RATE */
                    ArpNoteSize_LCD = (uint8_t)clamp_val((int)ArpNoteSize_LCD + delta, 0, 5);
                    trigger_popup(POPUP_SLIDER, "ARP RATE", arp_notesize_names[ArpNoteSize_LCD], ArpNoteSize_LCD * 25);
                    break;
                case 4: /* Knob 3 -> OCTAVE */
                    ArpOctPlus_LCD = (uint8_t)clamp_val((int)ArpOctPlus_LCD + delta, 0, 1);
                    trigger_popup(POPUP_NONE, ArpOctPlus_LCD ? "OCTAVE: 2 OCT" : "OCTAVE: 1 OCT", "", ArpOctPlus_LCD);
                    break;
                case 5: { /* Knob 4 -> LATCH */
                    uint8_t new_hold = (uint8_t)clamp_val((int)ArpHold_LCD + delta, 0, 1);
                    if (new_hold != ArpHold_LCD) {
                        ArpHold_LCD = new_hold;
                        if (!ArpHold_LCD) arp_hold_off();
                        trigger_popup(POPUP_NONE, ArpHold_LCD ? "LATCH: ON" : "LATCH: OFF", "", ArpHold_LCD);
                    }
                    break;
                }
            }
        } else if (arp_tab == 1) { /* 2.SCALE TAB */
            switch (encoder_idx) {
                case 2: /* Knob 1 -> SCALE */
                    seq_scale_idx = (uint8_t)clamp_val((int)seq_scale_idx + delta, 0, 8);
                    trigger_popup(POPUP_SLIDER, "ARP SCALE", arp_scale_names[seq_scale_idx], seq_scale_idx * 15);
                    break;
                case 3: /* Knob 2 -> RATE */
                    ArpNoteSize_LCD = (uint8_t)clamp_val((int)ArpNoteSize_LCD + delta, 0, 5);
                    trigger_popup(POPUP_SLIDER, "ARP RATE", arp_notesize_names[ArpNoteSize_LCD], ArpNoteSize_LCD * 25);
                    break;
                case 4: /* Knob 3 -> OCTAVE */
                    ArpOctPlus_LCD = (uint8_t)clamp_val((int)ArpOctPlus_LCD + delta, 0, 1);
                    trigger_popup(POPUP_NONE, ArpOctPlus_LCD ? "OCTAVE: 2 OCT" : "OCTAVE: 1 OCT", "", ArpOctPlus_LCD);
                    break;
                case 5: { /* Knob 4 -> LATCH */
                    uint8_t new_hold = (uint8_t)clamp_val((int)ArpHold_LCD + delta, 0, 1);
                    if (new_hold != ArpHold_LCD) {
                        ArpHold_LCD = new_hold;
                        if (!ArpHold_LCD) arp_hold_off();
                        trigger_popup(POPUP_NONE, ArpHold_LCD ? "LATCH: ON" : "LATCH: OFF", "", ArpHold_LCD);
                    }
                    break;
                }
            }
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
                    seq_play_mode = (uint8_t)clamp_val((int)seq_play_mode + delta, 0, 3);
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
                    ArpTempo_LCD = (uint8_t)clamp_val((int)ArpTempo_LCD + delta * 2, 0, 127);
                    uint16_t bpm = 40 + ((uint16_t)ArpTempo_LCD * 200) / 127;
                    char bbuf[16];
                    snprintf(bbuf, sizeof(bbuf), "%d BPM", bpm);
                    trigger_popup(POPUP_SLIDER, "TEMPO", bbuf, ArpTempo_LCD);
                    break;
                }
                case 3: { /* Knob 2 -> SWING */
                    seq_swing = (uint8_t)clamp_val((int)seq_swing + delta * 2, 0, 50);
                    char swbuf[16];
                    snprintf(swbuf, sizeof(swbuf), "%d%%", 50 + seq_swing / 2);
                    trigger_popup(POPUP_SLIDER, "SWING", swbuf, seq_swing * 2);
                    break;
                }
                case 4: { /* Knob 3 -> BEAT LOOP */
                    seq_beat_loop = (uint8_t)clamp_val((int)seq_beat_loop + delta, 0, SEQ_BL_COUNT - 1);
                    seq_rebuild_step_pool();
                    trigger_popup(POPUP_SLIDER, "BEAT LOOP", seq_beat_loop_names[seq_beat_loop], seq_beat_loop * 9);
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
                    gaterSlew_LCD = (uint8_t)clamp_val((int)gaterSlew_LCD + delta * 2, 0, 127);
                    trigger_popup(POPUP_SLIDER, "SLEW", "", gaterSlew_LCD);
                    break;
                }
                case 4: { /* Knob 3 -> DEPTH */
                    gaterDepth_LCD = (uint8_t)clamp_val((int)gaterDepth_LCD + delta * 2, 0, 127);
                    trigger_popup(POPUP_SLIDER, "DEPTH", "", gaterDepth_LCD);
                    break;
                }
                case 5: { /* Knob 4 -> TEMPLATE */
                    static uint8_t gater_preset_ptn = 0;
                    gater_preset_ptn = (uint8_t)clamp_val((int)gater_preset_ptn + delta, 0, 7);
                    load_gater_template(gater_preset_ptn);
                    static const char* ptn_names[] = {"TRANCE 1", "TRANCE 2", "PUMP 4/4", "OFFBEAT", "POLY 3", "POLY 5", "STACCATO", "ALL ON"};
                    trigger_popup(POPUP_SLIDER, "TEMPLATE", ptn_names[gater_preset_ptn], gater_preset_ptn * 18);
                    break;
                }
            }
        }
        return;
    }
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

static void render_pulse_wave(unsigned cx, unsigned cy, unsigned w, unsigned h, int duty_idx, uint16_t col) {
    if (!ui_band_overlaps(cy, h)) return;
    draw_fill(cx, cy, w, h, COL_BG);
    draw_fill(cx, cy + h / 2, w, 1, COL_DIM);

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

static void render_waveshaper_wave(unsigned cx, unsigned cy, unsigned w, unsigned h, int duty_idx, uint16_t col) {
    if (!ui_band_overlaps(cy, h)) return;
    draw_fill(cx, cy, w, h, COL_BG);
    draw_fill(cx, cy + h / 2, w, 1, COL_DIM);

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

static void render_wave_graphic(unsigned cx, unsigned cy, unsigned w, unsigned h, int wave, int pw_val) {
    if (!ui_band_overlaps(cy, h)) return;
    if (wave == 0) { /* SAW */
        draw_fill(cx, cy, w, h, COL_BG);
        draw_fill(cx, cy + h / 2, w, 1, COL_DIM);
        unsigned cycles = 3;
        unsigned cw = w / cycles;
        for (unsigned c = 0; c < cycles; c++) {
            unsigned x0 = cx + c * cw;
            for (unsigned x = 0; x < cw; x++) {
                int y = cy + h - 4 - (x * (h - 8)) / cw;
                draw_fill(x0 + x, y, 1, 2, COL_ACCENT);
            }
            draw_fill(x0 + cw - 1, cy + 4, 1, h - 8, COL_ACCENT);
        }
    } else if (wave == 1) { /* PULSE */
        int duty = (pw_val > 0) ? (pw_val - 1) : 63;
        render_pulse_wave(cx, cy, w, h, duty, COL_ACCENT);
    } else if (wave == 2) { /* WAVESHAPER */
        /* Accurate OLED waveshaper render at ~mid amount (duty 64) for OSC selection */
        int duty = (pw_val > 0) ? (pw_val - 1) : 64;
        render_waveshaper_wave(cx, cy, w, h, duty, COL_ACCENT);
    } else { /* NOISE OSC: Tight continuous jagged V and ^ vertical noise waveform */
        draw_fill(cx, cy, w, h, COL_BG);
        draw_fill(cx, cy + h / 2, w, 1, COL_DIM);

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

static void render_arp_graphic(unsigned cx, unsigned cy, unsigned w, unsigned h) {
    if (!ui_band_overlaps(cy, h)) return;
    draw_fill(cx, cy, w, h, COL_BG);
    draw_fill(cx, cy, w, 1, COL_BORDER);
    draw_fill(cx, cy + h - 1, w, 1, COL_BORDER);

    int floor_y = cy + h - 14;
    int mid_y   = cy + 42;

    /* Top Badges Header */
    draw_text(cx + 6, cy + 4, "ARPEGGIATOR", 1, COL_ACCENT, COL_BG);

    /* ON / OFF Status Badge */
    if (ArpSw_LCD) {
        draw_fill(cx + 80, cy + 3, 30, 11, COL_GREEN);
        draw_text(cx + 84, cy + 4, "[ON]", 1, COL_BG, COL_GREEN);
    } else {
        draw_fill(cx + 80, cy + 3, 34, 11, COL_PANEL_HI);
        draw_text(cx + 84, cy + 4, "[OFF]", 1, COL_DIM, COL_PANEL_HI);
    }

    /* Latch Badge */
    if (ArpHold_LCD) {
        draw_fill(cx + 120, cy + 3, 42, 11, COL_AMBER);
        draw_text(cx + 124, cy + 4, "[LATCH]", 1, COL_BG, COL_AMBER);
    }

    /* Tempo & Division Badge */
    char tempo_buf[24];
    uint16_t bpm = 40 + ((uint16_t)ArpTempo_LCD * 200) / 127;
    int_to_str(tempo_buf, bpm);
    strcat(tempo_buf, "BPM ");
    uint8_t safeNsz = (ArpNoteSize_LCD > 5) ? 5 : ArpNoteSize_LCD;
    strcat(tempo_buf, arp_notesize_names[safeNsz]);
    draw_text(cx + w - 74, cy + 4, tempo_buf, 1, COL_LAVENDER, COL_BG);

    /* Background Rhythm Guideline */
    draw_fill(cx + 8, mid_y, w - 16, 1, COL_PANEL);

    uint8_t count = 0;
    for (int i = 0; i < 22; i++) {
        if (arpNotes[i] != 0) count++;
        else break;
    }

    /* Graphic Display: Active Notes vs Pattern Preview */
    if (count > 0) {
        /* User is playing or chord is latched! */
        int max_disp = (count > 8) ? 8 : count;
        int step_w = (w - 24) / max_disp;
        int cur_beat = playBeat % (max_disp > 0 ? max_disp : 1);

        for (int i = 0; i < max_disp; i++) {
            uint8_t n = arpNotes[i];
            int bx = cx + 12 + i * step_w;

            /* Calculate relative height on pitch ladder */
            int min_p = arpNotes[0];
            int max_p = arpNotes[count - 1];
            if (ArpOctPlus_LCD) max_p += 12;
            int range = max_p - min_p;
            if (range <= 0) range = 12;
            int rel_h = ((int)(n - min_p) * 28) / range;
            if (rel_h > 28) rel_h = 28;
            int ny = floor_y - 12 - rel_h;

            bool is_active_step = (arp_curr_note == n) || (i == cur_beat);

            if (is_active_step && ArpSw_LCD) {
                /* Glowing active note pillar */
                draw_fill(bx, ny - 2, step_w - 4, 14, COL_ACCENT);
                draw_fill(bx - 1, ny - 3, step_w - 2, 2, COL_GREEN);
                char n_name[8];
                midi_note_to_str(n_name, n);
                draw_text(bx + 1, ny, n_name, 1, COL_BG, COL_ACCENT);
            } else {
                /* Inactive note pill */
                draw_fill(bx, ny, step_w - 4, 10, COL_PANEL_HI);
                draw_fill(bx, ny, step_w - 4, 1, COL_BORDER);
                char n_name[8];
                midi_note_to_str(n_name, n);
                draw_text(bx + 1, ny + 1, n_name, 1, COL_DIM, COL_PANEL_HI);
            }

            /* Step connection line to next node */
            if (i < max_disp - 1) {
                uint8_t next_n = arpNotes[i + 1];
                int next_h = ((int)(next_n - min_p) * 28) / range;
                int next_y = floor_y - 12 - next_h;
                int nx = cx + 12 + (i + 1) * step_w;
                draw_fill(bx + step_w - 4, ny + 4, nx - (bx + step_w - 4), 1, COL_BORDER);
            }
        }
    } else {
        /* Standby / Mode Pattern Geometry Preview */
        uint32_t now = HAL_GetTick();
        int anim_tick = (now / 180) % 8;
        int step_w = (w - 24) / 8;

        for (int i = 0; i < 8; i++) {
            int bx = cx + 12 + i * step_w;
            int step_val = 0;

            /* Compute preview height per ArpMode */
            if (ArpMode_LCD == 0 || ArpMode_LCD == 3 || ArpMode_LCD == 6) {
                step_val = i; /* UP */
            } else if (ArpMode_LCD == 1 || ArpMode_LCD == 4 || ArpMode_LCD == 7) {
                step_val = 7 - i; /* DOWN */
            } else {
                step_val = (i < 4) ? (i * 2) : (7 - (i - 4) * 2); /* BOUNCE */
            }

            int bar_h = 4 + step_val * 3;
            int by = floor_y - 6 - bar_h;
            bool is_anim = (i == anim_tick) && ArpSw_LCD;

            if (is_anim) {
                draw_fill(bx, by, step_w - 4, bar_h, COL_ACCENT);
                draw_fill(bx, by - 3, step_w - 4, 2, COL_GREEN);
            } else {
                draw_fill(bx, by, step_w - 4, bar_h, COL_PANEL_HI);
                draw_fill(bx, by, step_w - 4, 1, COL_BORDER);
            }
        }

        draw_text(cx + 38, floor_y - 18, "[PLAY KEYS TO ARPEGGIATE]", 1, COL_DIM, COL_BG);
    }

    /* Sub-bar Detail */
    char sub_desc[48];
    uint8_t safeMde = (ArpMode_LCD > 8) ? 8 : ArpMode_LCD;
    strcpy(sub_desc, "MODE: ");
    strcat(sub_desc, arp_mode_names[safeMde]);
    if (ArpOctPlus_LCD) {
        strcat(sub_desc, " [2 OCT]");
    } else {
        strcat(sub_desc, " [1 OCT]");
    }
    if (safeMde >= 3 && safeMde <= 8) {
        strcat(sub_desc, " [QNT: ");
        uint8_t safeSc = (seq_scale_idx <= 8) ? seq_scale_idx : 0;
        strcat(sub_desc, arp_scale_names[safeSc]);
        strcat(sub_desc, "]");
    }
    draw_text(cx + 6, floor_y + 2, sub_desc, 1, COL_AMBER, COL_BG);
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

static void render_seq_grid(unsigned x, unsigned y, unsigned w, unsigned h) {
    if (!ui_band_overlaps(y, h)) return;
    draw_fill(x, y, w, h, COL_BG);
    draw_fill(x, y, w, 1, COL_BORDER);
    draw_fill(x, y + h - 1, w, 1, COL_BORDER);

    static const char* nms[] = {"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};

    for (int step = 0; step < 32; step++) {
        int row = (step < 16) ? 0 : 1;
        int col = step & 15;

        unsigned cx = x + 2 + col * 14;
        unsigned cy = (row == 0) ? (y + 4) : (y + 39);

        bool is_active = (step < seq_active_steps);
        bool is_cursor = (step == seq_cursor);
        bool is_playhead = (step == (seq_step & 31)) && (seq_play_mode > 0);

        uint8_t note = customSeqPatterns[0].notes[step & 31];
        uint8_t glen = customSeqPatterns[0].gate_lengths[step & 31];
        uint8_t vel = customSeqPatterns[0].velocities[step & 31];

        // Base cell
        draw_fill(cx, cy, 13, 32, COL_PANEL);

        if (!is_active) {
            draw_fill(cx, cy, 13, 32, COL_BG);
            draw_fill(cx, cy, 13, 32, COL_BORDER);
        } else {
            // Note pitch text
            if (note == 0) {
                draw_text(cx + 2, cy + 3, "--", 1, COL_DIM, COL_PANEL);
            } else {
                char sname[8];
                int oct = (note / 12) - 1;
                snprintf(sname, sizeof(sname), "%s%d", nms[note % 12], oct);
                uint16_t txt_col = is_playhead ? COL_GREEN : COL_TEXT;
                draw_text(cx + 1, cy + 3, sname, 1, txt_col, COL_PANEL);
            }

            // Velocity bar on right
            if (note > 0 && vel > 0) {
                unsigned vh = (vel * 16) / 127;
                if (vh < 2) vh = 2;
                if (vh > 18) vh = 18;
                draw_fill(cx + 10, cy + 30 - vh, 2, vh, is_playhead ? COL_GREEN : COL_CYAN);
            }

            // TIE connector bridge to next step
            if (glen == 3 && col < 15 && (step + 1 < seq_active_steps)) {
                if (customSeqPatterns[0].notes[(step + 1) & 31] > 0) {
                    draw_fill(cx + 12, cy + 24, 3, 3, COL_ACCENT);
                }
            }
        }

        // Playhead indicator: green top border
        if (is_playhead) {
            draw_fill(cx, cy, 13, 2, COL_GREEN);
            draw_fill(cx, cy + 30, 13, 2, COL_GREEN);
        }

        // Cursor indicator: bright amber frame
        if (is_cursor) {
            draw_fill(cx, cy, 13, 1, COL_ACCENT);
            draw_fill(cx, cy + 31, 13, 1, COL_ACCENT);
            draw_fill(cx, cy, 1, 32, COL_ACCENT);
            draw_fill(cx + 12, cy, 1, 32, COL_ACCENT);
        }
    }
}

static void render_gater_grid(unsigned x, unsigned y, unsigned w, unsigned h) {
    if (!ui_band_overlaps(y, h)) return;
    draw_fill(x, y, w, h, COL_BG);
    draw_fill(x, y, w, 1, COL_BORDER);
    draw_fill(x, y + h - 1, w, 1, COL_BORDER);

    for (int step = 0; step < 32; step++) {
        int row = step / 16;
        int col = step % 16;
        unsigned cx = x + 1 + col * 14;
        unsigned cy = (row == 0) ? (y + 4) : (y + 39);

        bool is_active = (step < gater_active_steps);
        bool is_cursor = (step == gater_cursor);
        bool is_playhead = (step == (gater_step & 31)) && (gaterSw_LCD > 0);

        uint8_t vol_lvl = gater_step_vol[step & 31] & 3;
        uint8_t len_lvl = gater_step_len[step & 31] & 3;

        // Base cell
        draw_fill(cx, cy, 13, 31, is_active ? COL_PANEL : COL_BG);
        draw_fill(cx, cy, 13, 1, COL_BORDER);
        draw_fill(cx, cy + 30, 13, 1, COL_BORDER);

        if (is_active) {
            static const unsigned v_heights[4] = {2, 9, 20, 28};
            static const uint16_t v_colors[4] = {COL_DIM, COL_DIM, COL_ACCENT, COL_AMBER};
            unsigned bh = v_heights[vol_lvl];
            uint16_t col_bar = v_colors[vol_lvl];

            static const unsigned g_widths[4] = {3, 6, 9, 13};
            unsigned bw = g_widths[len_lvl];

            draw_fill(cx + 1, cy + 30 - bh, bw, bh, col_bar);

            // TIE bridge: seamlessly connects to next step if next step is ALSO active!
            if (len_lvl == 3 && col < 15 && (step + 1 < gater_active_steps)) {
                uint8_t next_vol = gater_step_vol[(step + 1) & 31] & 3;
                if (next_vol > 0) {
                    draw_fill(cx + 12, cy + 30 - bh, 3, bh, col_bar);
                }
            }
        }

        // Selection Cursor Box
        if (is_cursor) {
            draw_fill(cx - 1, cy - 1, 15, 1, COL_TEXT);
            draw_fill(cx - 1, cy + 31, 15, 1, COL_TEXT);
            draw_fill(cx - 1, cy - 1, 1, 33, COL_TEXT);
            draw_fill(cx + 13, cy - 1, 1, 33, COL_TEXT);
        }

        // Live Playhead Indicator
        if (is_playhead) {
            draw_fill(cx + 5, cy + 1, 3, 29, COL_GREEN);
        }
    }
}

void bpsynth_ui_render(void (*fill_fn)(unsigned x, unsigned y, unsigned w, unsigned h, uint16_t col),
                       void (*text_fn)(unsigned x, unsigned y, const char *s, unsigned scale, uint16_t col, uint16_t bg)) {
    draw_fill = fill_fn;
    raw_draw_text = text_fn;

    uint32_t now = HAL_GetTick();

#ifndef FM1_HOST_TEST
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
        last_gater_step_drawn = gater_step;
        last_arp_anim_ms = now;
        draw_fill(0, 0, 240, 240, COL_BG);
        return;
    }

    /* 1. Clear Screen */
    draw_fill(0, 0, 240, 240, COL_BG);

    /* SAVE / RENAME OVERLAY */
    if (save_dialog_open) {
        draw_fill(8, 16, 224, 208, COL_PANEL);
        draw_fill(8, 16, 224, 2, COL_ACCENT);
        draw_fill(8, 222, 224, 2, COL_ACCENT);
        draw_fill(8, 16, 2, 208, COL_ACCENT);
        draw_fill(230, 16, 2, 208, COL_ACCENT);

        /* 1. Header Title */
        draw_text(52, 20, ">>> PRESET MANAGER <<<", 1, COL_ACCENT, COL_PANEL);

        /* 2. SOURCE & DYNAMIC ACTION BADGE */
        char src_str[24];
        strcpy(src_str, "SOURCE: ");
        strcat(src_str, (activePresetBank == 1) ? "U:" : "P:");
        char snum[8];
        int_to_str(snum, activePresetSlot + 1);
        if (activePresetSlot + 1 < 10) strcat(src_str, "00");
        else if (activePresetSlot + 1 < 100) strcat(src_str, "0");
        strcat(src_str, snum);
        draw_text(16, 38, src_str, 1, COL_TEXT, COL_PANEL);

        bool is_overwrite = (activePresetBank == 1 && save_target_slot == activePresetSlot + 1);
        if (is_overwrite) {
            draw_fill(144, 34, 80, 14, COL_RED);
            draw_text(152, 38, "OVERWRITE", 1, COL_TEXT, COL_RED);
        } else {
            draw_fill(134, 34, 90, 14, COL_ACCENT);
            draw_text(138, 38, "SAVE AS COPY", 1, COL_BG, COL_ACCENT);
        }

        draw_fill(14, 52, 212, 1, COL_BORDER);

        /* 3. NAME INPUT BOX & CATEGORY PILL ON THE RIGHT */
        /* Name Input Box */
        draw_fill(16, 60, 136, 28, COL_PANEL_HI);
        draw_fill(16, 60, 136, 1, COL_BORDER);
        draw_fill(16, 87, 136, 1, COL_BORDER);
        draw_fill(16, 60, 1, 28, COL_BORDER);
        draw_fill(151, 60, 1, 28, COL_BORDER);

        /* Render save_name in Font11x18 */
        draw_text_11x18(22, 65, save_name, COL_TEXT, COL_PANEL_HI);

        /* Blinking Cursor under active character */
        if ((now / 350) % 2 == 0) {
            unsigned cursor_x = 22 + save_cursor * 12;
            draw_fill(cursor_x, 84, 11, 2, COL_AMBER);
        }

        /* Category Pill on Right - Matches Preset Browser format */
        uint16_t cat_col = get_category_color(save_category);
        draw_fill(166, 66, 52, 16, cat_col);
        draw_text(174, 71, cat_abbreviations[save_category], 1, COL_BG, cat_col);

        /* 4. TARGET SLOT & OVERWRITE INSPECTION */
        char target_str[24];
        if (is_overwrite) {
            strcpy(target_str, "SAVE TO  U:");
        } else {
            strcpy(target_str, "COPY TO  U:");
        }
        char tnum[8];
        int_to_str(tnum, save_target_slot);
        if (save_target_slot < 10) strcat(target_str, "00");
        else if (save_target_slot < 100) strcat(target_str, "0");
        strcat(target_str, tnum);
        draw_text_11x18(20, 96, target_str, COL_LAVENDER, COL_PANEL);

        const char *existing_name = user_preset_names[save_target_slot - 1];
        char clean_exist[13];
        strncpy(clean_exist, existing_name, 9);
        clean_exist[9] = '\0';
        int elen = (int)strlen(clean_exist);
        while (elen > 0 && clean_exist[elen - 1] == ' ') clean_exist[--elen] = '\0';

        char warn_str[48];
        bool has_exist = (elen > 0);
        if (has_exist) {
            strcpy(warn_str, "(\"");
            strcat(warn_str, clean_exist);
            strcat(warn_str, "\" WILL BE OVERWRITTEN!)");
        } else {
            strcpy(warn_str, "(EMPTY SLOT - SAFE TO WRITE)");
        }
        unsigned w_len = (unsigned)strlen(warn_str);
        draw_text((240 - w_len * 6) / 2, 120, warn_str, 1, has_exist ? COL_RED : COL_DIM, COL_PANEL);

        draw_fill(14, 136, 212, 1, COL_BORDER);

        /* 5. NAVIGATION / KNOB LEGENDS (Clean 2-Column Grid) */
        draw_text(18, 144, "K1:CHAR   K2:POS", 1, COL_DIM, COL_PANEL);
        draw_text(126, 144, "K3:CAT   K4:SLOT", 1, COL_DIM, COL_PANEL);

        draw_text(18, 160, "ALGO: JUMP +/-10", 1, COL_AMBER, COL_PANEL);
        draw_text(126, 160, "PRESET: +/-1", 1, COL_AMBER, COL_PANEL);

        draw_text(16, 176, "OCT+: UP/LOW CASE", 1, COL_ACCENT, COL_PANEL);
        draw_text(142, 176, "OCT-: #/SYM", 1, COL_ACCENT, COL_PANEL);

        draw_text(18, 194, "[SAVE]: WRITE", 1, COL_GREEN, COL_PANEL);
        draw_text(126, 194, "[HOME]: CANCEL", 1, COL_TEXT, COL_PANEL);

        /* 6. CONFIRM MODAL OVERLAY */
        if (save_confirm_prompt) {
            draw_fill(16, 68, 208, 98, COL_BG);
            draw_fill(16, 68, 208, 2, COL_RED);
            draw_fill(16, 164, 208, 2, COL_RED);
            draw_fill(16, 68, 2, 98, COL_RED);
            draw_fill(222, 68, 2, 98, COL_RED);

            char prompt[32];
            strcpy(prompt, "OVERWRITE USER ");
            char snum_s[8];
            int_to_str(snum_s, save_target_slot);
            if (save_target_slot < 10) strcat(prompt, "00");
            else if (save_target_slot < 100) strcat(prompt, "0");
            strcat(prompt, snum_s);
            strcat(prompt, " ?");

            unsigned p_len = (unsigned)strlen(prompt);
            draw_text(16 + (208 - p_len * 6) / 2, 80, prompt, 1, COL_RED, COL_BG);

            draw_text(16 + (208 - 23 * 6) / 2, 108, "[SAVE] : CONFIRM WRITE", 1, COL_GREEN, COL_BG);
            draw_text(16 + (208 - 15 * 6) / 2, 128, "[HOME] : CANCEL", 1, COL_DIM, COL_BG);
        }
        return;
    }

    /* 2. Top Header */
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

    /* Toast Notification */
    if (now < toast_until && toast_msg) {
        draw_fill(40, 80, 160, 30, COL_GREEN);
        draw_text(50, 90, toast_msg, 1, COL_BG, COL_GREEN);
    }

    /* 3. Page Content */
    if (current_page == BPSYNTH_PAGE_HOME) {
        /* Tab Bar: 2 Tabs (1.PERFORM, 2.BROWSER) */
        draw_fill(10, 28, 220, 16, COL_PANEL);
        draw_fill(10, 44, 220, 1, COL_BORDER);

        const char* htabs[] = {"1.PERFORM", "2.BROWSER"};
        for (int t = 0; t < 2; t++) {
            unsigned tx = 14 + t * 80;
            bool active = (home_tab == t);
            if (active) {
                draw_fill(tx, 30, 74, 14, COL_ACCENT);
                draw_text(tx + 6, 33, htabs[t], 1, COL_BG, COL_ACCENT);
            } else {
                draw_text(tx + 6, 33, htabs[t], 1, COL_DIM, COL_PANEL);
            }
        }

        if (home_tab == 0) {
            /* 1. PERFORM TAB */
            /* Preset Name Hero */
            draw_text(12, 48, psMemCopy, 2, COL_TEXT, COL_BG);

            char cat_badge[24];
            strcpy(cat_badge, "[");
            strcat(cat_badge, category_names[activePresetCategory < CAT_COUNT ? activePresetCategory : CAT_INIT]);
            strcat(cat_badge, "]");
            draw_text(150, 52, cat_badge, 1, COL_AMBER, COL_BG);

            /* Macro Group Ribbon Card */
            draw_fill(10, 72, 220, 52, COL_PANEL);
            draw_fill(10, 72, 220, 1, COL_BORDER);
            draw_fill(10, 123, 220, 1, COL_BORDER);

            draw_text(18, 77, "PERFORMANCE MACRO GROUP:", 1, COL_DIM, COL_PANEL);
            draw_text(18, 90, home_group_names[home_group], 2, COL_AMBER, COL_PANEL);
            draw_text(18, 110, "TURN [ALGO] TO CHANGE MACRO GROUP", 1, COL_ACCENT, COL_PANEL);

            /* Dynamic 4 Sliders based on home_group */
            if (home_group == 0) { /* 1.CORE & MOD */
                draw_slider(6,   135, 54, 40, "CUTOFF", flt_cutoff, 0, 127, false, 0);
                draw_slider(65,  135, 54, 40, "RESO",   flt_reso,   0, 127, false, 0);
                draw_slider(124, 135, 54, 40, "MW 1",   mw1_val,    0, 127, false, get_mw_name(ModWhlSel1_LCD));
                draw_slider(183, 135, 54, 40, "MW 2",   mw2_val,    0, 127, false, get_mw_name(ModWhlSel2_LCD));
            } else if (home_group == 1) { /* 2.AMP ENVELOPE */
                draw_slider(6,   135, 54, 40, "ATTACK",  amp_atk, 0, 127, false, 0);
                draw_slider(65,  135, 54, 40, "DECAY",   amp_dec, 0, 127, false, 0);
                draw_slider(124, 135, 54, 40, "SUSTAIN", amp_sus, 0, 127, false, 0);
                draw_slider(183, 135, 54, 40, "RELEASE", amp_rel, 0, 127, false, 0);
            } else if (home_group == 2) { /* 3.FX & SPACE */
                draw_slider(6,   135, 54, 40, "REV MIX",  ReverbMix_LCD,   0, 127, false, 0);
                draw_slider(65,  135, 54, 40, "REV TIME", ReverbDecay_LCD, 0, 127, false, 0);
                draw_slider(124, 135, 54, 40, "DLY MIX",  DelayMix_LCD,    0, 127, false, 0);
                draw_slider(183, 135, 54, 40, "DLY TIME", DelayTime_LCD,   0, 127, false, 0);
            } else if (home_group == 3) { /* 4.FILTER & TONE */
                draw_slider(6,   135, 54, 40, "CUTOFF",   flt_cutoff, 0, 127, false, 0);
                draw_slider(65,  135, 54, 40, "RESO",     flt_reso,   0, 127, false, 0);
                char feg_tag[12];
                if (flt_eg_depth > 0) {
                    strcpy(feg_tag, "+");
                    char dnum[8];
                    int_to_str(dnum, flt_eg_depth);
                    strcat(feg_tag, dnum);
                } else {
                    int_to_str(feg_tag, flt_eg_depth);
                }
                draw_slider(124, 135, 54, 40, "EG DEP", flt_eg_depth + 63, 0, 126, false, feg_tag);
                draw_slider(183, 135, 54, 40, "KEY TRK", key_trk_dep, 0, 127, false, 0);
            }

            draw_text(8, 200, "PRESETS: SELECT PATCH   SELECT: BANK (P/U)", 1, COL_DIM, COL_BG);
            draw_text(8, 215, "ALGO: MACRO GROUP (1-4)   HOME: PRESET BROWSER", 1, COL_DIM, COL_BG);
        } else {
            /* 2. BROWSER TAB (Single Column of 10 Presets with 17px Row Height) */
            int decade = activePresetSlot / 10;

            /* Render 10 slots in single column (Y=48 to Y=217, 17px pitch) */
            for (int i = 0; i < 10; i++) {
                unsigned bx = 6;
                unsigned by = 48 + i * 17;
                int slot = decade * 10 + i;

                if (slot > 127) {
                    draw_fill(bx, by, 228, 16, COL_PANEL);
                    continue;
                }

                bool is_active = (slot == activePresetSlot);
                const char *s_name = (activePresetBank == 1) ? user_preset_names[slot] : factory_presets[slot].name;
                uint8_t s_cat = (activePresetBank == 1) ? user_preset_categories[slot] : factory_presets[slot].category;
                uint8_t cat_idx = (s_cat < CAT_COUNT) ? s_cat : CAT_INIT;
                uint16_t cat_col = get_category_color(cat_idx);

                /* Fixed-width preset number: "P:001".."P:128" or "U:001".."U:128" */
                char num_str[8];
                strcpy(num_str, (activePresetBank == 1) ? "U:" : "P:");
                if (slot + 1 < 10) {
                    strcat(num_str, "00");
                } else if (slot + 1 < 100) {
                    strcat(num_str, "0");
                }
                char snum_s[8];
                int_to_str(snum_s, slot + 1);
                strcat(num_str, snum_s);

                /* Clean name (up to 12 chars trimmed) */
                char clean_name[14];
                strncpy(clean_name, s_name, 12);
                clean_name[12] = '\0';
                int nlen = (int)strlen(clean_name);
                while (nlen > 0 && clean_name[nlen - 1] == ' ') {
                    clean_name[nlen - 1] = '\0';
                    nlen--;
                }

                if (is_active) {
                    /* Active row background: subtle card fill, NO outline lines striking through characters */
                    draw_fill(bx, by, 228, 16, COL_PANEL_HI);

                    /* Highlight the P/U:# on the left with a compact accent block (ends at bx+42) */
                    draw_fill(bx + 2, by + 1, 40, 14, COL_ACCENT);
                    draw_text_7x10(bx + 3, by + 3, num_str, COL_BG, COL_ACCENT);

                    /* Preset Name in Font11x18 starting at bx+46 (12 chars * 12px pitch = ends at bx+190) */
                    draw_text_11x18(bx + 46, by - 1, clean_name, COL_TEXT, 0);

                    /* Slim 28px Category Pill placed at X=196 (ends at bx+224, giving 6px gap from name) */
                    draw_fill(bx + 196, by + 2, 28, 12, cat_col);
                    draw_text(bx + 198, by + 4, cat_abbreviations[cat_idx], 1, COL_BG, cat_col);
                } else {
                    /* Inactive row background */
                    draw_fill(bx, by, 228, 16, COL_PANEL);

                    /* Inactive P/U:# on the left */
                    draw_text_7x10(bx + 3, by + 3, num_str, COL_DIM, COL_PANEL);

                    /* Preset Name in Font11x18 starting at bx+46 */
                    draw_text_11x18(bx + 46, by - 1, clean_name, 0xd6ba, 0);

                    /* Slim 28px Outlined Category Pill placed at X=196 */
                    draw_fill(bx + 196, by + 2, 28, 12, COL_PANEL);
                    draw_fill(bx + 196, by + 2, 28, 1, cat_col);
                    draw_fill(bx + 196, by + 13, 28, 1, cat_col);
                    draw_fill(bx + 196, by + 2, 1, 12, cat_col);
                    draw_fill(bx + 223, by + 2, 1, 12, cat_col);
                    draw_text(bx + 198, by + 4, cat_abbreviations[cat_idx], 1, cat_col, COL_PANEL);
                }
            }

            /* Slim Footer Status Bar at Y=222 */
            draw_fill(6, 221, 228, 1, COL_BORDER);
            char footer_str[64];
            char v_cut[8], v_res[8], v_mw[8];
            int_to_str(v_cut, flt_cutoff);
            int_to_str(v_res, flt_reso);
            int_to_str(v_mw, mw1_val);
            strcpy(footer_str, "CUT:");
            strcat(footer_str, v_cut);
            strcat(footer_str, " RES:");
            strcat(footer_str, v_res);
            strcat(footer_str, " MW1:");
            strcat(footer_str, v_mw);
            draw_text(8, 226, footer_str, 1, COL_DIM, COL_BG);

            char fcat_str[24];
            strcpy(fcat_str, "[K4:");
            strcat(fcat_str, browser_cat_names[browser_cat_filter]);
            strcat(fcat_str, "]");
            unsigned fcat_len = strlen(fcat_str);
            draw_text(234 - fcat_len * 6, 226, fcat_str, 1, (browser_cat_filter > 0) ? COL_AMBER : COL_DIM, COL_BG);

            /* Floating HUD Popup for K1/K2/K3/K4 adjustments */
            if (now < popup_until && active_popup == POPUP_SLIDER) {
                draw_fill(25, 84, 190, 52, COL_BG);
                draw_fill(25, 84, 190, 2, COL_ACCENT);
                draw_fill(25, 134, 190, 2, COL_ACCENT);
                draw_fill(25, 84, 2, 52, COL_ACCENT);
                draw_fill(213, 84, 2, 52, COL_ACCENT);

                draw_text(35, 90, popup_title, 1, COL_AMBER, COL_BG);

                if (popup_sub && popup_sub[0]) {
                    draw_text(130, 90, popup_sub, 1, COL_ACCENT, COL_BG);
                } else {
                    char val_str[16];
                    char vnum[8];
                    int_to_str(vnum, popup_param_val);
                    strcpy(val_str, "[");
                    strcat(val_str, vnum);
                    strcat(val_str, "]");
                    draw_text(160, 90, val_str, 1, COL_ACCENT, COL_BG);
                }

                /* Graphical Slider Bar */
                draw_fill(35, 110, 170, 14, COL_PANEL);
                int bar_w = (popup_param_val * 168) / 127;
                if (bar_w > 168) bar_w = 168;
                if (bar_w < 0) bar_w = 0;
                draw_fill(36, 111, bar_w, 12, COL_ACCENT);
            }
        }
        return;
    }

    if (current_page == BPSYNTH_PAGE_ENGINE) {
        /* Tab Bar */
        if (engineMode == 1) {
            draw_fill(10, 28, 220, 16, COL_PANEL);
            draw_fill(10, 44, 220, 1, COL_BORDER);
            const char* etabs[] = {"1.OSC", "2.PWM", "3.SYNC", (classic_playMode == 0) ? "4.SUB" : "4.VCO3", "5.MOD"};
            for (int t = 0; t < 5; t++) {
                unsigned tx = 12 + t * 43;
                bool active = (engine_tab == t);
                if (active) {
                    draw_fill(tx, 30, 41, 14, COL_ACCENT);
                    draw_text(tx + 2, 33, etabs[t], 1, COL_BG, COL_ACCENT);
                } else {
                    draw_text(tx + 2, 33, etabs[t], 1, COL_DIM, COL_PANEL);
                }
            }
        } else {
            char tab_info[24];
            int max_tabs = (engineMode == 0) ? 3 : 2;
            char t1[4], t2[4];
            int_to_str(t1, engine_tab + 1);
            int_to_str(t2, max_tabs);
            strcpy(tab_info, "TAB ");
            strcat(tab_info, t1);
            strcat(tab_info, "/");
            strcat(tab_info, t2);
            draw_text(12, 32, tab_info, 1, COL_ACCENT, COL_BG);

            /* Mode indicator next to Tab indicator on Tab 1 */
            if (engine_tab == 1 && engineMode != 2) {
                const char *mode_badge = (pwm_wav > 0) ? "[MANUAL SHAPE]" : ((pwm_depth > 0) ? "[LFO PWM]" : "[EG FOLLOW]");
                uint16_t mode_badge_col = (pwm_wav > 0) ? COL_AMBER : ((pwm_depth > 0) ? COL_ACCENT : COL_LAVENDER);
                draw_text(76, 32, mode_badge, 1, mode_badge_col, COL_BG);
            } else if (engine_tab == 2 && engineMode == 0) {
                const char *v_badge = paraphonic_mode ? "[PARAPHONIC]" : "[POLYPHONIC]";
                uint16_t v_col = paraphonic_mode ? COL_CYAN : COL_GREEN;
                draw_text(76, 32, v_badge, 1, v_col, COL_BG);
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
            /* Engine Overview Hero Graphic in upper zone (y=48..122) */
            if (ui_band_overlaps(48, 75)) {
                draw_fill(12, 48, 216, 75, COL_BG);
                draw_fill(12, 48, 216, 1, COL_BORDER);
                draw_fill(12, 122, 216, 1, COL_BORDER);
                if (engineMode == 1) {
                    int w1 = (classic_playMode == 0) ? poly2_wave1 : mono_wave1;
                    int w2 = (classic_playMode == 0) ? poly2_wave2 : mono_wave2;
                    draw_text_7x10(18, 52, (classic_playMode == 0) ? "CLASSIC 4V POLY" : "CLASSIC 3-OSC MONO", COL_AMBER, 0);
                    render_wave_graphic(18, 66, 96, 50, w1, pwm_wav);
                    render_wave_graphic(126, 66, 96, 50, w2, pwm_wav);
                } else if (engineMode == 0) {
                    draw_text_7x10(18, 52, get_super_wave_name(super_wave), COL_AMBER, 0);
                    render_spread_graphic(18, 66, 204, 50, super_spread);
                } else {
                    draw_text_7x10(18, 52, "4-OP FM SYNTHESIS", COL_AMBER, 0);
                    draw_text_11x18(24, 72, get_fm_template_name(fm_template), COL_ACCENT, 0);
                    draw_text(24, 98, "SELECT: CHANGE ENGINE   ALGO: TABS", 1, COL_DIM, 0);
                }
            }
        }
        {
            /* Parameter Sliders depending on Engine and Tab */
            if (engineMode == 1) { /* CLASSIC MODE (POLY / MONO) */
                if (engine_tab == 0) { /* 1.OSC */
                    int w1 = (classic_playMode == 0) ? poly2_wave1 : mono_wave1;
                    int w2 = (classic_playMode == 0) ? poly2_wave2 : mono_wave2;
                    int det = (classic_playMode == 0) ? poly2_detune : mono_detune;
                    draw_slider(6,   55, 54, 40, "OSC 1", w1, 0, 4, false, get_wave_name(w1));
                    draw_slider(65,  55, 54, 40, "OSC 2", w2, 0, 4, false, get_wave_name(w2));
                    draw_slider(124, 55, 54, 40, "DETUNE", det, 0, 127, false, 0);
                    draw_slider(183, 55, 54, 40, "GLIDE", portamento, 0, 127, false, 0);
                } else if (engine_tab == 1) { /* 2.PWM */
                    bool has_p = false, has_w = false;
                    get_engine_pwm_targets(&has_p, &has_w);
                    bool no_pulse = (!has_p && !has_w);
                    bool eg_follow = (pwm_wav == 0 && pwm_depth == 0);
                    bool manual = (pwm_wav > 0);
                    draw_slider(6,   55, 54, 40, "PW SHP", pwm_wav, 0, 127, no_pulse, no_pulse ? "NO PULSE" : 0);
                    draw_slider(65,  55, 54, 40, "PW DP", pwm_depth, 0, 127, no_pulse || manual, manual ? "MANUAL" : (eg_follow ? "EG MOD" : 0));
                    draw_slider(124, 55, 54, 40, "PW RAT", pwm_rate, 0, 127, no_pulse || manual || eg_follow, (manual || eg_follow) ? "OFF" : 0);
                    draw_mode_card(183, 55, 54, 40, "PW PHASE", pwm_phase_names[pwm_phase_mode % 5], (pwm_phase_mode > 0) ? COL_AMBER : COL_DIM);
                } else if (engine_tab == 2) { /* 3.SYNC */
                    if (classic_playMode == 0) {
                        draw_slider(6,   55, 54, 40, "OSC1 T", poly2_off1, -24, 24, false, 0);
                        draw_slider(65,  55, 54, 40, "OSC2 T", poly2_off2, -24, 24, false, 0);
                    } else {
                        int st1 = (mono_tune1 >= 0) ? ((mono_tune1 * 24 + 31) / 63) : -(((-mono_tune1) * 24 + 31) / 63);
                        int st2 = (mono_tune2 >= 0) ? ((mono_tune2 * 24 + 31) / 63) : -(((-mono_tune2) * 24 + 31) / 63);
                        draw_slider(6,   55, 54, 40, "OSC1 T", st1, -24, 24, false, 0);
                        draw_slider(65,  55, 54, 40, "OSC2 T", st2, -24, 24, false, 0);
                    }
                    draw_slider(124, 55, 54, 40, "SYNC", mono_sync, 0, 1, false, mono_sync ? "ON" : "OFF");
                    draw_slider(183, 55, 54, 40, "SYNC EG", mono_pdp + 63, 0, 126, !mono_sync, !mono_sync ? "OFF" : 0);
                } else if (engine_tab == 3) { /* 4.SUB / VCO3 & VOICE MODE */
                    if (classic_playMode == 0) {
                        draw_slider(6,   55, 54, 40, "SUB VOL", sub_vol, 0, 127, false, (sub_vol == 0) ? "OFF" : 0);
                        draw_mode_card(65, 55, 54, 40, "SUB WAVE", sub_wave_names[sub_wave % 2], (sub_vol > 0) ? COL_ACCENT : COL_DIM);
                        if (paraphonic_mode == 1) {
                            draw_mode_card(124, 55, 54, 40, "RETRIG", legato ? "LEGATO" : "MULTI", legato ? COL_AMBER : COL_ACCENT);
                            draw_mode_card(183, 55, 54, 40, "VOICE", "PARA (6)", COL_CYAN);
                        } else {
                            draw_mode_card(124, 55, 54, 40, "SUB OCT", sub_oct_names[sub_oct % 2], (sub_vol > 0) ? COL_CYAN : COL_DIM);
                            draw_mode_card(183, 55, 54, 40, "VOICE", "POLY (4)", COL_GREEN);
                        }
                    } else {
                        int st1 = (mono_tune1 >= 0) ? ((mono_tune1 * 24 + 31) / 63) : -(((-mono_tune1) * 24 + 31) / 63);
                        int st2 = (mono_tune2 >= 0) ? ((mono_tune2 * 24 + 31) / 63) : -(((-mono_tune2) * 24 + 31) / 63);
                        draw_slider(6,   55, 54, 40, "OSC 3", mono_wave3, 0, 4, false, get_wave_name(mono_wave3));
                        draw_slider(65,  55, 54, 40, "OSC1 T", st1, -24, 24, false, 0);
                        draw_slider(124, 55, 54, 40, "OSC2 T", st2, -24, 24, false, 0);
                        draw_mode_card(183, 55, 54, 40, "VOICE", "MONO (1)", COL_AMBER);
                    }
                } else if (engine_tab == 4) { /* 5.MOD / DRIFT */
                    draw_slider(6,   55, 54, 40, "CR-FM", fm_depth, 0, 127, false, (fm_depth == 0) ? "OFF" : 0);
                    draw_slider(65,  55, 54, 40, "FM EG", fm_env_mod + 63, 0, 126, false, 0);
                    draw_slider(124, 55, 54, 40, "DRIFT", analog_drift, 0, 127, false, (analog_drift == 0) ? "OFF" : 0);
                    int det = (classic_playMode == 0) ? poly2_detune : mono_detune;
                    draw_slider(183, 55, 54, 40, "DETUNE", det, 0, 127, false, 0);
                }

            } else if (engineMode == 0) { /* SUPER OSC */
                if (engine_tab == 0) {
                    draw_slider(6,   55, 54, 40, "WAVE", super_wave, 0, 2, false, get_super_wave_name(super_wave));
                    draw_slider(65,  55, 54, 40, "DETUNE", super_spread, 0, 127, false, 0);
                    draw_slider(124, 55, 54, 40, "GLIDE", portamento, 0, 127, false, 0);
                    int osc_cnt = get_super_osc_count();
                    const char* osc_str = (osc_cnt == 3) ? "3 OSC" : ((osc_cnt == 4) ? "4 OSC" : "5 OSC");
                    draw_slider(183, 55, 54, 40, "OSCS", super_stereo_width, 0, 127, false, osc_str);
                } else if (engine_tab == 1) {
                    bool has_p = false, has_w = false;
                    get_engine_pwm_targets(&has_p, &has_w);
                    bool no_pulse = (!has_p && !has_w);
                    bool eg_follow = (pwm_wav == 0 && pwm_depth == 0);
                    bool manual = (pwm_wav > 0);
                    draw_slider(6,   55, 54, 40, "PW SHP", pwm_wav, 0, 127, no_pulse, no_pulse ? "NO PULSE" : 0);
                    draw_slider(65,  55, 54, 40, "PW DP", pwm_depth, 0, 127, no_pulse || manual, manual ? "MANUAL" : (eg_follow ? "EG MOD" : 0));
                    draw_slider(124, 55, 54, 40, "PW RAT", pwm_rate, 0, 127, no_pulse || manual || eg_follow, (manual || eg_follow) ? "OFF" : 0);
                    draw_mode_card(183, 55, 54, 40, "PW MODE", manual ? "SHAPE" : (eg_follow ? "EG FOLW" : "PWM LFO"), manual ? COL_AMBER : (eg_follow ? COL_LAVENDER : COL_ACCENT));
                } else if (engine_tab == 2) {
                    draw_slider(6,   55, 54, 40, "GLIDE", portamento, 0, 127, false, 0);
                    draw_mode_card(65,  55, 54, 40, "RETRIG", legato ? "LEGATO" : "MULTI", legato ? COL_AMBER : COL_ACCENT);
                    draw_slider(124, 55, 54, 40, "---", 0, 0, 0, true, "UNUSED");
                    draw_mode_card(183, 55, 54, 40, "VOICE", paraphonic_mode ? "PARA (6)" : "POLY (6)", paraphonic_mode ? COL_CYAN : COL_GREEN);
                }
            } else if (engineMode == 2) { /* 4-OP FM */
                if (engine_tab == 0) {
                    draw_slider(6,   55, 54, 40, "TEMPL", fm_template, 0, 5, false, get_fm_template_name(fm_template));
                    draw_slider(65,  55, 54, 40, "INDEX", fm_index, 0, 127, false, 0);
                    draw_slider(124, 55, 54, 40, "ENV DP", fm_envdep + 63, 0, 126, false, 0);
                    draw_slider(183, 55, 54, 40, "FDBK", fm_feedback, 0, 127, false, 0);
                } else if (engine_tab == 1) {
                    draw_slider(6,   55, 54, 40, "RATIO", fm_ratio + 63, 0, 126, false, 0);
                    draw_slider(65,  55, 54, 40, "GLIDE", portamento, 0, 127, false, 0);
                    draw_mode_card(124, 55, 54, 40, "RETRIG", legato ? "LEGATO" : "MULTI", legato ? COL_AMBER : COL_ACCENT);
                    draw_mode_card(183, 55, 54, 40, "VOICE", paraphonic_mode ? "PARA (4)" : "POLY (4)", paraphonic_mode ? COL_CYAN : COL_GREEN);
                }
            }
        }

        if (engineMode == 1) {
            if (engine_tab == 3) {
                draw_text(8, 200, "K1-K3: SUB/RETRIG   K4: VOICE (POLY/PARA/MONO)", 1, COL_ACCENT, COL_BG);
            } else {
                draw_text(8, 200, "SELECT: ENGINE TYPE   ALGORITHM: TABS", 1, COL_DIM, COL_BG);
            }
        } else if (engineMode == 0) {
            if (engine_tab == 2) {
                draw_text(8, 200, "K1: GLIDE  K2: RETRIG   K4: VOICE (POLY/PARA)", 1, COL_ACCENT, COL_BG);
            } else {
                draw_text(8, 200, "SELECT: ENGINE TYPE   ALGORITHM: TABS", 1, COL_DIM, COL_BG);
            }
        } else if (engineMode == 2) {
            if (engine_tab == 1) {
                draw_text(8, 200, "K1: RATIO  K2: GLIDE  K3: RETRIG  K4: VOICE", 1, COL_ACCENT, COL_BG);
            } else {
                draw_text(8, 200, "SELECT: ENGINE TYPE   ALGORITHM: TABS", 1, COL_DIM, COL_BG);
            }
        }
        draw_text(8, 215, "TAP [EDIT] TO FLIP TABS   [HOME]: EXIT", 1, COL_DIM, COL_BG);
    }

    if (current_page == BPSYNTH_PAGE_FILTER) {
        /* Tab Bar: 5 Tabs (FLT1, FLT2, DRIVE, KEY TRK, EG) */
        draw_fill(10, 28, 220, 16, COL_PANEL);
        draw_fill(10, 44, 220, 1, COL_BORDER);

        const char* ftabs[] = {"1.FLT1", "2.FLT2", "3.DRV", "4.KTRK", "5.EG"};
        for (int t = 0; t < 5; t++) {
            unsigned tx = 12 + t * 43;
            bool active = (filter_tab == t);
            if (active) {
                draw_fill(tx, 30, 41, 14, COL_ACCENT);
                draw_text(tx + 2, 33, ftabs[t], 1, COL_BG, COL_ACCENT);
            } else {
                draw_text(tx + 2, 33, ftabs[t], 1, COL_DIM, COL_PANEL);
            }
        }

        /* Hero Graphic */
        if (filter_tab == 0) {
            render_filter_curve(12, 50, 216, 75, flt_type, flt_cutoff, flt_reso);
            /* Type Tag Badge */
            char type_badge[24];
            strcpy(type_badge, "FLT1: ");
            strcat(type_badge, flt_types[flt_type]);
            draw_text(18, 54, type_badge, 1, COL_AMBER, COL_BG);

            /* Routing & Link Status Badge */
            char rt_badge[32];
            strcpy(rt_badge, flt_routings[flt_routing]);
            if (flt_link) strcat(rt_badge, " [LINK]");
            if (paraphonic_mode) strcat(rt_badge, " [PARA]");
            draw_text(130, 54, rt_badge, 1, COL_ACCENT, COL_BG);

            /* Sliders */
            draw_slider(6,   135, 54, 40, "CUTOFF", flt_cutoff, 0, 127, false, 0);
            draw_slider(65,  135, 54, 40, "RESO",   flt_reso,   0, 127, false, 0);
            char eg_tag[12];
            if (flt_eg_depth > 0) {
                strcpy(eg_tag, "+");
                char dnum[8];
                int_to_str(dnum, flt_eg_depth);
                strcat(eg_tag, dnum);
            } else {
                int_to_str(eg_tag, flt_eg_depth);
            }
            draw_slider(124, 135, 54, 40, "EG DEP", flt_eg_depth + 63, 0, 126, false, eg_tag);
            draw_slider(183, 135, 54, 40, "LINK", flt_link, 0, 1, false, flt_link ? "ON" : "OFF");

            draw_text(8, 200, "SELECT: FLT1 TYPE   ALGO: TABS (1-5)", 1, COL_DIM, COL_BG);
            draw_text(8, 215, "K1:CUTOFF  K2:RESO  K3:EG DEP  K4:LINK", 1, COL_DIM, COL_BG);
        } else if (filter_tab == 1) {
            render_filter2_curve(12, 50, 216, 75, flt2_type, flt2_cutoff, flt2_reso);
            /* Type Tag Badge */
            char type_badge[24];
            strcpy(type_badge, "FLT2: ");
            strcat(type_badge, flt2_types[flt2_type]);
            draw_text(18, 54, type_badge, 1, COL_AMBER, COL_BG);

            /* Route Badge */
            char rt_badge[24];
            strcpy(rt_badge, "ROUTE: ");
            strcat(rt_badge, flt_routings[flt_routing]);
            draw_text(140, 54, rt_badge, 1, COL_ACCENT, COL_BG);

            /* Sliders */
            const char* cut_label = flt_link ? "SPREAD" : "CUTOFF 2";
            draw_slider(6,   135, 54, 40, cut_label, flt2_cutoff, 0, 127, false, 0);
            draw_slider(65,  135, 54, 40, "RESO 2",  flt2_reso,   0, 127, false, 0);
            draw_slider(124, 135, 54, 40, "TYPE",    flt2_type,   0, 4,   false, flt2_types[flt2_type]);
            draw_slider(183, 135, 54, 40, "ROUTING", flt_routing, 0, 1,   false, flt_routings[flt_routing]);

            draw_text(8, 200, "SELECT: FLT2 TYPE   ALGO: TABS (1-5)", 1, COL_DIM, COL_BG);
            draw_text(8, 215, "K1:CUT2/SPRD  K2:RESO2  K3:TYPE  K4:ROUTE", 1, COL_DIM, COL_BG);
        } else if (filter_tab == 2) {
            render_drive_curve(12, 50, 216, 75, drive_curve, drive_amt);
            /* Curve Badge */
            char crv_badge[24];
            strcpy(crv_badge, "DRV: ");
            strcat(crv_badge, drive_curves[drive_curve]);
            draw_text(18, 54, crv_badge, 1, COL_AMBER, COL_BG);

            /* FM Info Badge */
            char fm_badge[24];
            if (flt_fm_amt == 0) {
                strcpy(fm_badge, "FM: OFF");
            } else {
                strcpy(fm_badge, "FM: ");
                strcat(fm_badge, flt_fm_sources[flt_fm_src]);
            }
            draw_text(130, 54, fm_badge, 1, (flt_fm_amt > 0) ? COL_ACCENT : COL_DIM, COL_BG);

            /* Sliders */
            draw_slider(6,   135, 54, 40, "DRIVE",   drive_amt,   0, 127, false, 0);
            draw_slider(65,  135, 54, 40, "CURVE",   drive_curve, 0, 4,   false, drive_curves[drive_curve]);
            draw_slider(124, 135, 54, 40, "FLT FM",  flt_fm_amt,  0, 127, false, 0);
            draw_slider(183, 135, 54, 40, "FM SRC",  flt_fm_src,  0, 3,   false, flt_fm_sources[flt_fm_src]);

            draw_text(8, 200, "SELECT: DRIVE & FM SRC   ALGO: TABS (1-5)", 1, COL_DIM, COL_BG);
            draw_text(8, 215, "K1:DRIVE  K2:CURVE  K3:FLT FM  K4:FM SRC", 1, COL_DIM, COL_BG);
        } else if (filter_tab == 3) {
            render_key_track_graphic(12, 50, 216, 75, key_trk_sw, key_trk_dep, key_trk_exp);

            /* Sliders */
            draw_slider(6,   135, 54, 40, "TRACK", key_trk_sw, 0, 1, false, key_trk_sw ? "ON" : "OFF");
            draw_slider(65,  135, 54, 40, "DEPTH", key_trk_dep, 0, 127, !key_trk_sw, 0);
            int curve_val = (int)key_trk_exp - 64;
            char c_tag[12];
            if (curve_val > 0) {
                strcpy(c_tag, "+");
                char cnum[8];
                int_to_str(cnum, curve_val);
                strcat(c_tag, cnum);
            } else {
                int_to_str(c_tag, curve_val);
            }
            draw_slider(124, 135, 54, 40, "CURVE", key_trk_exp, 0, 128, !key_trk_sw, c_tag);
            draw_slider(183, 135, 54, 40, "CUTOFF", flt_cutoff, 0, 127, false, 0);

            draw_text(8, 200, "SELECT: TRACK ON/OFF   ALGO: TABS (1-5)", 1, COL_DIM, COL_BG);
            draw_text(8, 215, "K1:TRACK  K2:DEPTH  K3:CURVE (-64..+64)  K4:CUTOFF", 1, COL_DIM, COL_BG);
        } else if (filter_tab == 4) {
            const char* eg_title = paraphonic_mode ? (legato ? "EG (PARA LEG):" : "EG (PARA RET):") : "EG Depth:";
            render_adsr_graphic(12, 50, 216, 75, eg_title, flt_atk, flt_dec, flt_sus, flt_rel, flt_eg_depth, 0);

            /* Sliders */
            draw_slider(6,   135, 54, 40, "ATTACK",  flt_atk, 0, 127, false, 0);
            draw_slider(65,  135, 54, 40, "DECAY",   flt_dec, 0, 127, false, 0);
            draw_slider(124, 135, 54, 40, "SUSTAIN", flt_sus, 0, 127, false, 0);
            draw_slider(183, 135, 54, 40, "RELEASE", flt_rel, 0, 127, false, 0);

            draw_text(8, 200, "SELECT: EG DEPTH (-63..+63)   ALGO: TABS (1-5)", 1, COL_DIM, COL_BG);
            draw_text(8, 215, "K1:ATTACK  K2:DECAY  K3:SUSTAIN  K4:RELEASE", 1, COL_DIM, COL_BG);
        }
        return;
    }

    if (current_page == BPSYNTH_PAGE_ENV) {
        /* Tab Bar: 3 Tabs (1.AMP EG, 2.FILTER EG, 3.PITCH EG) */
        draw_fill(10, 28, 220, 16, COL_PANEL);
        draw_fill(10, 44, 220, 1, COL_BORDER);

        const char* etabs[] = {"1.AMP EG", "2.FILTER EG", "3.PITCH EG"};
        for (int t = 0; t < 3; t++) {
            unsigned tx = 14 + t * 74;
            bool active = (env_tab == t);
            if (active) {
                draw_fill(tx, 30, 68, 14, COL_ACCENT);
                draw_text(tx + 6, 33, etabs[t], 1, COL_BG, COL_ACCENT);
            } else {
                draw_text(tx + 6, 33, etabs[t], 1, COL_DIM, COL_PANEL);
            }
        }

        if (env_tab == 0) {
            /* AMP EG Hero */
            char vel_badge[32];
            strcpy(vel_badge, "[V:");
            char vnum[8];
            int_to_str(vnum, amp_velocity);
            strcat(vel_badge, vnum);
            strcat(vel_badge, "] ");
            strcat(vel_badge, legato ? "[LEGATO]" : "[RETRIG]");
            render_adsr_graphic(12, 50, 216, 75, "Velocity:", amp_atk, amp_dec, amp_sus, amp_rel, 63, vel_badge);

            /* Sliders */
            draw_slider(6,   135, 54, 40, "ATTACK",  amp_atk, 0, 127, false, 0);
            draw_slider(65,  135, 54, 40, "DECAY",   amp_dec, 0, 127, false, 0);
            draw_slider(124, 135, 54, 40, "SUSTAIN", amp_sus, 0, 127, false, 0);
            draw_slider(183, 135, 54, 40, "RELEASE", amp_rel, 0, 127, false, 0);

            draw_text(8, 200, "SELECT: VELOCITY (0..127)   ALGO: TABS (1-3)", 1, COL_DIM, COL_BG);
            draw_text(8, 215, "K1:ATTACK  K2:DECAY  K3:SUSTAIN  K4:RELEASE", 1, COL_DIM, COL_BG);
        } else if (env_tab == 1) {
            /* FILTER EG Hero (with Inversion) */
            const char* feg_title = paraphonic_mode ? (legato ? "EG (PARA LEG):" : "EG (PARA RET):") : "EG Depth:";
            render_adsr_graphic(12, 50, 216, 75, feg_title, flt_atk, flt_dec, flt_sus, flt_rel, flt_eg_depth, 0);

            /* Sliders */
            draw_slider(6,   135, 54, 40, "ATTACK",  flt_atk, 0, 127, false, 0);
            draw_slider(65,  135, 54, 40, "DECAY",   flt_dec, 0, 127, false, 0);
            draw_slider(124, 135, 54, 40, "SUSTAIN", flt_sus, 0, 127, false, 0);
            draw_slider(183, 135, 54, 40, "RELEASE", flt_rel, 0, 127, false, 0);

            draw_text(8, 200, "SELECT: EG DEPTH (-63..+63)   ALGO: TABS (1-3)", 1, COL_DIM, COL_BG);
            draw_text(8, 215, "K1:ATTACK  K2:DECAY  K3:SUSTAIN  K4:RELEASE", 1, COL_DIM, COL_BG);
        } else if (env_tab == 2) {
            /* PITCH EG Hero (with Inversion) */
            render_pitch_eg_graphic(12, 50, 216, 75, pitch_atk, pitch_dec, pitch_sus, pitch_pdp, pitch_bend_range);

            /* Sliders */
            char pdp_tag[12];
            if (pitch_pdp > 0) {
                strcpy(pdp_tag, "+");
                char num[8];
                int_to_str(num, pitch_pdp);
                strcat(pdp_tag, num);
            } else {
                int_to_str(pdp_tag, pitch_pdp);
            }
            draw_slider(6,   135, 54, 40, "ATTACK",  pitch_atk, 0, 127, false, 0);
            draw_slider(65,  135, 54, 40, "DECAY",   pitch_dec, 0, 127, false, 0);
            draw_slider(124, 135, 54, 40, "SUSTAIN", pitch_sus, 0, 127, false, 0);
            draw_slider(183, 135, 54, 40, "DEPTH",   pitch_pdp + 63, 0, 126, false, pdp_tag);

            draw_text(8, 200, "SELECT: BEND RANGE (1..24st)   ALGO: TABS (1-3)", 1, COL_DIM, COL_BG);
            draw_text(8, 215, "K1:ATTACK  K2:DECAY  K3:SUSTAIN  K4:DEPTH", 1, COL_DIM, COL_BG);
        }
        return;
    }

    if (current_page == BPSYNTH_PAGE_LFO) {
        /* Tab Bar: 3 Tabs (1.FILTER LFO, 2.TREMOLO, 3.VIBRATO) */
        draw_fill(10, 28, 220, 16, COL_PANEL);
        draw_fill(10, 44, 220, 1, COL_BORDER);

        const char* ltabs[] = {"1.FLT LFO", "2.TREMOLO", "3.VIBRATO"};
        for (int t = 0; t < 3; t++) {
            unsigned tx = 14 + t * 74;
            bool active = (lfo_tab == t);
            if (active) {
                draw_fill(tx, 30, 68, 14, COL_ACCENT);
                draw_text(tx + 4, 33, ltabs[t], 1, COL_BG, COL_ACCENT);
            } else {
                draw_text(tx + 4, 33, ltabs[t], 1, COL_DIM, COL_PANEL);
            }
        }

        if (lfo_tab == 0) { /* FILTER LFO */
            if (lfo_subtab == 0) {
                render_lfo_wave_graphic(12, 50, 216, 75, "VCF LFO", flt_lfo_wave, flt_lfo_speed, flt_lfo_depth);
                draw_slider(6,   135, 54, 40, "WAVE",  flt_lfo_wave, 0, 5, false, lfo_wave_names[flt_lfo_wave % 6]);
                draw_slider(65,  135, 54, 40, "SPEED", flt_lfo_speed, 0, 127, false, 0);
                draw_slider(124, 135, 54, 40, "DEPTH", flt_lfo_depth, 0, 127, false, 0);
                draw_slider(183, 135, 54, 40, "CUTOFF", flt_cutoff, 0, 127, false, 0);

                draw_text(8, 200, "SELECT: WAVE   ALGO: TABS   TAP [LFO]: ASR ENV", 1, COL_DIM, COL_BG);
                draw_text(8, 215, "K1:WAVE  K2:SPEED  K3:DEPTH  K4:CUTOFF", 1, COL_DIM, COL_BG);
            } else {
                render_asr_graphic(12, 50, 216, 75, "VCF LFO", flt_lfo_atk, flt_lfo_sus, flt_lfo_rel, flt_lfo_inv, flt_lfo_des, flt_lfo_des_names[flt_lfo_des]);
                draw_slider(6,   135, 54, 40, "ATTACK",  flt_lfo_atk, 0, 127, false, 0);
                draw_slider(65,  135, 54, 40, "SUSTAIN", flt_lfo_sus, 0, 127, false, 0);
                draw_slider(124, 135, 54, 40, "RELEASE", flt_lfo_rel, 0, 127, false, 0);
                draw_slider(183, 135, 54, 40, "DEST",    flt_lfo_des, 0, 2, false, flt_lfo_des_names[flt_lfo_des]);

                draw_text(8, 200, "SELECT: INVERT (CW:ON CCW:OFF)   TAP [LFO]: CORE", 1, COL_DIM, COL_BG);
                draw_text(8, 215, "K1:ATTACK  K2:SUSTAIN  K3:RELEASE  K4:DEST", 1, COL_DIM, COL_BG);
            }
        } else if (lfo_tab == 1) { /* TREMOLO */
            if (lfo_subtab == 0) {
                render_lfo_wave_graphic(12, 50, 216, 75, "TREMOLO", amp_lfo_wave, amp_lfo_rate, amp_lfo_depth);
                draw_slider(6,   135, 54, 40, "WAVE",  amp_lfo_wave, 0, 5, false, lfo_wave_names[amp_lfo_wave % 6]);
                draw_slider(65,  135, 54, 40, "SPEED", amp_lfo_rate, 0, 127, false, 0);
                draw_slider(124, 135, 54, 40, "DEPTH", amp_lfo_depth, 0, 127, false, 0);
                draw_slider(183, 135, 54, 40, "VOLUME", amp_volume, 0, 127, false, 0);

                draw_text(8, 200, "SELECT: WAVE   ALGO: TABS   TAP [LFO]: ASR ENV", 1, COL_DIM, COL_BG);
                draw_text(8, 215, "K1:WAVE  K2:SPEED  K3:DEPTH  K4:VOLUME", 1, COL_DIM, COL_BG);
            } else {
                render_asr_graphic(12, 50, 216, 75, "TREMOLO", trem_atk, trem_sus, trem_rel, trem_inv, trem_des, trem_des_names[trem_des]);
                draw_slider(6,   135, 54, 40, "ATTACK",  trem_atk, 0, 127, false, 0);
                draw_slider(65,  135, 54, 40, "SUSTAIN", trem_sus, 0, 127, false, 0);
                draw_slider(124, 135, 54, 40, "RELEASE", trem_rel, 0, 127, false, 0);
                draw_slider(183, 135, 54, 40, "DEST",    trem_des, 0, 2, false, trem_des_names[trem_des]);

                draw_text(8, 200, "SELECT: INVERT (CW:ON CCW:OFF)   TAP [LFO]: CORE", 1, COL_DIM, COL_BG);
                draw_text(8, 215, "K1:ATTACK  K2:SUSTAIN  K3:RELEASE  K4:DEST", 1, COL_DIM, COL_BG);
            }
        } else if (lfo_tab == 2) { /* VIBRATO */
            if (lfo_subtab == 0) {
                render_lfo_wave_graphic(12, 50, 216, 75, "VIBRATO", vibr_wave, vibr_speed, vibr_depth);
                draw_slider(6,   135, 54, 40, "WAVE",  vibr_wave, 0, 5, false, lfo_wave_names[vibr_wave % 6]);
                draw_slider(65,  135, 54, 40, "SPEED", vibr_speed, 0, 127, false, 0);
                draw_slider(124, 135, 54, 40, "DEPTH", vibr_depth, 0, 127, false, 0);
                draw_slider(183, 135, 54, 40, "BEND RG", pitch_bend_range, 1, 24, false, 0);

                draw_text(8, 200, "SELECT: WAVE   ALGO: TABS   TAP [LFO]: ASR ENV", 1, COL_DIM, COL_BG);
                draw_text(8, 215, "K1:WAVE  K2:SPEED  K3:DEPTH  K4:BEND RG", 1, COL_DIM, COL_BG);
            } else {
                render_asr_graphic(12, 50, 216, 75, "VIBRATO", vibr_atk, vibr_sus, vibr_rel, vibr_inv, vibr_des, vibr_des_names[vibr_des]);
                draw_slider(6,   135, 54, 40, "ATTACK",  vibr_atk, 0, 127, false, 0);
                draw_slider(65,  135, 54, 40, "SUSTAIN", vibr_sus, 0, 127, false, 0);
                draw_slider(124, 135, 54, 40, "RELEASE", vibr_rel, 0, 127, false, 0);
                draw_slider(183, 135, 54, 40, "DEST",    vibr_des, 0, 2, false, vibr_des_names[vibr_des]);

                draw_text(8, 200, "SELECT: INVERT (CW:ON CCW:OFF)   TAP [LFO]: CORE", 1, COL_DIM, COL_BG);
                draw_text(8, 215, "K1:ATTACK  K2:SUSTAIN  K3:RELEASE  K4:DEST", 1, COL_DIM, COL_BG);
            }
        }

        /* Subtab Indicator Badge on Hero Header */
        if (lfo_subtab == 0) {
            draw_fill(72, 52, 58, 11, COL_ACCENT);
            draw_text(76, 54, "[A: CORE]", 1, COL_BG, COL_ACCENT);
        } else {
            draw_fill(70, 52, 74, 11, COL_AMBER);
            draw_text(74, 54, "[B: ASR ENV]", 1, COL_BG, COL_AMBER);
        }
        return;
    }

    if (current_page == BPSYNTH_PAGE_FX) {
        /* Tab Bar: 6 Tabs (1.DLY, 2.REV, 3.CHO, 4.PHS, 5.RNG, 6.PAN) */
        draw_fill(10, 28, 220, 16, COL_PANEL);
        draw_fill(10, 44, 220, 1, COL_BORDER);

        const char *fxtabs[] = {"1.DLY", "2.REV", "3.CHO", "4.PHS", "5.RNG", "6.PAN"};
        uint8_t fx_switches[] = {DelaySw_LCD, ReverbSw_LCD, ChorusSw_LCD, PhaserSw_LCD, RingModSw_LCD, (PanMode_LCD > 0) ? 1 : 0};

        for (int t = 0; t < 6; t++) {
            unsigned tx = 11 + t * 36;
            bool active = (fx_tab == t);
            if (active) {
                draw_fill(tx, 30, 35, 14, COL_ACCENT);
                draw_text(tx + 2, 33, fxtabs[t], 1, COL_BG, COL_ACCENT);
            } else {
                draw_text(tx + 2, 33, fxtabs[t], 1, COL_DIM, COL_PANEL);
            }
            /* Active ON indicator dot */
            if (fx_switches[t]) {
                draw_fill(tx + 31, 31, 3, 2, active ? COL_BG : COL_GREEN);
            }
        }

        /* Hero Graphic Area */
        if (fx_tab == 0) {
            render_delay_graphic(12, 50, 216, 75);
            draw_slider(6,   135, 54, 40, "MODE", DelayMode_LCD, 0, 5, false, delay_mode_names[DelayMode_LCD % 6]);
            draw_slider(65,  135, 54, 40, "TIME", DelayTime_LCD, 0, 127, false, 0);
            draw_slider(124, 135, 54, 40, "FEEDBK", DelayFb_LCD, 0, 127, false, 0);
            if (DelayMode_LCD < 3) {
                draw_slider(183, 135, 54, 40, "XPAND", DelayXpand_LCD, 0, 127, false, 0);
            } else {
                draw_slider(183, 135, 54, 40, "WOW", DelayWow_LCD, 0, 127, false, 0);
            }
            draw_text(8, 200, "SELECT: ON/OFF    ALGO: WET MIX (0-127)", 1, COL_DIM, COL_BG);
            draw_text(8, 215, "K1:MODE K2:TIME K3:FEEDBK K4:XPAND/WOW", 1, COL_DIM, COL_BG);
        } else if (fx_tab == 1) {
            render_reverb_graphic(12, 50, 216, 75);
            draw_slider(6,   135, 54, 40, "MODE",  ReverbMode_LCD, 0, 5, false, reverb_mode_names[ReverbMode_LCD % 6]);
            draw_slider(65,  135, 54, 40, "DECAY", ReverbDecay_LCD, 0, 127, false, 0);
            draw_slider(124, 135, 54, 40, "DAMP",  ReverbDamp_LCD, 0, 127, false, 0);
            const char *verb_sizes[] = {"TIGHT", "MEDIUM", "PLATE", "SPRING", "SHIMMER", "SPACE"};
            draw_slider(183, 135, 54, 40, "SPACE", ReverbMode_LCD, 0, 5, false, verb_sizes[ReverbMode_LCD % 6]);
            draw_text(8, 200, "SELECT: ON/OFF    ALGO: WET MIX (0-127)", 1, COL_DIM, COL_BG);
            draw_text(8, 215, "K1:MODE  K2:DECAY  K3:DAMP  K4:SPACE", 1, COL_DIM, COL_BG);
        } else if (fx_tab == 2) {
            render_chorus_graphic(12, 50, 216, 75);
            draw_slider(6,   135, 54, 40, "RATE",  ChorusRate_LCD, 0, 127, false, 0);
            draw_slider(65,  135, 54, 40, "DEPTH", ChorusDepth_LCD, 0, 127, false, 0);
            draw_slider(124, 135, 54, 40, "SPREAD", 100, 0, 127, false, "WIDE");
            draw_slider(183, 135, 54, 40, "VOICES", 2, 0, 2, false, "DUAL");
            draw_text(8, 200, "SELECT: ON/OFF    ALGO: WET MIX (0-127)", 1, COL_DIM, COL_BG);
            draw_text(8, 215, "K1:RATE  K2:DEPTH  K3:SPREAD  K4:VOICES", 1, COL_DIM, COL_BG);
        } else if (fx_tab == 3) {
            render_phaser_graphic(12, 50, 216, 75);
            draw_slider(6,   135, 54, 40, "STAGES", PhaserStages_LCD, 0, 2, false, phaser_stage_names[PhaserStages_LCD % 3]);
            draw_slider(65,  135, 54, 40, "RATE",   PhaserRate_LCD, 0, 127, false, 0);
            draw_slider(124, 135, 54, 40, "DEPTH",  PhaserDepth_LCD, 0, 127, false, 0);
            draw_slider(183, 135, 54, 40, "FEEDBK", PhaserFb_LCD, 0, 127, false, 0);
            draw_text(8, 200, "SELECT: ON/OFF    ALGO: WET MIX (0-127)", 1, COL_DIM, COL_BG);
            draw_text(8, 215, "K1:STAGES K2:RATE K3:DEPTH K4:FEEDBK", 1, COL_DIM, COL_BG);
        } else if (fx_tab == 4) {
            render_ringmod_graphic(12, 50, 216, 75);
            char rm_dep_tag[12];
            int st = (((int)RingModDepth_LCD - 64) * 48) / 64;
            if (st > 0) {
                strcpy(rm_dep_tag, "+");
                char snum[8];
                int_to_str(snum, st);
                strcat(rm_dep_tag, snum);
                strcat(rm_dep_tag, "st");
            } else if (st < 0) {
                char snum[8];
                int_to_str(snum, st);
                strcpy(rm_dep_tag, snum);
                strcat(rm_dep_tag, "st");
            } else {
                strcpy(rm_dep_tag, "0st");
            }
            draw_slider(6,   135, 54, 40, "FREQ",   RingModFreq_LCD, 0, 127, false, 0);
            draw_slider(65,  135, 54, 40, "P-EG DP", RingModDepth_LCD, 0, 127, false, rm_dep_tag);
            draw_slider(124, 135, 54, 40, "LFO DP", RingModLfo_LCD, 0, 127, false, 0);
            draw_slider(183, 135, 54, 40, "KEY TRK", RingModTrk_LCD, 0, 1, false, RingModTrk_LCD ? "ON" : "OFF");
            draw_text(8, 200, "SELECT: ON/OFF    ALGO: WET MIX (0-127)", 1, COL_DIM, COL_BG);
            draw_text(8, 215, "K1:FREQ K2:P-EG K3:LFO K4:KEY TRK", 1, COL_DIM, COL_BG);
        } else if (fx_tab == 5) {
            render_panner_graphic(12, 50, 216, 75);
            draw_slider(6,   135, 54, 40, "MODE",   PanMode_LCD, 0, 16, false, pan_mode_names[PanMode_LCD % 17]);
            draw_slider(65,  135, 54, 40, "RATE",   PanRate_LCD, 0, 127, false, 0);
            char pan_ctr_tag[12];
            int cval = (int)PanCenter_LCD - 64;
            if (cval > 0) {
                strcpy(pan_ctr_tag, "R");
                char num[8];
                int_to_str(num, cval);
                strcat(pan_ctr_tag, num);
            } else if (cval < 0) {
                strcpy(pan_ctr_tag, "L");
                char num[8];
                int_to_str(num, -cval);
                strcat(pan_ctr_tag, num);
            } else {
                strcpy(pan_ctr_tag, "CTR");
            }
            draw_slider(124, 135, 54, 40, "CENTER",  PanCenter_LCD, 0, 127, false, pan_ctr_tag);
            draw_slider(183, 135, 54, 40, "ENV MOD", PanEnv_LCD, 0, 3, false, pan_env_names[PanEnv_LCD % 4]);
            draw_text(8, 200, "SELECT: ON/POL (NORM/INV/ALT)   ALGO: DEPTH", 1, COL_DIM, COL_BG);
            draw_text(8, 215, "K1:MODE  K2:RATE  K3:CENTER  K4:ENV MOD", 1, COL_DIM, COL_BG);
        }

        draw_text(8, 230, "TAP [FX] TO FLIP TABS   [HOME]: EXIT", 1, COL_ACCENT, COL_BG);
        return;
    }

    if (current_page == BPSYNTH_PAGE_ARP) {
        /* Tab Bar: 2 Tabs (1.PATTERN, 2.SCALE) */
        draw_fill(10, 28, 220, 16, COL_PANEL);
        draw_fill(10, 44, 220, 1, COL_BORDER);

        const char *arptabs[] = {"1.PATTERN", "2.SCALE"};
        for (int t = 0; t < 2; t++) {
            unsigned tx = 14 + t * 90;
            bool active = (arp_tab == t);
            if (active) {
                draw_fill(tx, 30, 84, 14, COL_ACCENT);
                draw_text(tx + 6, 33, arptabs[t], 1, COL_BG, COL_ACCENT);
            } else {
                draw_text(tx + 6, 33, arptabs[t], 1, COL_DIM, COL_PANEL);
            }
            /* Active ON indicator dot */
            if (ArpSw_LCD) {
                draw_fill(tx + 76, 33, 3, 3, active ? COL_BG : COL_GREEN);
            }
        }

        /* Hero Graphic Area */
        render_arp_graphic(12, 50, 216, 75);

        uint8_t safeMde = (ArpMode_LCD > 8) ? 8 : ArpMode_LCD;
        uint8_t safeNsz = (ArpNoteSize_LCD > 5) ? 5 : ArpNoteSize_LCD;
        uint8_t safeSc  = (seq_scale_idx <= 8) ? seq_scale_idx : 0;

        if (arp_tab == 0) {
            /* 1.PATTERN TAB */
            draw_slider(6,   135, 54, 40, "MODE",   ArpMode_LCD,     0, 8, false, arp_mode_names[safeMde]);
            draw_slider(65,  135, 54, 40, "RATE",   ArpNoteSize_LCD, 0, 5, false, arp_notesize_names[safeNsz]);
            draw_slider(124, 135, 54, 40, "OCTAVE", ArpOctPlus_LCD,  0, 1, false, ArpOctPlus_LCD ? "2 OCT" : "1 OCT");
            draw_slider(183, 135, 54, 40, "LATCH",  ArpHold_LCD,     0, 1, false, ArpHold_LCD ? "ON" : "OFF");
            draw_text(8, 200, "SELECT: ON/OFF    ALGO: TEMPO (40-240 BPM)", 1, COL_DIM, COL_BG);
            draw_text(8, 215, "K1:MODE  K2:RATE  K3:OCTAVE  K4:LATCH", 1, COL_DIM, COL_BG);
        } else {
            /* 2.SCALE TAB */
            draw_slider(6,   135, 54, 40, "SCALE",  seq_scale_idx,   0, 8, false, arp_scale_names[safeSc]);
            draw_slider(65,  135, 54, 40, "RATE",   ArpNoteSize_LCD, 0, 5, false, arp_notesize_names[safeNsz]);
            draw_slider(124, 135, 54, 40, "OCTAVE", ArpOctPlus_LCD,  0, 1, false, ArpOctPlus_LCD ? "2 OCT" : "1 OCT");
            draw_slider(183, 135, 54, 40, "LATCH",  ArpHold_LCD,     0, 1, false, ArpHold_LCD ? "ON" : "OFF");
            draw_text(8, 200, "SELECT: ON/OFF    ALGO: TEMPO (40-240 BPM)", 1, COL_DIM, COL_BG);
            draw_text(8, 215, "K1:SCALE  K2:RATE  K3:OCTAVE  K4:LATCH", 1, COL_DIM, COL_BG);
        }

        draw_text(8, 230, "TAP [ARP] TO FLIP TABS   [HOME]: EXIT", 1, COL_ACCENT, COL_BG);
        return;
    }

    if (current_page == BPSYNTH_PAGE_SEQ) {
        /* Tab Bar: 3 Tabs (1.PATTERN, 2.PLAYBACK, 3.GROOVE) */
        draw_fill(10, 28, 220, 16, COL_PANEL);
        draw_fill(10, 44, 220, 1, COL_BORDER);

        const char *seqtabs[] = {"1.PATTERN", "2.PLAYBACK", "3.GROOVE"};
        for (int t = 0; t < 3; t++) {
            unsigned tx = 14 + t * 62;
            bool active = (seq_tab == t);
            if (active) {
                draw_fill(tx, 30, 58, 14, COL_ACCENT);
                draw_text(tx + 4, 33, seqtabs[t], 1, COL_BG, COL_ACCENT);
            } else {
                draw_text(tx + 4, 33, seqtabs[t], 1, COL_DIM, COL_PANEL);
            }
        }

        // REC ARMED badge at top right
        if (seq_rec_armed) {
            draw_fill(175, 30, 52, 14, COL_RED);
            draw_text(178, 33, "REC ARM", 1, COL_TEXT, COL_RED);
        } else if (seq_play_mode > 0) {
            draw_fill(192, 30, 35, 14, COL_GREEN);
            draw_text(196, 33, "PLAY", 1, COL_BG, COL_GREEN);
        }

        if (seq_tab == 0) {
            /* 1.PATTERN TAB: 32-Step Matrix */
            render_seq_grid(8, 48, 224, 76);

            uint8_t cur_note = customSeqPatterns[0].notes[seq_cursor & 31];
            uint8_t cur_len  = customSeqPatterns[0].gate_lengths[seq_cursor & 31] & 3;
            uint8_t cur_vel  = customSeqPatterns[0].velocities[seq_cursor & 31];

            char note_str[16];
            if (cur_note == 0) snprintf(note_str, sizeof(note_str), "REST");
            else {
                static const char* nms[] = {"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
                snprintf(note_str, sizeof(note_str), "%s%d", nms[cur_note % 12], (cur_note / 12) - 1);
            }

            char vel_str[16];
            snprintf(vel_str, sizeof(vel_str), "%d", cur_vel);

            char steps_buf[16];
            snprintf(steps_buf, sizeof(steps_buf), "%d/32", seq_active_steps);

            draw_slider(6,   130, 54, 40, "PITCH", cur_note,         0, 127, false, note_str);
            draw_slider(65,  130, 54, 40, "GATE",  cur_len,          0, 3,   false, seq_gate_len_names[cur_len]);
            draw_slider(124, 130, 54, 40, "VEL",   cur_vel,          0, 127, false, vel_str);
            draw_slider(183, 130, 54, 40, "STEPS", seq_active_steps, 1, 32,  false, steps_buf);

            char cur_info[48];
            snprintf(cur_info, sizeof(cur_info), "STEP %02d: %s | VEL %d | %s",
                     seq_cursor + 1, note_str, cur_vel, seq_gate_len_names[cur_len]);
            draw_text(8, 178, cur_info, 1, COL_TEXT, COL_BG);

            draw_text(8, 198, "SELECT: STEP (01-32)  ALGO: PLAY MODE", 1, COL_DIM, COL_BG);
            draw_text(8, 212, "PLAY: START/STOP      REC: ARMED REC", 1, COL_DIM, COL_BG);
        } else if (seq_tab == 1) {
            /* 2.PLAYBACK TAB */
            draw_fill(10, 50, 220, 72, COL_PANEL);
            draw_text(24, 60, "SEQUENCER ENGINE SETUP", 1, COL_ACCENT, COL_PANEL);

            char st_info[48];
            snprintf(st_info, sizeof(st_info), "MODE: %s | RATE: %s | LOOP: %s",
                     seq_play_mode_names[seq_play_mode],
                     arp_notesize_names[customSeqPatterns[0].noteSize],
                     seq_loop_mode_names[seq_loop_mode]);
            draw_text(24, 80, st_info, 1, COL_TEXT, COL_PANEL);

            char sc_info[48];
            snprintf(sc_info, sizeof(sc_info), "SCALE QUANTIZE: %s", seq_scale_names[seq_scale_idx]);
            draw_text(24, 100, sc_info, 1, COL_CYAN, COL_PANEL);

            uint8_t sz = customSeqPatterns[0].noteSize;
            draw_slider(6,   130, 54, 40, "PLAY",  seq_play_mode, 0, 3, false, seq_play_mode_names[seq_play_mode]);
            draw_slider(65,  130, 54, 40, "RATE",  sz,            0, 5, false, arp_notesize_names[sz]);
            draw_slider(124, 130, 54, 40, "LOOP",  seq_loop_mode, 0, 3, false, seq_loop_mode_names[seq_loop_mode]);
            draw_slider(183, 130, 54, 40, "SCALE", seq_scale_idx, 0, 8, false, seq_scale_names[seq_scale_idx]);

            draw_text(8, 198, "SELECT: STEP (01-32)  ALGO: PLAY MODE", 1, COL_DIM, COL_BG);
            draw_text(8, 212, "K1:PLAY  K2:RATE  K3:LOOP  K4:SCALE", 1, COL_DIM, COL_BG);
        } else {
            /* 3.GROOVE TAB */
            draw_fill(10, 50, 220, 72, COL_PANEL);
            draw_text(24, 60, "GROOVE & BEAT JUMP", 1, COL_ACCENT, COL_PANEL);

            uint16_t bpm = 40 + ((uint16_t)ArpTempo_LCD * 200) / 127;
            char bbuf[32];
            snprintf(bbuf, sizeof(bbuf), "TEMPO: %d BPM | SWING: %d%%", bpm, 50 + seq_swing / 2);
            draw_text(24, 80, bbuf, 1, COL_TEXT, COL_PANEL);

            char bl_info[48];
            snprintf(bl_info, sizeof(bl_info), "BEAT LOOP: %s", seq_beat_loop_names[seq_beat_loop]);
            draw_text(24, 100, bl_info, 1, COL_CYAN, COL_PANEL);

            char bpm_str[16];
            snprintf(bpm_str, sizeof(bpm_str), "%d BPM", bpm);

            char sw_str[16];
            snprintf(sw_str, sizeof(sw_str), "%d%%", 50 + seq_swing / 2);

            draw_slider(6,   130, 54, 40, "TEMPO", ArpTempo_LCD,   0, 127, false, bpm_str);
            draw_slider(65,  130, 54, 40, "SWING", seq_swing,      0, 50,  false, sw_str);
            draw_slider(124, 130, 54, 40, "BEAT",  seq_beat_loop,  0, 14,  false, seq_beat_loop_names[seq_beat_loop]);
            draw_slider(183, 130, 54, 40, "LOAD",  0,              0, 3,   false, "TEMPLATE");

            draw_text(8, 198, "SELECT: STEP (01-32)  ALGO: PLAY MODE", 1, COL_DIM, COL_BG);
            draw_text(8, 212, "K1:TEMPO  K2:SWING  K3:BEAT  K4:TEMPLATE", 1, COL_DIM, COL_BG);
        }
    }

    if (current_page == BPSYNTH_PAGE_GATER) {
        /* Tab Bar: 2 Tabs (1.PATTERN, 2.TIMING) */
        draw_fill(10, 28, 220, 16, COL_PANEL);
        draw_fill(10, 44, 220, 1, COL_BORDER);

        const char *gatertabs[] = {"1.PATTERN", "2.TIMING"};
        for (int t = 0; t < 2; t++) {
            unsigned tx = 14 + t * 90;
            bool active = (gater_tab == t);
            if (active) {
                draw_fill(tx, 30, 84, 14, COL_ACCENT);
                draw_text(tx + 6, 33, gatertabs[t], 1, COL_BG, COL_ACCENT);
            } else {
                draw_text(tx + 6, 33, gatertabs[t], 1, COL_DIM, COL_PANEL);
            }
            if (gaterSw_LCD) {
                draw_fill(tx + 76, 33, 3, 3, active ? COL_BG : COL_GREEN);
            }
        }

        static const char *vol_names[] = {"OFF", "GHOST", "NORM", "ACCENT"};
        static const char *len_names[] = {"25% STAC", "50% NORM", "75% PULS", "100% TIE"};

        if (gater_tab == 0) {
            /* 1.PATTERN TAB: 32-Step Grid */
            render_gater_grid(8, 48, 224, 76);

            uint8_t cur_v = gater_step_vol[gater_cursor & 31] & 3;
            uint8_t cur_l = gater_step_len[gater_cursor & 31] & 3;
            uint8_t safeNsz = (gaterNoteSize_LCD <= 5) ? gaterNoteSize_LCD : 3;

            char steps_buf[16];
            snprintf(steps_buf, sizeof(steps_buf), "%d/32", gater_active_steps);

            draw_slider(6,   130, 54, 40, "VOL",   cur_v,              0, 3, false, vol_names[cur_v]);
            draw_slider(65,  130, 54, 40, "GATE",  cur_l,              0, 3, false, len_names[cur_l]);
            draw_slider(124, 130, 54, 40, "RATE",  safeNsz,            0, 5, false, arp_notesize_names[safeNsz]);
            draw_slider(183, 130, 54, 40, "STEPS", gater_active_steps, 1, 32, false, steps_buf);

            char cur_info[40];
            snprintf(cur_info, sizeof(cur_info), "STEP %02d: %s | %s", gater_cursor + 1, vol_names[cur_v], len_names[cur_l]);
            draw_text(8, 178, cur_info, 1, COL_TEXT, COL_BG);

            draw_text(8, 198, "SELECT: STEP (01-32)  ALGO: GATER ON/OFF", 1, COL_DIM, COL_BG);
            draw_text(8, 212, "K1:VOL  K2:GATE  K3:RATE(1/8)  K4:STEPS", 1, COL_DIM, COL_BG);
        } else {
            /* 2.TIMING TAB */
            draw_fill(12, 50, 216, 74, COL_PANEL);
            draw_fill(12, 50, 216, 1, COL_BORDER);
            draw_fill(12, 123, 216, 1, COL_BORDER);

            uint16_t bpm = 40 + ((uint16_t)ArpTempo_LCD * 200) / 127;
            char bpm_str[16];
            snprintf(bpm_str, sizeof(bpm_str), "%d BPM", bpm);

            draw_text(24, 62, "TRANCE GATER ENVELOPE", 1, COL_ACCENT, COL_PANEL);
            char state_str[32];
            snprintf(state_str, sizeof(state_str), "STATUS: %s | SLEW: %d | DEPTH: %d%%",
                     gaterSw_LCD ? "RUNNING" : "BYPASSED", gaterSlew_LCD, (gaterDepth_LCD * 100) / 127);
            draw_text(24, 82, state_str, 1, COL_TEXT, COL_PANEL);

            // Mini visual representation of slew depth
            unsigned sw_bar = (gaterDepth_LCD * 160) / 127;
            draw_fill(24, 102, 160, 6, COL_BG);
            draw_fill(24, 102, sw_bar, 6, gaterSw_LCD ? COL_GREEN : COL_DIM);

            draw_slider(6,   130, 54, 40, "TEMPO", ArpTempo_LCD,   0, 127, false, bpm_str);
            draw_slider(65,  130, 54, 40, "SLEW",  gaterSlew_LCD,  0, 127, false, NULL);
            draw_slider(124, 130, 54, 40, "DEPTH", gaterDepth_LCD, 0, 127, false, NULL);
            draw_slider(183, 130, 54, 40, "LOAD",  0,              0, 7,   false, "TEMPLATE");

            draw_text(8, 198, "SELECT: STEP (01-32)  ALGO: GATER ON/OFF", 1, COL_DIM, COL_BG);
            draw_text(8, 212, "K1:TEMPO  K2:SLEW  K3:DEPTH  K4:TEMPLATE", 1, COL_DIM, COL_BG);
        }

        draw_text(8, 230, "TAP [SEQ] TO FLIP TABS   [HOME]: EXIT", 1, COL_ACCENT, COL_BG);
        return;
    }
}

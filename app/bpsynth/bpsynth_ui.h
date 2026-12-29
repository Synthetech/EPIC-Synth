#ifndef BPSYNTH_UI_H
#define BPSYNTH_UI_H

#include <stdint.h>
#include <stdbool.h>

enum bpsynth_page {
    BPSYNTH_PAGE_HOME = 0,
    BPSYNTH_PAGE_ENGINE,
    BPSYNTH_PAGE_FILTER,
    BPSYNTH_PAGE_ENV,
    BPSYNTH_PAGE_LFO,
    BPSYNTH_PAGE_FX,
    BPSYNTH_PAGE_ARP,
    BPSYNTH_PAGE_GATER,
    BPSYNTH_PAGE_SEQ,
    BPSYNTH_PAGE_GLO
};

enum bpsynth_popup {
    POPUP_NONE = 0,
    POPUP_WAVE,
    POPUP_PWM,
    POPUP_DETUNE,
    POPUP_SPREAD,
    POPUP_SYNC,
    POPUP_SLIDER
};

void bpsynth_ui_init(void);
void bpsynth_ui_button(unsigned button_idx, int is_down);
void bpsynth_ui_encoder(unsigned encoder_idx, int delta);
bool bpsynth_ui_is_save_open(void);
bool bpsynth_ui_is_beat_shift_active(void);
void bpsynth_ui_beat_shift_key(unsigned key);
void bpsynth_ui_get_led_state(int octave, uint16_t *btn_bits, uint32_t *key_bits);
bool bpsynth_ui_needs_redraw(uint32_t now);
void bpsynth_ui_mark_dirty(void);
void bpsynth_ui_show_toast(const char *msg);
void bpsynth_get_paint_clip(unsigned *rendering, unsigned *top_row, unsigned *bot_row);
void bpsynth_ui_draw_splash_credits(void (*fill_fn)(unsigned x, unsigned y, unsigned w, unsigned h, uint16_t col));
void bpsynth_ui_render(void (*fill_fn)(unsigned x, unsigned y, unsigned w, unsigned h, uint16_t col),
                       void (*text_fn)(unsigned x, unsigned y, const char *s, unsigned scale, uint16_t col, uint16_t bg));
typedef struct {
    uint8_t on;
    uint8_t audio_on;
    uint8_t midi_role; /* 0=OFF, 1=DEVICE, 2=HOST */
    uint8_t ready;
    uint8_t audio_connected;
    uint8_t audio_playing;
    uint8_t state;
    uint8_t error;
    uint8_t pending;
    uint8_t seconds;
    uint8_t ble_view;
    uint8_t ble_action;
    uint8_t ble_forget;
    int8_t  ble_result;
    uint8_t ble_device;
    uint8_t dev_count;
    char    dev_names[6][24];
    int8_t  dev_rssi[6];
} bpsynth_bt_ui_t;

void bpsynth_ui_set_bt_state(const bpsynth_bt_ui_t *bt);
void bpsynth_ui_render_glo(void (*fill_fn)(unsigned x, unsigned y, unsigned w, unsigned h, uint16_t col),
                           void (*text_fn)(unsigned x, unsigned y, const char *s, unsigned scale, uint16_t col, uint16_t bg),
                           int subtab);
void bpsynth_ui_glo_encoder(unsigned encoder_idx, int delta);

#endif /* BPSYNTH_UI_H */
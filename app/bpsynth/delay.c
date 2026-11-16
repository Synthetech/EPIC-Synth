/**
 ******************************************************************************
 * File Name          : delay.c
 * Description        : Multi-mode Delay FX implementation for BeepySynth Pro H523.
 ******************************************************************************
 */

#include "delay.h"
#include "synth_params.h"
#include <string.h>

/* Delay line state variables in SRAM1 */
int16_t   delayline[DELAYLINE_LEN + 2];
int16_t*  readpos = NULL;
int16_t*  writepos = NULL;
int16_t*  writepos_L = NULL;
int16_t*  writepos_R = NULL;
uint32_t  delay_shift = DELAY;
float     delay_coeff_a1 = 0.6f;
float     old_dy = 0.0f;
float     old_dy_L = 0.0f;
float     old_dy_R = 0.0f;
float     delay_hp_x = 0.0f;
float     delay_hp_y = 0.0f;
float     delay_hp_x_L = 0.0f;
float     delay_hp_y_L = 0.0f;
float     delay_hp_x_R = 0.0f;
float     delay_hp_y_R = 0.0f;
float     delay_fdb = INIT_FEEDB;
float     delay_wet = INIT_WET;
float     Ldelay = 0.0f;
float     Rdelay = 0.0f;
uint16_t  delOffset = 4;
uint16_t  pending_delOffset = 4;
uint32_t  last_delOffset_change_time = 0;
uint8_t   delayON = 0;
uint8_t   delay_mode = 0;
float     flutter_depth = 0.8f;
float     flutter_phase = 0.0f;
float     smoothed_shift = DELAY;
float     current_wet_R = 0.0f;
uint16_t  active_offset = 4;
uint16_t  last_delOffset = 4;
DelayFadeState_t del_fade_state = STATE_NORMAL;

/* Cached parameter values for block-rate sync */
static uint8_t last_DelaySw = 255;
static uint8_t last_DelayMode = 255;
static uint8_t last_DelayTime = 255;
static uint8_t last_DelayFb = 255;
static uint8_t last_DelayMix = 255;
static uint8_t last_DelayXpand = 255;
static uint8_t last_DelayWow = 255;

void Delay_init(void)
{
    delay_shift = DELAY;
    smoothed_shift = DELAY;
    readpos = delayline;
    writepos = delayline + DELAY;
    writepos_L = delayline + (DELAY % PP_HALF);
    writepos_R = delayline + PP_HALF + (DELAY % PP_HALF);
    Delay_clean();

    // Reset caches so initial parameters are applied
    last_DelaySw = 255;
    last_DelayMode = 255;
    last_DelayTime = 255;
    last_DelayFb = 255;
    last_DelayMix = 255;
    last_DelayXpand = 255;
    last_DelayWow = 255;
}

void Delay_clean(void)
{
    memset(delayline, 0, sizeof(delayline));
    old_dy = 0.0f;
    old_dy_L = 0.0f;
    old_dy_R = 0.0f;
    delay_hp_x = 0.0f;
    delay_hp_y = 0.0f;
    delay_hp_x_L = 0.0f;
    delay_hp_y_L = 0.0f;
    delay_hp_x_R = 0.0f;
    delay_hp_y_R = 0.0f;
    del_fade_state = STATE_NORMAL;
    current_wet_R = delay_wet;
    active_offset = delOffset;
    last_delOffset = delOffset;
    Ldelay = 0.0f;
    Rdelay = 0.0f;
    readpos = delayline;
    writepos = delayline;
    writepos_L = delayline;
    writepos_R = delayline + PP_HALF;
}

void Delay_switch(uint8_t val)
{
    delayON = (val > 0) ? 1 : 0;
    Delay_clean();
}

void Delay_time_set(uint8_t val)
{
    uint32_t max_limit = DELAYLINE_LEN - 1 - MIN_DELAY;
    if (delay_mode >= 3) {
        max_limit = (DELAYLINE_LEN * 100) / 215 - 1 - MIN_DELAY;
    } else if (delay_mode == 1 || delay_mode == 2) {
        max_limit = PP_HALF - 1 - MIN_DELAY;
    }

    delay_shift = (uint32_t) lrintf((float)max_limit / 127.0f * (float)val + MIN_DELAY);

    if (delay_mode == 0) {
        int roff = (int)delay_shift % DELAYLINE_LEN;
        int16_t *pos = writepos - roff;
        if (pos >= delayline) {
            readpos = pos;
        } else {
            readpos = pos + DELAYLINE_LEN;
        }
    }
}

void DelayFeedback_set(uint8_t val)
{
    delay_fdb = (float)val / 127.0f;
}

void DelayWet_set(uint8_t val)
{
    delay_wet = (float)val / 127.0f;
}

void delOffset_set(uint16_t val)
{
    pending_delOffset = 4 + (val * 52);
    last_delOffset_change_time = HAL_GetTick();
}

void Delay_Mode_set(uint8_t val)
{
    if (val > 5) val = 5;
    delay_mode = val;

    // Clamp shift if switching to Space Echo or Ping-Pong modes
    if (delay_mode >= 3) {
        uint32_t max_limit = (DELAYLINE_LEN * 100) / 215 - 1 - MIN_DELAY;
        if (delay_shift > max_limit) delay_shift = max_limit;
        if (smoothed_shift > (float)max_limit) smoothed_shift = (float)max_limit;
    } else if (delay_mode == 1 || delay_mode == 2) {
        uint32_t max_limit = PP_HALF - 1 - MIN_DELAY;
        if (delay_shift > max_limit) delay_shift = max_limit;
        if (smoothed_shift > (float)max_limit) smoothed_shift = (float)max_limit;
    }
}

void Delay_Flutter_set(uint8_t val)
{
    flutter_depth = ((float)val * 5.0f) / 127.0f; // Scale 0-127 to 0.0f-5.0f samples
}

void Delay_sync_params(void)
{
    // Commit pending stereo offset change after 200ms debounce
    if (pending_delOffset != delOffset) {
        if (HAL_GetTick() - last_delOffset_change_time > 200) {
            delOffset = pending_delOffset;
        }
    }

    // Sync parameters if modified by UI knob, preset load, or MIDI CC
    if (DelaySw_LCD != last_DelaySw) {
        Delay_switch(DelaySw_LCD);
        last_DelaySw = DelaySw_LCD;
    }
    if (DelayMode_LCD != last_DelayMode) {
        Delay_Mode_set(DelayMode_LCD);
        last_DelayMode = DelayMode_LCD;
    }
    if (DelayTime_LCD != last_DelayTime) {
        Delay_time_set(DelayTime_LCD);
        last_DelayTime = DelayTime_LCD;
    }
    if (DelayFb_LCD != last_DelayFb) {
        DelayFeedback_set(DelayFb_LCD);
        last_DelayFb = DelayFb_LCD;
    }
    if (DelayMix_LCD != last_DelayMix) {
        DelayWet_set(DelayMix_LCD);
        last_DelayMix = DelayMix_LCD;
    }
    if (DelayXpand_LCD != last_DelayXpand) {
        delOffset_set(DelayXpand_LCD);
        last_DelayXpand = DelayXpand_LCD;
    }
    if (DelayWow_LCD != last_DelayWow) {
        Delay_Flutter_set(DelayWow_LCD);
        last_DelayWow = DelayWow_LCD;
    }
}

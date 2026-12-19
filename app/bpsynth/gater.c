#include "gater.h"
#include "main.h"
#include "i2c.h"
#include "midi_sysex.h"

// 8 classic trance gate patterns (16 steps each)
const uint16_t GATER_PATTERNS[8] = {
    0xAAAA, // P1: 1010101010101010 (16th alternating)
    0xCCCC, // P2: 1100110011001100 (8th alternating)
    0x7777, // P3: 0111011101110111 (Sidechain ducking style)
    0x8888, // P4: 1000100010001000 (Onbeat 8ths)
    0x4444, // P5: 0100010001000100 (Offbeat 8ths)
    0xDB6D, // P6: 1101101101101101 (3-step polyrhythm)
    0xB6DB, // P7: 1011011011011011 (Syncopated)
    0xF0F0  // P8: 1111000011110000 (Quarter notes)
};

// Short names for main page
const char* gaterPatterns[] = {
    "PT1", "PT2", "PT3", "PT4", "PT5", "PT6", "PT7", "PT8", "CST"
};

// Zoomed full-length names
const char* gaterPatternsZoom[] = {
    "16th Alt",
    "8th Alt",
    "Sidechain",
    "Onbeat",
    "Offbeat",
    "Polyrhythm",
    "Syncopated",
    "Quarter",
    "Custom"
};

// Rotated step rectangles array: index 0 is top-center (12 o'clock), advances clockwise
const StepRect gater_step_rects[16] = {
    {54, 2, 73, 8},     // 12 o'clock (top-center)
    {76, 2, 95, 8},     // top-right-middle
    {98, 2, 116, 8},    // top-right
    {119, 11, 125, 23}, // right-top
    {119, 26, 125, 37}, // right-center
    {119, 40, 125, 52}, // right-bottom
    {98, 55, 116, 61},  // bottom-right
    {76, 55, 95, 61},   // bottom-right-middle
    {54, 55, 73, 61},   // bottom-center
    {32, 55, 51, 61},   // bottom-left-middle
    {11, 55, 29, 61},   // bottom-left
    {2, 40, 8, 52},     // left-bottom
    {2, 26, 8, 37},     // left-center
    {2, 11, 8, 23},     // left-top
    {11, 2, 29, 8},     // top-left
    {32, 2, 51, 8}      // top-left-middle
};

// Global variables for UI mapping
uint8_t gaterSw_LCD = 0;
uint8_t gaterPtn_LCD = 0;
uint8_t gaterDepth_LCD = 127; // Default to full gate depth (total silence)
uint8_t gaterSlew_LCD = 20;
uint8_t gaterNoteSize_LCD = 3;   // Default to snappy but click-free slew

// DSP state
float gater_current_vol = 1.0f;
uint8_t gater_step = 0;
uint8_t gater_step_vol[32] = {
    3, 0, 2, 0, 3, 0, 2, 0, 3, 0, 2, 0, 3, 1, 2, 1,
    3, 0, 2, 0, 3, 0, 2, 0, 3, 0, 2, 0, 3, 2, 1, 0
};
uint8_t gater_step_len[32] = {
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1
};
uint8_t gater_active_steps = 16;
uint8_t gater_cursor = 0;
uint8_t gater_tab = 0;
uint8_t gater_template_idx = 0;

static uint8_t gater_orig_vol[32] = {
    3, 0, 2, 0, 3, 0, 2, 0, 3, 0, 2, 0, 3, 1, 2, 1,
    3, 0, 2, 0, 3, 0, 2, 0, 3, 0, 2, 0, 3, 2, 1, 0
};
static uint8_t gater_orig_len[32] = {
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1
};
static uint8_t gater_orig_active_steps = 16;

const char * const gater_template_names[24] = {
    "PRESET",   "TRANCE 1", "TRANCE 2", "ANTHEMIC",
    "OFFBEAT",  "PUMP 4/4", "GALLOP",   "STUTTER",
    "TRESILLO", "DOT 8TH",  "POLY 3",   "POLY 5",
    "BERLIN",   "UPLIFT",   "ROLLING",  "ACID",
    "DUB CHOP", "HALFTIME", "SHUFFLE",  "SWELL",
    "TIE WAVE", "ECHO",     "STACCATO", "ALL 16TH"
};

void gater_snapshot_preset(void) {
    for (int i = 0; i < 32; i++) {
        gater_orig_vol[i] = gater_step_vol[i] & 3;
        gater_orig_len[i] = gater_step_len[i] & 3;
    }
    gater_orig_active_steps = (gater_active_steps >= 1 && gater_active_steps <= 32) ? gater_active_steps : 16;
    gater_template_idx = 0;
}

#define GS(v0,l0, v1,l1) ((uint8_t)((((((v1)&3)<<2)|((l1)&3))<<4) | ((((v0)&3)<<2)|((l0)&3))))

void load_gater_template(uint8_t template_idx) {
    if (template_idx == 0) {
        for (int i = 0; i < 32; i++) {
            gater_step_vol[i] = gater_orig_vol[i];
            gater_step_len[i] = gater_orig_len[i];
        }
        gater_active_steps = gater_orig_active_steps;
        return;
    }
    static const uint8_t tmpl_data[23][16] = {
        /* 1: TRANCE 1 (Classic Driving 16ths) */
        { GS(3,1, 0,1), GS(2,1, 0,1), GS(3,1, 0,1), GS(2,1, 0,1), GS(3,1, 0,1), GS(2,1, 0,1), GS(3,1, 1,1), GS(2,1, 1,1),
          GS(3,1, 0,1), GS(2,1, 0,1), GS(3,1, 0,1), GS(2,1, 0,1), GS(3,1, 0,1), GS(2,1, 0,1), GS(3,1, 2,1), GS(1,1, 0,1) },
        /* 2: TRANCE 2 (Syncopated Accents) */
        { GS(3,2, 0,1), GS(0,1, 2,2), GS(0,1, 3,2), GS(0,1, 0,1), GS(2,2, 0,1), GS(3,2, 0,1), GS(0,1, 2,2), GS(3,2, 0,1),
          GS(3,2, 0,1), GS(0,1, 2,2), GS(0,1, 3,2), GS(0,1, 0,1), GS(2,2, 0,1), GS(3,2, 0,1), GS(0,1, 2,2), GS(3,2, 0,1) },
        /* 3: ANTHEMIC (x . x x . x x . x . x x . x . x) */
        { GS(3,1, 0,1), GS(2,1, 3,1), GS(0,1, 2,1), GS(3,1, 0,1), GS(3,1, 0,1), GS(2,1, 3,1), GS(0,1, 2,1), GS(0,1, 3,1),
          GS(3,1, 0,1), GS(2,1, 3,1), GS(0,1, 2,1), GS(3,1, 0,1), GS(3,1, 0,1), GS(2,1, 3,1), GS(0,1, 2,1), GS(0,1, 3,1) },
        /* 4: OFFBEAT (Upbeat House/EDM) */
        { GS(0,1, 3,1), GS(0,1, 3,1), GS(0,1, 3,1), GS(0,1, 3,1), GS(0,1, 3,1), GS(0,1, 3,1), GS(0,1, 3,1), GS(0,1, 3,1),
          GS(0,1, 3,1), GS(0,1, 3,1), GS(0,1, 3,1), GS(0,1, 3,1), GS(0,1, 3,1), GS(0,1, 3,1), GS(0,1, 3,1), GS(0,1, 3,1) },
        /* 5: PUMP 4/4 (Sidechain Ducking) */
        { GS(0,0, 1,1), GS(2,2, 3,3), GS(0,0, 1,1), GS(2,2, 3,3), GS(0,0, 1,1), GS(2,2, 3,3), GS(0,0, 1,1), GS(2,2, 3,3),
          GS(0,0, 1,1), GS(2,2, 3,3), GS(0,0, 1,1), GS(2,2, 3,3), GS(0,0, 1,1), GS(2,2, 3,3), GS(0,0, 1,1), GS(2,2, 3,3) },
        /* 6: GALLOP (x x . x x x . x) */
        { GS(3,0, 2,1), GS(0,1, 3,0), GS(2,1, 2,0), GS(0,1, 3,1), GS(3,0, 2,1), GS(0,1, 3,0), GS(2,1, 2,0), GS(0,1, 3,1),
          GS(3,0, 2,1), GS(0,1, 3,0), GS(2,1, 2,0), GS(0,1, 3,1), GS(3,0, 2,1), GS(0,1, 3,0), GS(2,1, 2,0), GS(0,1, 3,1) },
        /* 7: STUTTER (x . x . x . x . x x x x . . . .) */
        { GS(3,1, 0,1), GS(2,1, 0,1), GS(3,1, 0,1), GS(2,1, 0,1), GS(3,0, 3,0), GS(3,0, 3,0), GS(0,0, 0,0), GS(0,0, 0,0),
          GS(3,1, 0,1), GS(2,1, 0,1), GS(3,1, 0,1), GS(2,1, 0,1), GS(3,0, 3,0), GS(3,0, 3,0), GS(2,2, 1,1), GS(0,0, 0,0) },
        /* 8: TRESILLO (3-3-2 Groove) */
        { GS(3,2, 0,1), GS(0,1, 3,2), GS(0,1, 0,1), GS(2,2, 0,1), GS(3,2, 0,1), GS(0,1, 3,2), GS(0,1, 0,1), GS(2,2, 0,1),
          GS(3,2, 0,1), GS(0,1, 3,2), GS(0,1, 0,1), GS(2,2, 0,1), GS(3,2, 0,1), GS(0,1, 3,2), GS(0,1, 0,1), GS(2,2, 1,1) },
        /* 9: DOT 8TH (Dotted 8th Bounce) */
        { GS(3,2, 0,1), GS(0,1, 3,2), GS(0,1, 0,1), GS(2,2, 0,1), GS(0,1, 3,2), GS(0,1, 0,1), GS(2,2, 0,1), GS(0,1, 3,2),
          GS(3,2, 0,1), GS(0,1, 3,2), GS(0,1, 0,1), GS(2,2, 0,1), GS(0,1, 3,2), GS(0,1, 0,1), GS(2,2, 0,1), GS(0,1, 1,1) },
        /* 10: POLY 3 (3-Step Polyrhythm) */
        { GS(3,1, 2,1), GS(0,1, 3,1), GS(2,1, 0,1), GS(3,1, 2,1), GS(0,1, 3,1), GS(2,1, 0,1), GS(3,1, 2,1), GS(0,1, 1,1),
          GS(3,1, 2,1), GS(0,1, 3,1), GS(2,1, 0,1), GS(3,1, 2,1), GS(0,1, 3,1), GS(2,1, 0,1), GS(3,1, 2,1), GS(0,1, 1,1) },
        /* 11: POLY 5 (5-Step Stride) */
        { GS(3,0, 0,0), GS(2,0, 0,0), GS(1,0, 3,0), GS(0,0, 2,0), GS(0,0, 1,0), GS(3,0, 0,0), GS(2,0, 0,0), GS(1,0, 0,0),
          GS(3,0, 0,0), GS(2,0, 0,0), GS(1,0, 3,0), GS(0,0, 2,0), GS(0,0, 1,0), GS(3,0, 0,0), GS(2,0, 0,0), GS(1,0, 0,0) },
        /* 12: BERLIN (Berlin School 16ths) */
        { GS(3,1, 1,0), GS(2,1, 1,0), GS(3,1, 1,0), GS(2,1, 0,0), GS(3,1, 1,0), GS(2,1, 1,0), GS(3,1, 2,1), GS(1,0, 2,1),
          GS(3,1, 1,0), GS(2,1, 1,0), GS(3,1, 1,0), GS(2,1, 0,0), GS(3,1, 1,0), GS(2,1, 1,0), GS(3,2, 2,1), GS(1,0, 0,0) },
        /* 13: UPLIFT (90s Tied + Accents) */
        { GS(3,3, 3,1), GS(0,1, 2,2), GS(0,1, 3,3), GS(3,1, 0,1), GS(2,2, 0,1), GS(3,3, 3,1), GS(0,1, 2,1), GS(3,1, 1,0),
          GS(3,3, 3,1), GS(0,1, 2,2), GS(0,1, 3,3), GS(3,1, 0,1), GS(2,2, 0,1), GS(3,3, 3,1), GS(2,1, 3,1), GS(2,1, 0,0) },
        /* 14: ROLLING (Psy Rolling 16ths) */
        { GS(3,1, 1,0), GS(2,1, 2,1), GS(3,1, 1,0), GS(2,1, 2,1), GS(3,1, 1,0), GS(2,1, 2,1), GS(3,1, 1,0), GS(2,1, 3,1),
          GS(3,1, 1,0), GS(2,1, 2,1), GS(3,1, 1,0), GS(2,1, 2,1), GS(3,1, 1,0), GS(2,1, 2,1), GS(3,1, 2,1), GS(3,1, 1,0) },
        /* 15: ACID (Accented Ties & Stabs) */
        { GS(3,3, 3,0), GS(0,0, 2,1), GS(3,0, 0,0), GS(2,3, 2,0), GS(3,0, 1,0), GS(0,0, 3,2), GS(0,0, 2,0), GS(3,1, 0,0),
          GS(3,3, 3,0), GS(0,0, 2,1), GS(3,0, 0,0), GS(2,3, 2,0), GS(3,0, 1,0), GS(2,0, 3,2), GS(2,1, 3,1), GS(1,0, 0,0) },
        /* 16: DUB CHOP (Dub Chord Echo) */
        { GS(3,2, 0,0), GS(2,1, 0,0), GS(1,0, 0,0), GS(0,0, 0,0), GS(3,2, 0,0), GS(2,1, 0,0), GS(1,0, 0,0), GS(1,0, 0,0),
          GS(3,2, 0,0), GS(2,1, 0,0), GS(1,0, 0,0), GS(0,0, 0,0), GS(3,2, 0,0), GS(2,1, 0,0), GS(2,1, 1,0), GS(0,0, 0,0) },
        /* 17: HALFTIME (Heavy Beat 1 & 3) */
        { GS(3,3, 3,2), GS(1,0, 0,0), GS(0,0, 0,0), GS(2,1, 0,0), GS(3,3, 3,2), GS(2,1, 0,0), GS(1,0, 0,0), GS(2,0, 1,0),
          GS(3,3, 3,2), GS(1,0, 0,0), GS(0,0, 0,0), GS(2,1, 0,0), GS(3,3, 3,2), GS(2,1, 1,0), GS(2,1, 2,1), GS(1,0, 0,0) },
        /* 18: SHUFFLE (Swung 16th Feel) */
        { GS(3,1, 0,0), GS(0,0, 2,1), GS(3,1, 0,0), GS(0,0, 2,1), GS(3,1, 0,0), GS(0,0, 2,1), GS(3,1, 0,0), GS(2,1, 1,0),
          GS(3,1, 0,0), GS(0,0, 2,1), GS(3,1, 0,0), GS(0,0, 2,1), GS(3,1, 0,0), GS(0,0, 2,1), GS(3,1, 2,0), GS(2,1, 1,0) },
        /* 19: SWELL (Long Tied Swells) */
        { GS(1,3, 2,3), GS(3,3, 3,2), GS(0,0, 0,0), GS(1,3, 2,2), GS(1,3, 2,3), GS(3,3, 3,2), GS(0,0, 0,0), GS(2,2, 1,0),
          GS(1,3, 2,3), GS(3,3, 3,2), GS(0,0, 0,0), GS(1,3, 2,2), GS(1,3, 2,3), GS(3,3, 3,3), GS(3,2, 2,1), GS(1,0, 0,0) },
        /* 20: TIE WAVE (Alternating Tied Pulses) */
        { GS(3,3, 3,1), GS(0,0, 2,3), GS(2,1, 0,0), GS(3,3, 3,1), GS(0,0, 2,3), GS(2,1, 0,0), GS(3,3, 3,1), GS(0,0, 2,1),
          GS(3,3, 3,1), GS(0,0, 2,3), GS(2,1, 0,0), GS(3,3, 3,1), GS(0,0, 2,3), GS(2,1, 0,0), GS(3,2, 2,1), GS(1,0, 0,0) },
        /* 21: ECHO (Decaying Ghost Trail) */
        { GS(3,1, 2,1), GS(1,0, 1,0), GS(3,1, 2,1), GS(1,0, 0,0), GS(3,1, 2,1), GS(1,0, 1,0), GS(2,1, 1,0), GS(1,0, 0,0),
          GS(3,1, 2,1), GS(1,0, 1,0), GS(3,1, 2,1), GS(1,0, 0,0), GS(3,1, 2,1), GS(1,0, 2,1), GS(1,0, 1,0), GS(0,0, 0,0) },
        /* 22: STACCATO (Rapid Chop) */
        { GS(3,0, 1,0), GS(3,0, 1,0), GS(3,0, 1,0), GS(3,0, 1,0), GS(3,0, 1,0), GS(3,0, 1,0), GS(3,0, 1,0), GS(3,0, 1,0),
          GS(3,0, 1,0), GS(3,0, 1,0), GS(3,0, 1,0), GS(3,0, 1,0), GS(3,0, 1,0), GS(3,0, 1,0), GS(3,0, 1,0), GS(3,0, 1,0) },
        /* 23: ALL 16TH (Solid Accented 16ths) */
        { GS(3,1, 2,1), GS(2,1, 2,1), GS(3,1, 2,1), GS(2,1, 2,1), GS(3,1, 2,1), GS(2,1, 2,1), GS(3,1, 2,1), GS(2,1, 2,1),
          GS(3,1, 2,1), GS(2,1, 2,1), GS(3,1, 2,1), GS(2,1, 2,1), GS(3,1, 2,1), GS(2,1, 2,1), GS(3,1, 2,1), GS(2,1, 2,1) }
    };
    uint8_t idx = (template_idx - 1) % 23;
    for (int i = 0; i < 16; i++) {
        uint8_t b = tmpl_data[idx][i];
        gater_step_vol[i * 2]     = (b >> 2) & 3;
        gater_step_len[i * 2]     = b & 3;
        gater_step_vol[i * 2 + 1] = (b >> 6) & 3;
        gater_step_len[i * 2 + 1] = (b >> 4) & 3;
    }
}
#undef GS
uint16_t customGaterPatterns[8] = {
    0xAAAA, 0xAAAA, 0xAAAA, 0xAAAA, 0xAAAA, 0xAAAA, 0xAAAA, 0xAAAA
};
uint8_t customGaterNoteSizes[8] = {
    3, 3, 3, 3, 3, 3, 3, 3 // default: 1/8 note size
};
uint8_t selectedGaterPatternIdx = 0;
uint8_t gater_edit_cursor = 0;
volatile uint8_t gater_clear_state = 0;
uint8_t gater_undo_step = 255;
uint8_t gater_undo_val = 0;

volatile uint8_t gater_edit_mode = 0;
volatile uint8_t gater_edit_substate = 0; // 0 = Step Select, 1 = Pattern Select
volatile uint8_t gater_param_sel = 0;
volatile uint8_t gater_noteSize = 3; // default: 1/8 note size
volatile uint16_t gater_noteLength = 125;
volatile uint32_t gater_lastTime = 0;
volatile uint8_t gater_midiTicks = 0;
uint8_t gater_save_state = 0; // 0: Edit, 1: "SAVE?", 2: "SAVED"
bool midiClock = false;


// Deferred SysEx operations (processed safely outside of ISR in main loop)
volatile int8_t gater_pending_dump_req = -1;
volatile uint8_t gater_pending_save_mask = 0;

// EEPROM address for custom gater patterns (16 bytes total)
#define GATER_EEPROM_ADDR 0x6100
extern I2C_HandleTypeDef hi2c3;
extern I2C_HandleTypeDef hi2c1;
extern uint8_t eeprom_present;
extern uint8_t eeprom_addr;
extern I2C_HandleTypeDef* eeprom_h2c;

static I2C_HandleTypeDef* get_active_eeprom_i2c(void) {
    if (eeprom_h2c != NULL) return eeprom_h2c;
    if (HAL_I2C_IsDeviceReady(&hi2c3, 0xA0, 2, 100) == HAL_OK) {
        return &hi2c3;
    }
    if (HAL_I2C_IsDeviceReady(&hi2c1, 0xA0, 2, 100) == HAL_OK) {
        return &hi2c1;
    }
    return &hi2c3;
}

void load_gater_patterns_from_eeprom(void) {
    I2C_HandleTypeDef* h2c = get_active_eeprom_i2c();
    uint16_t dev_addr = (eeprom_addr != 0) ? eeprom_addr : 0xA0;

    // Check if EEPROM is responding
    if (HAL_I2C_IsDeviceReady(h2c, dev_addr, 2, 100) != HAL_OK) {
        return;
    }

    uint8_t temp[16];
    if (HAL_I2C_Mem_Read(h2c, dev_addr, GATER_EEPROM_ADDR, I2C_MEMADD_SIZE_16BIT, temp, 16, 200) == HAL_OK) {
        for (int i = 0; i < 8; i++) {
            uint16_t pattern = ((uint16_t)temp[i * 2] << 8) | temp[i * 2 + 1];
            // If the EEPROM is blank (contains 0xFFFF), we keep our default 0xAAAA
            if (pattern != 0xFFFF) {
                customGaterPatterns[i] = pattern;
            }
        }
    }

    uint8_t sizeTemp[8];
    if (HAL_I2C_Mem_Read(h2c, dev_addr, GATER_EEPROM_ADDR + 0x20, I2C_MEMADD_SIZE_16BIT, sizeTemp, 8, 200) == HAL_OK) {
        for (int i = 0; i < 8; i++) {
            if (sizeTemp[i] <= 5) {
                customGaterNoteSizes[i] = sizeTemp[i];
            }
        }
    }
    // Set initial active noteSize from loaded settings
    gater_noteSize = customGaterNoteSizes[selectedGaterPatternIdx];
    static const uint16_t seq_note_sizes_ms[6] = {1000, 500, 250, 125, 62, 31};
    gater_noteLength = seq_note_sizes_ms[gater_noteSize];
}

void save_gater_pattern_to_eeprom(uint8_t idx) {
    if (idx >= 8) return;

    I2C_HandleTypeDef* h2c = get_active_eeprom_i2c();
    uint16_t dev_addr = (eeprom_addr != 0) ? eeprom_addr : 0xA0;

    // Check if EEPROM is responding
    if (HAL_I2C_IsDeviceReady(h2c, dev_addr, 2, 100) != HAL_OK) {
        return;
    }

    uint16_t pattern = customGaterPatterns[idx];
    uint8_t temp[2] = {
        (uint8_t)(pattern >> 8),
        (uint8_t)(pattern & 0xFF)
    };

    HAL_I2C_Mem_Write(h2c, dev_addr, GATER_EEPROM_ADDR + (idx * 2), I2C_MEMADD_SIZE_16BIT, temp, 2, 200);
    // Wait for the EEPROM write cycle to complete
    while (HAL_I2C_IsDeviceReady(h2c, dev_addr, 2, 100) != HAL_OK);

    // Save noteSize as well
    uint8_t sizeVal = customGaterNoteSizes[idx];
    HAL_I2C_Mem_Write(h2c, dev_addr, GATER_EEPROM_ADDR + 0x20 + idx, I2C_MEMADD_SIZE_16BIT, &sizeVal, 1, 200);
    while (HAL_I2C_IsDeviceReady(h2c, dev_addr, 2, 100) != HAL_OK);
}

/**
 * @brief Single-purpose Gater SysEx payload router.
 *        Reassembles high/low 4-bit nibbles and updates active Gater states.
 */
void handle_gater_sysex_stream(uint8_t gater_cmd, uint8_t *payload, uint16_t payload_len) {
    if (payload == NULL) return;

    static const uint16_t seq_sizes_ms[6] = {1000, 500, 250, 125, 62, 31};

    switch (gater_cmd) {
        // Case 0x10 (Pattern Edit): Expects 4 nibbles (2 reassembled bytes).
        // Reassemble into a single uint16_t value and overwrite customGaterPatterns[selectedGaterPatternIdx].
        case 0x10: {
            if (payload_len < 4) return;
            if (selectedGaterPatternIdx < 8) {
                uint8_t hi_byte = (uint8_t)((payload[0] << 4) | (payload[1] & 0x0F));
                uint8_t lo_byte = (uint8_t)((payload[2] << 4) | (payload[3] & 0x0F));
                uint16_t ptn = ((uint16_t)hi_byte << 8) | lo_byte;
                customGaterPatterns[selectedGaterPatternIdx] = ptn;
                for (int s = 0; s < 16; s++) {
                    bool cur_on = (ptn & (1 << (15 - s))) != 0;
                    int next_s = (s + 1) % 16;
                    bool next_on = (ptn & (1 << (15 - next_s))) != 0;
                    gater_step_vol[s] = cur_on ? 3 : 0;
                    gater_step_len[s] = (cur_on && next_on) ? 3 : 1; // 3 = TIE, 1 = 50% NORM
                    gater_step_vol[s + 16] = gater_step_vol[s];
                    gater_step_len[s + 16] = gater_step_len[s];
                }
            }
            break;
        }

        // Case 0x11 (Note Size Change): Expects 2 nibbles (1 byte).
        // If byte_val <= 5, update customGaterNoteSizes[selectedGaterPatternIdx] and gater_noteSize,
        // then calculate new gater_noteLength using seq_sizes_ms.
        case 0x11: {
            if (payload_len < 2) return;
            uint8_t byte_val = (uint8_t)((payload[0] << 4) | (payload[1] & 0x0F));
            if (byte_val <= 5) {
                if (selectedGaterPatternIdx < 8) {
                    customGaterNoteSizes[selectedGaterPatternIdx] = byte_val;
                }
                gater_noteSize = byte_val;
                gater_noteLength = seq_sizes_ms[byte_val];
            }
            break;
        }

        // Case 0x12 (Pattern Index Slot Change): Expects 2 nibbles (1 byte).
        // If byte_val < 8, update selectedGaterPatternIdx to byte_val,
        // then update gater_noteSize and gater_noteLength to match data in newly selected slot.
        case 0x12: {
            if (payload_len < 2) return;
            uint8_t byte_val = (uint8_t)((payload[0] << 4) | (payload[1] & 0x0F));
            if (byte_val < 8) {
                selectedGaterPatternIdx = byte_val;
                uint16_t ptn = customGaterPatterns[selectedGaterPatternIdx];
                for (int s = 0; s < 16; s++) {
                    bool cur_on = (ptn & (1 << (15 - s))) != 0;
                    int next_s = (s + 1) % 16;
                    bool next_on = (ptn & (1 << (15 - next_s))) != 0;
                    gater_step_vol[s] = cur_on ? 3 : 0;
                    gater_step_len[s] = (cur_on && next_on) ? 3 : 1; // 3 = TIE, 1 = 50% NORM
                    gater_step_vol[s + 16] = gater_step_vol[s];
                    gater_step_len[s + 16] = gater_step_len[s];
                }
                uint8_t stored_size = customGaterNoteSizes[selectedGaterPatternIdx];
                if (stored_size <= 5) {
                    gater_noteSize = stored_size;
                    gater_noteLength = seq_sizes_ms[stored_size];
                }
            }
            break;
        }

        // Case 0x13 (Gater On/Off Switch): Expects 2 nibbles (1 byte).
        // Set gaterSw_LCD = (byte_val > 0) ? 1 : 0;
        case 0x13: {
            if (payload_len < 2) return;
            uint8_t byte_val = (uint8_t)((payload[0] << 4) | (payload[1] & 0x0F));
            gaterSw_LCD = (byte_val > 0) ? 1 : 0;
            break;
        }

        // Case 0x14 (Slew Rate Adjustment): Expects 2 nibbles (1 byte).
        // If byte_val <= 127, set gaterSlew_LCD = byte_val;
        case 0x14: {
            if (payload_len < 2) return;
            uint8_t byte_val = (uint8_t)((payload[0] << 4) | (payload[1] & 0x0F));
            if (byte_val <= 127) {
                gaterSlew_LCD = byte_val;
            }
            break;
        }

        // Case 0x15 (Dump All Patterns from H5 to Browser):
        // Deferred to main() loop outside of ISR to prevent USB endpoint deadlock
        case 0x15: {
            gater_pending_dump_req = 1;
            break;
        }

        // Case 0x16 (Commit Pattern to EEPROM): Expects 2 nibbles (slot index 0..7, or >=8 for all)
        // Deferred to main() loop outside of ISR to prevent I2C bus stalls during audio streaming
        case 0x16: {
            if (payload_len < 2) {
                gater_pending_save_mask |= (1 << (selectedGaterPatternIdx & 7));
            } else {
                uint8_t byte_val = (uint8_t)((payload[0] << 4) | (payload[1] & 0x0F));
                if (byte_val < 8) {
                    gater_pending_save_mask |= (1 << byte_val);
                } else {
                    gater_pending_save_mask = 0xFF; // All 8 patterns
                }
            }
            break;
        }

        // Case 0x17: Gater Active Steps 1..32 (expects 2 nibbles)
        case 0x17: {
            if (payload_len >= 2) {
                uint8_t byte_val = (uint8_t)(((payload[0] & 0x0F) << 4) | (payload[1] & 0x0F));
                if (byte_val >= 1 && byte_val <= 32) {
                    gater_active_steps = byte_val;
                    if (gater_step >= gater_active_steps) {
                        gater_step = 0;
                    }
                }
            }
            break;
        }

        // Case 0x18: Single Step Volume & Gate Length (expects 6 nibbles: stepIdx, vol, len)
        case 0x18: {
            if (payload_len >= 6) {
                uint8_t s_idx = (uint8_t)(((payload[0] & 0x0F) << 4) | (payload[1] & 0x0F));
                uint8_t vol   = (uint8_t)(((payload[2] & 0x0F) << 4) | (payload[3] & 0x0F));
                uint8_t len   = (uint8_t)(((payload[4] & 0x0F) << 4) | (payload[5] & 0x0F));
                if (s_idx < 32) {
                    gater_step_vol[s_idx] = vol & 3;
                    gater_step_len[s_idx] = len & 3;
                }
            }
            break;
        }

        // Case 0x19: Full 32-step Sync (expects 128 nibbles: 32 * [vol, len])
        case 0x19: {
            if (payload_len >= 128) {
                for (int s = 0; s < 32; s++) {
                    int p = s * 4;
                    uint8_t vol = (uint8_t)(((payload[p] & 0x0F) << 4) | (payload[p + 1] & 0x0F));
                    uint8_t len = (uint8_t)(((payload[p + 2] & 0x0F) << 4) | (payload[p + 3] & 0x0F));
                    gater_step_vol[s] = vol & 3;
                    gater_step_len[s] = len & 3;
                }
            }
            break;
        }

        default:
            break;
    }
}

/**
 * @brief Dumps all 8 Gater patterns and 8 note sizes to SysEx.
 */
void send_gater_sysex_dump(void) {
    uint8_t msg[64];
    uint16_t idx = 0;

    // SysEx Header
    msg[idx++] = SYSEX_START_BYTE;     // 0xF0
    msg[idx++] = SYSEX_MFR_ID;         // 0x7D
    msg[idx++] = SYSEX_MODEL_BYTE0;    // 'B'
    msg[idx++] = SYSEX_MODEL_BYTE1;    // 'P'
    msg[idx++] = SYSEX_MODEL_BYTE2;    // '5'
    msg[idx++] = SYSEX_DEVICE_ID;      // 0x01
    msg[idx++] = SYSEX_CMD_LIVE_TWEAK; // 0x01
    msg[idx++] = 0x15;                 // Gater Dump Response

    // 8 Patterns: 16-bit word per pattern -> 4 nibbles each = 32 nibbles
    for (int p = 0; p < 8; p++) {
        uint16_t ptn = customGaterPatterns[p];
        uint8_t hi = (uint8_t)(ptn >> 8);
        uint8_t lo = (uint8_t)(ptn & 0xFF);
        msg[idx++] = (hi >> 4) & 0x0F;
        msg[idx++] = hi & 0x0F;
        msg[idx++] = (lo >> 4) & 0x0F;
        msg[idx++] = lo & 0x0F;
    }

    // 8 Note division sizes: 1 byte each -> 2 nibbles each = 16 nibbles
    for (int s = 0; s < 8; s++) {
        uint8_t size = customGaterNoteSizes[s];
        msg[idx++] = (size >> 4) & 0x0F;
        msg[idx++] = size & 0x0F;
    }

    // Active Slot Index (2 nibbles)
    msg[idx++] = (selectedGaterPatternIdx >> 4) & 0x0F;
    msg[idx++] = selectedGaterPatternIdx & 0x0F;

    // Active Switch State (2 nibbles)
    msg[idx++] = (gaterSw_LCD >> 4) & 0x0F;
    msg[idx++] = gaterSw_LCD & 0x0F;

    // Active Slew (2 nibbles)
    msg[idx++] = (gaterSlew_LCD >> 4) & 0x0F;
    msg[idx++] = gaterSlew_LCD & 0x0F;

    // SysEx Terminator
    msg[idx++] = SYSEX_END_BYTE; // 0xF7

    midi_sysex_send(msg, idx);
}



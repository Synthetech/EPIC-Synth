#include "synth_params.h"
#include "delay.h"
#include "seq.h"
#include "gater.h"
#include "arp.h"
#include "audio_engine.h"
#include "i2c.h"
#include "ssd1306.h"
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
#include <string.h>

extern I2C_HandleTypeDef hi2c1;
extern I2C_HandleTypeDef hi2c3;

uint32_t save_toast_until = 0;
uint32_t load_toast_until = 0;


uint8_t eeprom_present = 0;
uint8_t eeprom_addr = 0x00;
I2C_HandleTypeDef* eeprom_h2c = NULL;

char psMemCopy[13] = "INIT PATCH  ";
char editBuf[10] = "INIT PATCH";

int engineMode = 0;
int paraphonic_mode = 0;
int flt_trigger_mode = 0;
int poly1_wave1 = 0;
int poly1_off1 = 0;

int poly2_wave1 = 0;
int poly2_wave2 = 1;
int poly2_detune = 12;
int poly2_off1 = 0;
int poly2_off2 = 0;

int fm_template = 0;
int fm_index = 64;
int fm_envdep = 0;
int fm_feedback = 0;
int fm_ratio = 0;

int super_wave = 0;
int super_spread = 64;        // Detune amount (0..127)
int super_stereo_width = 96;  // Stereo Pan & Phase Spreading (0..127)

int mono_sync = 0;
int mono_wave1 = 0;
int mono_wave2 = 1;
int mono_wave3 = 0;
int mono_detune = 12;
int mono_tune1 = 0;
int mono_tune2 = 0;
int mono_pdp = 0;

/* Phase 3: Classic Mode Globals */
int classic_playMode = 0; // 0=Poly, 1=Mono
int sub_wave = 0;         // 0=Square, 1=Triangle
int sub_oct = 0;          // 0=-1 Oct, 1=-2 Oct
int sub_vol = 0;          // 0..127
int fm_depth = 0;         // 0..127
int fm_env_mod = 0;       // -64..+63
int pwm_phase_mode = 0;   // 0=Free, 1=0 deg, 2=90 deg, 3=180 deg, 4=270 deg
int analog_drift = 0;     // 0..127
int mono_osc3_wave = 0;   // 0..3
int mono_osc3_tune = 0;   // -24..+24
int mono_osc3_detune = 0; // -64..+63
int mono_osc3_level = 127; // 0..127

const char* sub_wave_names[] = { "SQUARE", "TRIANGLE" };
const char* sub_oct_names[] = { "-1 OCT", "-2 OCT" };
const char* pwm_phase_names[] = { "FREE", "0 DEG", "90 DEG", "180 DEG", "270 DEG" };

int amp_velocity = 64;
int amp_volume = 100;
int amp_lfo_depth = 0;
int amp_lfo_rate = 32;
int amp_lfo_wave = 0;

int amp_atk = 10;
int amp_dec = 30;
int amp_sus = 127;
int amp_rel = 40;
int legato = 1;

const char* lfo_wave_names[] = { "TRIANGLE", "SINE", "SAW UP", "SAW DOWN", "SQUARE", "RANDOM" };

int trem_atk = 10;
int trem_sus = 127;
int trem_rel = 30;
int trem_inv = 0;
int trem_des = 0;
const char* trem_des_names[] = { "Speed", "Depth", "Speed+Dpth" };

int pitch_atk = 0;
int pitch_dec = 30;
int pitch_sus = 0;
int pitch_pdp = 0;
volatile int portamento = 0;
int pitch_bend_range = 12;
int vibr_speed = 64;
int vibr_depth = 0;
int vibr_wave = 0;

int vibr_atk = 10;
int vibr_sus = 127;
int vibr_rel = 30;
int vibr_inv = 0;
int vibr_des = 0;
const char* vibr_des_names[] = { "Speed", "Depth", "Speed+Dpth" };

int pwm_wav = 0;
int pwm_depth = 0;
int pwm_rate = 32;

int flt_cutoff = 127;
int flt_reso = 0;
int flt_type = 1;
int flt_lfo_wave = 0;
int flt_lfo_depth = 0;
int flt_lfo_speed = 32;

int flt_lfo_atk = 10;
int flt_lfo_sus = 127;
int flt_lfo_rel = 30;
int flt_lfo_inv = 0;
int flt_lfo_des = 0;
const char* flt_lfo_des_names[] = { "Speed", "Depth", "Speed+Dpth" };

const char* flt_types[] = { "OFF", "LowPass", "HighPass", "LowPassLT", "HighPassLT" };
const char* flt_lfo_waves[] = { "TRIANGLE", "SINE", "SAW UP", "SAW DOWN", "SQUARE", "RANDOM" };

/* Phase 2: Dual Filters & Pre-Drive */
int flt2_cutoff = 127;
int flt2_reso = 0;
int flt2_type = 0;       // 0=OFF (bypassed)
int flt_routing = 0;     // 0=Serial, 1=Parallel
int flt_link = 0;        // 0=Off, 1=On
int drive_amt = 0;       // 0=Clean (0..127)
int drive_curve = 0;     // 0=Off, 1=Tanh, 2=Diode, 3=Sine, 4=Moog FB
int flt_fm_amt = 0;       // 0..127 Filter FM depth
int flt_fm_src = 0;       // 0=OSC 1, 1=OSC 2, 2=SUB, 3=NOISE

const char* flt2_types[] = { "OFF", "LP 12", "HP 12", "BP 12", "NOTCH" };
const char* flt_routings[] = { "SERIAL", "PARALLEL" };
const char* flt_links[] = { "OFF", "LINKED" };
const char* drive_curves[] = { "OFF", "TANH", "DIODE", "SINE", "MOOG FB" };
const char* flt_fm_sources[] = { "OSC 1", "OSC 2", "SUB", "NOISE" };

int flt_atk = 0;
int flt_dec = 40;
int flt_sus = 0;
int flt_rel = 20;
int flt_eg_depth = 0;
int flt_vel = 0;

int key_trk_sw = 0;
int key_trk_dep = 64;
int key_trk_exp = 64;

uint8_t ArpSw_LCD = 0;
uint8_t ArpHold_LCD = 0;
uint8_t ArpOctPlus_LCD = 0;
uint8_t ArpNoteSize_LCD = 2; // Default to 1/4 note size
uint8_t ArpMode_LCD = 0;
const char* arpNoteSizes[] = { "1/1", "1/2", "1/4", "1/8", "1/16", "1/32" };
const char* arpModes[] = { "UP", "DOWN", "BOUNCE", "UP-QNT", "DOWN-QNT", "BNC-QNT", "UP-WALK", "DOWN-WALK", "BNC-WALK" };

uint8_t DelaySw_LCD = 0;
uint8_t DelayMode_LCD = 0;
uint8_t DelayTime_LCD = 64;
uint8_t DelayFb_LCD = 40;
uint8_t DelayMix_LCD = 30;
uint8_t DelayXpand_LCD = 0;
uint8_t DelayWow_LCD = 0;

uint8_t ChorusSw_LCD = 0;
uint8_t ChorusRate_LCD = 30;
uint8_t ChorusDepth_LCD = 50;
uint8_t ChorusMix_LCD = 50;

uint8_t PhaserSw_LCD = 0;
uint8_t PhaserRate_LCD = 35;
uint8_t PhaserDepth_LCD = 127;
uint8_t PhaserFb_LCD = 50;
uint8_t PhaserStages_LCD = 1;
uint8_t PhaserMix_LCD = 76;

uint8_t ReverbSw_LCD = 0;
uint8_t ReverbMode_LCD = 1;
uint8_t ReverbDecay_LCD = 64;
uint8_t ReverbDamp_LCD = 40;
uint8_t ReverbMix_LCD = 35;

uint8_t RingModSw_LCD = 0;
uint8_t RingModFreq_LCD = 50;
uint8_t RingModDepth_LCD = 64;
uint8_t RingModMix_LCD = 40;
uint8_t RingModLfo_LCD = 0;
uint8_t RingModTrk_LCD = 0;

uint8_t PanMode_LCD = 0;
uint8_t PanDepth_LCD = 64;
uint8_t PanRate_LCD = 64;
uint8_t PanCenter_LCD = 64;
uint8_t PanEnv_LCD = 0;
uint8_t PanPol_LCD = 0;

uint8_t ModWhlSel1_LCD = 0;
uint8_t ModWhlSel2_LCD = 0;
uint8_t ModWhlSel3_LCD = 0;

uint8_t ArpTempo_LCD = 51; // Default to 120 BPM (40 + (51 * 200) / 127 = 120 BPM)

// Global Utility & MIDI Configuration
uint8_t MidiSync_LCD = 0;   // 0 = Auto (lock to external 0xF8), 1 = Internal Only
uint8_t MidiRxCh_LCD = 0;   // 0 = OMNI (All channels), 1..16 = Channel 1..16
uint8_t MidiThru_LCD = 3;   // 0 = Synth Only, 1 = DIN->USB, 2 = USB->DIN, 3 = Full Duplex Bridge
uint8_t poly_glide_mode = 0; // 0 = LAST, 1 = VOICE, 2 = LEGATO
uint8_t ptn_lock_mode = 0;   // 0 = OFF, 1 = AUTO (keep if running), 2 = ON (always lock)
volatile uint32_t last_clock_tick_time = 0;

// Independent Last Event Trackers for USB and DIN MIDI Monitors
uint8_t usb_last_status = 0;
uint8_t usb_last_note = 0;
uint8_t usb_last_vel = 0;
uint8_t din_last_status = 0;
uint8_t din_last_note = 0;
uint8_t din_last_vel = 0;

const char* engine_names[] = { "Super Osc", "POLY-1 6-VOICE", "POLY-2 4-VOICE", "MONO 3-OSC", "4-OP FM 6-VOICE" };
const char* wave_names[] = { "SAW", "PULSE", "WAVESHAPER", "NOISE" };
const char* super_wave_names[] = { "SAW", "PULSE", "WAVESHAPER" };
const char* fm_templates[] = { "E-PIANO", "LATELYBASS", "BELLS", "ORGAN", "BRASS", "CUSTOM" };

void check_eeprom(void) {
    if (HAL_I2C_IsDeviceReady(&hi2c3, 0xA0, 2, 100) == HAL_OK) {
        eeprom_present = 1;
        eeprom_addr = 0xA0;
        eeprom_h2c = &hi2c3;
    } else if (HAL_I2C_IsDeviceReady(&hi2c1, 0xA0, 2, 100) == HAL_OK) {
        eeprom_present = 1;
        eeprom_addr = 0xA0;
        eeprom_h2c = &hi2c1;
    } else {
        eeprom_present = 0;
    }
}

uint8_t activePresetBank = 0;    // 0=Factory (P), 1=User (U)
uint8_t activePresetSlot = 0;    // 0..127
uint8_t activePresetCategory = 0;
uint8_t targetUserSlot = 1;
char targetSlotName[13] = "USER 001    ";
char user_preset_names[TOTAL_PRESETS_PER_BANK][13];
uint8_t user_preset_categories[TOTAL_PRESETS_PER_BANK];
bool user_cache_initialized = false;

const char* category_names[CAT_COUNT] = {
    "INIT", "LEAD", "BASS", "PAD", "STRINGS", "PLUCK", "ARP", "GATER", "KEYS", "FX"
};

const char* seq_beat_loop_names[SEQ_BL_COUNT] = {
    "ALL", "B1", "B2", "B3", "B4", "1-2", "2-3", "3-4", "1,3", "2,4", "1,4",
    "1-3", "2-4", "1,2,4", "1,3,4"
};

static void eeprom_i2c_recover(void) {
    if (!eeprom_present || eeprom_h2c == NULL) return;
    if (eeprom_h2c->State != HAL_I2C_STATE_READY || eeprom_h2c->ErrorCode != HAL_I2C_ERROR_NONE) {
        __HAL_I2C_DISABLE(eeprom_h2c);
        __HAL_I2C_CLEAR_FLAG(eeprom_h2c, I2C_FLAG_AF | I2C_FLAG_BERR | I2C_FLAG_ARLO | I2C_FLAG_OVR | I2C_FLAG_STOPF);
        __HAL_I2C_ENABLE(eeprom_h2c);
        eeprom_h2c->State = HAL_I2C_STATE_READY;
        eeprom_h2c->Mode = HAL_I2C_MODE_NONE;
        eeprom_h2c->ErrorCode = HAL_I2C_ERROR_NONE;
    }
}

// Safe page-boundary compliant EEPROM write (prevents 64-byte rollover on 24C256)
static bool eeprom_write_safe(uint16_t addr, const uint8_t* data, uint16_t len) {
    if (!eeprom_present || eeprom_h2c == NULL) return false;
    uint16_t offset = 0;
    while (offset < len) {
        uint16_t curr_addr = addr + offset;
        uint16_t page_offset = curr_addr % 64;
        uint16_t chunk = 64 - page_offset;
        if (chunk > (len - offset)) chunk = len - offset;

        // Wait for OLED DMA to finish if sharing I2C1
        if (eeprom_h2c == &hi2c1) {
            uint32_t t_dma = HAL_GetTick();
            while (oled_dma_busy && (HAL_GetTick() - t_dma < 50));
        }

        bool chunk_ok = false;
        for (int retry = 0; retry < 5; retry++) {
            __HAL_I2C_CLEAR_FLAG(eeprom_h2c, I2C_FLAG_AF | I2C_FLAG_BERR | I2C_FLAG_ARLO | I2C_FLAG_OVR | I2C_FLAG_STOPF);
            eeprom_h2c->ErrorCode = HAL_I2C_ERROR_NONE;
            eeprom_h2c->State = HAL_I2C_STATE_READY;
            eeprom_h2c->Mode = HAL_I2C_MODE_NONE;

            if (HAL_I2C_Mem_Write(eeprom_h2c, eeprom_addr, curr_addr, I2C_MEMADD_SIZE_16BIT, (uint8_t*)(data + offset), chunk, 100) == HAL_OK) {
                chunk_ok = true;
                break;
            }
            HAL_Delay(5);
        }

        if (!chunk_ok) {
            return false;
        }

        offset += chunk;
        
        // 24C256 internal self-timed page write cycle is max 5ms; wait 8ms safely
        HAL_Delay(8);
    }
    return true;
}

void preset_init_cache(void) {
    // Fill RAM cache with clean authentic backup defaults first
    for (int i = 0; i < TOTAL_PRESETS_PER_BANK; i++) {
        SynthPreset def_p;
        build_default_user_preset(i, &def_p);
        strncpy(user_preset_names[i], def_p.name, 13);
        user_preset_names[i][12] = '\0';
        user_preset_categories[i] = def_p.category;
    }

    if (!eeprom_present || eeprom_h2c == NULL) {
        user_cache_initialized = true;
        return;
    }

    // Read 14 bytes header per preset (13 bytes name + 1 byte category at index 13)
    uint8_t hdr[14];
    for (int i = 0; i < TOTAL_PRESETS_PER_BANK; i++) {
        uint16_t addr = PRESET_EEPROM_BASE_ADDR + (PRESET_SIZE * i);
        __HAL_I2C_CLEAR_FLAG(eeprom_h2c, I2C_FLAG_AF | I2C_FLAG_BERR | I2C_FLAG_ARLO | I2C_FLAG_OVR);
        if (HAL_I2C_Mem_Read(eeprom_h2c, eeprom_addr, addr, I2C_MEMADD_SIZE_16BIT, hdr, 14, 20) == HAL_OK) {
            // Strictly validate: printable ASCII name, valid category < CAT_COUNT, and not erased (0xFF)
            if (hdr[0] >= 32 && hdr[0] <= 126 && hdr[1] >= 32 && hdr[1] <= 126 && hdr[13] < CAT_COUNT) {
                hdr[12] = '\0';
                for (int c = 0; c < 12; c++) {
                    if (hdr[c] < 32 || hdr[c] > 126) hdr[c] = ' ';
                }
                strncpy(user_preset_names[i], (char*)hdr, 13);
                user_preset_names[i][12] = '\0';
                user_preset_categories[i] = hdr[13];
            }
        }
    }
    user_cache_initialized = true;
}

void preset_serialize_from_engine(SynthPreset* p, const char* name, uint8_t category) {
    if (!p) return;
    memset(p, 0, sizeof(SynthPreset));

    if (name && strlen(name) > 0) {
        strncpy(p->name, name, 12);
        p->name[12] = '\0';
    } else {
        strncpy(p->name, "INIT PATCH", 9);
        p->name[12] = '\0';
    }
    p->category = (category < CAT_COUNT) ? category : CAT_INIT;

    // Oscillators
    if (engineMode == 0) {
        p->engineMode = 0; // SUPER OSC
    } else if (engineMode == 2) {
        p->engineMode = 4; // 4-OP FM (compatibility)
    } else {
        p->engineMode = (classic_playMode == 1) ? 3 : 2; // CLASSIC: 2=Poly, 3=Mono
    }
    p->poly1_wave1  = (uint8_t)poly1_wave1;
    p->poly1_off1   = (int8_t)poly1_off1;
    p->poly2_wave1  = (uint8_t)poly2_wave1;
    p->poly2_wave2  = (uint8_t)poly2_wave2;
    p->poly2_detune = (uint8_t)poly2_detune;
    p->poly2_off1   = (int8_t)poly2_off1;
    p->poly2_off2   = (int8_t)poly2_off2;
    p->fm_template  = (uint8_t)fm_template;
    p->fm_index     = (uint8_t)fm_index;
    p->fm_envdep    = (int8_t)fm_envdep;
    p->fm_feedback  = (uint8_t)fm_feedback;
    p->fm_ratio     = (int8_t)fm_ratio;
    p->super_wave   = (uint8_t)super_wave;
    p->super_spread = (uint8_t)super_spread;
    p->mono_sync    = (uint8_t)mono_sync;
    p->mono_wave1   = (uint8_t)mono_wave1;
    p->mono_wave2   = (uint8_t)mono_wave2;
    p->mono_wave3   = (uint8_t)mono_wave3;
    p->mono_detune  = (uint8_t)mono_detune;
    p->mono_tune1   = (int8_t)mono_tune1;
    p->mono_tune2   = (int8_t)mono_tune2;
    p->mono_pdp     = (int8_t)mono_pdp;

    // Amp
    p->amp_atk      = (uint8_t)amp_atk;
    p->amp_dec      = (uint8_t)amp_dec;
    p->amp_sus      = (uint8_t)amp_sus;
    p->amp_rel      = (uint8_t)amp_rel;
    p->legato       = (uint8_t)legato;
    p->amp_velocity = (uint8_t)amp_velocity;
    p->amp_volume   = (uint8_t)amp_volume;
    p->amp_lfo_depth= (uint8_t)amp_lfo_depth;
    p->amp_lfo_rate = (uint8_t)amp_lfo_rate;
    p->amp_lfo_wave = (uint8_t)amp_lfo_wave;
    p->trem_atk     = (uint8_t)trem_atk;
    p->trem_sus     = (uint8_t)trem_sus;
    p->trem_rel     = (uint8_t)trem_rel;
    p->trem_inv     = (uint8_t)trem_inv;
    p->trem_des     = (uint8_t)trem_des;

    // Pitch
    p->pitch_atk    = (uint8_t)pitch_atk;
    p->pitch_dec    = (uint8_t)pitch_dec;
    p->pitch_sus    = (uint8_t)pitch_sus;
    p->pitch_pdp    = (int8_t)pitch_pdp;
    p->portamento   = (uint8_t)portamento;
    p->pitch_bend_range = (uint8_t)pitch_bend_range;
    p->vibr_speed   = (uint8_t)vibr_speed;
    p->vibr_depth   = (uint8_t)vibr_depth;
    p->vibr_wave    = (uint8_t)vibr_wave;
    p->vibr_atk     = (uint8_t)vibr_atk;
    p->vibr_sus     = (uint8_t)vibr_sus;
    p->vibr_rel     = (uint8_t)vibr_rel;
    p->vibr_inv     = (uint8_t)vibr_inv;
    p->vibr_des     = (uint8_t)vibr_des;

    // PWM
    p->pwm_wav      = (uint8_t)pwm_wav;
    p->pwm_depth    = (uint8_t)pwm_depth;
    p->pwm_rate     = (uint8_t)pwm_rate;

    // Filter
    p->flt_cutoff   = (uint8_t)flt_cutoff;
    p->flt_reso     = (uint8_t)flt_reso;
    p->flt_type     = (uint8_t)flt_type;
    p->flt_atk      = (uint8_t)flt_atk;
    p->flt_dec      = (uint8_t)flt_dec;
    p->flt_sus      = (uint8_t)flt_sus;
    p->flt_rel      = (uint8_t)flt_rel;
    p->flt_eg_depth = (int8_t)flt_eg_depth;
    p->flt_vel      = (uint8_t)flt_vel;
    p->flt_lfo_wave = (uint8_t)flt_lfo_wave;
    p->flt_lfo_depth= (uint8_t)flt_lfo_depth;
    p->flt_lfo_speed= (uint8_t)flt_lfo_speed;
    p->flt_lfo_atk  = (uint8_t)flt_lfo_atk;
    p->flt_lfo_sus  = (uint8_t)flt_lfo_sus;
    p->flt_lfo_rel  = (uint8_t)flt_lfo_rel;
    p->flt_lfo_inv  = (uint8_t)flt_lfo_inv;
    p->flt_lfo_des  = (uint8_t)flt_lfo_des;
    p->key_trk_sw   = (uint8_t)key_trk_sw;
    p->key_trk_dep  = (uint8_t)key_trk_dep;
    p->key_trk_exp  = (uint8_t)key_trk_exp;

    /* Phase 2: Dual Filters & Pre-Drive */
    p->flt2_cutoff   = (uint8_t)flt2_cutoff;
    p->flt2_reso     = (uint8_t)flt2_reso;
    p->flt2_type     = (uint8_t)flt2_type;
    p->flt_routing   = (uint8_t)flt_routing;
    p->flt_link      = (uint8_t)flt_link;
    p->drive_amt     = (uint8_t)drive_amt;
    p->drive_curve   = (uint8_t)drive_curve;
    p->flt_fm_amt    = (uint8_t)flt_fm_amt;
    p->flt_fm_src    = (uint8_t)flt_fm_src;
    p->super_stereo_width = (uint8_t)super_stereo_width;

    /* Phase 3: Classic Mode Oscillator Enhancements */
    p->classic_playMode = (uint8_t)classic_playMode;
    p->sub_wave         = (uint8_t)sub_wave;
    p->sub_oct          = (uint8_t)sub_oct;
    p->sub_vol          = (uint8_t)sub_vol;
    p->fm_depth         = (uint8_t)fm_depth;
    p->fm_env_mod       = (int8_t)fm_env_mod;
    p->pwm_phase_mode   = (uint8_t)pwm_phase_mode;
    p->analog_drift     = (uint8_t)analog_drift;
    p->mono_osc3_wave   = (uint8_t)mono_osc3_wave;
    p->mono_osc3_tune   = (int8_t)mono_osc3_tune;
    p->mono_osc3_detune = (uint8_t)mono_osc3_detune;
    p->mono_osc3_level  = (uint8_t)mono_osc3_level;

    // Effects
    p->DelaySw_LCD    = DelaySw_LCD;
    p->DelayMode_LCD  = DelayMode_LCD;
    p->DelayTime_LCD  = DelayTime_LCD;
    p->DelayFb_LCD    = DelayFb_LCD;
    p->DelayMix_LCD   = DelayMix_LCD;
    p->DelayXpand_LCD = DelayXpand_LCD;
    p->DelayWow_LCD   = DelayWow_LCD;

    p->ChorusSw_LCD   = ChorusSw_LCD;
    p->ChorusRate_LCD = ChorusRate_LCD;
    p->ChorusDepth_LCD= ChorusDepth_LCD;
    p->ChorusMix_LCD  = ChorusMix_LCD;

    p->PhaserSw_LCD    = PhaserSw_LCD;
    p->PhaserRate_LCD  = PhaserRate_LCD;
    p->PhaserDepth_LCD = PhaserDepth_LCD;
    p->PhaserFb_LCD    = PhaserFb_LCD;
    p->PhaserStages_LCD= PhaserStages_LCD;
    p->PhaserMix_LCD   = PhaserMix_LCD;

    p->ReverbSw_LCD   = ReverbSw_LCD;
    p->ReverbMode_LCD = ReverbMode_LCD;
    p->ReverbDecay_LCD= ReverbDecay_LCD;
    p->ReverbDamp_LCD = ReverbDamp_LCD;
    p->ReverbMix_LCD  = ReverbMix_LCD;

    p->RingModSw_LCD  = RingModSw_LCD;
    p->RingModFreq_LCD= RingModFreq_LCD;
    p->RingModDepth_LCD= RingModDepth_LCD;
    p->RingModMix_LCD = RingModMix_LCD;
    p->RingModLfo_LCD = RingModLfo_LCD;
    p->RingModTrk_LCD = RingModTrk_LCD;

    // ModWheel & Arp
    p->ModWhlSel1_LCD = ModWhlSel1_LCD;
    p->ModWhlSel2_LCD = ModWhlSel2_LCD;
    p->ModWhlSel3_LCD = ModWhlSel3_LCD;
    p->ArpSw_LCD      = ArpSw_LCD;
    p->ArpHold_LCD    = ArpHold_LCD;
    p->ArpOctPlus_LCD = ArpOctPlus_LCD;
    p->ArpNoteSize_LCD= ArpNoteSize_LCD;
    p->ArpMode_LCD    = ArpMode_LCD;
    p->ArpTempo_LCD   = ArpTempo_LCD;

    // Gater (Pattern 1 is the dedicated patch slot)
    p->gaterSw_LCD       = gaterSw_LCD;
    p->gaterPtn_LCD      = 0;
    uint16_t ptn_mask = 0;
    for (int i = 0; i < 16; i++) {
        if (gater_step_vol[i] > 0) ptn_mask |= (1 << (15 - i));
    }
    p->gaterPattern_LCD  = ptn_mask;
    customGaterPatterns[0] = ptn_mask;
    p->gaterNoteSize_LCD = (gaterNoteSize_LCD <= 5) ? gaterNoteSize_LCD : 3;
    memcpy(p->gater_step_vol, gater_step_vol, 32);
    memcpy(p->gater_step_len, gater_step_len, 32);
    p->gater_active_steps = gater_active_steps;
    gater_snapshot_preset();

    // Sequencer (Saved directly with each patch)
    for (int s = 0; s < 16; s++) {
        p->seq_notes[s] = customSeqPatterns[0].notes[s];
        p->seq_notes_ext[s] = customSeqPatterns[0].notes[s + 16];
    }
    p->seq_ties     = (uint16_t)(customSeqPatterns[0].ties & 0xFFFF);
    p->seq_ties_ext = (uint16_t)((customSeqPatterns[0].ties >> 16) & 0xFFFF);
    memcpy(p->seq_velocities, (void*)customSeqPatterns[0].velocities, 32);
    memcpy(p->seq_gate_lengths, (void*)customSeqPatterns[0].gate_lengths, 32);
    p->seq_noteSize = (customSeqPatterns[0].noteSize <= 5) ? customSeqPatterns[0].noteSize : 3;
    p->seq_range    = (customSeqPatterns[0].range >= 1 && customSeqPatterns[0].range <= 32) ? customSeqPatterns[0].range : 16;
    p->seq_active_steps = p->seq_range;
    p->seq_playMode = (seq_play_mode <= 3) ? seq_play_mode : 0;
    p->seq_loopMode = (seq_loop_mode <= 3) ? seq_loop_mode : 0;
    p->seq_scaleIdx = (seq_scale_idx <= 8) ? seq_scale_idx : 0;
    p->seq_beatLoop = (seq_beat_loop == 255) ? 0 : seq_beat_loop;
    p->paraphonic_mode = (uint8_t)paraphonic_mode;
    p->pan_mode      = PanMode_LCD;
    p->pan_depth     = PanDepth_LCD;
    p->pan_rate      = PanRate_LCD;
    p->pan_center    = PanCenter_LCD;
    p->pan_env_mod   = PanEnv_LCD;
    p->pan_polarity  = PanPol_LCD;
    for (int r = 0; r < 8; r++) {
        p->reserved[r] = 0;
    }
}

void preset_apply_to_engine(const SynthPreset* p) {
    if (!p) return;

    // Purge any held notes, latched chords, and active voices from the previous preset
    arp_stop();
    audio_all_notes_off();

    strncpy(psMemCopy, p->name, 12);
    psMemCopy[12] = '\0';
    activePresetCategory = (p->category < CAT_COUNT) ? p->category : CAT_INIT;

    uint8_t raw_eng = p->engineMode;
    if (raw_eng == 0) {
        engineMode = 0; // SUPER OSC
    } else if (raw_eng == 4) {
        engineMode = 2; // 4-OP FM
    } else if (raw_eng == 2 && (p->fm_template > 0 || (p->fm_index > 0 && p->poly2_wave1 == 0 && p->poly2_detune == 0))) {
        // Fallback for presets saved with unified engineMode=2 from older builds
        engineMode = 2; // 4-OP FM
    } else {
        // Unified CLASSIC (1): Poly-1 (1), Poly-2 (2), or Mono (3)
        engineMode = 1;
        if (raw_eng == 3 || p->classic_playMode == 1) {
            classic_playMode = 1; // MONO
        } else {
            classic_playMode = 0; // POLY (raw_eng 1 or 2)
        }
    }
    poly1_wave1  = p->poly1_wave1;
    poly1_off1   = p->poly1_off1;
    poly2_wave1  = (raw_eng == 1 && p->poly2_wave1 == 0 && p->poly1_wave1 != 0) ? p->poly1_wave1 : p->poly2_wave1;
    poly2_wave2  = p->poly2_wave2;
    poly2_detune = p->poly2_detune;
    poly2_off1   = (raw_eng == 1 && p->poly2_off1 == 0 && p->poly1_off1 != 0) ? p->poly1_off1 : p->poly2_off1;
    poly2_off2   = p->poly2_off2;
    fm_template  = p->fm_template;
    fm_index     = p->fm_index;
    fm_envdep    = p->fm_envdep;
    fm_feedback  = p->fm_feedback;
    fm_ratio     = p->fm_ratio;
    super_wave   = p->super_wave;
    super_spread = p->super_spread;
    mono_sync    = p->mono_sync;
    mono_wave1   = p->mono_wave1;
    mono_wave2   = p->mono_wave2;
    mono_wave3   = p->mono_wave3;
    mono_detune  = p->mono_detune;
    mono_tune1   = p->mono_tune1;
    mono_tune2   = p->mono_tune2;
    mono_pdp     = p->mono_pdp;

    amp_atk      = p->amp_atk;
    amp_dec      = p->amp_dec;
    amp_sus      = p->amp_sus;
    amp_rel      = p->amp_rel;
    legato       = p->legato;
    amp_velocity = p->amp_velocity;
    amp_volume   = p->amp_volume;
    amp_lfo_depth= p->amp_lfo_depth;
    amp_lfo_rate = p->amp_lfo_rate;
    amp_lfo_wave = p->amp_lfo_wave;
    trem_atk     = p->trem_atk;
    trem_sus     = p->trem_sus;
    trem_rel     = p->trem_rel;
    trem_inv     = p->trem_inv;
    trem_des     = p->trem_des;

    pitch_atk    = p->pitch_atk;
    pitch_dec    = p->pitch_dec;
    pitch_sus    = p->pitch_sus;
    pitch_pdp    = p->pitch_pdp;
    portamento   = p->portamento;
    pitch_bend_range = p->pitch_bend_range;
    vibr_speed   = p->vibr_speed;
    vibr_depth   = p->vibr_depth;
    vibr_wave    = p->vibr_wave;
    vibr_atk     = p->vibr_atk;
    vibr_sus     = p->vibr_sus;
    vibr_rel     = p->vibr_rel;
    vibr_inv     = p->vibr_inv;
    vibr_des     = p->vibr_des;

    pwm_wav      = p->pwm_wav;
    pwm_depth    = p->pwm_depth;
    pwm_rate     = p->pwm_rate;

    flt_cutoff   = p->flt_cutoff;
    flt_reso     = p->flt_reso;
    flt_type     = p->flt_type;
    flt_atk      = p->flt_atk;
    flt_dec      = p->flt_dec;
    flt_sus      = p->flt_sus;
    flt_rel      = p->flt_rel;
    flt_eg_depth = p->flt_eg_depth;
    flt_vel      = p->flt_vel;
    flt_lfo_wave = p->flt_lfo_wave;
    flt_lfo_depth= p->flt_lfo_depth;
    flt_lfo_speed= p->flt_lfo_speed;
    flt_lfo_atk  = p->flt_lfo_atk;
    flt_lfo_sus  = p->flt_lfo_sus;
    flt_lfo_rel  = p->flt_lfo_rel;
    flt_lfo_inv  = p->flt_lfo_inv;
    flt_lfo_des  = p->flt_lfo_des;
    key_trk_sw   = p->key_trk_sw;
    key_trk_dep  = p->key_trk_dep;
    key_trk_exp  = p->key_trk_exp;

    /* Phase 2: Dual Filters & Pre-Drive */
    flt2_cutoff   = (p->flt2_cutoff <= 127) ? p->flt2_cutoff : 127;
    flt2_reso     = (p->flt2_reso <= 127) ? p->flt2_reso : 0;
    flt2_type     = (p->flt2_type <= 4) ? p->flt2_type : 0;
    flt_routing   = (p->flt_routing <= 1) ? p->flt_routing : 0;
    flt_link      = (p->flt_link <= 1) ? p->flt_link : 0;
    drive_amt     = (p->drive_amt <= 127) ? p->drive_amt : 0;
    drive_curve   = (p->drive_curve <= 4) ? p->drive_curve : 0;
    flt_fm_amt    = (p->flt_fm_amt <= 127) ? p->flt_fm_amt : 0;
    flt_fm_src    = (p->flt_fm_src <= 3) ? p->flt_fm_src : 0;
    super_stereo_width = (p->super_stereo_width <= 127) ? p->super_stereo_width : 96;
    paraphonic_mode = (p->paraphonic_mode <= 1) ? p->paraphonic_mode : 0;

    /* Phase 3: Classic Mode Oscillator Enhancements */
    classic_playMode = (p->classic_playMode <= 1) ? p->classic_playMode : ((p->engineMode == 3) ? 1 : 0);
    sub_wave         = (p->sub_wave <= 1) ? p->sub_wave : 0;
    sub_oct          = (p->sub_oct <= 1) ? p->sub_oct : 0;
    sub_vol          = (p->sub_vol <= 127) ? p->sub_vol : 0;
    fm_depth         = (p->fm_depth <= 127) ? p->fm_depth : 0;
    fm_env_mod       = (p->fm_env_mod >= -64 && p->fm_env_mod <= 63) ? p->fm_env_mod : 0;
    pwm_phase_mode   = (p->pwm_phase_mode <= 4) ? p->pwm_phase_mode : 0;
    analog_drift     = (p->analog_drift <= 127) ? p->analog_drift : 0;
    mono_osc3_wave   = (p->mono_osc3_wave <= 4) ? p->mono_osc3_wave : p->mono_wave3;
    mono_osc3_tune   = (p->mono_osc3_tune >= -24 && p->mono_osc3_tune <= 24) ? p->mono_osc3_tune : 0;
    mono_osc3_detune = (p->mono_osc3_detune <= 127) ? p->mono_osc3_detune : p->mono_detune;
    mono_osc3_level  = (p->mono_osc3_level <= 127) ? p->mono_osc3_level : 127;

    DelaySw_LCD    = p->DelaySw_LCD;
    DelayMode_LCD  = p->DelayMode_LCD;
    DelayTime_LCD  = p->DelayTime_LCD;
    DelayFb_LCD    = p->DelayFb_LCD;
    DelayMix_LCD   = p->DelayMix_LCD;
    DelayXpand_LCD = p->DelayXpand_LCD;
    DelayWow_LCD   = p->DelayWow_LCD;

    ChorusSw_LCD   = p->ChorusSw_LCD;
    ChorusRate_LCD = p->ChorusRate_LCD;
    ChorusDepth_LCD= p->ChorusDepth_LCD;
    ChorusMix_LCD  = p->ChorusMix_LCD;

    PhaserSw_LCD    = p->PhaserSw_LCD;
    PhaserRate_LCD  = p->PhaserRate_LCD;
    PhaserDepth_LCD = p->PhaserDepth_LCD;
    PhaserFb_LCD    = p->PhaserFb_LCD;
    PhaserStages_LCD= p->PhaserStages_LCD;
    PhaserMix_LCD   = p->PhaserMix_LCD;

    ReverbSw_LCD   = p->ReverbSw_LCD;
    ReverbMode_LCD = p->ReverbMode_LCD;
    ReverbDecay_LCD= p->ReverbDecay_LCD;
    ReverbDamp_LCD = p->ReverbDamp_LCD;
    ReverbMix_LCD  = p->ReverbMix_LCD;

    RingModSw_LCD  = p->RingModSw_LCD;
    RingModFreq_LCD= p->RingModFreq_LCD;
    RingModDepth_LCD= p->RingModDepth_LCD;
    RingModMix_LCD = p->RingModMix_LCD;
    RingModLfo_LCD = p->RingModLfo_LCD;
    RingModTrk_LCD = p->RingModTrk_LCD;

    PanMode_LCD   = (p->pan_mode <= 16) ? p->pan_mode : 0;
    if (p->pan_depth == 0 && p->pan_rate == 0 && p->pan_center == 0) {
        PanDepth_LCD  = 64;
        PanRate_LCD   = 64;
        PanCenter_LCD = 64;
    } else {
        PanDepth_LCD  = (p->pan_depth <= 127) ? p->pan_depth : 64;
        PanRate_LCD   = (p->pan_rate <= 127) ? p->pan_rate : 64;
        PanCenter_LCD = (p->pan_center <= 127) ? p->pan_center : 64;
        if (PanCenter_LCD == 0 && p->pan_mode == 0) PanCenter_LCD = 64;
    }
    PanEnv_LCD    = (p->pan_env_mod <= 3) ? p->pan_env_mod : 0;
    PanPol_LCD    = (p->pan_polarity <= 2) ? p->pan_polarity : 0;

    ModWhlSel1_LCD = p->ModWhlSel1_LCD;
    ModWhlSel2_LCD = p->ModWhlSel2_LCD;
    ModWhlSel3_LCD = p->ModWhlSel3_LCD;
    ArpSw_LCD      = p->ArpSw_LCD;
    ArpHold_LCD    = p->ArpHold_LCD;
    ArpOctPlus_LCD = p->ArpOctPlus_LCD;
    ArpNoteSize_LCD= (p->ArpNoteSize_LCD == 0 || p->ArpNoteSize_LCD > 5) ? 2 : p->ArpNoteSize_LCD;
    ArpMode_LCD    = (p->ArpMode_LCD <= 8) ? p->ArpMode_LCD : 0;
    ArpTempo_LCD   = (p->ArpTempo_LCD == 0 || p->ArpTempo_LCD == 120) ? 51 : p->ArpTempo_LCD;

    // Gater (Pattern 1 is the dedicated patch slot)
    gaterSw_LCD    = p->gaterSw_LCD;
    gaterPtn_LCD   = 0;
    selectedGaterPatternIdx = 0;
    customGaterPatterns[0] = (p->gaterPattern_LCD != 0) ? p->gaterPattern_LCD : 0xAAAA;
    customGaterNoteSizes[0] = (p->gaterNoteSize_LCD <= 5) ? p->gaterNoteSize_LCD : 3;
    gater_noteSize = (p->gaterNoteSize_LCD <= 5) ? p->gaterNoteSize_LCD : 3;
    gaterNoteSize_LCD = gater_noteSize;
    {
        bool gater_has_data = false;
        for (int i = 0; i < 32; i++) {
            if (p->gater_step_vol[i] != 0) { gater_has_data = true; break; }
        }
        if (gater_has_data) {
            memcpy(gater_step_vol, p->gater_step_vol, 32);
            memcpy(gater_step_len, p->gater_step_len, 32);
            gater_active_steps = (p->gater_active_steps >= 1 && p->gater_active_steps <= 32) ? p->gater_active_steps : 16;
            uint16_t ptn_m = 0;
            for (int i = 0; i < 16; i++) {
                if (gater_step_vol[i] > 0) ptn_m |= (1 << (15 - i));
            }
            customGaterPatterns[0] = ptn_m;
        } else {
            /* Decode authentic 16-bit preset pattern */
            uint16_t ptn = p->gaterPattern_LCD;
            if (ptn == 0 && p->gaterPtn_LCD < 8) {
                ptn = GATER_PATTERNS[p->gaterPtn_LCD];
            }
            if (ptn != 0) {
                for (int i = 0; i < 16; i++) {
                    bool on = (ptn & (1 << (15 - i))) != 0;
                    if (on) {
                        gater_step_vol[i] = 3; /* ACCENT full volume */
                        gater_step_len[i] = 3;  /* 100% full length / TIE */
                    } else {
                        gater_step_vol[i] = 0; /* OFF */
                        gater_step_len[i] = 1;  /* 50% */
                    }
                    gater_step_vol[i + 16] = gater_step_vol[i];
                    gater_step_len[i + 16] = gater_step_len[i];
                }
            } else {
                load_gater_template(1);
            }
            gater_active_steps = (p->gater_active_steps >= 1 && p->gater_active_steps <= 32) ? p->gater_active_steps : 16;
        }
        gater_snapshot_preset();
    }
    static const uint16_t seq_sizes_ms[6] = {1000, 500, 250, 125, 62, 31};
    gater_noteLength = seq_sizes_ms[gater_noteSize];

    // Sequencer (Restore per-patch sequence)
    if (p->seq_range < 1 || p->seq_range > 32 || p->seq_noteSize > 5) {
        // Blank or uninitialized: default to clean rests
        for (int s = 0; s < 32; s++) {
            customSeqPatterns[0].notes[s] = 0;
            customSeqPatterns[0].velocities[s] = 100;
            customSeqPatterns[0].gate_lengths[s] = 1; // 50%
        }
        customSeqPatterns[0].ties     = 0;
        customSeqPatterns[0].noteSize = 3; // 8th note
        customSeqPatterns[0].range    = 16;
        seq_active_steps = 16;
        seq_set_play_mode(0); // OFF (clears notes & phase cleanly)
        seq_loop_mode = 0; // Fwd
        seq_scale_idx = 0; // Chromatic (OFF)
        seq_beat_loop = 0; // ALL
    } else {
        uint8_t effective_range = (p->seq_active_steps >= 1 && p->seq_active_steps <= 32)
                                    ? p->seq_active_steps
                                    : ((p->seq_range >= 1 && p->seq_range <= 32) ? p->seq_range : 16);
        customSeqPatterns[0].range = effective_range;
        seq_active_steps = effective_range;
        customSeqPatterns[0].noteSize = p->seq_noteSize;
        uint8_t pm = (p->seq_playMode <= 3) ? p->seq_playMode : 0;
        if (pm == 3) {
            /* Preset saved in FREE mode: arm FREE for PLAY button, stay OFF until PLAY is pressed */
            seq_set_play_mode(0);
            seq_last_active_mode = 3;
        } else {
            seq_set_play_mode(pm);
        }
        seq_loop_mode = (p->seq_loopMode <= 3) ? p->seq_loopMode : 0;
        seq_scale_idx = (p->seq_scaleIdx <= 8) ? p->seq_scaleIdx : 0;
        seq_beat_loop = (p->seq_beatLoop == 255) ? 0 : p->seq_beatLoop;

        bool has_vel_data = false;
        for (int s = 0; s < 32; s++) {
            if (p->seq_velocities[s] != 0) { has_vel_data = true; break; }
        }

        if (has_vel_data) {
            for (int s = 0; s < 16; s++) {
                customSeqPatterns[0].notes[s] = (p->seq_notes[s] <= 127) ? p->seq_notes[s] : 0;
                customSeqPatterns[0].notes[s + 16] = (p->seq_notes_ext[s] <= 127) ? p->seq_notes_ext[s] : 0;
            }
            customSeqPatterns[0].ties = (uint32_t)p->seq_ties | ((uint32_t)p->seq_ties_ext << 16);
            memcpy((void*)customSeqPatterns[0].velocities, p->seq_velocities, 32);
            memcpy((void*)customSeqPatterns[0].gate_lengths, p->seq_gate_lengths, 32);
        } else {
            // First migration from authentic user preset sequence:
            for (int s = 0; s < 16; s++) {
                uint8_t n = (p->seq_notes[s] <= 127) ? p->seq_notes[s] : 0;
                customSeqPatterns[0].notes[s] = n;
                customSeqPatterns[0].velocities[s] = (n > 0) ? 100 : 0;
                bool tied = (p->seq_ties & (1U << s)) != 0;
                customSeqPatterns[0].gate_lengths[s] = tied ? 3 : 2; // 3=100% TIE, 2=75%
                if (effective_range == 16) {
                    customSeqPatterns[0].notes[s + 16] = n;
                    customSeqPatterns[0].velocities[s + 16] = (n > 0) ? 100 : 0;
                    customSeqPatterns[0].gate_lengths[s + 16] = tied ? 3 : 2;
                } else {
                    customSeqPatterns[0].notes[s + 16] = 0;
                    customSeqPatterns[0].velocities[s + 16] = 100;
                    customSeqPatterns[0].gate_lengths[s + 16] = 1;
                }
            }
            customSeqPatterns[0].ties = (uint32_t)p->seq_ties | (effective_range == 16 ? ((uint32_t)p->seq_ties << 16) : 0);
        }
    }
    selectedSeqPatternIdx = 0;
    seq_rebuild_step_pool();
    seq_reset_clock();

    sanitize_synth_state();
}

bool preset_load(uint8_t bank, uint8_t slot, SynthPreset* out_preset) {
    if (!out_preset) return false;
    if (slot >= TOTAL_PRESETS_PER_BANK) slot = TOTAL_PRESETS_PER_BANK - 1;

    activePresetBank = (bank == 0) ? 0 : 1;
    activePresetSlot = slot;
    preset_schedule_last_loaded_save(activePresetBank, activePresetSlot);

    // Bank 0 = Factory Presets (Internal Flash)
    if (bank == 0) {
        memcpy(out_preset, &factory_presets[slot], sizeof(SynthPreset));
        activePresetCategory = out_preset->category;
        preset_apply_to_engine(out_preset);
        return true;
    }

    // Bank 1 = User Presets (External EEPROM)
    if (eeprom_present && eeprom_h2c != NULL) {
        if (eeprom_h2c == &hi2c1) {
            uint32_t t_dma = HAL_GetTick();
            while (oled_dma_busy && (HAL_GetTick() - t_dma < 50));
        }
        eeprom_i2c_recover();

        uint16_t addr = PRESET_EEPROM_BASE_ADDR + (PRESET_SIZE * slot);
        bool read_ok = false;
        for (int r = 0; r < 5; r++) {
            if (HAL_I2C_Mem_Read(eeprom_h2c, eeprom_addr, addr, I2C_MEMADD_SIZE_16BIT, (uint8_t*)out_preset, sizeof(SynthPreset), 100) == HAL_OK) {
                read_ok = true;
                break;
            }
            eeprom_i2c_recover();
            HAL_Delay(10);
        }

        if (read_ok) {
            // Strictly validate: printable ASCII name, valid category, and valid filter cutoff/volume
            if ((uint8_t)out_preset->name[0] >= 32 && (uint8_t)out_preset->name[0] <= 126 &&
                (uint8_t)out_preset->name[1] >= 32 && (uint8_t)out_preset->name[1] <= 126 &&
                out_preset->category < CAT_COUNT &&
                out_preset->flt_cutoff <= 127 && out_preset->amp_volume <= 127) {
                out_preset->name[12] = '\0';
                for (int i = 0; i < 9; i++) {
                    if (out_preset->name[i] < 32 || out_preset->name[i] > 126) out_preset->name[i] = ' ';
                }
                activePresetCategory = out_preset->category;
                preset_apply_to_engine(out_preset);
                return true;
            }
        }
    }

    // Fallback if EEPROM slot is blank or uninitialized: use authentic user backup preset
    build_default_user_preset(slot, out_preset);
    activePresetCategory = out_preset->category;
    preset_apply_to_engine(out_preset);
    return true;
}

bool preset_read(uint8_t bank, uint8_t slot, SynthPreset* out_preset) {
    if (!out_preset) return false;
    if (slot >= TOTAL_PRESETS_PER_BANK) slot = TOTAL_PRESETS_PER_BANK - 1;

    // Bank 0 = Factory Presets (Internal Flash)
    if (bank == 0) {
        memcpy(out_preset, &factory_presets[slot], sizeof(SynthPreset));
        return true;
    }

    // Bank 1 = User Presets (External EEPROM)
    if (eeprom_present && eeprom_h2c != NULL) {
        if (eeprom_h2c == &hi2c1) {
            uint32_t t_dma = HAL_GetTick();
            while (oled_dma_busy && (HAL_GetTick() - t_dma < 50));
        }
        eeprom_i2c_recover();

        uint16_t addr = PRESET_EEPROM_BASE_ADDR + (PRESET_SIZE * slot);
        bool read_ok = false;
        for (int r = 0; r < 5; r++) {
            if (HAL_I2C_Mem_Read(eeprom_h2c, eeprom_addr, addr, I2C_MEMADD_SIZE_16BIT, (uint8_t*)out_preset, sizeof(SynthPreset), 100) == HAL_OK) {
                read_ok = true;
                break;
            }
            eeprom_i2c_recover();
            HAL_Delay(10);
        }

        if (read_ok) {
            // Strictly validate: printable ASCII name, valid category, and valid filter cutoff/volume
            if ((uint8_t)out_preset->name[0] >= 32 && (uint8_t)out_preset->name[0] <= 126 &&
                (uint8_t)out_preset->name[1] >= 32 && (uint8_t)out_preset->name[1] <= 126 &&
                out_preset->category < CAT_COUNT &&
                out_preset->flt_cutoff <= 127 && out_preset->amp_volume <= 127) {
                out_preset->name[12] = '\0';
                for (int i = 0; i < 9; i++) {
                    if (out_preset->name[i] < 32 || out_preset->name[i] > 126) out_preset->name[i] = ' ';
                }
                return true;
            }
        }
    }

    // Fallback if EEPROM slot is blank or uninitialized: use authentic user backup preset
    build_default_user_preset(slot, out_preset);
    return true;
}

extern volatile bool screen_dirty;

bool preset_save_user(uint8_t slot, const SynthPreset* in_preset) {
    if (!in_preset) return false;
    if (slot >= TOTAL_PRESETS_PER_BANK) slot = TOTAL_PRESETS_PER_BANK - 1;
    if (!eeprom_present || eeprom_h2c == NULL) return false;

    uint16_t addr = PRESET_EEPROM_BASE_ADDR + (PRESET_SIZE * slot);
    bool ok = eeprom_write_safe(addr, (const uint8_t*)in_preset, sizeof(SynthPreset));
    if (ok) {
        strncpy(user_preset_names[slot], in_preset->name, 13);
        user_preset_names[slot][12] = '\0';
        user_preset_categories[slot] = in_preset->category;
        if (activePresetBank == 1 && activePresetSlot == slot) {
            strncpy(psMemCopy, in_preset->name, 12);
            psMemCopy[12] = '\0';
            activePresetCategory = (in_preset->category < CAT_COUNT) ? in_preset->category : CAT_INIT;
            screen_dirty = true;
        }
    }
    return ok;
}

bool preset_copy(uint8_t src_bank, uint8_t src_slot, uint8_t dst_slot) {
    SynthPreset temp;
    if (src_bank == 0) {
        if (src_slot >= TOTAL_PRESETS_PER_BANK) src_slot = 0;
        memcpy(&temp, &factory_presets[src_slot], sizeof(SynthPreset));
    } else {
        if (!preset_load(src_bank, src_slot, &temp)) return false;
    }
    return preset_save_user(dst_slot, &temp);
}

void update_target_slot_preview(uint8_t slot) {
    if (slot >= TOTAL_PRESETS_PER_BANK) slot = TOTAL_PRESETS_PER_BANK - 1;
    strncpy(targetSlotName, user_preset_names[slot], 12);
    targetSlotName[12] = '\0';
}

static uint8_t cached_eeprom_last_bank = 0xFF;
static uint8_t cached_eeprom_last_slot = 0xFF;
static uint8_t pending_last_bank = 0;
static uint8_t pending_last_slot = 0;
static bool last_preset_dirty = false;
static uint32_t last_preset_change_tick = 0;

void preset_schedule_last_loaded_save(uint8_t bank, uint8_t slot) {
    if (slot >= TOTAL_PRESETS_PER_BANK) slot = TOTAL_PRESETS_PER_BANK - 1;
    bank = (bank == 0) ? 0 : 1;

    // Zero-wear filter: if already recorded in EEPROM, do nothing
    if (bank == cached_eeprom_last_bank && slot == cached_eeprom_last_slot) {
        last_preset_dirty = false;
        return;
    }

    pending_last_bank = bank;
    pending_last_slot = slot;
    last_preset_dirty = true;
    last_preset_change_tick = HAL_GetTick();
}


void preset_save_last_loaded_immediate(uint8_t bank, uint8_t slot) {
    if (slot >= TOTAL_PRESETS_PER_BANK) slot = TOTAL_PRESETS_PER_BANK - 1;
    bank = (bank == 0) ? 0 : 1;
    if (!eeprom_present || eeprom_h2c == NULL) return;

    uint8_t full_payload[4];
    full_payload[0] = EEPROM_LAST_PRESET_MAGIC;
    full_payload[1] = bank;
    full_payload[2] = slot;
    full_payload[3] = (uint8_t)(EEPROM_LAST_PRESET_MAGIC ^ bank ^ slot);
    eeprom_write_safe(EEPROM_LAST_PRESET_ADDR, full_payload, 4);

    cached_eeprom_last_bank = bank;
    cached_eeprom_last_slot = slot;
    last_preset_dirty = false;
}

void preset_service_auto_save(uint32_t now) {
    if (!last_preset_dirty) return;
    if (now - last_preset_change_tick < 1500) return; // 1.5s debounce settle time
    if (!eeprom_present || eeprom_h2c == NULL) {
        last_preset_dirty = false;
        return;
    }

    // Wait if OLED DMA is busy on I2C1
    if (eeprom_h2c == &hi2c1 && oled_dma_busy) {
        return; // Retry on next frame
    }

    last_preset_dirty = false;

    // Check if magic byte is already initialized in EEPROM
    uint8_t read_hdr[4] = {0};
    bool magic_valid = false;
    eeprom_i2c_recover();
    if (HAL_I2C_Mem_Read(eeprom_h2c, eeprom_addr, EEPROM_LAST_PRESET_ADDR, I2C_MEMADD_SIZE_16BIT, read_hdr, 4, 100) == HAL_OK) {
        uint8_t expected_chk = (uint8_t)(EEPROM_LAST_PRESET_MAGIC ^ read_hdr[1] ^ read_hdr[2]);
        if (read_hdr[0] == EEPROM_LAST_PRESET_MAGIC && read_hdr[3] == expected_chk) {
            magic_valid = true;
            cached_eeprom_last_bank = read_hdr[1];
            cached_eeprom_last_slot = read_hdr[2];
        }
    }

    // If matches what is already in EEPROM, do not write
    if (magic_valid && cached_eeprom_last_bank == pending_last_bank && cached_eeprom_last_slot == pending_last_slot) {
        return;
    }

    // Differential write:
    // If magic byte and bank are already valid and identical, write ONLY 2 bytes: Slot (0x002A) and Checksum (0x002B)
    if (magic_valid && cached_eeprom_last_bank == pending_last_bank) {
        uint8_t diff_payload[2];
        diff_payload[0] = pending_last_slot;
        diff_payload[1] = (uint8_t)(EEPROM_LAST_PRESET_MAGIC ^ pending_last_bank ^ pending_last_slot);
        eeprom_write_safe(EEPROM_LAST_PRESET_ADDR + 2, diff_payload, 2);
    } else {
        // Full 4-byte commit (first time or bank changed)
        uint8_t full_payload[4];
        full_payload[0] = EEPROM_LAST_PRESET_MAGIC;
        full_payload[1] = pending_last_bank;
        full_payload[2] = pending_last_slot;
        full_payload[3] = (uint8_t)(EEPROM_LAST_PRESET_MAGIC ^ pending_last_bank ^ pending_last_slot);
        eeprom_write_safe(EEPROM_LAST_PRESET_ADDR, full_payload, 4);
    }

    cached_eeprom_last_bank = pending_last_bank;
    cached_eeprom_last_slot = pending_last_slot;
}

bool preset_load_last_boot(uint8_t* out_bank, uint8_t* out_slot) {
    if (!out_bank || !out_slot) return false;
    if (!eeprom_present || eeprom_h2c == NULL) return false;

    eeprom_i2c_recover();
    uint8_t hdr[4] = {0};
    if (HAL_I2C_Mem_Read(eeprom_h2c, eeprom_addr, EEPROM_LAST_PRESET_ADDR, I2C_MEMADD_SIZE_16BIT, hdr, 4, 100) != HAL_OK) {
        return false;
    }

    uint8_t expected_chk = (uint8_t)(EEPROM_LAST_PRESET_MAGIC ^ hdr[1] ^ hdr[2]);
    if (hdr[0] == EEPROM_LAST_PRESET_MAGIC && hdr[3] == expected_chk) {
        uint8_t b = (hdr[1] == 0) ? 0 : 1;
        uint8_t s = (hdr[2] < TOTAL_PRESETS_PER_BANK) ? hdr[2] : 0;
        *out_bank = b;
        *out_slot = s;
        cached_eeprom_last_bank = b;
        cached_eeprom_last_slot = s;
        return true;
    }
    return false;
}

#define GLOBAL_SETTINGS_MAGIC 0x5A

void global_settings_save(void) {
    if (!eeprom_present || eeprom_h2c == NULL) return;
    uint8_t buf[6];
    buf[0] = GLOBAL_SETTINGS_MAGIC;
    buf[1] = (MidiRxCh_LCD <= 16) ? MidiRxCh_LCD : 0;
    buf[2] = (MidiSync_LCD <= 1) ? MidiSync_LCD : 0;
    buf[3] = (poly_glide_mode <= 2) ? poly_glide_mode : 0;
    buf[4] = 0;
    buf[5] = (uint8_t)(buf[0] ^ buf[1] ^ buf[2] ^ buf[3] ^ buf[4]);
    eeprom_write_safe(EEPROM_MIDI_CH_ADDR, buf, 6);
}

void global_settings_load(void) {
    if (!eeprom_present || eeprom_h2c == NULL) return;
    eeprom_i2c_recover();
    uint8_t buf[6] = {0};
    if (HAL_I2C_Mem_Read(eeprom_h2c, eeprom_addr, EEPROM_MIDI_CH_ADDR, I2C_MEMADD_SIZE_16BIT, buf, 6, 100) != HAL_OK) {
        return;
    }
    uint8_t chk = (uint8_t)(buf[0] ^ buf[1] ^ buf[2] ^ buf[3] ^ buf[4]);
    if (buf[0] == GLOBAL_SETTINGS_MAGIC && buf[5] == chk) {
        MidiRxCh_LCD    = (buf[1] <= 16) ? buf[1] : 0;
        MidiSync_LCD    = (buf[2] <= 1) ? buf[2] : 0;
        poly_glide_mode = (buf[3] <= 2) ? buf[3] : 0;
        ptn_lock_mode   = 0;
    }
}

void getEEprmPS(int pNum) {
    uint8_t slot = (pNum >= 1 && pNum <= TOTAL_PRESETS_PER_BANK) ? (uint8_t)(pNum - 1) : 0;
    activePresetSlot = slot;
    if (activePresetBank == 0) {
        // Factory Presets: Direct flash access (zero I2C traffic)
        strncpy(psMemCopy, factory_presets[slot].name, 12);
        psMemCopy[12] = '\0';
        activePresetCategory = factory_presets[slot].category;
    } else {
        // User Presets: Read from RAM cache (zero I2C traffic)
        strncpy(psMemCopy, user_preset_names[slot], 12);
        psMemCopy[12] = '\0';
        activePresetCategory = user_preset_categories[slot];
    }
}

void saveEEprmPS(int pNum, const char* name) {
    uint8_t slot = (pNum >= 1 && pNum <= TOTAL_PRESETS_PER_BANK) ? (uint8_t)(pNum - 1) : 0;
    SynthPreset temp;
    preset_serialize_from_engine(&temp, name, activePresetCategory);
    preset_save_user(slot, &temp);
    activePresetBank = 1;
    activePresetSlot = slot;
    getEEprmPS(slot + 1);
    preset_apply_to_engine(&temp);
}

/* 128 Factory Presets permanently stored in internal STM32 Flash */
const SynthPreset factory_presets[TOTAL_PRESETS_PER_BANK] = {
    // 0..15: LEADS
    { "SUPER SAW ", CAT_LEAD, 0, 0, 0, 0, 1, 12, 0, 0, 0, 64, 0, 0, 0, 0, 64, 0, 0, 1, 0, 12, 0, 0, 0, 5, 25, 120, 35, 1, 64, 100, 0, 32, 0, 10, 127, 30, 0, 0, 0, 30, 0, 0, 0, 12, 64, 0, 0, 10, 127, 30, 0, 0, 0, 0, 32, 127, 0, 1, 10, 30, 127, 40, 0, 0, 0, 0, 32, 10, 127, 30, 0, 0, 0, 0, 0, 0, 0, 30, 20, 40, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 50, 40, 35, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 51, 0, 0, 0, 0, {0} },
    { "SYNC LEAD ", CAT_LEAD, 3, 0, 0, 0, 1, 12, 0, 0, 0, 64, 0, 0, 0, 0, 64, 1, 0, 1, 0, 18, 0, 12, 0, 2, 20, 127, 25, 1, 64, 100, 0, 32, 0, 10, 127, 30, 0, 0, 0, 30, 0, 0, 0, 12, 64, 0, 0, 10, 127, 30, 0, 0, 0, 0, 32, 110, 30, 1, 10, 30, 127, 40, 0, 0, 0, 0, 32, 10, 127, 30, 0, 0, 0, 0, 0, 1, 0, 35, 25, 45, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 51, 0, 0, 0, 0, {0} },
    { "ACID 303  ", CAT_LEAD, 3, 0, 0, 0, 1, 12, 0, 0, 0, 64, 0, 0, 0, 0, 64, 0, 0, 0, 0, 0, 0, 0, 0, 1, 40, 0, 15, 1, 80, 100, 0, 32, 0, 10, 127, 30, 0, 0, 0, 30, 0, 0, 0, 12, 64, 0, 0, 10, 127, 30, 0, 0, 0, 0, 32, 45, 85, 1, 2, 45, 10, 20, 64, 64, 0, 0, 32, 10, 127, 30, 0, 0, 1, 64, 0, 1, 0, 25, 30, 35, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 51, 0, 0, 0, 0, {0} },
    { "FM BRASS  ", CAT_LEAD, 4, 0, 0, 0, 1, 12, 0, 0, 4, 75, 40, 20, 0, 0, 64, 0, 0, 1, 0, 12, 0, 0, 0, 10, 35, 110, 30, 1, 70, 100, 0, 32, 0, 10, 127, 30, 0, 0, 0, 30, 0, 0, 0, 12, 64, 0, 0, 10, 127, 30, 0, 0, 0, 0, 32, 95, 15, 3, 15, 40, 110, 30, 30, 40, 0, 0, 32, 10, 127, 30, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 20, 40, 35, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 40, 30, 25, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 51, 0, 0, 0, 0, {0} },
    { "POLY LEAD ", CAT_LEAD, 2, 0, 0, 0, 1, 16, 0, 0, 0, 64, 0, 0, 0, 0, 64, 0, 0, 1, 0, 12, 0, 0, 0, 4, 30, 127, 40, 1, 64, 100, 0, 32, 0, 10, 127, 30, 0, 0, 0, 30, 0, 0, 0, 12, 64, 0, 0, 10, 127, 30, 0, 0, 0, 0, 32, 115, 20, 1, 8, 30, 127, 40, 0, 0, 0, 0, 32, 10, 127, 30, 0, 0, 0, 0, 0, 1, 0, 40, 35, 40, 0, 0, 0, 0, 1, 15, 50, 40, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 55, 35, 30, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 51, 0, 0, 0, 0, {0} },
    { "HOOVER    ", CAT_LEAD, 0, 0, 0, 0, 1, 12, 0, 0, 0, 64, 0, 0, 0, 0, 90, 0, 0, 1, 0, 12, 0, 0, 0, 8, 40, 127, 30, 1, 64, 100, 0, 32, 0, 10, 127, 30, 0, 0, 20, 35, 0, 0, 0, 12, 64, 0, 0, 10, 127, 30, 0, 0, 0, 0, 32, 120, 25, 1, 10, 35, 127, 30, 0, 0, 0, 0, 32, 10, 127, 30, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 30, 60, 50, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 45, 30, 25, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 51, 0, 0, 0, 0, {0} },
    { "HERO SAW  ", CAT_LEAD, 2, 0, 0, 0, 0, 20, 0, 0, 0, 64, 0, 0, 0, 0, 64, 0, 0, 1, 0, 12, 0, 0, 0, 5, 25, 127, 30, 1, 64, 100, 0, 32, 0, 10, 127, 30, 0, 0, 0, 30, 0, 0, 0, 12, 64, 0, 0, 10, 127, 30, 0, 0, 0, 0, 32, 105, 15, 1, 5, 25, 127, 30, 0, 0, 0, 0, 32, 10, 127, 30, 0, 0, 0, 0, 0, 1, 0, 35, 25, 35, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 50, 35, 30, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 51, 0, 0, 0, 0, {0} },
    { "RETRO 80S ", CAT_LEAD, 1, 1, 0, 0, 1, 12, 0, 0, 0, 64, 0, 0, 0, 0, 64, 0, 0, 1, 0, 12, 0, 0, 0, 8, 30, 110, 35, 1, 64, 100, 0, 32, 0, 10, 127, 30, 0, 0, 0, 30, 0, 0, 0, 12, 64, 0, 0, 10, 127, 30, 0, 0, 1, 40, 32, 90, 20, 1, 12, 30, 110, 35, 20, 30, 0, 0, 32, 10, 127, 30, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 25, 55, 45, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 45, 35, 30, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 51, 0, 0, 0, 0, {0} },
    { "PULSE WIDE", CAT_LEAD, 1, 1, 0, 0, 1, 12, 0, 0, 0, 64, 0, 0, 0, 0, 64, 0, 0, 1, 0, 12, 0, 0, 0, 6, 28, 127, 30, 1, 64, 100, 0, 32, 0, 10, 127, 30, 0, 0, 0, 30, 0, 0, 0, 12, 64, 0, 0, 10, 127, 30, 0, 0, 1, 60, 25, 100, 15, 1, 8, 28, 127, 30, 0, 0, 0, 0, 32, 10, 127, 30, 0, 0, 0, 0, 0, 1, 0, 40, 25, 35, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 40, 30, 25, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 51, 0, 0, 0, 0, {0} },
    { "MELLOW SAW", CAT_LEAD, 1, 0, 0, 0, 1, 12, 0, 0, 0, 64, 0, 0, 0, 0, 64, 0, 0, 1, 0, 12, 0, 0, 0, 15, 35, 100, 45, 1, 64, 100, 0, 32, 0, 10, 127, 30, 0, 0, 0, 30, 0, 0, 0, 12, 64, 0, 0, 10, 127, 30, 0, 0, 0, 0, 32, 80, 10, 1, 20, 35, 100, 45, 0, 0, 0, 0, 32, 10, 127, 30, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 15, 40, 35, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 60, 40, 40, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 51, 0, 0, 0, 0, {0} },
    { "VINTAGE SQ", CAT_LEAD, 2, 4, 0, 4, 4, 8, 0, 0, 0, 64, 0, 0, 0, 0, 64, 0, 0, 1, 0, 12, 0, 0, 0, 4, 25, 127, 25, 1, 64, 100, 0, 32, 0, 10, 127, 30, 0, 0, 0, 30, 0, 0, 0, 12, 64, 0, 0, 10, 127, 30, 0, 0, 0, 0, 32, 90, 20, 1, 8, 25, 127, 25, 0, 0, 0, 0, 32, 10, 127, 30, 0, 0, 0, 0, 0, 1, 0, 30, 20, 30, 0, 0, 0, 0, 1, 20, 50, 40, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 51, 0, 0, 0, 0, {0} },
    { "OVERDRIVE ", CAT_LEAD, 3, 0, 0, 0, 1, 12, 0, 0, 0, 64, 0, 0, 0, 0, 64, 0, 0, 0, 0, 12, 0, 0, 0, 3, 20, 127, 20, 1, 64, 100, 0, 32, 0, 10, 127, 30, 0, 0, 0, 30, 0, 0, 0, 12, 64, 0, 0, 10, 127, 30, 0, 0, 0, 0, 32, 127, 40, 1, 5, 20, 127, 20, 0, 0, 0, 0, 32, 10, 127, 30, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 35, 45, 0, 0, 30, 2, 40, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 51, 0, 0, 0, 0, {0} },
    { "GLIDE LEAD", CAT_LEAD, 3, 0, 0, 0, 1, 12, 0, 0, 0, 64, 0, 0, 0, 0, 64, 0, 0, 1, 0, 10, 0, 0, 0, 5, 30, 127, 35, 1, 64, 100, 0, 32, 0, 10, 127, 30, 0, 0, 0, 30, 0, 0, 35, 12, 64, 0, 0, 10, 127, 30, 0, 0, 0, 0, 32, 110, 25, 1, 8, 30, 127, 35, 0, 0, 0, 0, 32, 10, 127, 30, 0, 0, 0, 0, 0, 1, 0, 45, 30, 40, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 45, 35, 30, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 51, 0, 0, 0, 0, {0} },
    { "CYBER PUNK", CAT_LEAD, 0, 0, 0, 0, 1, 12, 0, 0, 0, 64, 0, 0, 0, 0, 80, 0, 0, 1, 0, 12, 0, 0, 0, 5, 30, 127, 35, 1, 64, 100, 0, 32, 0, 10, 127, 30, 0, 0, 0, 30, 0, 0, 0, 12, 64, 0, 0, 10, 127, 30, 0, 0, 0, 0, 32, 105, 30, 1, 8, 30, 127, 35, 0, 0, 0, 0, 32, 10, 127, 30, 0, 0, 0, 0, 0, 1, 0, 35, 35, 40, 0, 0, 0, 0, 1, 20, 40, 35, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 55, 40, 35, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 51, 0, 0, 0, 0, {0} },
    { "TRANCE WRT", CAT_LEAD, 0, 0, 0, 0, 1, 12, 0, 0, 0, 64, 0, 0, 0, 0, 100, 0, 0, 1, 0, 12, 0, 0, 0, 4, 25, 120, 35, 1, 64, 100, 0, 32, 0, 10, 127, 30, 0, 0, 0, 30, 0, 0, 0, 12, 64, 0, 0, 10, 127, 30, 0, 0, 0, 0, 32, 125, 15, 1, 6, 25, 120, 35, 0, 0, 0, 0, 32, 10, 127, 30, 0, 0, 0, 0, 0, 1, 0, 40, 40, 45, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 65, 45, 40, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 51, 0, 0, 0, 0, {0} },
    { "SH-101    ", CAT_LEAD, 3, 0, 0, 0, 1, 12, 0, 0, 0, 64, 0, 0, 0, 0, 64, 0, 0, 1, 0, 0, 0, 0, 0, 2, 25, 127, 25, 1, 64, 100, 0, 32, 0, 10, 127, 30, 0, 0, 0, 30, 0, 0, 0, 12, 64, 0, 0, 10, 127, 30, 0, 0, 0, 0, 32, 100, 35, 1, 5, 25, 127, 25, 0, 0, 0, 0, 32, 10, 127, 30, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 20, 50, 40, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 51, 0, 0, 0, 0, {0} },

    // 16..31: BASSES
    { "FAT SUB   ", CAT_BASS, 3, 0, 0, 0, 1, 12, 0, 0, 0, 64, 0, 0, 0, 0, 64, 0, 1, 1, 0, 0, -12, 0, 0, 2, 35, 0, 15, 1, 64, 100, 0, 32, 0, 10, 127, 30, 0, 0, 0, 30, 0, 0, 0, 12, 64, 0, 0, 10, 127, 30, 0, 0, 0, 0, 32, 50, 15, 1, 5, 35, 0, 15, 40, 50, 0, 0, 32, 10, 127, 30, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 51, 0, 0, 0, 0, {0} },
    { "LATELY FM ", CAT_BASS, 4, 0, 0, 0, 1, 12, 0, 0, 1, 90, 50, 35, 1, 0, 64, 0, 0, 1, 0, 12, 0, 0, 0, 2, 30, 0, 15, 1, 75, 100, 0, 32, 0, 10, 127, 30, 0, 0, 0, 30, 0, 0, 0, 12, 64, 0, 0, 10, 127, 30, 0, 0, 0, 0, 32, 85, 20, 3, 2, 30, 0, 15, 30, 50, 0, 0, 32, 10, 127, 30, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 51, 0, 0, 0, 0, {0} },
    { "REESE BASS", CAT_BASS, 2, 0, 0, 0, 0, 18, 0, 0, 0, 64, 0, 0, 0, 0, 64, 0, 0, 1, 0, 12, 0, 0, 0, 5, 40, 127, 25, 1, 64, 100, 0, 32, 0, 10, 127, 30, 0, 0, 0, 30, 0, 0, 0, 12, 64, 0, 0, 10, 127, 30, 0, 0, 0, 0, 32, 65, 30, 1, 10, 40, 127, 25, 0, 0, 0, 0, 32, 10, 127, 30, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 15, 45, 40, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 51, 0, 0, 0, 0, {0} },
    { "808 BOOM  ", CAT_BASS, 3, 1, 0, 0, 1, 12, 0, 0, 0, 64, 0, 0, 0, 0, 64, 0, 1, 1, 0, 0, -12, 0, 0, 2, 50, 0, 20, 1, 64, 100, 0, 32, 0, 10, 127, 30, 0, 0, 0, 15, 0, 45, 0, 12, 64, 0, 0, 10, 127, 30, 0, 0, 0, 0, 32, 45, 10, 1, 2, 50, 0, 20, 0, 0, 0, 0, 32, 10, 127, 30, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 51, 0, 0, 0, 0, {0} },
    { "MOOG BASS ", CAT_BASS, 3, 0, 0, 0, 1, 12, 0, 0, 0, 64, 0, 0, 0, 0, 64, 0, 0, 1, 1, 10, 0, 0, 0, 2, 30, 40, 15, 1, 70, 100, 0, 32, 0, 10, 127, 30, 0, 0, 0, 30, 0, 0, 0, 12, 64, 0, 0, 10, 127, 30, 0, 0, 0, 0, 32, 55, 45, 1, 4, 30, 20, 15, 45, 50, 0, 0, 32, 10, 127, 30, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 51, 0, 0, 0, 0, {0} },
    { "SLAP BASS ", CAT_BASS, 4, 0, 0, 0, 1, 12, 0, 0, 1, 105, 60, 45, 1, 0, 64, 0, 0, 1, 0, 12, 0, 0, 0, 1, 25, 0, 10, 1, 90, 100, 0, 32, 0, 10, 127, 30, 0, 0, 0, 30, 0, 0, 0, 12, 64, 0, 0, 10, 127, 30, 0, 0, 0, 0, 32, 90, 25, 3, 1, 25, 0, 10, 45, 60, 0, 0, 32, 10, 127, 30, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 51, 0, 0, 0, 0, {0} },
    { "SQUARE SUB", CAT_BASS, 3, 4, 0, 0, 1, 12, 0, 0, 0, 64, 0, 0, 0, 0, 64, 0, 4, 4, 0, 0, -12, 0, 0, 2, 35, 0, 15, 1, 64, 100, 0, 32, 0, 10, 127, 30, 0, 0, 0, 30, 0, 0, 0, 12, 64, 0, 0, 10, 127, 30, 0, 0, 0, 0, 32, 55, 20, 1, 4, 35, 0, 15, 35, 45, 0, 0, 32, 10, 127, 30, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 51, 0, 0, 0, 0, {0} },
    { "ORGAN BASS", CAT_BASS, 4, 0, 0, 0, 1, 12, 0, 0, 3, 70, 20, 10, 0, 0, 64, 0, 0, 1, 0, 12, 0, 0, 0, 2, 20, 127, 20, 1, 64, 100, 0, 32, 0, 10, 127, 30, 0, 0, 0, 30, 0, 0, 0, 12, 64, 0, 0, 10, 127, 30, 0, 0, 0, 0, 32, 80, 15, 3, 5, 20, 127, 20, 0, 0, 0, 0, 32, 10, 127, 30, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 30, 45, 35, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 51, 0, 0, 0, 0, {0} },
    { "FUZZ BASS ", CAT_BASS, 3, 0, 0, 0, 1, 12, 0, 0, 0, 64, 0, 0, 0, 0, 64, 0, 0, 0, 2, 14, 0, 0, 0, 3, 30, 60, 20, 1, 75, 100, 0, 32, 0, 10, 127, 30, 0, 0, 0, 30, 0, 0, 0, 12, 64, 0, 0, 10, 127, 30, 0, 0, 0, 0, 32, 80, 50, 1, 6, 30, 60, 20, 35, 50, 0, 0, 32, 10, 127, 30, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 51, 0, 0, 0, 0, {0} },
    { "DISTO ACID", CAT_BASS, 3, 0, 0, 0, 1, 12, 0, 0, 0, 64, 0, 0, 0, 0, 64, 0, 0, 0, 0, 0, 0, 0, 0, 2, 40, 10, 15, 1, 85, 100, 0, 32, 0, 10, 127, 30, 0, 0, 0, 30, 0, 0, 0, 12, 64, 0, 0, 10, 127, 30, 0, 0, 0, 0, 32, 50, 90, 1, 2, 40, 10, 15, 60, 65, 0, 0, 32, 10, 127, 30, 0, 0, 0, 0, 0, 1, 0, 20, 25, 25, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 51, 0, 0, 0, 0, {0} },
    { "TALK BASS ", CAT_BASS, 3, 0, 0, 0, 1, 12, 0, 0, 0, 64, 0, 0, 0, 0, 64, 0, 0, 1, 0, 8, 0, 0, 0, 3, 35, 40, 20, 1, 70, 100, 0, 32, 0, 10, 127, 30, 0, 0, 0, 30, 0, 0, 0, 12, 64, 0, 0, 10, 127, 30, 0, 0, 0, 0, 32, 60, 70, 1, 8, 35, 40, 20, 45, 55, 0, 0, 32, 10, 127, 30, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 40, 50, 0, 0, 40, 3, 50, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 51, 0, 0, 0, 0, {0} },
    { "ANALOG PLK", CAT_BASS, 2, 0, 0, 0, 4, 10, 0, 0, 0, 64, 0, 0, 0, 0, 64, 0, 0, 1, 0, 12, 0, 0, 0, 2, 28, 0, 15, 1, 64, 100, 0, 32, 0, 10, 127, 30, 0, 0, 0, 30, 0, 0, 0, 12, 64, 0, 0, 10, 127, 30, 0, 0, 0, 0, 32, 65, 30, 1, 3, 28, 0, 15, 40, 55, 0, 0, 32, 10, 127, 30, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 51, 0, 0, 0, 0, {0} },
    { "LOW ENDER ", CAT_BASS, 1, 0, 0, 0, 1, 12, 0, 0, 0, 64, 0, 0, 0, 0, 64, 0, 0, 1, 0, 12, 0, 0, 0, 3, 40, 20, 20, 1, 64, 100, 0, 32, 0, 10, 127, 30, 0, 0, 0, 30, 0, 0, 0, 12, 64, 0, 0, 10, 127, 30, 0, 0, 0, 0, 32, 50, 10, 1, 5, 40, 20, 20, 20, 30, 0, 0, 32, 10, 127, 30, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 51, 0, 0, 0, 0, {0} },
    { "SUB DRIVE ", CAT_BASS, 3, 0, 0, 0, 1, 12, 0, 0, 0, 64, 0, 0, 0, 0, 64, 0, 0, 1, 0, 14, 0, 0, 0, 3, 35, 10, 15, 1, 75, 100, 0, 32, 0, 10, 127, 30, 0, 0, 0, 30, 0, 0, 0, 12, 64, 0, 0, 10, 127, 30, 0, 0, 0, 0, 32, 60, 45, 1, 5, 35, 10, 15, 40, 50, 0, 0, 32, 10, 127, 30, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 51, 0, 0, 0, 0, {0} },
    { "ATTACK BSS", CAT_BASS, 3, 0, 0, 0, 1, 12, 0, 0, 0, 64, 0, 0, 0, 0, 64, 0, 0, 1, 0, 10, 0, 0, 0, 1, 25, 0, 12, 1, 80, 100, 0, 32, 0, 10, 127, 30, 0, 0, 0, 30, 0, 0, 0, 12, 64, 0, 0, 10, 127, 30, 0, 0, 0, 0, 32, 70, 35, 1, 1, 25, 0, 12, 45, 60, 0, 0, 32, 10, 127, 30, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 51, 0, 0, 0, 0, {0} },
    { "SOLID BASS", CAT_BASS, 4, 0, 0, 0, 1, 12, 0, 0, 1, 80, 45, 30, 1, 0, 64, 0, 0, 1, 0, 12, 0, 0, 0, 2, 30, 10, 15, 1, 70, 100, 0, 32, 0, 10, 127, 30, 0, 0, 0, 30, 0, 0, 0, 12, 64, 0, 0, 10, 127, 30, 0, 0, 0, 0, 32, 80, 20, 3, 3, 30, 10, 15, 35, 50, 0, 0, 32, 10, 127, 30, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 51, 0, 0, 0, 0, {0} },

    // 32..35: PADS
    { "WARM PAD  ", CAT_PAD, 2, 0, 0, 0, 1, 14, 0, 0, 0, 64, 0, 0, 0, 0, 64, 0, 0, 1, 0, 12, 0, 0, 0, 45, 60, 110, 65, 0, 64, 100, 0, 32, 0, 10, 127, 30, 0, 0, 0, 30, 0, 0, 0, 12, 64, 0, 0, 10, 127, 30, 0, 0, 1, 30, 20, 75, 15, 1, 40, 60, 110, 65, 20, 20, 0, 0, 32, 10, 127, 30, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 20, 50, 45, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 75, 50, 45, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 51, 0, 0, 0, 0, {0} },
    { "AMBIENCE  ", CAT_PAD, 2, 0, 0, 0, 0, 18, 0, 0, 0, 64, 0, 0, 0, 0, 64, 0, 0, 1, 0, 12, 0, 0, 0, 60, 70, 120, 80, 0, 64, 100, 0, 32, 0, 10, 127, 30, 0, 0, 0, 30, 0, 0, 0, 12, 64, 0, 0, 10, 127, 30, 0, 0, 0, 0, 32, 85, 20, 1, 55, 70, 120, 80, 0, 0, 0, 0, 32, 10, 127, 30, 0, 0, 0, 0, 0, 1, 0, 50, 45, 50, 0, 0, 0, 0, 1, 15, 60, 50, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 85, 60, 55, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 51, 0, 0, 0, 0, {0} },
    { "GLASS PAD ", CAT_PAD, 4, 0, 0, 0, 1, 12, 0, 0, 2, 60, 30, 15, 0, 0, 64, 0, 0, 1, 0, 12, 0, 0, 0, 40, 50, 110, 60, 0, 64, 100, 0, 32, 0, 10, 127, 30, 0, 0, 0, 30, 0, 0, 0, 12, 64, 0, 0, 10, 127, 30, 0, 0, 0, 0, 32, 90, 10, 3, 35, 50, 110, 60, 15, 20, 0, 0, 32, 10, 127, 30, 0, 0, 0, 0, 0, 1, 0, 40, 35, 40, 0, 0, 0, 0, 1, 20, 40, 35, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 80, 50, 45, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 51, 0, 0, 0, 0, {0} },
    { "DARK SKY  ", CAT_PAD, 2, 0, 0, 0, 1, 10, 0, 0, 0, 64, 0, 0, 0, 0, 64, 0, 0, 1, 0, 12, 0, 0, 0, 50, 65, 100, 70, 0, 64, 100, 0, 32, 0, 10, 127, 30, 0, 0, 0, 30, 0, 0, 0, 12, 64, 0, 0, 10, 127, 30, 0, 0, 0, 0, 32, 60, 25, 1, 45, 65, 100, 70, 0, 0, 0, 0, 32, 10, 127, 30, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 25, 60, 0, 0, 40, 2, 40, 0, 1, 0, 80, 55, 50, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 51, 0, 0, 0, 0, {0} },

    // Remainder 36..127 initialized to clean INIT PATCH entries
    [36 ... (TOTAL_PRESETS_PER_BANK - 1)] = {
        "INIT PATCH", CAT_INIT, 1, 0, 0, 0, 1, 12, 0, 0, 0, 64, 0, 0, 0, 0, 64, 0, 0, 1, 0, 12, 0, 0, 0,
        10, 30, 127, 40, 1, 64, 100, 0, 32, 0, 10, 127, 30, 0, 0,
        0, 30, 0, 0, 0, 12, 64, 0, 0, 10, 127, 30, 0, 0,
        0, 0, 32,
        100, 20, 1, 10, 30, 127, 30, 0, 0, 0, 0, 32, 10, 127, 30, 0, 0,
        0, 0, 0,
        0, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0,
        0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0,
        0, 0, 0,
        0, 0, 0, 2, 0, 51,
        0, 0, 0, 0,
        {0}
    }
};

bool is_fx_combination_allowed(int em, int sw_wave, int ft, bool delay, bool chorus, bool phaser, bool reverb) {
    (void)em; (void)sw_wave; (void)ft; (void)delay; (void)chorus; (void)phaser; (void)reverb;
    return true; /* All FX combinations allowed in EPIC2 */
}

static bool legacy_is_fx_combination_allowed(int em, int sw_wave, int ft, bool delay, bool chorus, bool phaser, bool reverb) {
    int count = (delay ? 1 : 0) + (chorus ? 1 : 0) + (phaser ? 1 : 0) + (reverb ? 1 : 0);
    if (count == 0) return true;

    // Mono 3-Osc can use any combination of FX or Filters
    if (em == 3) {
        return true;
    }

    bool is_lt_or_off = (ft == 0 || ft == 3 || ft == 4);

    // Poly-1
    if (em == 1) {
        // Any Filter: Delay+Chorus+Phaser, Chorus+Reverb, any 2 or 1.
        // CANT DO REVERB+CHORUS+(Delay or Phaser), cannot do all 4!
        if (count <= 2) return true;
        if (count == 3) {
            return (delay && chorus && phaser);
        }
        return false;
    }

    // Poly-2
    if (em == 2) {
        if (is_lt_or_off) {
            // LowPassLT / HighPassLT / OFF:
            // FX Combo's allowed: Reverb+ Any One FX. Delay+Chorus+Phaser. Any one or two FX.
            if (count <= 2) return true;
            if (count == 3) {
                return (delay && chorus && phaser);
            }
            return false;
        } else {
            // LowPass or HighPass 4-pole: leave FX as is in the Poly-2 LOWPASS FILTER combo
            // Max 3 FX: Delay+(Chorus or Reverb)+Phaser, Chorus+Reverb+Phaser
            // Any single or two FX can be used
            if (count <= 2) return true;
            if (count == 3) {
                if ((delay && chorus && phaser) ||
                    (delay && reverb && phaser) ||
                    (chorus && reverb && phaser)) {
                    return true;
                }
            }
            return false;
        }
    }

    // 4-OP FM: max 3 FX in any combination
    if (em == 4) {
        return (count <= 3);
    }

    // Super Osc
    if (em == 0) {
        if (!is_lt_or_off) {
            // With LowPass or HighPass (4-pole):
            if (sw_wave == 0) { // SAW
                // Saw can work with Delay+Chorus+Phaser & Reverb+Chorus+Phaser. Reverb+Delay can't be used together.
                if (delay && reverb) return false;
                if (count <= 2) return true;
                if (count == 3) {
                    return ((delay && chorus && phaser) || (reverb && chorus && phaser));
                }
                return false;
            } else if (sw_wave == 1) { // PULSE (4osc)
                // Pulse (4osc) can work with Chorus+Phaser, Delay+Phaser. Reverb can be used solo. No other combos allowed.
                if (count == 1) return true; // Any single FX including Reverb solo
                if (count == 2) {
                    return ((chorus && phaser) || (delay && phaser));
                }
                return false;
            } else if (sw_wave == 2) { // WAVESHAPER
                // Waveshaper can work with Chorus+Phaser, Reverb+Phaser, Delay+Phaser. No other FX combinations allowed.
                if (count == 1) return true;
                if (count == 2) {
                    return ((chorus && phaser) || (reverb && phaser) || (delay && phaser));
                }
                return false;
            }
            return false;
        } else {
            // With LowPassLT or HighPassLT (or OFF):
            if (sw_wave == 0) { // SAW
                // Delay+(Reverb or Chorus)+Phaser, Reverb+Chorus+Phaser, any two or one. Cant do all 4!
                if (count <= 2) return true;
                if (count == 3) {
                    return ((delay && chorus && phaser) ||
                            (delay && reverb && phaser) ||
                            (chorus && reverb && phaser));
                }
                return false;
            } else if (sw_wave == 1) { // PULSE
                // Delay+(Chorus or Reverb)+Phaser, Chorus+Reverb+Phaser. Max 3 FX. Any 1 or 2 FX.
                if (count <= 2) return true;
                if (count == 3) {
                    return ((delay && chorus && phaser) ||
                            (delay && reverb && phaser) ||
                            (chorus && reverb && phaser));
                }
                return false;
            } else if (sw_wave == 2) { // WAVESHAPER
                // Delay+(Reverb or Chorus)+Phaser, Chorus+Reverb, any 2 or 1.
                // CANT DO REVERB+CHORUS+(Delay or Phaser)! Cant do all 4!
                if (count <= 2) return true;
                if (count == 3) {
                    return ((delay && chorus && phaser) ||
                            (delay && reverb && phaser));
                }
                return false;
            }
            return false;
        }
    }

    return true;
}

bool can_enable_fx(int target_fx) {
    bool d = (DelaySw_LCD != 0);
    bool c = (ChorusSw_LCD != 0);
    bool p = (PhaserSw_LCD != 0);
    bool r = (ReverbSw_LCD != 0);

    if (target_fx == FX_DELAY) d = true;
    else if (target_fx == FX_CHORUS) c = true;
    else if (target_fx == FX_PHASER) p = true;
    else if (target_fx == FX_REVERB) r = true;

    return is_fx_combination_allowed(engineMode, super_wave, flt_type, d, c, p, r);
}

void sanitize_synth_state(void) {
    // 1. 4-OP FM filter restriction: only LowPassLT, HighPassLT, or OFF
    if (engineMode == 2 || engineMode == 4) {
        if (flt_type == 1 || flt_type == 2) {
            flt_type = 3; // Default to LowPassLT
        }
        flt2_type = 0; // Disable 2nd filter in FM to prevent DSP budget overrun
        drive_amt = 0; // Disable heavy pre-drive in FM
    }

    // 2. Super Osc sequencer restriction: allowed on high-performance engine

    // 3. FX combinations: ensure active mix automatically enables the effect switch
}

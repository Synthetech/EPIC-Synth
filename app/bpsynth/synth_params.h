#ifndef __SYNTH_PARAMS_H
#define __SYNTH_PARAMS_H

#include "main.h"
#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#include "gater.h"
#include "ModWheel.h"
#include "ringmod.h"

extern int amp_atk;
extern int amp_dec;
extern int amp_sus;
extern int amp_rel;
extern int legato;

extern uint8_t ArpSw_LCD;
extern uint8_t ArpHold_LCD;
extern uint8_t ArpOctPlus_LCD;
extern uint8_t ArpNoteSize_LCD;
extern uint8_t ArpMode_LCD;
extern const char* arpNoteSizes[];
extern const char* arpModes[];

extern int key_trk_sw;
extern int key_trk_dep;
extern int key_trk_exp;


extern uint8_t eeprom_present;
extern uint8_t eeprom_addr;
extern I2C_HandleTypeDef* eeprom_h2c;

extern char psMemCopy[13];
extern char editBuf[10];

extern int engineMode;
extern int paraphonic_mode;
extern int flt_trigger_mode;
extern int poly1_wave1;
extern int poly1_off1;

extern int poly2_wave1;
extern int poly2_wave2;
extern int poly2_detune;
extern int poly2_off1;
extern int poly2_off2;

extern int fm_template;
extern int fm_index;
extern int fm_envdep;
extern int fm_feedback;
extern int fm_ratio;

extern int super_wave;
extern int super_spread;        // Detune amount (0..127)
extern int super_stereo_width; // Super Osc Count mapping (0..127): 0..42 -> 3, 43..85 -> 4, 86..127 -> 5

static inline int get_super_osc_count(void) {
    if (super_stereo_width <= 42) return 3;
    if (super_stereo_width <= 85) return 4;
    return 5;
}

extern int mono_sync;
extern int mono_wave1;
extern int mono_wave2;
extern int mono_wave3;
extern int mono_detune;
extern int mono_tune1;
extern int mono_tune2;
extern int mono_pdp;

extern int amp_velocity;
extern int amp_volume;
extern int amp_lfo_depth;
extern int amp_lfo_rate;
extern int amp_lfo_wave;

extern int trem_atk;
extern int trem_sus;
extern int trem_rel;
extern int trem_inv;
extern int trem_des;

extern int pitch_atk;
extern int pitch_dec;
extern int pitch_sus;
extern int pitch_pdp;
extern volatile int portamento;
extern int pitch_bend_range;
extern int vibr_speed;
extern int vibr_depth;
extern int vibr_wave;

extern int vibr_atk;
extern int vibr_sus;
extern int vibr_rel;
extern int vibr_inv;
extern int vibr_des;

extern int pwm_wav;
extern int pwm_depth;
extern int pwm_rate;

extern int flt_cutoff;
extern int flt_reso;
extern int flt_type;
extern int flt_lfo_wave;
extern int flt_lfo_depth;
extern int flt_lfo_speed;

/* Phase 2: Dual Filters & Pre-Drive */
extern int flt2_cutoff;
extern int flt2_reso;
extern int flt2_type;
extern int flt_routing;     // 0=Serial, 1=Parallel
extern int flt_link;        // 0=Off, 1=On
extern int drive_amt;
extern int drive_curve;     // 0=Off, 1=Soft Tanh, 2=Diode, 3=Sine, 4=Moog FB
extern int flt_fm_amt;      // 0..127 Filter FM depth (audio-rate cutoff mod)
extern int flt_fm_src;      // 0=Osc 1, 1=Osc 2, 2=Sub/Osc 3, 3=Noise

extern const char* flt2_types[];
extern const char* flt_routings[];
extern const char* flt_links[];
extern const char* drive_curves[];
extern const char* flt_fm_sources[];

/* Phase 3: Classic Mode Globals */
extern int classic_playMode;
extern int sub_wave;
extern int sub_oct;
extern int sub_vol;
extern int fm_depth;
extern int fm_env_mod;
extern int pwm_phase_mode;
extern int analog_drift;
extern int mono_osc3_wave;
extern int mono_osc3_tune;
extern int mono_osc3_detune;
extern int mono_osc3_level;

extern const char* sub_wave_names[];
extern const char* sub_oct_names[];
extern const char* pwm_phase_names[];

extern int flt_lfo_atk;
extern int flt_lfo_sus;
extern int flt_lfo_rel;
extern int flt_lfo_inv;
extern int flt_lfo_des;

extern int flt_atk;
extern int flt_dec;
extern int flt_sus;
extern int flt_rel;
extern int flt_eg_depth;
extern int flt_vel;

extern uint8_t DelaySw_LCD;
extern uint8_t DelayMode_LCD;
extern uint8_t DelayTime_LCD;
extern uint8_t DelayFb_LCD;
extern uint8_t DelayMix_LCD;
extern uint8_t DelayXpand_LCD;
extern uint8_t DelayWow_LCD;

extern uint8_t ChorusSw_LCD;
extern uint8_t ChorusRate_LCD;
extern uint8_t ChorusDepth_LCD;
extern uint8_t ChorusMix_LCD;

extern uint8_t PhaserSw_LCD;
extern uint8_t PhaserRate_LCD;
extern uint8_t PhaserDepth_LCD;
extern uint8_t PhaserFb_LCD;
extern uint8_t PhaserStages_LCD;
extern uint8_t PhaserMix_LCD;

extern uint8_t ReverbSw_LCD;
extern uint8_t ReverbMode_LCD;
extern uint8_t ReverbDecay_LCD;
extern uint8_t ReverbDamp_LCD;
extern uint8_t ReverbMix_LCD;

extern uint8_t RingModSw_LCD;
extern uint8_t RingModFreq_LCD;
extern uint8_t RingModDepth_LCD;
extern uint8_t RingModMix_LCD;
extern uint8_t RingModLfo_LCD;
extern uint8_t RingModTrk_LCD;

extern uint8_t PanMode_LCD;
extern uint8_t PanDepth_LCD;
extern uint8_t PanRate_LCD;
extern uint8_t PanCenter_LCD;
extern uint8_t PanEnv_LCD;
extern uint8_t PanPol_LCD;

extern uint8_t ModWhlSel1_LCD;
extern uint8_t ModWhlSel2_LCD;
extern uint8_t ModWhlSel3_LCD;

extern uint8_t ArpTempo_LCD;

// Global Utility & MIDI Configuration
extern uint8_t MidiSync_LCD;   // 0 = Internal, 1 = External MIDI Sync (CC 36)
extern uint8_t MidiRxCh_LCD;   // 0 = OMNI, 1..16 = Channel 1..16
extern uint8_t MidiThru_LCD;   // 0 = Synth Only, 1 = DIN->USB, 2 = USB->DIN, 3 = Full Duplex Bridge
extern volatile uint32_t last_clock_tick_time;

// Independent Last Event Trackers for USB and DIN MIDI Monitors
extern uint8_t usb_last_status;
extern uint8_t usb_last_note;
extern uint8_t usb_last_vel;
extern uint8_t din_last_status;
extern uint8_t din_last_note;
extern uint8_t din_last_vel;

extern const char* lfo_wave_names[];
extern const char* trem_des_names[];
extern const char* vibr_des_names[];
extern const char* flt_lfo_des_names[];
extern const char* flt_types[];
extern const char* flt_lfo_waves[];
extern const char* engine_names[];
extern const char* wave_names[];
extern const char* super_wave_names[];
extern const char* fm_templates[];

/* Categories */
#define CAT_INIT     0
#define CAT_LEAD     1
#define CAT_BASS     2
#define CAT_PAD      3
#define CAT_STRINGS  4
#define CAT_PLUCK    5
#define CAT_ARP      6
#define CAT_GATER    7
#define CAT_KEYS     8
#define CAT_FX       9
#define CAT_COUNT    10
extern const char* category_names[CAT_COUNT];

/* EEPROM Memory Mapping */
#define SYSTEM_EEPROM_HEADER_ADDR   0x0000  // 0x0000..0x00FF (256 bytes for Hardware Pairing / UID Hash / Global Settings)
#define EEPROM_MIDI_CH_ADDR         0x0020  // Global MIDI Channel (0=OMNI, 1..16)
#define EEPROM_LAST_PRESET_ADDR     0x0028  // 4 bytes: Magic(0xA5), Bank(0..1), Slot(0..127), Checksum
#define EEPROM_LAST_PRESET_MAGIC    0xA5
#define PRESET_EEPROM_BASE_ADDR     0x0100  // 0x0100..0x50FF (128 User Presets @ 160 bytes = 20,480 bytes)
#define PRESET_SIZE                 512     // Exactly 160 bytes per preset block
#define TOTAL_PRESETS_PER_BANK      128     // 128 Factory + 128 User

#pragma pack(push, 1)
typedef struct {
    char name[13];              // 13 bytes (12 ASCII + null terminator)
    uint8_t category;           // 1 byte (0..9)
    
    // Engine & Oscillators (23 bytes)
    uint8_t engineMode;
    uint8_t poly1_wave1;
    int8_t  poly1_off1;
    uint8_t poly2_wave1;
    uint8_t poly2_wave2;
    uint8_t poly2_detune;
    int8_t  poly2_off1;
    int8_t  poly2_off2;
    uint8_t fm_template;
    uint8_t fm_index;
    int8_t  fm_envdep;
    uint8_t fm_feedback;
    int8_t  fm_ratio;
    uint8_t super_wave;
    uint8_t super_spread;
    uint8_t mono_sync;
    uint8_t mono_wave1;
    uint8_t mono_wave2;
    uint8_t mono_wave3;
    uint8_t mono_detune;
    int8_t  mono_tune1;
    int8_t  mono_tune2;
    int8_t  mono_pdp;

    // Amp & Tremolo (15 bytes)
    uint8_t amp_atk;
    uint8_t amp_dec;
    uint8_t amp_sus;
    uint8_t amp_rel;
    uint8_t legato;
    uint8_t amp_velocity;
    uint8_t amp_volume;
    uint8_t amp_lfo_depth;
    uint8_t amp_lfo_rate;
    uint8_t amp_lfo_wave;
    uint8_t trem_atk;
    uint8_t trem_sus;
    uint8_t trem_rel;
    uint8_t trem_inv;
    uint8_t trem_des;

    // Pitch & Vibrato (14 bytes)
    uint8_t pitch_atk;
    uint8_t pitch_dec;
    uint8_t pitch_sus;
    int8_t  pitch_pdp;
    uint8_t portamento;
    uint8_t pitch_bend_range;
    uint8_t vibr_speed;
    uint8_t vibr_depth;
    uint8_t vibr_wave;
    uint8_t vibr_atk;
    uint8_t vibr_sus;
    uint8_t vibr_rel;
    uint8_t vibr_inv;
    uint8_t vibr_des;

    // PWM (3 bytes)
    uint8_t pwm_wav;
    uint8_t pwm_depth;
    uint8_t pwm_rate;

    // Filter & Tracking (20 bytes)
    uint8_t flt_cutoff;
    uint8_t flt_reso;
    uint8_t flt_type;
    uint8_t flt_atk;
    uint8_t flt_dec;
    uint8_t flt_sus;
    uint8_t flt_rel;
    int8_t  flt_eg_depth;
    uint8_t flt_vel;
    uint8_t flt_lfo_wave;
    uint8_t flt_lfo_depth;
    uint8_t flt_lfo_speed;
    uint8_t flt_lfo_atk;
    uint8_t flt_lfo_sus;
    uint8_t flt_lfo_rel;
    uint8_t flt_lfo_inv;
    uint8_t flt_lfo_des;
    uint8_t key_trk_sw;
    uint8_t key_trk_dep;
    uint8_t key_trk_exp;

    // Effects (28 bytes)
    uint8_t DelaySw_LCD;
    uint8_t DelayMode_LCD;
    uint8_t DelayTime_LCD;
    uint8_t DelayFb_LCD;
    uint8_t DelayMix_LCD;
    uint8_t DelayXpand_LCD;
    uint8_t DelayWow_LCD;

    uint8_t ChorusSw_LCD;
    uint8_t ChorusRate_LCD;
    uint8_t ChorusDepth_LCD;
    uint8_t ChorusMix_LCD;

    uint8_t PhaserSw_LCD;
    uint8_t PhaserRate_LCD;
    uint8_t PhaserDepth_LCD;
    uint8_t PhaserFb_LCD;
    uint8_t PhaserStages_LCD;
    uint8_t PhaserMix_LCD;

    uint8_t ReverbSw_LCD;
    uint8_t ReverbMode_LCD;
    uint8_t ReverbDecay_LCD;
    uint8_t ReverbDamp_LCD;
    uint8_t ReverbMix_LCD;

    uint8_t RingModSw_LCD;
    uint8_t RingModFreq_LCD;
    uint8_t RingModDepth_LCD;
    uint8_t RingModMix_LCD;
    uint8_t RingModLfo_LCD;
    uint8_t RingModTrk_LCD;

    // ModWheel & Arp (9 bytes)
    uint8_t ModWhlSel1_LCD;
    uint8_t ModWhlSel2_LCD;
    uint8_t ModWhlSel3_LCD;
    uint8_t ArpSw_LCD;
    uint8_t ArpHold_LCD;
    uint8_t ArpOctPlus_LCD;
    uint8_t ArpNoteSize_LCD;
    uint8_t ArpMode_LCD;
    uint8_t ArpTempo_LCD;

    // Gater (5 bytes: switch, slot, 16-step bitmask, note division)
    uint8_t gaterSw_LCD;
    uint8_t gaterPtn_LCD;
    uint16_t gaterPattern_LCD;
    uint8_t gaterNoteSize_LCD;

    // Embedded 16-Step Sequencer (23 bytes)
    uint8_t  seq_notes[16];   // 16 bytes: 0=REST, 1..127 MIDI note
    uint16_t seq_ties;        // 2 bytes: 16-bit tie bitmask (bit N = step N tied to N+1)
    uint8_t  seq_noteSize;    // 1 byte: division (0..5: 1/1, 1/2, 1/4, 1/8, 1/16, 1/32)
    uint8_t  seq_range;       // 1 byte: 1..16 steps
    uint8_t  seq_playMode;    // 1 byte: 0=OFF, 1=KEY, 2=FREE
    uint8_t  seq_loopMode;    // 1 byte: 0=Fwd, 1=Rev, 2=Bnce, 3=Brwn
    uint8_t  seq_scaleIdx;    // 1 byte: 0..8 (scale quantization)
    uint8_t  seq_beatLoop;    // 1 byte: 0=ALL, 1=B1, 2=B2, 3=B3, 4=B4, 5=1-2, 6=3-4, 7=1,3, 8=2,4, 9=1,4
    uint8_t  reserved[8];     // 8 bytes (original legacy reserved)

    /* Phase 2: Dual Filters & Pre-Drive (7 bytes) */
    uint8_t  flt2_cutoff;
    uint8_t  flt2_reso;
    uint8_t  flt2_type;
    uint8_t  flt_routing;     // 0=Serial, 1=Parallel
    uint8_t  flt_link;        // 0=Off, 1=On
    uint8_t  drive_amt;
    uint8_t  drive_curve;     // 0=Off, 1=Soft Tanh, 2=Diode, 3=Sine, 4=Moog FB

    /* Phase 3: Classic Mode Oscillator Enhancements (12 bytes) */
    uint8_t  classic_playMode;// 0=Poly, 1=Mono
    uint8_t  sub_wave;        // 0=Square, 1=Triangle
    uint8_t  sub_oct;         // 0=-1 Oct, 1=-2 Oct
    uint8_t  sub_vol;         // 0..127
    uint8_t  fm_depth;        // 0..127
    int8_t   fm_env_mod;      // -64..+63
    uint8_t  pwm_phase_mode;  // 0=Free, 1=0deg, 2=90deg, 3=180deg, 4=270deg
    uint8_t  analog_drift;    // 0..127
    uint8_t  mono_osc3_wave;  // In Mono: 3rd VCO wave
    int8_t   mono_osc3_tune;  // In Mono: 3rd VCO semitone
    uint8_t  mono_osc3_detune;// In Mono: 3rd VCO detune
    uint8_t  mono_osc3_level; // In Mono: 3rd VCO level
    uint8_t  flt_fm_amt;      // 0..127 Filter FM depth
    uint8_t  flt_fm_src;      // 0=Osc 1, 1=Osc 2, 2=Sub/Osc 3, 3=Noise
    uint8_t  super_stereo_width; // 0..127 Super Osc stereo pan/phase width

    /* Phase 4: Expressive Sequencer & Gater Expansion */
    uint8_t  gater_step_vol[32];   // 32 bytes: Gater step volumes (0..3: OFF, GHOST, NORM, ACCENT)
    uint8_t  gater_step_len[32];   // 32 bytes: Gater step lengths (0..3: 25%, 50%, 75%, TIE)
    uint8_t  gater_active_steps;   // 1 byte: 1..32 Gater active steps

    /* 32-Step Note Sequencer Expansion */
    uint8_t  seq_notes_ext[16];    // 16 bytes: Steps 16..31 notes (steps 0..15 in seq_notes[16])
    uint8_t  seq_velocities[32];   // 32 bytes: Per-step note velocity (0..127)
    uint8_t  seq_gate_lengths[32]; // 32 bytes: Per-step note gate length (0..3: 25%, 50%, 75%, TIE)
    uint16_t seq_ties_ext;         // 2 bytes: Steps 16..31 ties (steps 0..15 in seq_ties)
    uint8_t  seq_active_steps;     // 1 byte: 1..32 Sequencer active steps
    uint8_t  paraphonic_mode;      // 0=Off, 1=On
    uint8_t  pan_mode;             // 0=OFF, 1..15
    uint8_t  pan_depth;            // 0..127
    uint8_t  pan_rate;             // 0..127
    uint8_t  pan_center;           // 0..127 (default 64)
    uint8_t  pan_env_mod;          // 0..3 (0=NONE, 1=FLT EG, 2=AMP EG, 3=VEL)
    uint8_t  pan_polarity;         // 0=Normal (L->R), 1=Invert (R->L)
    uint8_t  reserved_expansion[172]; // 172 bytes padding to reach exactly 512 bytes total!
} SynthPreset;
#pragma pack(pop)

#define SEQ_BL_ALL  0
#define SEQ_BL_B1   1
#define SEQ_BL_B2   2
#define SEQ_BL_B3   3
#define SEQ_BL_B4   4
#define SEQ_BL_1_2  5
#define SEQ_BL_2_3  6
#define SEQ_BL_3_4  7
#define SEQ_BL_1_3  8
#define SEQ_BL_2_4  9
#define SEQ_BL_1_4  10
#define SEQ_BL_1_2_3 11
#define SEQ_BL_2_3_4 12
#define SEQ_BL_1_2_4 13
#define SEQ_BL_1_3_4 14
#define SEQ_BL_COUNT 15
extern const char* seq_beat_loop_names[SEQ_BL_COUNT];

/* Bank 0 = Factory (Flash), Bank 1 = User (EEPROM) */
extern const SynthPreset factory_presets[TOTAL_PRESETS_PER_BANK];
extern char user_preset_names[TOTAL_PRESETS_PER_BANK][13];
extern uint8_t user_preset_categories[TOTAL_PRESETS_PER_BANK];
extern uint8_t activePresetBank;
extern uint8_t activePresetSlot;
extern uint8_t activePresetCategory;
extern uint8_t targetUserSlot;
extern char targetSlotName[13];
extern uint32_t save_toast_until;
extern uint32_t load_toast_until;

void check_eeprom(void);
void preset_init_cache(void);
void build_default_user_preset(int i, SynthPreset *p);
void preset_serialize_from_engine(SynthPreset* p, const char* name, uint8_t category);
void preset_apply_to_engine(const SynthPreset* p);
bool preset_load(uint8_t bank, uint8_t slot, SynthPreset* out_preset);
bool preset_read(uint8_t bank, uint8_t slot, SynthPreset* out_preset);
bool preset_save_user(uint8_t slot, const SynthPreset* in_preset);
bool preset_copy(uint8_t src_bank, uint8_t src_slot, uint8_t dst_slot);
void update_target_slot_preview(uint8_t slot);
void getEEprmPS(int pNum);
void saveEEprmPS(int pNum, const char* name);
void preset_schedule_last_loaded_save(uint8_t bank, uint8_t slot);
void preset_save_last_loaded_immediate(uint8_t bank, uint8_t slot);
bool preset_load_last_boot(uint8_t* out_bank, uint8_t* out_slot);
void preset_service_auto_save(uint32_t now);
extern uint8_t poly_glide_mode;
extern uint8_t ptn_lock_mode;
extern uint8_t MidiRxCh_LCD;
extern uint8_t MidiSync_LCD;
void global_settings_save(void);
void global_settings_load(void);

#define FX_DELAY   1
#define FX_CHORUS  2
#define FX_PHASER  3
#define FX_REVERB  4

bool is_fx_combination_allowed(int em, int sw_wave, int ft, bool delay, bool chorus, bool phaser, bool reverb);
bool can_enable_fx(int target_fx);
void sanitize_synth_state(void);

#ifdef __cplusplus
}
#endif

#endif /* __SYNTH_PARAMS_H */

/**
 ******************************************************************************
 * File Name          : ModWheel.c
 * Description        : Mod Wheel multi-destination modulation implementation
 ******************************************************************************
 */
#include "ModWheel.h"
#include "synth_params.h"

void wheelMod1_set(uint8_t val) {
    if (val > 12) val = 12;
    ModWhlSel1_LCD = val;
}

void wheelMod2_set(uint8_t val) {
    if (val > 12) val = 12;
    ModWhlSel2_LCD = val;
}

void wheelMod3_set(uint8_t val) {
    if (val > 12) val = 12;
    ModWhlSel3_LCD = val;
}

void WheelMod_setup(uint8_t select, uint8_t val) {
    switch (select) {
        case VIBRATO_MW:
            vibr_depth = val;
            break;

        case TREMELO_MW:
            amp_lfo_depth = val;
            break;

        case FLTR_CO_MW:
            flt_cutoff = val;
            break;

        case LFO_FLTR_MW:
            flt_lfo_depth = val;
            break;

        case FLTR_SPD_MW:
            flt_lfo_speed = val;
            break;

        case VIBR_SPD_MW:
            vibr_speed = val;
            break;

        case TREM_SPD_MW:
            amp_lfo_rate = val;
            break;

        case PWM_MW:
            pwm_depth = val;
            break;

        case PWM_SPD_MW:
            pwm_rate = val;
            break;

        case PHASER_SPD_MW:
            PhaserRate_LCD = val;
            break;

        case OSC1_FRQ_MW: {
            int semitones = ((int)val * 48 + 63) / 127 - 24;
            if (semitones > 24) semitones = 24;
            if (semitones < -24) semitones = -24;
            poly1_off1 = semitones;
            poly2_off1 = semitones;
            mono_tune1 = (semitones >= 0) ? ((semitones * 63 + 12) / 24) : -(((-semitones) * 63 + 11) / 24);
            break;
        }

        case OSC2_FRQ_MW: {
            int semitones = ((int)val * 48 + 63) / 127 - 24;
            if (semitones > 24) semitones = 24;
            if (semitones < -24) semitones = -24;
            poly2_off2 = semitones;
            mono_tune2 = (semitones >= 0) ? ((semitones * 63 + 12) / 24) : -(((-semitones) * 63 + 11) / 24);
            break;
        }

        default:
            break;
    }
}

void ModWheel_set(uint8_t val) {
    if (ModWhlSel1_LCD) WheelMod_setup(ModWhlSel1_LCD, val);
    if (ModWhlSel2_LCD) WheelMod_setup(ModWhlSel2_LCD, val);
    if (ModWhlSel3_LCD) WheelMod_setup(ModWhlSel3_LCD, val);
}

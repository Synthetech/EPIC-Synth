/**
 ******************************************************************************
 * File Name          : ModWheel.h
 * Description        : Mod Wheel multi-destination modulation system
 ******************************************************************************
 */
#ifndef MODWHEEL_H
#define MODWHEEL_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

enum modWheels {
    NIL_MW = 0,     // OFF
    VIBRATO_MW,     // VbrDepth
    TREMELO_MW,     // TremloDepth
    FLTR_CO_MW,     // Filt Cutoff
    LFO_FLTR_MW,    // FltrLFOdpth
    FLTR_SPD_MW,    // FltrLFOspd
    VIBR_SPD_MW,    // Vibrt Speed
    TREM_SPD_MW,    // TremloSpeed
    PWM_MW,         // PWM Depth
    PWM_SPD_MW,     // PWM Speed
    PHASER_SPD_MW,  // PhaserSpeed
    OSC1_FRQ_MW,    // Osc1-Freq
    OSC2_FRQ_MW,    // Osc2-Freq
    LAST_MW
};

void WheelMod_setup(uint8_t select, uint8_t val);
void wheelMod1_set(uint8_t val);
void wheelMod2_set(uint8_t val);
void wheelMod3_set(uint8_t val);
void ModWheel_set(uint8_t val);

#ifdef __cplusplus
}
#endif

#endif /* MODWHEEL_H */

/**
 ******************************************************************************
 * @file    sinetable.h
 * @brief   Header for 1024-point sine lookup table used by Chorus & Phaser.
 ******************************************************************************
 */

#ifndef __SINETABLE_H__
#define __SINETABLE_H__

#include <math.h>
#include <stdint.h>

#define SINETABLE_SIZE  1024
#define _2PI            6.283185307f
#define _PI             3.14159265f
#define ALPHA           (SINETABLE_SIZE / _2PI)

extern const float sinetable[1025];

#endif /* __SINETABLE_H__ */

#ifndef USBD_MIDI_H
#define USBD_MIDI_H
#include "main.h"

#define USBD_STATE_CONFIGURED 3

typedef struct {
    uint8_t dev_state;
} USBD_HandleTypeDef;

extern USBD_HandleTypeDef hUsbDeviceFS;

void USBD_MIDI_SendReport(USBD_HandleTypeDef *pdev, uint8_t *report, uint16_t len);

#endif

#ifndef __MAIN_H
#define __MAIN_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <stdlib.h>
// #include <stdio.h>
#include <math.h>

/* STM32 HAL Status & Definitions for Emulator */
#define HAL_OK       0x00U
#define HAL_ERROR    0x01U
#define HAL_BUSY     0x02U
#define HAL_TIMEOUT  0x03U
typedef uint32_t HAL_StatusTypeDef;

#define HAL_I2C_STATE_READY  0x20U
#define HAL_I2C_ERROR_NONE   0x00000000U
#define HAL_I2C_MODE_NONE    0x00U
#define I2C_MEMADD_SIZE_16BIT 16
#define I2C_FLAG_AF    (1 << 0)
#define I2C_FLAG_BERR  (1 << 1)
#define I2C_FLAG_ARLO  (1 << 2)
#define I2C_FLAG_OVR   (1 << 3)
#define I2C_FLAG_STOPF (1 << 4)

typedef struct {
    uint32_t State;
    uint32_t ErrorCode;
    uint32_t Mode;
} I2C_HandleTypeDef;

typedef struct {
    uint32_t dummy;
} I2S_HandleTypeDef;

typedef struct {
    uint32_t gState;
} UART_HandleTypeDef;
#define HAL_UART_STATE_READY 1

extern I2C_HandleTypeDef hi2c1;
extern I2C_HandleTypeDef hi2c3;
extern I2S_HandleTypeDef hi2s2;
extern UART_HandleTypeDef huart1;
extern volatile bool oled_dma_busy;

#define __HAL_I2C_DISABLE(x) ((void)0)
#define __HAL_I2C_ENABLE(x) ((void)0)
#define __HAL_I2C_CLEAR_FLAG(x, flags) ((void)0)

#ifndef __set_FPSCR
#define __set_FPSCR(x) ((void)0)
#define __get_FPSCR() (0)
#endif

#ifndef __disable_irq
#define __disable_irq() ((void)0)
#define __enable_irq() ((void)0)
#define __get_PRIMASK() (0U)
#define __set_PRIMASK(x) ((void)(x))
#endif

uint32_t HAL_GetTick(void);
void HAL_Delay(uint32_t ms);

HAL_StatusTypeDef HAL_I2C_IsDeviceReady(I2C_HandleTypeDef *hi2c, uint16_t DevAddress, uint32_t Trials, uint32_t Timeout);
HAL_StatusTypeDef HAL_I2C_Mem_Write(I2C_HandleTypeDef *hi2c, uint16_t DevAddress, uint16_t MemAddress, uint16_t MemAddSize, uint8_t *pData, uint16_t Size, uint32_t Timeout);
HAL_StatusTypeDef HAL_I2C_Mem_Read(I2C_HandleTypeDef *hi2c, uint16_t DevAddress, uint16_t MemAddress, uint16_t MemAddSize, uint8_t *pData, uint16_t Size, uint32_t Timeout);
HAL_StatusTypeDef HAL_I2S_Transmit_DMA(I2S_HandleTypeDef *hi2s, uint16_t *pData, uint16_t Size);
HAL_StatusTypeDef HAL_UART_Transmit_IT(UART_HandleTypeDef *huart, const uint8_t *pData, uint16_t Size);

void Error_Handler(void);

#ifdef __cplusplus
}
#endif

#endif /* __MAIN_H */

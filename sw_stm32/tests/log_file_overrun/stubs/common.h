// Host stub: the HAL names flexible_log_file_implementation.cpp uses.
#pragma once
#include <stdint.h>
typedef enum { GPIO_PIN_RESET = 0, GPIO_PIN_SET = 1 } GPIO_PinState;
typedef struct { int dummy; } GPIO_TypeDef;
extern GPIO_TypeDef host_gpio;
#define LED_STATUS1_GPIO_Port (&host_gpio)
#define LED_STATUS2_Pin 1
inline void HAL_GPIO_WritePin (GPIO_TypeDef *, uint16_t, GPIO_PinState) {}

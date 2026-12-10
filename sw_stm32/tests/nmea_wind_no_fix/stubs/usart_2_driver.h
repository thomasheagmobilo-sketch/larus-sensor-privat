#pragma once
#include <stdint.h>
inline void USART_2_Init (void) {}
inline bool USART_2_transmit_DMA (uint8_t *, unsigned size) { return size != 0; } // HAL: size 0 is an error

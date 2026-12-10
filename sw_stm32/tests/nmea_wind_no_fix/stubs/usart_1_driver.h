#pragma once
#include <stdint.h>
void USART_1_Init (void);
bool USART_1_transmit_DMA (uint8_t *data, unsigned size);

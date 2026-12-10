#pragma once
#include <stdint.h>
typedef int HAL_StatusTypeDef;
enum { HAL_OK = 0 };
struct GPIO_InitTypeDef { int Pin, Mode, Pull, Speed, Alternate; };
struct DMA_InitTypeDef { int Channel, Direction, PeriphInc, MemInc, PeriphDataAlignment, MemDataAlignment, Mode, Priority, FIFOMode; };
struct DMA_HandleTypeDef { int Instance; DMA_InitTypeDef Init; };
struct UART_InitTypeDef { int BaudRate, WordLength, StopBits, Parity, Mode, HwFlowCtl, OverSampling; };
struct UART_HandleTypeDef { int Instance; UART_InitTypeDef Init; DMA_HandleTypeDef *hdmarx; };
enum { GPIOA, GPIO_PIN_0, GPIO_PIN_1, GPIO_MODE_AF_PP, GPIO_PULLUP, GPIO_SPEED_FREQ_VERY_HIGH, GPIO_AF8_UART4,
  DMA1_Stream2, DMA_CHANNEL_4, DMA_PERIPH_TO_MEMORY, DMA_PINC_DISABLE, DMA_MINC_ENABLE, DMA_PDATAALIGN_BYTE,
  DMA_MDATAALIGN_BYTE, DMA_NORMAL, DMA_PRIORITY_HIGH, DMA_FIFOMODE_DISABLE, UART4, UART_WORDLENGTH_8B,
  UART_STOPBITS_1, UART_PARITY_NONE, UART_MODE_TX_RX, UART_HWCONTROL_NONE, UART_OVERSAMPLING_16,
  DMA1_Stream2_IRQn, STANDARD_ISR_PRIORITY };
#define __HAL_RCC_UART4_CLK_ENABLE()
#define __HAL_RCC_GPIOA_CLK_ENABLE()
#define __HAL_LINKDMA(h, member, dma) ((h)->member = &(dma))
inline void HAL_GPIO_Init (int, GPIO_InitTypeDef *) {}
inline HAL_StatusTypeDef HAL_DMA_Init (DMA_HandleTypeDef *) { return HAL_OK; }
inline HAL_StatusTypeDef HAL_UART_Init (UART_HandleTypeDef *) { return HAL_OK; }
inline void HAL_NVIC_SetPriority (int, int, int) {}
inline void HAL_NVIC_EnableIRQ (int) {}
inline void HAL_DMA_IRQHandler (DMA_HandleTypeDef *) {}
inline HAL_StatusTypeDef HAL_UART_Receive_DMA (UART_HandleTypeDef *, uint8_t *, unsigned) { return HAL_OK; }
inline void HAL_UART_Abort (UART_HandleTypeDef *) {}

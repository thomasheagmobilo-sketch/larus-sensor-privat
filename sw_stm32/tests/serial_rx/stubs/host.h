#pragma once
// the parts of the HAL and FreeRTOS that the two UART drivers use
#include <stdint.h>
#include <stddef.h>
#define COMMON
#define ACTIVATE_BLUETOOTH_HM19 1
#define RUN_USART_1_TEST 0
#define STANDARD_ISR_PRIORITY 8
void host_assert (void);
#define ASSERT(x) do { if (!(x)) host_assert (); } while (0)

typedef long BaseType_t;
#define pdTRUE 1
#define pdFALSE 0
typedef struct host_queue *QueueHandle_t;
QueueHandle_t xQueueCreate (unsigned length, unsigned size);
BaseType_t xQueueSendFromISR (QueueHandle_t, const void *, BaseType_t *);
BaseType_t xQueueReceive (QueueHandle_t, void *, uint32_t);
#define portYIELD_FROM_ISR(x) ((void)(x))
#define portEND_SWITCHING_ISR(x) ((void)(x))

typedef enum { HAL_OK, HAL_ERROR, HAL_BUSY } HAL_StatusTypeDef;
typedef enum { HAL_UART_STATE_READY, HAL_UART_STATE_BUSY_RX } HAL_UART_StateTypeDef;
struct DMA_HandleTypeDef
{
  int Instance;
  struct { int Channel, Direction, PeriphInc, MemInc, PeriphDataAlignment, MemDataAlignment, Mode, Priority, FIFOMode; } Init;
};
struct UART_HandleTypeDef
{
  int Instance;
  struct { uint32_t BaudRate; int WordLength, StopBits, Parity, Mode, HwFlowCtl, OverSampling; } Init;
  DMA_HandleTypeDef *hdmatx;
  HAL_UART_StateTypeDef RxState;
  bool locked;       // __HAL_LOCK
  uint8_t *rx_to;    // where the next byte goes, while reception is armed
};
struct GPIO_InitTypeDef { int Pin, Mode, Pull, Speed, Alternate; };
#define USART1 1
#define USART6 6
enum { GPIOA, GPIO_PIN_9, GPIO_PIN_10, GPIO_MODE_AF_PP, GPIO_NOPULL, GPIO_SPEED_FREQ_VERY_HIGH, GPIO_AF7_USART1,
  DMA2_Stream7, DMA_CHANNEL_4, DMA_MEMORY_TO_PERIPH, DMA_PINC_DISABLE, DMA_MINC_ENABLE, DMA_PDATAALIGN_BYTE,
  DMA_MDATAALIGN_BYTE, DMA_NORMAL, DMA_PRIORITY_LOW, DMA_FIFOMODE_DISABLE, DMA2_Stream7_IRQn, USART1_IRQn,
  UART_WORDLENGTH_8B, UART_STOPBITS_1, UART_PARITY_NONE, UART_MODE_TX_RX, UART_HWCONTROL_NONE, UART_OVERSAMPLING_16 };
#define __HAL_RCC_USART1_CLK_ENABLE() ((void) 0)
#define __HAL_RCC_GPIOA_CLK_ENABLE() ((void) 0)
#define __HAL_LINKDMA(h, field, dma) ((h)->field = &(dma))
inline void HAL_GPIO_Init (int, GPIO_InitTypeDef *) {}
inline HAL_StatusTypeDef HAL_DMA_Init (DMA_HandleTypeDef *) { return HAL_OK; }
inline void HAL_NVIC_SetPriority (int, int, int) {}
inline void HAL_NVIC_EnableIRQ (int) {}
inline void HAL_DMA_IRQHandler (DMA_HandleTypeDef *) {}
inline void HAL_UART_IRQHandler (UART_HandleTypeDef *) {}
inline HAL_StatusTypeDef HAL_UART_Init (UART_HandleTypeDef *) { return HAL_OK; }
inline HAL_StatusTypeDef HAL_UART_DeInit (UART_HandleTypeDef *) { return HAL_OK; }
inline HAL_StatusTypeDef HAL_UART_Abort (UART_HandleTypeDef *h) { h->RxState = HAL_UART_STATE_READY; return HAL_OK; }
HAL_StatusTypeDef HAL_UART_Receive_IT (UART_HandleTypeDef *, uint8_t *, uint16_t);
HAL_StatusTypeDef HAL_UART_Transmit_DMA (UART_HandleTypeDef *, uint8_t *, uint16_t);
HAL_StatusTypeDef HAL_UART_Transmit_IT (UART_HandleTypeDef *, uint8_t *, uint16_t);
void HAL_UART_ErrorCallback (UART_HandleTypeDef *);

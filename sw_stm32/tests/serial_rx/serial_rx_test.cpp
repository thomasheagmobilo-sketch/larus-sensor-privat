// After each disturbance the sensor must not have reset (ASSERT) and a byte
// arriving later must still be received.
// HAL model (stm32f4xx_hal_uart.c): Receive_IT and the transmit start calls
// refuse while the other holds __HAL_LOCK; an overrun ends the reception
// (RxState READY) and then calls HAL_UART_ErrorCallback().
#include <stdio.h>
#include <string.h>
#include <deque>
#include "host.h"
#include "usart_1_driver.h"

// uart6.h is a C header: declared here to keep the C linkage of the driver
extern "C" {
void UART6_Init (void);
void UART6_Transmit (const uint8_t *, uint16_t);
bool UART6_Receive (uint8_t *, uint32_t);
void UART6_RxCpltCallback (void);
}
extern UART_HandleTypeDef huart1;
extern "C" { UART_HandleTypeDef huart6; }

struct host_queue { unsigned length, size; std::deque<uint8_t> items; unsigned count; };
QueueHandle_t xQueueCreate (unsigned length, unsigned size) { return new host_queue { length, size, {}, 0 }; }
BaseType_t xQueueSendFromISR (QueueHandle_t q, const void *item, BaseType_t *)
{
  if (q->size == 0) { q->count = 1; return pdTRUE; }
  if (q->items.size () >= q->length) return pdFALSE;
  q->items.push_back (*(const uint8_t *) item);
  return pdTRUE;
}
BaseType_t xQueueReceive (QueueHandle_t q, void *item, uint32_t)
{
  if (q->size == 0) return pdTRUE; // transmit complete
  if (q->items.empty ()) return pdFALSE;
  *(uint8_t *) item = q->items.front ();
  q->items.pop_front ();
  return pdTRUE;
}

static unsigned asserts;
void host_assert (void) { ++asserts; }

HAL_StatusTypeDef HAL_UART_Receive_IT (UART_HandleTypeDef *h, uint8_t *to, uint16_t)
{
  if (h->RxState != HAL_UART_STATE_READY || h->locked) return HAL_BUSY;
  h->RxState = HAL_UART_STATE_BUSY_RX;
  h->rx_to = to;
  return HAL_OK;
}

//!< the receive interrupt, as in Core/Src/stm32f4xx_it.c
static void wire_byte (UART_HandleTypeDef &h, uint8_t byte)
{
  if (h.RxState != HAL_UART_STATE_BUSY_RX) return; // deaf
  *h.rx_to = byte;
  h.RxState = HAL_UART_STATE_READY;
  if (&h == &huart1) UART1_RxCpltCallback (); else UART6_RxCpltCallback ();
}

static bool byte_during_transmit;
static HAL_StatusTypeDef transmit (UART_HandleTypeDef *h)
{
  h->locked = true;
  if (byte_during_transmit) wire_byte (*h, 'x'); // interrupt inside the locked region
  h->locked = false;
  return HAL_OK;
}
HAL_StatusTypeDef HAL_UART_Transmit_DMA (UART_HandleTypeDef *h, uint8_t *, uint16_t) { return transmit (h); }
HAL_StatusTypeDef HAL_UART_Transmit_IT (UART_HandleTypeDef *h, uint8_t *, uint16_t) { return transmit (h); }

static bool receive (bool six, uint8_t &byte) { return six ? UART6_Receive (&byte, 0) : UART1_Receive (&byte, 0); }

int main (int argc, char **argv)
{
  const char *which = argc > 1 ? argv[1] : "queue_full_uart1";
  bool six = strstr (which, "uart6") != 0;
  USART_1_Init ();
  huart6.Instance = USART6;
  UART6_Init ();
  UART_HandleTypeDef &h = six ? huart6 : huart1;
  uint8_t byte = 0;

  if (strstr (which, "queue_full"))
    for (int i = 0; i < 500; ++i) wire_byte (h, 'a'); // nobody reads
  else if (strstr (which, "overrun"))
    {
      h.RxState = HAL_UART_STATE_READY; // UART_EndRxTransfer()
      HAL_UART_ErrorCallback (&h);
    }
  else
    {
      byte_during_transmit = true;
      uint8_t text[] = "$PLARV";
      if (six) UART6_Transmit (text, 6); else USART_1_transmit_DMA (text, 6);
      byte_during_transmit = false;
    }

  while (receive (six, byte)) ;
  wire_byte (h, 'Z');
  byte = 0;
  bool alive = receive (six, byte) && byte == 'Z';
  bool ok = alive && asserts == 0;
  printf ("%s %-22s resets (ASSERT) %u, receives afterwards: %s\n", ok ? "PASS" : "FAIL", which, asserts,
          alive ? "yes" : "no");
  return ! ok;
}

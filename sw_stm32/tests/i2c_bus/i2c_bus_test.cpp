// The sensor tasks run above the watchdog task: a stuck data line must not
// keep them busy or looping, and old or double completion events must neither
// reset the sensor nor count for the next transfer.
#include <stdio.h>
#include <string.h>
#include <deque>
#include "host.h"

#include "i2c.h"

extern "C" {
I2C_HandleTypeDef hi2c1, hi2c2;
void HAL_I2C_MasterRxCpltCallback (I2C_HandleTypeDef *);
void HAL_I2C_ErrorCallback (I2C_HandleTypeDef *);
void HAL_I2C_AbortCpltCallback (I2C_HandleTypeDef *);
}

struct host_queue { unsigned length; std::deque<I2C_StatusTypeDef> items; };
extern "C" {
QueueHandle_t xQueueCreate (unsigned length, unsigned) { return new host_queue { length, {} }; }
BaseType_t xQueueSendFromISR (QueueHandle_t q, const void *item, BaseType_t *)
{
  if (q->items.size () >= q->length) return pdFALSE;
  q->items.push_back (*(const I2C_StatusTypeDef *) item);
  return pdTRUE;
}
BaseType_t xQueueReceive (QueueHandle_t q, void *item, uint32_t)
{
  if (q->items.empty ()) return pdFALSE; // time out
  *(I2C_StatusTypeDef *) item = q->items.front ();
  q->items.pop_front ();
  return pdTRUE;
}
BaseType_t xQueueReset (QueueHandle_t q) { q->items.clear (); return pdTRUE; }
static unsigned delays, asserts, busy_wait_ms, disarmed;
static bool stuck, answer;
struct looping {};
void vTaskDelay (uint32_t) { if (++delays > 1000) throw looping (); }
int host_bus_busy (void) { return stuck; }
int host_SDA_level (void) { return stuck ? 0 : 1; }
HAL_StatusTypeDef host_start (I2C_HandleTypeDef *h)
{
  if (stuck) { busy_wait_ms += 15; return HAL_BUSY; } // I2C_WaitOnFlagUntilTimeout, no blocking call
  if (answer) HAL_I2C_MasterRxCpltCallback (h);
  return HAL_OK;
}
void Error_Handler (void) {}
void host_disable_it (void) { ++disarmed; }
void host_assert (void) { ++asserts; }
}

int main (int argc, char **argv)
{
  const char *which = argc > 1 ? argv[1] : "normal";
  hi2c1.Instance = I2C1;
  uint8_t data[4];
  bool ok = false;
  try
    {
      stuck = ! strcmp (which, "stuck_line_init");
      I2C_Init (&hi2c1);
      if (! strcmp (which, "stuck_line_init"))
        ok = delays <= 100; // gave up
      else if (! strcmp (which, "normal"))
        {
          answer = true;
          ok = I2C_Read (&hi2c1, 1, data, 2) == I2C_OK && I2C_Write (&hi2c1, 1, data, 1) == I2C_OK
              && I2C_ReadRegister (&hi2c1, 1, 0, 1, data, 2) == I2C_OK
              && I2C_WriteRegister (&hi2c1, 1, 0, 1, data, 2) == I2C_OK;
        }
      else if (! strcmp (which, "stuck_line_read"))
        {
          stuck = true;
          ok = I2C_Read (&hi2c1, 1, data, 2) == I2C_ERROR && I2C_Write (&hi2c1, 1, data, 1) == I2C_ERROR
              && I2C_ReadRegister (&hi2c1, 1, 0, 1, data, 2) == I2C_ERROR
              && I2C_WriteRegister (&hi2c1, 1, 0, 1, data, 2) == I2C_ERROR && busy_wait_ms == 0;
        }
      else if (! strcmp (which, "late_completion"))
        { // no answer in time: all four calls silence the transfer, an answered one does not
          answer = true;
          ok = I2C_Read (&hi2c1, 1, data, 2) == I2C_OK && disarmed == 0;
          answer = false;
          ok = ok && I2C_Read (&hi2c1, 1, data, 2) == I2C_ERROR && I2C_Write (&hi2c1, 1, data, 1) == I2C_ERROR
              && I2C_ReadRegister (&hi2c1, 1, 0, 1, data, 2) == I2C_ERROR
              && I2C_WriteRegister (&hi2c1, 1, 0, 1, data, 2) == I2C_ERROR && disarmed == 4;
        }
      else if (! strcmp (which, "stale_completion"))
        {
          HAL_I2C_MasterRxCpltCallback (&hi2c1); // arrives after the caller gave up
          ok = I2C_Read (&hi2c1, 1, data, 2) == I2C_ERROR; // this transfer never completes
        }
      else
        {
          HAL_I2C_ErrorCallback (&hi2c1);
          HAL_I2C_ErrorCallback (&hi2c1);
          HAL_I2C_AbortCpltCallback (&hi2c1);
          ok = asserts == 0;
        }
    }
  catch (looping &)
    {
      printf ("  endless loop: more than 1000 vTaskDelay()\n");
    }
  printf ("%s %-17s delays %u, HAL busy-wait %u ms, resets (ASSERT) %u\n", ok ? "PASS" : "FAIL", which, delays,
          busy_wait_ms, asserts);
  return ! ok;
}

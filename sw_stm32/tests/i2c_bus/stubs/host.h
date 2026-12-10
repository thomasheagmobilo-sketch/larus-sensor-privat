#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#define COMMON
#define ASSERT(x) do { if (!(x)) host_assert (); } while (0)
typedef long BaseType_t;
#define pdTRUE 1
#define pdFALSE 0
typedef struct host_queue *QueueHandle_t;
typedef struct
{
  int Instance;
  struct { uint32_t ClockSpeed; int DutyCycle, OwnAddress1, AddressingMode, DualAddressMode, OwnAddress2,
    GeneralCallMode, NoStretchMode; } Init;
} I2C_HandleTypeDef;
typedef enum { HAL_OK, HAL_ERROR, HAL_BUSY } HAL_StatusTypeDef;
typedef struct { int Pin, Mode, Pull, Speed, Alternate; } GPIO_InitTypeDef;
#ifdef __cplusplus
extern "C" {
#endif
QueueHandle_t xQueueCreate (unsigned length, unsigned size);
BaseType_t xQueueSendFromISR (QueueHandle_t, const void *, BaseType_t *);
BaseType_t xQueueReceive (QueueHandle_t, void *, uint32_t);
BaseType_t xQueueReset (QueueHandle_t);
void vTaskDelay (uint32_t);
int host_bus_busy (void);
void host_disable_it (void);
int host_SDA_level (void);
HAL_StatusTypeDef host_start (I2C_HandleTypeDef *);
void Error_Handler (void);
void host_assert (void);
#ifdef __cplusplus
}
#endif
#define portYIELD_FROM_ISR(x) ((void)(x))
#define I2C1 1
#define I2C2 2
#define I2C_FLAG_BUSY 0
#define I2C_IT_EVT 1
#define I2C_IT_BUF 2
#define I2C_IT_ERR 4
#define __HAL_I2C_DISABLE_IT(h, it) host_disable_it ()
#define __HAL_I2C_GET_FLAG(h, flag) host_bus_busy ()
enum { GPIOB = 1, GPIO_PIN_7, GPIO_PIN_8, GPIO_PIN_10, GPIO_PIN_11, GPIO_MODE_INPUT, GPIO_MODE_OUTPUT_OD,
  GPIO_PULLUP, GPIO_SPEED_FREQ_VERY_HIGH, GPIO_AF4_I2C1, GPIO_AF4_I2C2, I2C_DUTYCYCLE_2, I2C_ADDRESSINGMODE_7BIT,
  I2C_DUALADDRESS_DISABLE, I2C_GENERALCALL_DISABLE, I2C_NOSTRETCH_DISABLE };
#define GPIO_PIN_RESET 0
#define HAL_I2C_Init(h) HAL_OK
#define HAL_I2C_DeInit(h) ((void) (h))
#define HAL_GPIO_Init(port, init) ((void) (init))
#define HAL_GPIO_ReadPin(port, pin) host_SDA_level ()
#define HAL_GPIO_TogglePin(port, pin) ((void) 0)
#define HAL_I2C_Master_Receive_IT(h, a, p, n) host_start (h)
#define HAL_I2C_Master_Transmit_IT(h, a, p, n) host_start (h)
#define HAL_I2C_Mem_Read_IT(h, a, m, s, p, n) host_start (h)
#define HAL_I2C_Mem_Write_IT(h, a, m, s, p, n) host_start (h)

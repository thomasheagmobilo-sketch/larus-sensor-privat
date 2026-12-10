#pragma once
#include <stdint.h>
#define COMMON
typedef long BaseType_t;
typedef uint32_t TickType_t;
typedef void *TaskHandle_t;
#define pdTRUE 1
#define portEND_SWITCHING_ISR(x) ((void) (x))
inline TaskHandle_t xTaskGetCurrentTaskHandle (void) { return 0; }
inline void vTaskNotifyGiveFromISR (TaskHandle_t, BaseType_t *) {}
TickType_t xTaskGetTickCount (void);
BaseType_t xTaskNotifyWait (uint32_t, uint32_t, uint32_t *, TickType_t);
void delay (TickType_t);
class Mutex { public: void lock (void) {} void release (void) {} };

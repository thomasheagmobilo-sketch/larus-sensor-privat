// Host stub: CMSIS-RTOS version 1, as in the firmware build.
#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#define osCMSIS 0x10002
typedef enum { osOK = 0, osEventMessage = 0x10, osEventTimeout = 0x40 } osStatus;
typedef struct { osStatus status; union { uint32_t v; } value; } osEvent;
typedef void *osMessageQId;
#define osMessageQDef(name, size, type) const int name = (size)
#define osMessageQ(name) (&name)
osMessageQId osMessageCreate (const int *, void *);
osStatus osMessagePut (osMessageQId, uint32_t, uint32_t);
osEvent osMessageGet (osMessageQId, uint32_t);
uint32_t osKernelSysTick (void);
int32_t osKernelRunning (void);
#ifdef __cplusplus
}
#endif

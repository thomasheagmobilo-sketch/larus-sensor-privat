// Host stub: scheduler, implemented in the test.
#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#define taskSCHEDULER_RUNNING 2
int xTaskGetSchedulerState (void);
void vTaskSuspendAll (void);
int xTaskResumeAll (void);
void vTaskDelay (uint32_t);
#ifdef __cplusplus
}
#endif

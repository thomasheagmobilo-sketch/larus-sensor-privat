// Host stub: GPIO and window watchdog
#pragma once
#include <stdint.h>
typedef enum { HAL_OK = 0 } HAL_StatusTypeDef;
typedef enum { GPIO_PIN_RESET = 0, GPIO_PIN_SET = 1 } GPIO_PinState;
#define GPIO_PIN_13 (1u << 13)
#define GPIOC ((void *)2)
typedef struct { uint32_t CR; } WWDG_TypeDef;
typedef struct { uint32_t Prescaler, Window, Counter, EWIMode; } WWDG_InitTypeDef;
typedef struct { WWDG_TypeDef *Instance; WWDG_InitTypeDef Init; } WWDG_HandleTypeDef;
#define WWDG ((WWDG_TypeDef *)3)
#define WWDG_PRESCALER_8 0
#define WWDG_EWI_ENABLE 1
typedef int IRQn_Type;
#define WWDG_IRQn 0
#define __HAL_RCC_WWDG_CLK_ENABLE() do {} while (0)
inline void NVIC_SetPriority (IRQn_Type, int) {}
inline void NVIC_EnableIRQ (IRQn_Type) {}
inline HAL_StatusTypeDef HAL_WWDG_Init (WWDG_HandleTypeDef *) { return HAL_OK; }
HAL_StatusTypeDef HAL_WWDG_Refresh (WWDG_HandleTypeDef *);
inline void HAL_WWDG_IRQHandler (WWDG_HandleTypeDef *) {}
GPIO_PinState HAL_GPIO_ReadPin (void *port, uint32_t pin);
inline void HAL_GPIO_WritePin (void *, uint32_t, GPIO_PinState) {}
inline void HAL_GPIO_TogglePin (void *, uint32_t) {}
inline void Error_Handler (void) {}

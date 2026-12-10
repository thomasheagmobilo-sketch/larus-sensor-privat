#pragma once
#include <stdint.h>
struct USBD_HandleTypeDef { void *pClassData; };
inline void USBD_CDC_SetTxBuffer (USBD_HandleTypeDef *, uint8_t *, unsigned) {}
inline void USBD_CDC_TransmitPacket (USBD_HandleTypeDef *) {}

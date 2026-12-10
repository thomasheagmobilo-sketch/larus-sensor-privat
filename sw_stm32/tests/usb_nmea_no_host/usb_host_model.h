// The USB device library as on the target, in place of the empty stubs of
// tests/imu_stall: USBD_CDC_SetTxBuffer() writes through pClassData without a
// check, USBD_CDC_TransmitPacket() checks it, and the USB interrupt that frees
// it on disconnect is held back by a critical section only.
#pragma once
#include "firmware_stubs.h"

void host_set_tx_buffer (USBD_HandleTypeDef *, uint8_t *, unsigned);
void host_transmit_packet (USBD_HandleTypeDef *);
void host_enter_critical (void);
void host_exit_critical (void);
#define USBD_CDC_SetTxBuffer host_set_tx_buffer
#define USBD_CDC_TransmitPacket host_transmit_packet
#undef taskENTER_CRITICAL
#undef taskEXIT_CRITICAL
#define taskENTER_CRITICAL() host_enter_critical ()
#define taskEXIT_CRITICAL() host_exit_critical ()

// firmware before the later fixes calls it without the GNSS flag
inline void format_NMEA_string_fast (const state_vector_t &s, string_buffer_t &b, bool horizon)
{ format_NMEA_string_fast (s, b, horizon, true); }

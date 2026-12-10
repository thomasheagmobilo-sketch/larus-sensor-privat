// host stubs for NMEA_listener.cpp
#pragma once
#include <stdint.h>
#include <string.h>
#include <stddef.h>
#define portMAX_DELAY 0xffffffffu
inline void delay( unsigned) {}
inline void vTaskDelay( unsigned) {}
struct RestrictedTask { RestrictedTask( void (*)(void*), const char *, unsigned, void *, unsigned) {} };
#define NMEA_LISTEN_PRIORITY 1
bool UART1_Receive( uint8_t * byte, uint32_t timeout);

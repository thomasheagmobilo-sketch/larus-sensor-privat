#pragma once
#include <stdint.h>
#define PITOT_SENSOR_AVAILABLE 1u
extern uint32_t system_state;
inline void update_system_state_set (uint32_t bits) { system_state |= bits; }
inline void update_system_state_clear (uint32_t bits) { system_state &= ~bits; }

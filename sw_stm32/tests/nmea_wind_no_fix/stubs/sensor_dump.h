#pragma once
#include "NMEA_format.h"
inline void format_sensor_dump (const measurement_data_t &, const D_GNSS_coordinates_t &, const state_vector_t &, string_buffer_t &) {}
inline void decimate_sensor_observations (const measurement_data_t &, const state_vector_t &) {}

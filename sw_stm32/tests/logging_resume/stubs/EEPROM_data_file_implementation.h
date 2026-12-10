#pragma once
void recover_and_initialize_flash (void);
bool ensure_EEPROM_parameter_integrity (void);

// the sensor mounting angles, as far as uSD_handler.cpp reads them
struct host_permanent_data_t { bool retrieve_data (int id, unsigned size, float *value); };
extern host_permanent_data_t permanent_data_file;

#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>
typedef float float32_t;
typedef unsigned UINT;
typedef enum { FR_OK = 0, FR_DISK_ERR = 1 } FRESULT;
struct FIL { int dummy; };
#define FA_CREATE_ALWAYS 8
#define FA_WRITE 2
FRESULT f_open (FIL *, const char *, int);
FRESULT f_write (FIL *, const void *, UINT, UINT *);
FRESULT f_close (FIL *);

// formatting and hashing: the content of the dump is not under test
inline void append_string (char *&to, const char *s) { while (*s) *to++ = *s++; *to = 0; }
inline void newline (char *&to) { append_string (to, "\r\n"); }
inline void utox (char *&to, uint32_t value, uint8_t nibbles = 8) { to += snprintf (to, 12, "%0*x", nibbles, (unsigned) value); }
inline char *my_ftoa (char *to, float value) { return to + snprintf (to, 24, "%g", value); }
inline char *my_itoa (char *to, int value) { return to + snprintf (to, 12, "%d", value); }
class SHA256
{
public:
  void reset (void) {}
  void update (const void *, unsigned) {}
  void make_digest (uint8_t *d) { memset (d, 0, 32); }
};

#define GIT_TAG_INFO "host"
#define M_PI_F 3.14159265f
#define HAL_OK 0
enum { SENS_TILT, HORIZON, MAG_SENSOR_XFER_MATRIX, EXT_MAG_SENSOR_XFER_MATRIX, ACCELEROMETER_CALIBRATION };
struct persistent_data_t { int id; const char *mnemonic; bool is_an_angle; };
static const persistent_data_t PERSISTENT_DATA[] = { { SENS_TILT, "SensTilt", true }, { HORIZON, "Horizon", false } };
#define PERSISTENT_DATA_ENTRIES 2
inline bool read_EEPROM_value (int, float &value) { value = 1.0f; return HAL_OK; }
struct host_data_file_t
{
  bool retrieve_data (int, unsigned words, uint32_t *to) { memset (to, 0, words * 4); return true; }
};
static host_data_file_t permanent_data_file;
static const uint8_t SHA_INITIALIZATION[] = "presently a well-known string";
static uint8_t firmware_SHA256_digest[32];
static uint32_t UNIQUE_ID[4];
static uint16_t host_option_bytes;

// Host stub: the FatFs calls flexible_log_file_implementation.cpp makes;
// the file content is collected in log_file_overrun_test.cpp.
#pragma once
#include <stdint.h>
typedef unsigned UINT;
typedef char TCHAR;
typedef enum { FR_OK = 0, FR_DISK_ERR } FRESULT;
typedef struct { int dummy; } FIL;
#define FA_WRITE 0x02
#define FA_CREATE_ALWAYS 0x08
FRESULT f_open (FIL *, const TCHAR *, uint8_t);
FRESULT f_write (FIL *, const void *, UINT, UINT *);
FRESULT f_sync (FIL *);
FRESULT f_close (FIL *);

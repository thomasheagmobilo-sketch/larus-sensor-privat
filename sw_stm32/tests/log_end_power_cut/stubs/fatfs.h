// the FatFs calls of the logger task and the log file; the card is in the test
#pragma once
#include <stdint.h>
typedef uint32_t DWORD;
typedef unsigned UINT;
typedef char TCHAR;
typedef enum { FR_OK = 0, FR_DISK_ERR, FR_NOT_READY = 3, FR_NO_FILE = 4 } FRESULT;
typedef struct { uint16_t csize; uint16_t ssize; } FATFS;
typedef struct { int dummy; } FIL;
typedef struct { uint8_t fattrib; } FILINFO;
typedef struct { int dummy; } DIR;
#define AM_DIR 0x10
#define FA_READ 0x01
#define FA_WRITE 0x02
#define FA_CREATE_ALWAYS 0x08
FRESULT f_mount (FATFS *, const char *, uint8_t);
FRESULT f_open (FIL *, const char *, uint8_t);
FRESULT f_write (FIL *, const void *, UINT, UINT *);
FRESULT f_sync (FIL *);
FRESULT f_close (FIL *);
FRESULT f_stat (const char *, FILINFO *);
FRESULT f_rename (const char *, const char *);
FRESULT f_unlink (const char *);
FRESULT f_getfree (const char *, DWORD *, FATFS **);
FRESULT f_opendir (DIR *, const char *);
FRESULT f_closedir (DIR *);

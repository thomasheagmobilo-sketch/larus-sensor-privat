// Host stub: FatFs disk driver interface.
#pragma once
#include <stdint.h>
#include "cmsis_os.h"
#include "task.h"
typedef uint8_t BYTE;
typedef uint16_t WORD;
typedef uint32_t DWORD;
typedef unsigned int UINT;
typedef BYTE DSTATUS;
typedef enum { RES_OK, RES_ERROR, RES_WRPRT, RES_NOTRDY, RES_PARERR } DRESULT;
#define STA_NOINIT 0x01
#define _USE_WRITE 1
#define _USE_IOCTL 1
#define CTRL_SYNC 0
#define GET_SECTOR_COUNT 1
#define GET_SECTOR_SIZE 2
#define GET_BLOCK_SIZE 3
typedef struct
{
  DSTATUS (*disk_initialize) (BYTE);
  DSTATUS (*disk_status) (BYTE);
  DRESULT (*disk_read) (BYTE, BYTE *, DWORD, UINT);
  DRESULT (*disk_write) (BYTE, const BYTE *, DWORD, UINT);
  DRESULT (*disk_ioctl) (BYTE, BYTE, void *);
} Diskio_drvTypeDef;

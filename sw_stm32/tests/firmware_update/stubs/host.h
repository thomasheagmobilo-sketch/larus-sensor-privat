// the parts of HAL, FatFs and the firmware that the update code uses
#pragma once
#include <stdint.h>
#include <string.h>
#include <string>
#include <vector>
#include <map>

#define DISALLOW_DOWNGRADE 1
extern uint32_t running_version;
#define GIT_TAG_DEC running_version
#define MEM_BUFSIZE 16384
extern uint8_t mem_buffer[MEM_BUFSIZE];
#define FIRMWARE_UPDATE_JUST_STAGED    0x12344321u
#define FIRMWARE_UPDATE_ALREADY_TRIED  0x98766789u
#define WATCHDOG_TASK_PRIORITY 6
#define LOGGER_PRIORITY 2
#define FATFS_ACCESS_WLAN_TIMEOUT_MS 100
#define pdMS_TO_TICKS(x) (x)
#define _MAX_LFN 255

void delay (unsigned); // another task runs meanwhile
struct host_task { void set_priority (int) {} };
static host_task uSD_handler_task;
inline bool fatfs_lock (unsigned = 0) { return true; }
inline void fatfs_unlock (void) {}
inline void append_string (char *&target, const char *source) { while (*source) *target++ = *source++; *target = 0; }

// ---- card: files in memory
typedef int FRESULT;
typedef unsigned UINT;
enum { FR_OK = 0, FR_NO_FILE = 4 };
#define FA_READ 1
extern std::map<std::string, std::vector<uint8_t> > card;
struct FIL { std::string name; size_t position; };
struct FILINFO { char fname[256]; };
struct DIR { std::vector<std::string> names; size_t next; };

inline FRESULT f_open (FIL *f, const char *name, int)
{
  if (! card.count (name))
    return FR_NO_FILE;
  f->name = name;
  f->position = 0;
  return FR_OK;
}
inline FRESULT f_close (FIL *) { return FR_OK; }
inline FRESULT f_lseek (FIL *f, size_t position) { f->position = position; return FR_OK; }
inline size_t f_size (FIL *f) { return card[f->name].size (); }
inline FRESULT f_read (FIL *f, void *to, UINT size, UINT *done)
{
  std::vector<uint8_t> &data = card[f->name];
  size_t left = data.size () - f->position;
  *done = left < size ? left : size;
  if (*done)
    memcpy (to, data.data () + f->position, *done);
  f->position += *done;
  return FR_OK;
}
inline FRESULT f_findnext (DIR *dj, FILINFO *fno)
{
  fno->fname[0] = 0;
  if (dj->next < dj->names.size ())
    strcpy (fno->fname, dj->names[dj->next++].c_str ());
  return FR_OK;
}
inline FRESULT f_findfirst (DIR *dj, FILINFO *fno, const char *, const char *)
{
  dj->names.clear ();
  dj->next = 0;
  for (auto &file : card)
    if ((file.first.size () > 4) && (file.first.compare (file.first.size () - 4, 4, ".bin") == 0))
      dj->names.push_back (file.first);
  return f_findnext (dj, fno);
}
inline FRESULT f_closedir (DIR *) { return FR_OK; }
inline FRESULT f_unlink (const char *name) { return card.erase (name) ? FR_OK : FR_NO_FILE; }
inline FRESULT f_rename (const char *from, const char *to)
{
  card[to] = card[from];
  card.erase (from);
  return FR_OK;
}
inline FRESULT f_mount (void *, const char *, int) { return FR_OK; }

// ---- flash: mapped at 0x60000 (alias) and 0x08060000, as on the target
typedef int HAL_StatusTypeDef;
enum { HAL_OK = 0, HAL_ERROR = 1 };
#define TYPEPROGRAM_WORD 2
extern int words_until_program_error;
// the flash control register and the lock the settings writers use
extern bool flash_unlocked;
extern int settings_lock_depth, programmed_without_lock;
inline HAL_StatusTypeDef HAL_FLASH_Unlock (void) { flash_unlocked = true; return HAL_OK; }
inline HAL_StatusTypeDef HAL_FLASH_Lock (void) { flash_unlocked = false; return HAL_OK; }
struct settings_section
{
  settings_section () { ++settings_lock_depth; }
  ~settings_section () { --settings_lock_depth; }
};
#define LOCK_SECTION() settings_section section_lock
inline HAL_StatusTypeDef HAL_FLASH_Program (int, uint32_t address, uint64_t data)
{
  if (words_until_program_error == 0 || ! flash_unlocked)
    return HAL_ERROR;
  if (settings_lock_depth == 0)
    ++programmed_without_lock;
  if (words_until_program_error > 0)
    --words_until_program_error;
  *(uint32_t *) (uintptr_t) address &= (uint32_t) data;
  return HAL_OK;
}
struct FLASH_EraseInitTypeDef { int TypeErase, Sector, NbSectors, VoltageRange; };
enum { FLASH_TYPEERASE_SECTORS, VOLTAGE_RANGE_3, FLASH_SECTOR_7 = 7, FLASH_SECTOR_8, FLASH_SECTOR_9 };
inline HAL_StatusTypeDef HAL_FLASHEx_Erase (FLASH_EraseInitTypeDef *init, uint32_t *error)
{
  if (! flash_unlocked)
    return HAL_ERROR;
  if (settings_lock_depth == 0)
    ++programmed_without_lock;
  memset ((void *) (uintptr_t) (0x08060000u + (init->Sector - FLASH_SECTOR_7) * 0x20000u), 0xff, 0x20000);
  *error = 0xffffffffu;
  return HAL_OK;
}
#define __HAL_FLASH_CLEAR_FLAG(x)
#define __HAL_FLASH_DATA_CACHE_DISABLE()
#define __HAL_FLASH_DATA_CACHE_RESET()
#define __HAL_FLASH_DATA_CACHE_ENABLE()
#define LED_ERROR_GPIO_Port 0
#define LED_ERROR_Pin 0
#define GPIO_PIN_SET 1
inline void HAL_GPIO_WritePin (int, int, int) {}

inline uint32_t wlan_link_crc32_hw_compute (const uint8_t *data, uint32_t size)
{
  uint32_t crc = 0xffffffffu;
  while (size--)
    {
      crc ^= *data++;
      for (int i = 0; i < 8; ++i)
        crc = (crc >> 1) ^ ((crc & 1) ? 0xedb88320u : 0);
    }
  return crc;
}

void host_copy_routine (void);

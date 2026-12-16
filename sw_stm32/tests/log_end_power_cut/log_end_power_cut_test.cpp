// Five minutes of logging. The communicator appends the records at 100 Hz, the
// uSD task writes them. Only what f_sync() or f_close() has entered into the
// directory survives a power cut, so at every 10 ms step the test asks: if the
// power failed now, how old is the oldest record that would be lost?
//
//   imu_only    only the sensor data (no GNSS records: the slowest data rate,
//               so the longest time between two f_sync())
//   with_gnss   sensor data and 10 Hz GNSS
//   slow_card   the same, f_sync() takes 900 ms: no overrun either
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <string>
#include <vector>
#include <sys/mman.h>

#include "main.h"
#include "FreeRTOS_wrapper.h"
#include "fatfs.h"
#include "communicator.h"
#include "uSD_handler.h"
#include "uSD_helpers.h"
#include "EEPROM_data_file_implementation.h"
#include "persistent_data.h"
#include "bsp_driver_sd.h"
#include "emergency.h"

void uSD_handler_runnable (void *);
void sync_logger (void);
extern RestrictedTask uSD_handler_task;

static const unsigned MAX_LOST_MS = 10000; // "f_sync about every 6s"
static const unsigned FLIGHT_MS = 300000;

GPIO_TypeDef host_gpio;
SD_HandleTypeDef hsd;
DMA_HandleTypeDef hdma_sdio_rx, hdma_sdio_tx;
uint64_t FAT_time;
D_GNSS_coordinates_t coordinates;
bool host_airborne;
Semaphore setup_file_handling_completed;
Semaphore watchdog_activator;
RestrictedTask watchdog_handler (0, "WDG", 0, 0, 0);
char *crashfile;
unsigned crashline;
void *pxCurrentTCB;
register_dump_t register_dump;
uint8_t firmware_SHA256_digest[32];
host_permanent_data_t permanent_data_file;
reminder_flag sensor_orientation_changed;

static uint32_t log_buffer[FIRMWARE_BUFFER_BYTES / 4];
flexible_log_file_implementation_t flex_file (log_buffer, FIRMWARE_BUFFER_BYTES / 4, sync_logger);
bool write_block (uint32_t *begin, uint32_t words);

// ---- the card: what is written, and what the directory knows of it ---------
static bool gnss_records;
static unsigned write_ms = 20, sync_ms = 100;
static size_t appended, written, in_directory; // bytes
static unsigned syncs, files_opened;

// ---- time and the communicator ----------------------------------------------
static unsigned now_ms;
struct step { unsigned t; size_t appended; };
static std::vector<step> history;
static size_t oldest_lost;
static unsigned worst_lost_ms;

bool write_block (uint32_t *begin, uint32_t words)
{
  appended += words * 4;
  return flex_file.write_block (begin, words);
}

static void report (void)
{
  bool ok = worst_lost_ms <= MAX_LOST_MS && flex_file.get_overrun_count () == 0
      && files_opened == 1 && syncs > 0;
  printf ("%s %.0f bytes/s, power cut loses at most %.1f s (limit %.0f s), %u overruns, %u files\n",
	  ok ? "PASS" : "FAIL", appended * 1000.0 / now_ms, worst_lost_ms / 1000.0,
	  MAX_LOST_MS / 1000.0, flex_file.get_overrun_count (), files_opened);
  fflush (stdout);
  _exit (ok ? 0 : 1); // the endless task is not left
}

static void tick (void)
{
  static unsigned n;
  static measurement_data_t sensors;
  static GNSS_coordinates_t position;
  now_ms += 10;
  ++n;
  if (flex_file.is_open ())
    {
      flex_file.append_record (BASIC_SENSOR_DATA, (uint32_t *) &sensors, sizeof (sensors) / 4);
      if (gnss_records && n % 10 == 0)
	flex_file.append_record (GNSS_DATA, (uint32_t *) &position, sizeof (position) / 4);
      history.push_back ({ now_ms, appended });
    }
  while (oldest_lost < history.size () && history[oldest_lost].appended <= in_directory)
    ++oldest_lost;
  if (oldest_lost < history.size () && now_ms - history[oldest_lost].t > worst_lost_ms)
    worst_lost_ms = now_ms - history[oldest_lost].t;
  if (now_ms >= FLIGHT_MS)
    report ();
}

void delay (unsigned ms) { for (unsigned t = 0; t < ms; t += 10) tick (); }
TickType_t xTaskGetTickCount (void) { return now_ms; }
uint32_t notify_take (bool, uint32_t ticks)
{
  if (ticks != INFINITE_WAIT)
    delay (ticks);
  else
    while (! uSD_handler_task.notified)
      tick ();
  uSD_handler_task.notified = false;
  return 1;
}

FRESULT f_open (FIL *, const char *name, uint8_t mode)
{
  if (! (mode & FA_WRITE))
    return FR_NO_FILE;
  ++files_opened;
  written = in_directory = 0;
  return FR_OK;
}
FRESULT f_write (FIL *, const void *, UINT bytes, UINT *done)
{
  delay (write_ms);
  written += bytes;
  *done = bytes;
  return FR_OK;
}
FRESULT f_sync (FIL *)
{
  size_t size = written;
  delay (sync_ms);
  in_directory = size;
  ++syncs;
  return FR_OK;
}
FRESULT f_close (FIL *) { in_directory = written; return FR_OK; }
FRESULT f_mount (FATFS *, const char *, uint8_t) { return FR_OK; }
FRESULT f_unlink (const char *) { return FR_OK; }
FRESULT f_rename (const char *, const char *) { return FR_OK; }
FRESULT f_stat (const char *path, FILINFO *info)
{
  if (strcmp (path, "logger") != 0)
    return FR_NO_FILE;
  info->fattrib = AM_DIR;
  return FR_OK;
}
FRESULT f_opendir (DIR *, const char *) { return FR_OK; }
FRESULT f_closedir (DIR *) { return FR_OK; }
FRESULT f_getfree (const char *, DWORD *free_clusters, FATFS **fs)
{
  static FATFS volume = { 64, 512 };
  *free_clusters = 100000;
  *fs = &volume;
  return FR_OK;
}

HAL_StatusTypeDef HAL_SD_Init (SD_HandleTypeDef *) { return HAL_OK; }
HAL_StatusTypeDef HAL_SD_DeInit (SD_HandleTypeDef *) { return HAL_OK; }
uint8_t BSP_SD_Init (void) { return MSD_OK; }
bool BSP_PlatformIsDetected (void) { return true; }
bool fatfs_lock (unsigned) { return true; }
void fatfs_unlock (void) {}
bool read_software_update (void) { return false; }
bool read_init_file (const char *) { return false; }
bool host_permanent_data_t::retrieve_data (int, unsigned, float *value) { *value = 0; return true; }
void rotate_stored_compass_calibration (const float *, const float *) {}
void recover_and_initialize_flash (void) {}
bool ensure_EEPROM_parameter_integrity (void) { return true; }
uint32_t wlan_link_crc32_hw_compute (const uint8_t *, uint32_t) { return 0; }
void write_crash_dump (bool) { abort (); }
bool crash_report_pending (void) { return false; }
bool crash_report_pending_unplanned (void) { return false; }
void write_pending_crash_report (void) {}
void write_reboot_report (const char *, FIL &) {}
void secure_crash_report (bool) {}
bool write_EEPROM_dump (const char *) { return true; }
void make_firmware_digest (void) {}
char * format_date_time (char *target, const D_GNSS_coordinates_t &) { return target + sprintf (target, "file"); }

__attribute__((constructor)) static void map_flash_staging_area (void)
{
  void *want = (void *) 0x08060000;
  if (mmap (want, 0x60000, PROT_READ | PROT_WRITE,
	    MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0) != want)
    exit (2);
  memset (want, 0xff, 0x60000);
}

int main (int argc, char **argv)
{
  std::string s = argc > 1 ? argv[1] : "";
  if (s == "with_gnss")
    gnss_records = true;
  else if (s == "slow_card")
    gnss_records = true, sync_ms = 900;
  else if (s != "imu_only")
    return 2;
  coordinates.sat_fix_type = 1;
  host_airborne = true;
  uSD_handler_runnable (0);
  return 3;
}

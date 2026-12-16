// The communicator runs every 10 ms and, having the higher priority, at any
// moment in between: here at each FatFs call and right behind the statements
// that open the file and ask for the header. Every file on the card must start
// with the format version, the description, the settings and the sensor state.
//
//   first_file        the first file after the start
//   after_landing     a new file after each of two landings
//   after_pause       a new file after a pause set on the web page
//   after_write_error one f_write() fails, the logger goes on in a new file
//   after_overrun     the card stalls for 30 s, new file after the overrun
//   after_open_error  f_open() fails twice
//   after_sd_full     no room at first, then again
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
#include "flexible_log_file_implementation.h"
#include "flexible_file_format.h"
#include "git-commit-version.h"
#include "system_state.h"
#ifndef GIT_TAG_INFO
#define GIT_TAG_INFO "host"
#endif

void uSD_handler_runnable (void *);
void sync_logger (void);
extern RestrictedTask uSD_handler_task;


static const unsigned RUN_MS = 90000;
void host_preempt (void);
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


extern reminder_flag write_configuration_data_now;
extern reminder_flag perform_after_landing_actions;

// ---- the card ---------------------------------------------------------------
struct card_file { std::string name; std::string bytes; };
static std::vector<card_file> files;
static int open_file = -1;
static std::string scenario;
static unsigned now_ms;
static unsigned fail_writes, fail_opens;
static bool file_error; // FatFs: a failed write makes all later ones fail too
static unsigned stall_ms;
static bool card_full;

// ---- the communicator -------------------------------------------------------
uint32_t UNIQUE_ID[4];
uint32_t system_state;
static uint32_t old_system_state;
static measurement_data_t observations;
static float external_magnetometer[3];
static reminder_flag new_GNSS_data_received;
struct host_event_queue { bool receive (uint32_t &, unsigned) { return false; } };
static host_event_queue flight_event_queue;
struct EEPROM_file_system_node { uint32_t word; };
struct host_eeprom_copy_t
{
  host_eeprom_copy_t (EEPROM_file_system_node *, EEPROM_file_system_node *) {}
  void import_all_data (host_permanent_data_t &, bool) {}
  unsigned get_size (void) { return 40 * 4; }
};

static void communicator_cycle (void)
{
  static unsigned n;
  if (++n % 10 == 0)
    new_GNSS_data_received.set ();
#include "log_part.inc"
}

void host_preempt (void) { communicator_cycle (); }
bool write_block (uint32_t *begin, uint32_t words) { return flex_file.write_block (begin, words); }

// ---- the checks -------------------------------------------------------------
static unsigned expected_files (void)
{
  if (scenario == "after_landing")
    return 3;
  if (scenario == "after_pause" || scenario == "after_write_error" || scenario == "after_overrun")
    return 2;
  return 1;
}

static void report (void)
{
  const flexible_log_file_record_type header[] = { FILE_FORMAT_VERSION, LARUS_DESCRIPTION, EEPROM_FILE, SENSOR_STATUS };
  unsigned bad = 0, with_data = 0;
  for (const card_file &f : files)
    {
      std::vector<uint32_t> words (f.bytes.size () / 4);
      memcpy (words.data (), f.bytes.data (), words.size () * 4);
      if (words.empty ())
	continue; // nothing arrived: the write or the card failed
      ++with_data;
      size_t at = 0;
      unsigned record = 0, headers_later = 0;
      bool ok = true;
      while (at < words.size ())
	{
	  uint32_t size = flexible_log_file_t::verify_record_get_size (words[at]);
	  unsigned type = words[at] & 0xff;
	  if (size == 0 || type == 255)
	    {
	      ok = false;
	      break;
	    }
	  if (record < 4)
	    ok &= type == (unsigned) header[record];
	  else
	    headers_later += type == FILE_FORMAT_VERSION;
	  at += 1 + size; // the last record may be cut off
	  ++record;
	}
      ok &= record > 4 && headers_later == 0;
      if (! ok)
	{
	  ++bad;
	  printf ("  file %s: wrong or broken records, first type %u\n", f.name.c_str (), (unsigned) (words[0] & 0xff));
	}
    }
  bool ok = bad == 0 && with_data >= expected_files ();
  printf ("%s %s: %u files with data (at least %u expected), %u without proper header\n",
	  ok ? "PASS" : "FAIL", scenario.c_str (), with_data, expected_files (), bad);
  fflush (stdout);
  _exit (ok ? 0 : 1); // the endless task is not left
}

// ---- time and events ---------------------------------------------------------
static void tick (void)
{
  now_ms += 10;
  if (scenario == "after_landing" && (now_ms == 20000 || now_ms == 40000))
    perform_after_landing_actions.set ();
  if (scenario == "after_pause")
    {
      if (now_ms == 20000)
	logging_paused_by_user = true;
      if (now_ms == 30000)
	logging_paused_by_user = false;
    }
  if (scenario == "after_write_error" && now_ms == 20000)
    fail_writes = 1;
  if (scenario == "after_overrun" && now_ms == 20000)
    stall_ms = 30000;
  if (scenario == "after_sd_full" && now_ms == 20000)
    card_full = false;
  communicator_cycle ();
  if (now_ms >= RUN_MS)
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
  host_preempt ();
  if (! (mode & FA_WRITE))
    return FR_NO_FILE;
  delay (30);
  if (fail_opens)
    {
      --fail_opens;
      return FR_DISK_ERR;
    }
  files.push_back ({ name, "" });
  open_file = files.size () - 1;
  file_error = false;
  host_preempt ();
  return FR_OK;
}
FRESULT f_write (FIL *, const void *data, UINT bytes, UINT *done)
{
  unsigned ms = 20 + stall_ms;
  stall_ms = 0;
  delay (ms);
  *done = 0;
  if (fail_writes)
    {
      --fail_writes;
      file_error = true;
    }
  if (file_error || open_file < 0)
    return FR_DISK_ERR;
  files[open_file].bytes.append ((const char *) data, bytes);
  *done = bytes;
  return FR_OK;
}
FRESULT f_sync (FIL *) { delay (100); return FR_OK; }
FRESULT f_close (FIL *) { host_preempt (); open_file = -1; return FR_OK; }
FRESULT f_mount (FATFS *, const char *, uint8_t) { return FR_OK; }
FRESULT f_unlink (const char *) { return FR_OK; }
FRESULT f_rename (const char *, const char *) { return FR_OK; }
FRESULT f_stat (const char *path, FILINFO *info)
{
  host_preempt ();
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
  *free_clusters = card_full ? 0 : 100000;
  *fs = &volume;
  return FR_OK;
}

HAL_StatusTypeDef HAL_SD_Init (SD_HandleTypeDef *) { return HAL_OK; }
HAL_StatusTypeDef HAL_SD_DeInit (SD_HandleTypeDef *) { return HAL_OK; }
uint8_t BSP_SD_Init (void) { return MSD_OK; }
bool BSP_PlatformIsDetected (void) { return true; }
bool fatfs_lock (unsigned) { host_preempt (); return true; }
void fatfs_unlock (void) { host_preempt (); }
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
char * format_date_time (char *target, const D_GNSS_coordinates_t &) { return target + sprintf (target, "t%u", now_ms / 1000); }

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
  scenario = argc > 1 ? argv[1] : "";
  if (scenario == "after_open_error")
    fail_opens = 2;
  else if (scenario == "after_sd_full")
    card_full = true;
  else if (scenario != "first_file" && scenario != "after_landing" && scenario != "after_pause"
      && scenario != "after_write_error" && scenario != "after_overrun")
    return 2;
  coordinates.sat_fix_type = 1;
  host_airborne = true;
  uSD_handler_runnable (0);
  return 3;
}

// The real uSD_handler_runnable() in flight with a card that loses contact.
// A restart of the SD card set-up reads the update and configuration files:
// that must never happen in flight (00e1a6f), and logging has to be possible
// again once the card is back.
//
//   paused_glitch_in_flight     logging stopped by the user, card out for 2 s,
//                               then "Resume logging": a new file, in flight.
//   full_card_glitch_in_flight  the same while logging waits on a full card.
//   wlan_busy_card_swap_in_flight  the WLAN task holds the SD lock while the
//                               card is pulled and put back: no update or
//                               configuration file is read.
//   pulled_stays_out_in_flight  the card stays out: not reported as mounted
//                               any more (2b83cbc).
//   card_swap_on_ground         control: on the ground the set-up does restart.
//   no_lock_during_card_init    after a write error the card is initialised
//                               without the FatFs lock and not reported as
//                               mounted meanwhile.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <functional>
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

GPIO_TypeDef host_gpio;
SD_HandleTypeDef hsd;
DMA_HandleTypeDef hdma_sdio_rx, hdma_sdio_tx;
uint64_t FAT_time;
D_GNSS_coordinates_t coordinates;
bool host_airborne;
Semaphore setup_file_handling_completed;
Semaphore watchdog_activator;
RestrictedTask watchdog_handler (0, "WDG", 0, 0, 0);
flexible_log_file_implementation_t flex_file;
char *crashfile;
unsigned crashline;
void *pxCurrentTCB;
register_dump_t register_dump;
uint8_t firmware_SHA256_digest[32];
host_permanent_data_t permanent_data_file;
reminder_flag sensor_orientation_changed;

// ---- simulated time -------------------------------------------------------
struct scenario_end { bool passed; std::string reason; };
static std::function<void (void)> scenario_step;
static unsigned now_ms;
static void fail (const std::string &reason) { throw scenario_end { false, reason }; }
static void pass (const std::string &reason) { throw scenario_end { true, reason }; }

// ---- the card -------------------------------------------------------------
static bool card_pulled, card_full;
static unsigned files_opened, update_reads, config_reads, write_errors_left;
static bool file_open;
static unsigned lock_depth, card_inits_checked;
static unsigned lock_busy_until; // another task (WLAN transfer) holds the lock
static std::string lock_error;

static void check_card_init (void)
{
  if (! file_open && files_opened == 0)
    return; // start-up
  ++card_inits_checked;
  if (lock_depth != 0 && lock_error.empty ())
    lock_error = "card initialised while the FatFs lock is held";
  if (sd_card_mounted && lock_error.empty ())
    lock_error = "card reported as mounted while it is initialised";
}
HAL_StatusTypeDef HAL_SD_Init (SD_HandleTypeDef *) { return card_pulled ? HAL_ERROR : HAL_OK; }
HAL_StatusTypeDef HAL_SD_DeInit (SD_HandleTypeDef *) { check_card_init (); return HAL_OK; }
uint8_t BSP_SD_Init (void) { check_card_init (); return card_pulled ? 1 : MSD_OK; }
bool BSP_PlatformIsDetected (void) { return ! card_pulled; }

void delay (unsigned ms) { now_ms += ms; scenario_step (); }
TickType_t xTaskGetTickCount (void) { return now_ms; }
uint32_t notify_take (bool, uint32_t ticks)
{
  if (ticks != INFINITE_WAIT)
    {
      delay (ticks);
      return 0;
    }
  do
    delay (10);
  while (! file_open); // only an open log file wakes the task
  return 1;
}

bool fatfs_lock (unsigned)
{
  while (now_ms < lock_busy_until)
    delay (100);
  ++lock_depth;
  return true;
}
void fatfs_unlock (void) { --lock_depth; }

bool flexible_log_file_implementation_t::open (const char *) { ++files_opened; file_open = true; return true; }
void flexible_log_file_implementation_t::close (void) { file_open = false; }
bool flexible_log_file_implementation_t::flush_buffer (void)
{
  if (write_errors_left == 0)
    return true;
  --write_errors_left;
  return false;
}
bool flexible_log_file_implementation_t::overrun_detected (void) { return false; }

FRESULT f_mount (FATFS *, const char *, uint8_t) { return FR_OK; }
FRESULT f_open (FIL *, const char *, uint8_t) { return FR_NO_FILE; }
FRESULT f_close (FIL *) { return FR_OK; }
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
  *free_clusters = card_full ? 10 : 100000;
  *fs = &volume;
  return FR_OK;
}

bool read_software_update (void) { ++update_reads; return false; }
bool read_init_file (const char *) { ++config_reads; return false; }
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

static void no_set_up_in_flight (void)
{
  if (host_airborne && (update_reads != 1 || config_reads != 1))
    fail ("update/configuration files read again in flight, t=" + std::to_string (now_ms) + " ms");
}

// stopped by the user or a full card; the contact is lost for 2 s in flight
static void glitch_in_flight (bool full)
{
  static unsigned stopped, closed, pulled, resumed;
  no_set_up_in_flight ();
  if (files_opened == 0)
    return;
  host_airborne = true;
  if (stopped == 0 && now_ms >= 3000)
    {
      stopped = now_ms;
      if (full)
	card_full = true, write_errors_left = 1; // the write fails, then no room
      else
	logging_paused_by_user = true;
    }
  if (stopped != 0 && closed == 0 && ! file_open && (! full || logging_stopped_sd_full))
    closed = now_ms;
  if (closed == 0)
    {
      if (now_ms > 20000)
	fail ("logging did not stop");
      return;
    }
  if (pulled == 0 && now_ms >= closed + 1000)
    card_pulled = true, pulled = now_ms;
  if (pulled != 0 && card_pulled && now_ms >= pulled + 2000)
    card_pulled = false;
  if (pulled != 0 && resumed == 0 && now_ms >= pulled + 6000)
    {
      resumed = now_ms;
      if (full)
	card_full = false;
      else
	logging_paused_by_user = false, logging_force_start = true;
    }
  if (resumed != 0 && files_opened >= 2 && file_open)
    pass ("logging again in flight " + std::to_string (now_ms - resumed) + " ms later, no file read");
  if (resumed != 0 && now_ms > resumed + 20000)
    fail ("no new log file in flight after the card is back");
}

static void wlan_busy_card_swap (void)
{
  static unsigned stopped, pulled;
  no_set_up_in_flight ();
  if (files_opened == 0)
    return;
  host_airborne = true;
  if (stopped == 0 && now_ms >= 3000)
    logging_paused_by_user = true, stopped = now_ms;
  if (stopped != 0 && pulled == 0 && now_ms >= stopped + 2000)
    {
      card_pulled = true;
      pulled = now_ms;
      lock_busy_until = now_ms + 4000; // a download that fails only slowly
    }
  if (pulled != 0 && now_ms >= pulled + 2000)
    card_pulled = false;
  if (pulled != 0 && now_ms >= pulled + 15000)
    pass ("no update or configuration file read in flight");
}

// the card is pulled on the ground, the take-off happens while the logger
// waits for the SD lock
static void takeoff_while_waiting (void)
{
  static unsigned stopped, pulled, inits_before;
  no_set_up_in_flight ();
  if (files_opened == 0)
    return;
  if (stopped == 0 && now_ms >= 3000)
    logging_paused_by_user = true, stopped = now_ms;
  if (stopped != 0 && pulled == 0 && now_ms >= stopped + 2000)
    {
      card_pulled = true;
      pulled = now_ms;
      inits_before = card_inits_checked;
      lock_busy_until = now_ms + 4000;
    }
  if (pulled != 0 && now_ms >= pulled + 2000)
    {
      host_airborne = true;
      card_pulled = false;
    }
  // the card was without power: it must be initialised before it is used
  if (pulled != 0 && files_opened >= 2 && card_inits_checked == inits_before)
    fail ("log file opened on a card that was not initialised again");
  if (pulled != 0 && now_ms >= pulled + 15000)
    {
      if (files_opened < 2)
	fail ("no new log file in flight");
      pass ("card initialised again, no update or configuration file read in flight");
    }
}

static void pulled_stays_out (void)
{
  static unsigned stopped;
  no_set_up_in_flight ();
  if (files_opened == 0)
    return;
  host_airborne = true;
  if (stopped == 0 && now_ms >= 3000)
    logging_paused_by_user = true, stopped = now_ms;
  if (stopped != 0 && now_ms >= stopped + 2000)
    card_pulled = true;
  if (stopped != 0 && now_ms >= stopped + 5000)
    {
      if (sd_card_mounted)
	fail ("pulled card still reported as mounted");
      pass ("pulled card not reported as mounted");
    }
}

static void swap_on_ground (void)
{
  static unsigned stopped;
  if (files_opened == 0)
    return;
  if (stopped == 0 && now_ms >= 3000)
    logging_paused_by_user = true, stopped = now_ms;
  if (stopped != 0)
    card_pulled = now_ms >= stopped + 2000 && now_ms < stopped + 5000;
  if (stopped != 0 && config_reads == 2 && update_reads == 2)
    pass ("set-up restarted on the ground");
  if (stopped != 0 && now_ms > stopped + 15000)
    fail ("set-up not restarted for the card put back on the ground");
}

static void no_lock_during_init (void)
{
  static unsigned error;
  if (files_opened == 0)
    return;
  host_airborne = true;
  if (error == 0 && now_ms >= 3000)
    write_errors_left = 1, error = now_ms;
  if (! lock_error.empty ())
    fail (lock_error);
  if (error != 0 && files_opened >= 2 && file_open)
    {
      if (card_inits_checked == 0)
	fail ("card not initialised again");
      pass ("card initialised without the lock, logging again");
    }
  if (error != 0 && now_ms > error + 8000)
    fail ("no new log file after the write error");
}

int main (int argc, char **argv)
{
  std::string s = argc > 1 ? argv[1] : "";
  if (s == "paused_glitch_in_flight")
    scenario_step = [] { glitch_in_flight (false); };
  else if (s == "full_card_glitch_in_flight")
    scenario_step = [] { glitch_in_flight (true); };
  else if (s == "wlan_busy_card_swap_in_flight")
    scenario_step = wlan_busy_card_swap;
  else if (s == "takeoff_while_waiting_for_card")
    scenario_step = takeoff_while_waiting;
  else if (s == "pulled_stays_out_in_flight")
    scenario_step = pulled_stays_out;
  else if (s == "card_swap_on_ground")
    scenario_step = swap_on_ground;
  else if (s == "no_lock_during_card_init")
    scenario_step = no_lock_during_init;
  else
    return 2;
  coordinates.sat_fix_type = 1;
  try
    {
      uSD_handler_runnable (0);
    }
  catch (scenario_end &e)
    {
      printf ("%s %s: %s\n", e.passed ? "PASS" : "FAIL", s.c_str (), e.reason.c_str ());
      return e.passed ? 0 : 1;
    }
  return 3;
}

// Host test for the logging pause in uSD_handler.cpp (issue #302).
//
// Builds the real uSD_handler_runnable() with FatFs, HAL and FreeRTOS
// simulated: time advances by 100 ms in delay() and by 10 ms per
// notify_take() with a time limit, or while a log file is open. Each scenario plays the
// web UI's stop/start requests (wlan_link_handler.cpp) or a takeoff and
// checks when the handler opens and closes log files. The endless task is
// left by throwing from the simulated time.
//
//   resume_after_stop   "Stop logging", then "Resume logging" while on
//                       ground: a new file must be opened (#302).
//   resume_at_takeoff   a forgotten pause must be cleared at takeoff, so
//                       the flight is logged (d9f1e88).
//   retry_when_sd_full  a full card blocks logging; once there is room
//                       again, logging starts (re-check every ~10 s).
//   sd_init_below_watchdog  the SD card init and the first mount run below
//                       WATCHDOG_TASK_PRIORITY, also after a failed init,
//                       and logging runs at LOGGER_PRIORITY again (#323).
//   new_file_after_overrun  the SD card fell behind the log data: the file
//                       is closed and logging continues in a new file.
//   write_error_recovers  one write error: the card is initialised again
//                       and logging continues in a new file.
//   write_error_gives_up  every write fails: the handler stops after
//                       LOG_FAILURE_LIMIT files instead of trying for ever.
//   name_not_reused     a file of that name exists (stalled GNSS clock):
//                       it gets a number instead of being overwritten.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>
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

// ---- simulated hardware and environment ------------------------------------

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

static bool sd_card_full;

extern RestrictedTask uSD_handler_task;
static unsigned sd_init_failures_left; // HAL_SD_Init() fails this often first
static unsigned sd_init_calls, mount_calls;
static std::string priority_error; // first priority violation seen

static void check_priority_below_watchdog (const char *what)
{
  if (uSD_handler_task.priority >= WATCHDOG_TASK_PRIORITY && priority_error.empty ())
    priority_error = std::string (what) + " at priority " + std::to_string (uSD_handler_task.priority);
}

HAL_StatusTypeDef HAL_SD_Init (SD_HandleTypeDef *)
{
  ++sd_init_calls;
  check_priority_below_watchdog ("HAL_SD_Init()");
  if (sd_init_failures_left > 0)
    {
      --sd_init_failures_left;
      return HAL_ERROR;
    }
  return HAL_OK;
}
HAL_StatusTypeDef HAL_SD_DeInit (SD_HandleTypeDef *) { return HAL_OK; }
static bool card_pulled;
bool BSP_PlatformIsDetected (void) { return ! card_pulled; }
static unsigned card_reinit_calls, card_init_failures_left;
uint8_t BSP_SD_Init (void)
{
  ++card_reinit_calls;
  check_priority_below_watchdog ("BSP_SD_Init()");
  if (card_init_failures_left > 0) // the card is not seated yet
    {
      --card_init_failures_left;
      return 1;
    }
  return MSD_OK;
}
static unsigned write_errors_left; // flush_buffer() fails this often
bool flexible_log_file_implementation_t::flush_buffer (void)
{
  if (write_errors_left == 0)
    return true;
  --write_errors_left;
  return false;
}
static std::string existing_file; // f_stat() finds this one

FRESULT f_mount (FATFS *, const char *, uint8_t) { return FR_OK; }
FRESULT f_open (FIL *, const char *, uint8_t) { return FR_NO_FILE; } // no "sensor.readings"
FRESULT f_close (FIL *) { return FR_OK; }
static std::string file_operations; // unlink and rename, in order
FRESULT f_unlink (const char *path) { file_operations += std::string ("unlink ") + path + ";"; return FR_OK; }
FRESULT f_rename (const char *from, const char *to)
{
  file_operations += std::string ("rename ") + from + " " + to + ";";
  return FR_OK;
}
static bool logger_folder_present = true;
static unsigned folder_lookups;
FRESULT f_stat (const char *path, FILINFO *info)
{
  if (strcmp (path, "logger") == 0)
    {
      ++folder_lookups;
      if (! logger_folder_present)
	return FR_NO_FILE;
      info->fattrib = AM_DIR;
      return FR_OK;
    }
  if (existing_file == path)
    return FR_OK;
  return FR_NO_FILE; // no "eeprom" entry: the handler writes its EEPROM dump
}
FRESULT f_opendir (DIR *, const char *) // the mount on the first access
{
  ++mount_calls;
  check_priority_below_watchdog ("first mount");
  return FR_OK;
}
FRESULT f_closedir (DIR *) { return FR_OK; }
FRESULT f_getfree (const char *, DWORD *free_clusters, FATFS **fs)
{
  static FATFS volume = { 64, 512 }; // 32 KiB clusters
  *free_clusters = sd_card_full ? 10 : 100000;
  *fs = &volume;
  return FR_OK;
}

bool fatfs_lock (unsigned) { return true; }
void fatfs_unlock (void) {}
// "larus_sensor_config.ini": present or not, and what it changes
static bool config_file_present;
static float mounting_angle[3], config_pitch;
static float rotated_from_pitch, rotated_to_pitch;
static unsigned rotations;
host_permanent_data_t permanent_data_file;
reminder_flag sensor_orientation_changed;
bool host_permanent_data_t::retrieve_data (int id, unsigned, float *value)
{
  *value = mounting_angle[id == SENS_TILT_ROLL ? 0 : id == SENS_TILT_PITCH ? 1 : 2];
  return true;
}
void rotate_stored_compass_calibration (const float *old_angles, const float *new_angles)
{
  ++rotations;
  rotated_from_pitch = old_angles[1];
  rotated_to_pitch = new_angles[1];
}
bool read_init_file (const char *)
{
  if (! config_file_present)
    return false;
  mounting_angle[1] = config_pitch;
  return true;
}
void recover_and_initialize_flash (void) {}
bool ensure_EEPROM_parameter_integrity (void) { return true; }
uint32_t wlan_link_crc32_hw_compute (const uint8_t *, uint32_t) { return 0; }
bool read_software_update (void) { return false; }
void write_crash_dump (bool) { abort (); }
bool crash_report_pending (void) { return false; }
bool crash_report_pending_unplanned (void) { return false; }
void write_pending_crash_report (void) {}
void write_reboot_report (const char *, FIL &) {}
void secure_crash_report (bool) {}
bool write_EEPROM_dump (const char *) { return true; }
void make_firmware_digest (void) {}
static unsigned file_number; // stands in for the date and time in the file name
char * format_date_time (char *target, const D_GNSS_coordinates_t &)
{
  return target + sprintf (target, "file%02u", ++file_number);
}

// uSD_handler.cpp reads the flash staging area at 0x08060000-0x080bffff
// directly. Map it as erased flash (0xff), so there is no update to jump to
// and nothing to erase.
__attribute__((constructor)) static void map_flash_staging_area (void)
{
  void *want = (void *) 0x08060000;
  void *got = mmap (want, 0x60000, PROT_READ | PROT_WRITE,
		    MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
  if (got != want)
    {
      fprintf (stderr, "cannot map the simulated flash at 0x08060000\n");
      exit (2);
    }
  memset (got, 0xff, 0x60000);
}

// ---- log files ------------------------------------------------------------

struct log_file { std::string name; unsigned opened_ms; unsigned closed_ms; uint32_t priority; };
static std::vector<log_file> files;
static unsigned now_ms;
static bool log_overrun; // flexible_log_file_implementation_t blocked its input

bool flexible_log_file_implementation_t::overrun_detected (void) { return log_overrun; }
bool flexible_log_file_implementation_t::open (const char *file_name)
{
  log_overrun = false;
  files.push_back ({ file_name, now_ms, 0, uSD_handler_task.priority });
  return true;
}
void flexible_log_file_implementation_t::close (void)
{
  if (! files.empty () && files.back ().closed_ms == 0)
    files.back ().closed_ms = now_ms;
}

// ---- simulated time and scenarios -------------------------------------------

struct scenario_end { bool passed; std::string reason; };
static std::function<void (void)> scenario_step;

void delay (unsigned ms) { now_ms += ms; scenario_step (); }
TickType_t xTaskGetTickCount (void) { return now_ms; }
// As on the target: only an open log file produces data that wakes the task.
// Without one, a wait without time limit never returns
uint32_t notify_take (bool, uint32_t ticks)
{
  if (ticks != INFINITE_WAIT)
    {
      now_ms += ticks;
      scenario_step ();
      return 0;
    }
  do
    {
      now_ms += 10;
      scenario_step ();
    }
  while (files.empty () || files.back ().closed_ms != 0);
  return 1;
}

static void fail (const std::string &reason) { throw scenario_end { false, reason }; }
static void pass (const std::string &reason) { throw scenario_end { true, reason }; }

static std::string at (unsigned ms)
{
  char buffer[32];
  snprintf (buffer, sizeof buffer, "t=%.1f s", ms / 1000.0);
  return buffer;
}

static std::string after (unsigned ms)
{
  char buffer[32];
  snprintf (buffer, sizeof buffer, "%u ms", ms);
  return buffer;
}

// Runs one scenario: its step() is called after every simulated delay.
static bool run (const char *name, std::function<void (void)> step)
{
  files.clear ();
  file_number = 0;
  now_ms = 0;
  host_airborne = false;
  sd_card_full = false;
  sd_init_failures_left = sd_init_calls = mount_calls = 0;
  log_overrun = false;
  write_errors_left = card_reinit_calls = 0;
  priority_error.clear ();
  file_operations.clear ();
  mounting_angle[0] = mounting_angle[1] = mounting_angle[2] = 0.0f;
  rotations = 0;
  sensor_orientation_changed.test_and_reset ();
  logging_active = logging_paused_by_user = logging_force_start = false;
  logging_stopped_sd_full = false;
  memset ((void *) &coordinates, 0, sizeof coordinates);
  coordinates.sat_fix_type = 1; // GNSS time is available
  scenario_step = step;
  scenario_end end { false, "" };
  try
    {
      uSD_handler_runnable (0);
    }
  catch (scenario_end &e)
    {
      end = e;
    }
  printf ("%s %-20s %s\n", end.passed ? "PASS" : "FAIL", name, end.reason.c_str ());
  for (const log_file &f : files)
    printf ("     %-12s opened %s, %s\n", f.name.c_str (), at (f.opened_ms).c_str (),
	    f.closed_ms ? ("closed " + at (f.closed_ms)).c_str () : "still open");
  return end.passed;
}

// The common start: the handler opens the first file shortly after boot.
// Then stop logging like the web UI's "Stop logging" (wlan_link_handler.cpp)
// and wait until the file is closed. Returns false while still in progress.
struct stop_sequence
{
  unsigned stop_ms = 0;
  bool done = false;

  bool step (void)
  {
    if (done)
      return true;
    if (files.empty ())
      {
	if (now_ms > 5000)
	  fail ("no log file opened within 5 s after boot");
	return false;
      }
    if (stop_ms == 0 && now_ms >= files[0].opened_ms + 3000)
      {
	logging_paused_by_user = true; // handle_stop_logging_request()
	stop_ms = now_ms;
      }
    if (stop_ms != 0)
      {
	if (files[0].closed_ms != 0 && ! logging_active)
	  done = true;
	else if (now_ms > stop_ms + 1000)
	  fail ("file not closed within 1 s after \"Stop logging\"");
      }
    return done;
  }
};

static bool resume_after_stop (void)
{
  stop_sequence stop;
  unsigned resume_ms = 0;
  return run ("resume_after_stop", [&] {
    if (! stop.step ())
      return;
    if (resume_ms == 0 && now_ms >= stop.stop_ms + 10000)
      {
	logging_paused_by_user = false; // handle_start_logging_request()
	logging_force_start = true;
	resume_ms = now_ms;
      }
    if (resume_ms == 0)
      return;
    if (files.size () >= 2 && logging_active)
      pass ("new file " + after (files[1].opened_ms - resume_ms) + " after \"Resume logging\"");
    if (now_ms > resume_ms + 5000)
      fail ("no new file within 5 s after \"Resume logging\" (logging_active="
	    + std::string (logging_active ? "true" : "false") + ")");
  });
}

static bool resume_at_takeoff (void)
{
  stop_sequence stop;
  unsigned takeoff_ms = 0;
  return run ("resume_at_takeoff", [&] {
    if (! stop.step ())
      return;
    if (takeoff_ms == 0 && now_ms >= stop.stop_ms + 10000)
      {
	host_airborne = true; // pause forgotten, the glider takes off
	takeoff_ms = now_ms;
      }
    if (takeoff_ms == 0)
      return;
    if (files.size () >= 2 && logging_active)
      pass ("new file " + after (files[1].opened_ms - takeoff_ms) + " after takeoff");
    if (now_ms > takeoff_ms + 5000)
      fail ("no new file within 5 s after takeoff (logging_paused_by_user="
	    + std::string (logging_paused_by_user ? "true" : "false") + ")");
  });
}

static bool retry_when_sd_full (void)
{
  unsigned room_ms = 0;
  sd_card_full = true;
  return run ("retry_when_sd_full", [&] {
    if (now_ms < 2000)
      sd_card_full = true; // full card at boot
    if (! files.empty () && room_ms == 0)
      fail ("log file opened although the card is full");
    if (room_ms == 0 && now_ms >= 15000)
      {
	if (! logging_stopped_sd_full)
	  fail ("logging_stopped_sd_full not set on a full card");
	sd_card_full = false; // files deleted via the web UI
	room_ms = now_ms;
      }
    if (room_ms == 0)
      return;
    if (! files.empty () && logging_active)
      pass ("logging started " + after (files[0].opened_ms - room_ms) + " after space was freed");
    if (now_ms > room_ms + 15000)
      fail ("logging did not start within 15 s after space was freed");
  });
}

static bool sd_init_below_watchdog (void)
{
  bool first = true;
  return run ("sd_init_below_watchdog", [&] {
    if (first)
      {
	first = false;
	sd_init_failures_left = 2; // a slow card: two failed inits, then OK
      }
    if (! priority_error.empty ())
      fail (priority_error + ", not below WATCHDOG_TASK_PRIORITY");
    if (files.empty ())
      {
	if (now_ms > 10000)
	  fail ("no log file opened within 10 s after boot");
	return;
      }
    if (sd_init_calls != 3 || mount_calls != 1)
      fail (std::to_string (sd_init_calls) + " inits and " + std::to_string (mount_calls)
	    + " mounts, expected 3 and 1");
    if (files[0].priority != LOGGER_PRIORITY)
      fail ("logging at priority " + std::to_string (files[0].priority)
	    + ", expected LOGGER_PRIORITY");
    pass ("3 inits and the mount below the watchdog, logging at LOGGER_PRIORITY");
  });
}

// Configuration file on the card: it is renamed over an older ".used" file, and
// new mounting angles reach the compass matrix and the running organizer.
static bool config_import (bool changes_angles)
{
  config_file_present = true;
  config_pitch = changes_angles ? 0.1f : 0.0f;
  const char *name = changes_angles ? "config_import" : "config_same_angles";
  bool passed = run (name, [&] {
    if (files.empty ())
      {
	if (now_ms > 5000)
	  fail ("no log file opened within 5 s after boot");
	return;
      }
    if (file_operations.find ("unlink larus_sensor_config.ini.used;"
	  "rename larus_sensor_config.ini larus_sensor_config.ini.used;") == std::string::npos)
      fail ("config file not renamed over the old one: " + file_operations);
    if (rotations != 1 || rotated_from_pitch != 0.0f || rotated_to_pitch != config_pitch)
      fail ("compass matrix not turned from the old to the new angles");
    if (sensor_orientation_changed.test_and_reset () != changes_angles)
      fail (changes_angles ? "organizer not told about the new angles"
	    : "organizer restarted although the angles are unchanged");
    pass ("renamed, matrix and organizer follow the angles");
  });
  config_file_present = false; // for the following scenarios
  return passed;
}

// The card is pulled while logging in flight and put back much later: this is
// not counted as a failure, logging goes on with the card.
static bool card_pulled_in_flight (void)
{
  unsigned pulled_ms = 0, back_ms = 0;
  bool passed = run ("card_pulled_in_flight", [&] {
    if (files.empty ())
      {
	if (now_ms > 5000)
	  fail ("no log file opened within 5 s after boot");
	return;
      }
    host_airborne = true;
    if (pulled_ms == 0 && now_ms >= files[0].opened_ms + 3000)
      {
	pulled_ms = now_ms;
	card_pulled = true;
	write_errors_left = 1;
      }
    if (pulled_ms != 0 && back_ms == 0)
      {
	if (files.size () > 1)
	  fail ("new log file although there is no card");
	if (now_ms >= pulled_ms + 60000)
	  {
	    back_ms = now_ms;
	    card_pulled = false;
	    card_init_failures_left = 2; // still being pushed in
	  }
      }
    if (back_ms != 0 && card_init_failures_left > 0 && files.size () >= 2)
      fail ("log file opened on a card that did not answer");
    if (back_ms != 0 && files.size () >= 2 && logging_active)
      pass ("logging again " + after (files[1].opened_ms - back_ms) + " after the card is back");
    if (back_ms != 0 && now_ms > back_ms + 10000)
      fail ("no new log file after the card is back");
  });
  card_pulled = false;
  return passed;
}

static bool new_file_after_overrun (void)
{
  unsigned overrun_ms = 0;
  return run ("new_file_after_overrun", [&] {
    if (files.empty ())
      {
	if (now_ms > 5000)
	  fail ("no log file opened within 5 s after boot");
	return;
      }
    if (overrun_ms == 0 && now_ms >= files[0].opened_ms + 3000)
      {
	log_overrun = true; // the card fell behind, see write_block()
	overrun_ms = now_ms;
      }
    if (overrun_ms == 0)
      return;
    if (files.size () >= 2 && logging_active)
      {
	if (files[0].closed_ms == 0)
	  fail ("first file not closed");
	if (files[0].name == files[1].name)
	  fail ("new file has the same name");
	pass ("new file " + after (files[1].opened_ms - overrun_ms) + " after the overrun");
      }
    if (now_ms > overrun_ms + 5000)
      fail ("no new file within 5 s after the overrun");
  });
}

static bool write_error_recovers (void)
{
  unsigned error_ms = 0;
  return run ("write_error_recovers", [&] {
    if (! priority_error.empty ())
      fail (priority_error + ", not below WATCHDOG_TASK_PRIORITY");
    if (files.empty ())
      return;
    if (error_ms == 0 && now_ms >= files[0].opened_ms + 3000)
      {
	write_errors_left = 1;
	error_ms = now_ms;
      }
    if (error_ms == 0)
      return;
    if (files.size () >= 2 && logging_active)
      {
	if (card_reinit_calls != 1)
	  fail ("card not initialised again");
	pass ("new file " + after (files[1].opened_ms - error_ms) + " after the write error");
      }
    if (now_ms > error_ms + 8000)
      fail ("no new file within 8 s after a write error");
  });
}

static bool write_error_gives_up (void)
{
  bool first = true;
  return run ("write_error_gives_up", [&] {
    if (first)
      {
	first = false;
	write_errors_left = 1000000;
      }
    if (files.size () > 5)
      fail ("more than 5 files for a card that never accepts data");
    if (now_ms >= 60000)
      {
	if (files.size () != 5 || logging_active)
	  fail (std::to_string (files.size ()) + " files, expected 5 and logging stopped");
	pass ("stopped after 5 files");
      }
  });
}

static bool name_not_reused (void)
{
  existing_file = "logger/file02.lrsx"; // file01 is the EEPROM dump
  return run ("name_not_reused", [&] {
    if (files.empty ())
      {
	if (now_ms > 5000)
	  fail ("no log file opened within 5 s after boot");
	return;
      }
    if (files[0].name != "logger/file02_01.lrsx")
      fail ("opened " + files[0].name);
    pass ("opened " + files[0].name);
  });
}

// a card that is detected but never initializes must not stop the sensor
static bool dead_card (void)
{
  unsigned signalled_ms = 0, calls_in_flight = 0, landed_ms = 0;
  setup_file_handling_completed.signals = 0;
  bool started = false;
  return run ("dead_card", [&] {
    if (! started)
      {
	started = true;
	sd_init_failures_left = 100000;
      }
    if (signalled_ms == 0)
      {
	if (setup_file_handling_completed.signals > 0)
	  {
	    signalled_ms = now_ms;
	    calls_in_flight = sd_init_calls;
	    host_airborne = true;
	  }
	else if (now_ms > 10000)
	  fail ("the sensor still waits for the card after 10 s");
	return;
      }
    if (host_airborne && sd_init_calls != calls_in_flight)
      fail ("card initialized again in flight");
    if (host_airborne && now_ms > signalled_ms + 120000)
      {
	host_airborne = false;
	landed_ms = now_ms;
	sd_init_failures_left = 0; // the contact is good again
      }
    if (landed_ms != 0 && sd_init_calls != calls_in_flight && now_ms < landed_ms + 29000)
      fail ("card initialized right after landing");
    if (landed_ms != 0 && ! files.empty ())
      pass ("started without the card, logging " + after (files[0].opened_ms - landed_ms) + " after landing");
    if (landed_ms != 0 && now_ms > landed_ms + 60000)
      fail ("no log file after the card works again");
  });
}

// No "logger" folder at start (card not formatted for the sensor). "Format" on
// the web page creates it: logging has to start without a power cycle. Same for
// a card taken out and put back with the folder on it.
static bool folder_appears (bool card_swapped)
{
  logger_folder_present = false;
  card_pulled = false;
  folder_lookups = 0;
  unsigned created_ms = 0;
  const char *name = card_swapped ? "card_swapped" : "format_creates_folder";
  bool passed = run (name, [&] {
    if (card_swapped && now_ms >= 5000 && now_ms < 9000)
      card_pulled = true;
    else
      card_pulled = false;
    if (created_ms == 0 && now_ms >= (card_swapped ? 7000u : 5000u))
      {
	if (! files.empty ())
	  fail ("logging without a logger folder");
	logger_folder_present = true;
	if (! card_swapped)
	  logger_directory_created = true; // as the WLAN task's "Format" does
	created_ms = now_ms;
      }
    // every access to a card without a file system initializes it again
    if (files.empty () && folder_lookups > (card_swapped && now_ms > 9000 ? 2u : 1u))
      fail ("the waiting task keeps accessing the card");
    if (! files.empty ())
      pass ("logging " + after (files[0].opened_ms - created_ms) + " after the folder is there");
    if (now_ms > 30000)
      fail ("no log file although the folder exists now");
  });
  logger_folder_present = true;
  card_pulled = false;
  return passed;
}

// Waiting for the folder, the card is pulled in flight: the WLAN task must not
// be told any more that there is a card, nor after it is back before landing
static bool pulled_while_waiting (void)
{
  logger_folder_present = false;
  card_pulled = false;
  bool passed = run ("pulled_while_waiting", [&] {
    host_airborne = now_ms >= 2000;
    card_pulled = now_ms >= 5000 && now_ms < 9000;
    if (now_ms > 3000 && now_ms < 5000 && ! sd_card_mounted)
      fail ("card not reported while it is there");
    if (now_ms > 6000 && sd_card_mounted)
      fail ("card still reported after it was pulled");
    if (now_ms > 15000)
      pass ("card not reported any more");
  });
  logger_folder_present = true;
  card_pulled = false;
  return passed;
}

int main (int argc, char **argv)
{
  const char *which = argc > 1 ? argv[1] : "all";
  bool all = strcmp (which, "all") == 0;
  int failures = 0;
  if (all || strcmp (which, "resume_after_stop") == 0)
    failures += ! resume_after_stop ();
  if (all || strcmp (which, "card_pulled_in_flight") == 0)
    failures += ! card_pulled_in_flight ();
  if (all || strcmp (which, "config_import") == 0)
    failures += ! config_import (true);
  if (all || strcmp (which, "config_same_angles") == 0)
    failures += ! config_import (false);
  if (all || strcmp (which, "resume_at_takeoff") == 0)
    failures += ! resume_at_takeoff ();
  if (all || strcmp (which, "retry_when_sd_full") == 0)
    failures += ! retry_when_sd_full ();
  if (all || strcmp (which, "sd_init_below_watchdog") == 0)
    failures += ! sd_init_below_watchdog ();
  if (all || strcmp (which, "new_file_after_overrun") == 0)
    failures += ! new_file_after_overrun ();
  if (all || strcmp (which, "write_error_recovers") == 0)
    failures += ! write_error_recovers ();
  if (all || strcmp (which, "write_error_gives_up") == 0)
    failures += ! write_error_gives_up ();
  if (all || strcmp (which, "dead_card") == 0)
    failures += ! dead_card ();
  existing_file.clear ();
  if (all || strcmp (which, "format_creates_folder") == 0)
    failures += ! folder_appears (false);
  if (all || strcmp (which, "pulled_while_waiting") == 0)
    failures += ! pulled_while_waiting ();
  if (all || strcmp (which, "card_swapped") == 0)
    failures += ! folder_appears (true);
  if (all || strcmp (which, "name_not_reused") == 0)
    failures += ! name_not_reused ();
  return failures ? 1 : 0;
}

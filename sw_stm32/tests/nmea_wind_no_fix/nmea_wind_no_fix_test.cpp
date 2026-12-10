// The wind of the last thermal stays in the state vector when the position fix
// is lost. It must not be sent as current wind: the NMEA task runs on a
// simulated clock, a simulated receiver feeds the real decoder every 100 ms.
//
//   fix            control: instant and average wind are sent
//   never_fix      PVT records without a fix
//   heading_only   second receiver delivers a heading, no position fix
//   fix_lost       fix lost after 10 s, back after 20 s
//   heading_stays  the same, the heading bit stays set during the loss
//   garbage        records with a wrong checksum from 10 s on
//   silent         no records from 10 s on (the communicator's watchdog)
//   flapping       fix on and off every 700 ms
#include <stdio.h>
#include <string>
#include <vector>
#include "firmware_stubs.h"
#include "common.h"
#include "GNSS.h"
#include "usart_1_driver.h"
#include "usbd_cdc.h"
#include "system_state.h"

uint32_t system_state;
measurement_data_t observations;
D_GNSS_coordinates_t coordinates;
state_vector_t state_vector;
bool dump_sensor_readings;
USBD_HandleTypeDef hUsbDeviceFS;
GNSS_type GNSS (coordinates);
void signal_logger_event (uint32_t) {}
void signal_GNSS_log_event (uint32_t) {}

static void (*nmea_task) (void *);
void host_register_task (const char *, void (*code) (void *)) { nmea_task = code; }
void suspend (void) {}

struct block { uint64_t t; unsigned instant, average, rmc_valid, vario; };
static std::vector<block> sent;

static unsigned count_in (const std::string &s, const char *what)
{
  unsigned n = 0;
  for (size_t at = s.find (what); at != std::string::npos; at = s.find (what, at + 1))
    ++n;
  return n;
}

void USART_1_Init (void) {}
bool USART_1_transmit_DMA (uint8_t *data, unsigned size)
{
  std::string text ((char *) data, size);
  block b = { sim::now, 0, 0, 0, count_in (text, "$PLARV,") };
  for (size_t at = text.find ("$PLARW,"); at != std::string::npos; at = text.find ("$PLARW,", at + 1))
    {
      std::string line = text.substr (at, text.find ('*', at) - at);
      b.instant += line.find (",I,") != std::string::npos;
      b.average += line.find (",A,") != std::string::npos;
    }
  size_t rmc = text.find ("$GPRMC,");
  if (rmc != std::string::npos)
    b.rmc_valid = text.compare (text.find (',', rmc + 7) + 1, 1, "A") == 0;
  sent.push_back (b);
  return size != 0;
}

// --- the simulated receiver -------------------------------------------------
static std::string scenario;

static bool has_fix (uint64_t t)
{
  if (scenario == "fix")
    return true;
  if (scenario == "never_fix" || scenario == "heading_only")
    return false;
  if (scenario == "flapping")
    return (t / 700) % 2 == 0;
  if (scenario == "fix_lost" || scenario == "heading_stays")
    return t < 10000 || t >= 20000;
  return t < 10000; // garbage, silent
}

static void feed_receiver (void)
{
  static uint32_t aligned[64];
  uint8_t *frame = (uint8_t *) aligned;
  const unsigned length = sizeof (uBlox_pvt);
  uBlox_pvt pvt;
  memset (&pvt, 0, sizeof pvt);
  pvt.year = 2026;
  pvt.month = 12;
  pvt.day = 10;
  pvt.fix_type = has_fix (sim::now) ? 3 : 0;
  pvt.num_SV = has_fix (sim::now) ? 12 : 3;
  pvt.fix_flags = has_fix (sim::now) ? 1 : 0; // gnssFixOK
  const uint8_t head[] = { 0xb5, 0x62, 0x01, 0x07, (uint8_t) length, 0 };
  memcpy (frame, head, 6);
  memcpy (frame + 6, &pvt, length);
  uint8_t a = 0, b = 0;
  for (unsigned i = 2; i < length + 6; ++i)
    b += a += frame[i];
  frame[length + 6] = a;
  frame[length + 7] = (scenario == "garbage" && sim::now >= 10000) ? b + 1 : b;

  if (scenario == "silent" && sim::now >= 10000)
    {
      if (sim::now >= 10200) // GNSS watchdog of the communicator: 20 x 10 ms
	coordinates.sat_fix_type = SAT_FIX_NONE;
      return;
    }
  GNSS.update (frame);
  if (scenario == "heading_only" || scenario == "heading_stays")
    coordinates.sat_fix_type |= SAT_HEADING; // as the second receiver's decoder does
}

static void receiver_task (void *)
{
  for (;;)
    {
      feed_receiver ();
      sim::block (100);
    }
}

// --- the checks -------------------------------------------------------------
static int failures;
static void check (bool ok, const char *what, unsigned got)
{
  printf ("  %s %s (%u)\n", ok ? "ok    " : "FAILED", what, got);
  failures += ! ok;
}

int main (int argc, char **argv)
{
  scenario = argc > 1 ? argv[1] : "";
  const char *known[] = { "fix", "never_fix", "heading_only", "fix_lost", "heading_stays", "garbage", "silent", "flapping" };
  bool found = false;
  for (const char *k : known)
    found |= scenario == k;
  if (! found)
    return 2;

  state_vector.user_wind[NORTH] = -8.0f; // the wind of the last thermal
  state_vector.user_wind_average[NORTH] = -8.0f;
  system_state = MTI_SENSOR_AVAILABE;

  sim::add (receiver_task);
  sim::add (nmea_task);
  sim::run (30000);

  unsigned blocks = 0, with_fix = 0, instant_ok = 0, instant_bad = 0, average_bad = 0, average_ok = 0, valid_without = 0;
  for (const block &b : sent)
    {
      // the receiver changes at multiples of 100 ms: judge by the state the
      // decoder had when the block was built
      uint64_t seen = b.t / 100 * 100;
      bool fix = has_fix (seen);
      if (scenario == "silent" && b.t >= 10000 && b.t < 10200)
	continue; // the watchdog has not noticed yet
      if ((scenario == "fix_lost" || scenario == "heading_stays" || scenario == "garbage" || scenario == "flapping")
	  && b.t % 100 == 0 && has_fix (b.t) != has_fix (b.t - 100))
	continue; // both run at the same instant
      ++blocks;
      with_fix += fix;
      instant_ok += fix && b.instant == 1;
      average_ok += fix && b.average == 1;
      if (! fix)
	{
	  instant_bad += b.instant;
	  average_bad += b.average;
	  valid_without += b.rmc_valid;
	}
    }
  check (blocks >= 100, "NMEA blocks", blocks);
  check (instant_bad == 0, "instant wind sentences without a position fix", instant_bad);
  check (average_bad == 0, "average wind sentences without a position fix", average_bad);
  check (valid_without == 0, "position sentences marked valid without a fix", valid_without);
  check (instant_ok == with_fix, "blocks with a fix that carry the instant wind", instant_ok);
  if (scenario == "never_fix" || scenario == "heading_only")
    check (with_fix == 0, "blocks with a fix", with_fix);
  else if (scenario != "flapping")
    check (average_ok >= 5, "average wind sentences with a fix", average_ok);
  printf ("%s: %s\n", scenario.c_str (), failures ? "FAILED" : "ok");
  return failures != 0;
}

// Host test: the GNSS driver (Communication/GNSS_driver.cpp) signals new
// data to the communicator only if the PVT record has been decoded
// (GNSS_PVT_data_updated(), Drivers/Custom/GNSS.cpp). Before, a broken
// record (preamble or checksum error) was reported as new data, so the
// communicator processed the old data again and its GNSS watchdog never
// saw a receiver that delivered only garbage.
//
// The UBX frames are built here and fed to the real decoders.
//
//   single_receiver  M9N / F9P+F9H: PVT record only.
//   pvt_first        F9P+F9P and X20D, PVT record in front.
//   heading_first    F9P+F9P and X20D, heading record in front.
//   dead_gnss        a PVT record without a valid fix: no nested locking.

#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

#include "FreeRTOS_wrapper.h"
#include "GNSS.h"
#include "GNSS_driver.h"

uint32_t system_state;
void signal_logger_event (uint32_t) {}

D_GNSS_coordinates_t coordinates;
GNSS_type GNSS (coordinates);
extern Mutex GNSS_data_guard;

enum frame_error { OK, BAD_PREAMBLE, BAD_CHECKSUM };

// UBX frame: B5 62 class id length(2) payload ck_a ck_b
static void append_frame (std::vector<uint8_t> &buffer, uint8_t id, unsigned length,
			  frame_error error, uint8_t fix_flags = 1)
{
  std::vector<uint8_t> frame = { 0xb5, 0x62, 0x01, id, (uint8_t) length, (uint8_t) (length >> 8) };
  std::vector<uint8_t> payload (length, 0);
  if (id == 0x07) // NAV-PVT
    {
      uBlox_pvt pvt;
      memset (&pvt, 0, sizeof pvt);
      pvt.year = 2026;
      pvt.month = 12;
      pvt.day = 9;
      pvt.fix_type = 3;
      pvt.fix_flags = fix_flags;
      pvt.speed[0] = 30000; // 30 m/s north
      memcpy (payload.data (), &pvt, sizeof pvt);
    }
  frame.insert (frame.end (), payload.begin (), payload.end ());
  uint8_t a = 0, b = 0;
  for (size_t i = 2; i < frame.size (); ++i)
    {
      a += frame[i];
      b += a;
    }
  frame.push_back (a);
  frame.push_back (error == BAD_CHECKSUM ? (uint8_t) (b + 1) : b);
  if (error == BAD_PREAMBLE)
    frame[3] = 0x99; // unexpected message id
  buffer.insert (buffer.end (), frame.begin (), frame.end ());
}

static void pvt (std::vector<uint8_t> &b, frame_error e, uint8_t fix_flags = 1)
{
  append_frame (b, 0x07, sizeof (uBlox_pvt), e, fix_flags);
}

static int failures;

static void check (const char *what, GNSS_configration_t gnss, const std::vector<uint8_t> &buffer,
		   bool expect_new_data)
{
  // aligned like USART_3_RX_buffer
  static uint32_t aligned[64];
  memcpy (aligned, buffer.data (), buffer.size ());
  const uint8_t *data = (const uint8_t *) aligned;

  memset ((void *) &coordinates, 0, sizeof coordinates);
  GNSS_Result result = (gnss == GNSS_M9N || gnss == GNSS_F9P_F9H) ? GNSS.update (data)
								  : GNSS.update_combined (data, gnss);
  bool pvt_decoded = coordinates.year == 26; // set from the PVT record only
  bool new_data = GNSS_PVT_data_updated (result, gnss, data);
  bool ok = (new_data == expect_new_data) && (new_data == pvt_decoded) && ! GNSS_data_guard.locked;
  printf ("%s %-40s result %d, PVT %s, new data %s\n", ok ? "  ok  " : "  FAIL", what, (int) result,
	  pvt_decoded ? "decoded" : "not decoded", new_data ? "reported" : "not reported");
  if (! ok)
    ++failures;
}

//! a heading record that cannot be read must not leave the old heading valid
static void stale_heading (GNSS_configration_t gnss, uint8_t id, unsigned length)
{
  std::vector<uint8_t> b;
  pvt (b, OK);
  append_frame (b, id, length, BAD_PREAMBLE);
  static uint32_t aligned[64];
  memcpy (aligned, b.data (), b.size ());
  coordinates.sat_fix_type = SAT_FIX | SAT_HEADING; // from the epoch before
  GNSS.update_combined ((const uint8_t *) aligned, gnss);
  bool ok = (coordinates.sat_fix_type & SAT_HEADING) == 0;
  printf ("%s heading record unreadable: old heading dropped\n", ok ? "  ok  " : "  FAIL");
  if (! ok)
    ++failures;
}

static void single_receiver (void)
{
  std::vector<uint8_t> b;
  pvt (b, OK);
  check ("M9N: PVT OK", GNSS_M9N, b, true);
  b.clear (); pvt (b, BAD_PREAMBLE);
  check ("M9N: PVT preamble error", GNSS_M9N, b, false);
  b.clear (); pvt (b, BAD_CHECKSUM);
  check ("M9N: PVT checksum error", GNSS_M9N, b, false);
  b.clear (); pvt (b, OK);
  check ("F9P+F9H: PVT OK", GNSS_F9P_F9H, b, true);
}

static void pvt_first (void)
{
  stale_heading (GNSS_F9P_F9P, 0x3c, sizeof (uBlox_relpos_NED));
  stale_heading (GNSS_X20D, 0x45, sizeof (uBlox_DAHEADING));
  struct { GNSS_configration_t gnss; uint8_t id; unsigned length; const char *name; } receivers[] =
    {
      { GNSS_F9P_F9P, 0x3c, sizeof (uBlox_relpos_NED), "F9P+F9P" },
      { GNSS_X20D, 0x45, sizeof (uBlox_DAHEADING), "X20D" },
    };
  for (auto &r : receivers)
    {
      std::string n = r.name;
      std::vector<uint8_t> b;
      pvt (b, OK); append_frame (b, r.id, r.length, OK);
      check ((n + ": PVT OK, heading OK").c_str (), r.gnss, b, true);
      b.clear (); pvt (b, OK); append_frame (b, r.id, r.length, BAD_PREAMBLE);
      check ((n + ": PVT OK, heading preamble error").c_str (), r.gnss, b, true);
      b.clear (); pvt (b, OK); append_frame (b, r.id, r.length, BAD_CHECKSUM);
      check ((n + ": PVT OK, heading checksum error").c_str (), r.gnss, b, true);
      b.clear (); pvt (b, BAD_CHECKSUM); append_frame (b, r.id, r.length, OK);
      check ((n + ": PVT checksum error").c_str (), r.gnss, b, false);
      b.clear (); pvt (b, BAD_PREAMBLE); append_frame (b, r.id, r.length, OK);
      check ((n + ": first record unknown").c_str (), r.gnss, b, false);
    }
}

static void heading_first (void)
{
  struct { GNSS_configration_t gnss; uint8_t id; unsigned length; const char *name; } receivers[] =
    {
      { GNSS_F9P_F9P, 0x3c, sizeof (uBlox_relpos_NED), "F9P+F9P" },
      { GNSS_X20D, 0x45, sizeof (uBlox_DAHEADING), "X20D" },
    };
  for (auto &r : receivers)
    {
      std::string n = r.name;
      std::vector<uint8_t> b;
      append_frame (b, r.id, r.length, OK); pvt (b, OK);
      check ((n + ": heading OK, PVT OK").c_str (), r.gnss, b, true);
      b.clear (); append_frame (b, r.id, r.length, BAD_CHECKSUM); pvt (b, OK);
      check ((n + ": heading checksum error").c_str (), r.gnss, b, false);
      b.clear (); append_frame (b, r.id, r.length, OK); pvt (b, BAD_PREAMBLE);
      check ((n + ": heading OK, PVT preamble error").c_str (), r.gnss, b, false);
      b.clear (); append_frame (b, r.id, r.length, OK); pvt (b, BAD_CHECKSUM);
      check ((n + ": heading OK, PVT checksum error").c_str (), r.gnss, b, false);
    }
}

static void dead_gnss (void)
{
  std::vector<uint8_t> b;
  pvt (b, OK, 0); // gnssFixOK not set: report_dead_GNSS()
  unsigned locks = GNSS_data_guard.locks;
  check ("M9N: PVT without valid fix", GNSS_M9N, b, true);
  bool ok = (GNSS_data_guard.locks == locks + 2) && (coordinates.velocity[0] == 0.0f)
      && (coordinates.sat_fix_type == 0);
  printf ("%s velocity and fix cleared under the guard\n", ok ? "  ok  " : "  FAIL");
  if (! ok)
    ++failures;
}

int main (int argc, char **argv)
{
  const char *which = argc > 1 ? argv[1] : "all";
  bool all = strcmp (which, "all") == 0;
  struct { const char *name; void (*run) (void); } scenarios[] =
    {
      { "single_receiver", single_receiver },
      { "pvt_first", pvt_first },
      { "heading_first", heading_first },
      { "dead_gnss", dead_gnss },
    };
  for (auto &s : scenarios)
    if (all || strcmp (which, s.name) == 0)
      {
	printf ("%s\n", s.name);
	s.run ();
      }
  return failures ? 1 : 0;
}

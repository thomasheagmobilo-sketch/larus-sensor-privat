// Runs communicator_runnable() tick by tick (10 ms each). When the GNSS data
// stops, the navigator must be told once, within about 1 s, that there is no fix.
#include <stdio.h>
#include <vector>
#include "host.h"

uint32_t system_state;
reminder_flag GNSS_new_data_ready, write_configuration_data_now, perform_after_landing_actions;
static GNSS_configration_t receiver = GNSS_M9N;
float configuration (int id) { return id == GNSS_CONFIGURATION ? (float) receiver : 0.0f; }

#include "communicator_host.cpp"
uint32_t UNIQUE_ID[4];

struct finished {};
static const unsigned WARM_UP = 100; // notify_take() calls before the main loop
static unsigned calls, tick, last_tick = 600;
static unsigned gap_from = 200, gap_to = 100000;
static bool second_receiver_lost;
static std::vector<unsigned> no_fix_reports; // main loop tick of each
static bool navigator_has_fix;

void host_navigator_GNSS (const D_GNSS_coordinates_t &c)
{
  navigator_has_fix = c.sat_fix_type != SAT_FIX_NONE;
  if (! navigator_has_fix) no_fix_reports.push_back (tick);
}

void host_tick (void)
{
  if (++calls <= WARM_UP) return;
  tick = calls - WARM_UP;
  if (tick > last_tick) throw finished ();
  if (second_receiver_lost && tick == 200)
    system_state &= ~D_GNSS_AVAILABLE; // its own task (D_GNSS_driver) clears the flag
  if ((tick % 10 == 0) && (tick < gap_from || tick >= gap_to))
    {
      coordinates.sat_fix_type = SAT_FIX;
      coordinates.speed = 30.0f;
      GNSS_new_data_ready.set ();
    }
}

int main (int argc, char **argv)
{
  const char *which = argc > 1 ? argv[1] : "stall";
  if (! strcmp (which, "short_gap")) gap_to = 280;
  if (! strcmp (which, "recovers")) gap_to = 400;
  if (! strcmp (which, "second_receiver_lost"))
    {
      receiver = GNSS_F9P_F9H;
      second_receiver_lost = true;
      gap_from = 100000;
      system_state = D_GNSS_AVAILABLE;
    }
  try { communicator_runnable (0); } catch (finished &) {}

  unsigned reports = no_fix_reports.size ();
  unsigned first = reports ? no_fix_reports[0] : 0;
  bool ok;
  if (! strcmp (which, "stall")) // last data at tick 190
    ok = reports == 1 && first >= 280 && first <= 300 && ! navigator_has_fix;
  else if (! strcmp (which, "short_gap"))
    ok = reports == 0 && navigator_has_fix;
  else if (! strcmp (which, "recovers"))
    ok = reports == 1 && navigator_has_fix && (system_state & GNSS_AVAILABLE);
  else
    ok = ! (system_state & D_GNSS_AVAILABLE) && (system_state & GNSS_AVAILABLE);
  printf ("%s %-20s navigator told 'no fix' %u times (first at %u ms), navigator thinks fix: %s, D-GNSS flag: %s\n",
          ok ? "PASS" : "FAIL", which, reports, first * 10, navigator_has_fix ? "yes" : "no",
          system_state & D_GNSS_AVAILABLE ? "set" : "clear");
  return ! ok;
}

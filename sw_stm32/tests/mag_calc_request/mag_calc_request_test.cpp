// The Communicator (100 Hz, priority 8) must not wait for the calculator task;
// the calculator must serve the right compass and report the result.
#include <stdio.h>
#include <string.h>
#include <vector>
#include "host.h"

unsigned host_blocked;
static std::vector<uint32_t> events;
void signal_logger_event (uint32_t event) { events.push_back (event); }
static void (*calculator) (void *);
RestrictedTask::RestrictedTask (const TaskParameters_t &p) { calculator = p.code; }

#include "mag_calc_host.cpp"

static void run_calculator (void) { try { calculator (0); } catch (finished &) {} }

int main (int argc, char **argv)
{
  const char *which = argc > 1 ? argv[1] : "calculator_busy";
  bool ok;
  if (! strcmp (which, "calculator_busy"))
    {
      for (int i = 0; i < 10; ++i) // calculator not scheduled meanwhile
        trigger_compass_calibrator_3D_calculation (i & 1);
      ok = host_blocked == 0;
      run_calculator ();
      ok = ok && events.size () == 4; // the queued ones are still served
      printf ("%s %-16s caller blocked %u times, %u requests served\n", ok ? "PASS" : "FAIL", which, host_blocked,
              (unsigned) events.size ());
    }
  else
    {
      compass_calibrator_3D.result = true;
      external_compass_calibrator_3D.result = false;
      trigger_compass_calibrator_3D_calculation (false);
      trigger_compass_calibrator_3D_calculation (true);
      run_calculator ();
      ok = compass_calibrator_3D.calls == 1 && external_compass_calibrator_3D.calls == 1 && events.size () == 2
          && events[0] == (MAG_CALIBRATION_DONE | 0x100) && events[1] == EXT_MAG_CALIBRATION_DONE;
      printf ("%s %-16s internal %u, external %u calculations\n", ok ? "PASS" : "FAIL", which,
              compass_calibrator_3D.calls, external_compass_calibrator_3D.calls);
    }
  return ! ok;
}

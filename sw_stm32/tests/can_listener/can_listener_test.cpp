// The listener task gets a list of CAN frames; afterwards the test looks at
// what it passed on.
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <initializer_list>
#include "can_listener_host.cpp"

unsigned eeprom_writes;
flag sensor_orientation_changed;
float stored_value;
bool has_value;
bool host_airborne;
Queue<int> communicator_command_queue;
float external_magnetometer[3];
const char *user_reset_reason;
bool user_initiated_reset;
TickType_t xTaskGetTickCount (void) { return 0; }

static CANpacket frames[16];
static unsigned frame_count, next_frame;
struct done {};

bool host_receive (CANpacket &item)
{
  if (next_frame >= frame_count)
    throw done ();
  item = frames[next_frame++];
  return true;
}

static void add_value (uint16_t item, uint16_t dlc, float value)
{
  CANpacket p (0x402, dlc);
  p.data_h[0] = item;
  p.data_f[1] = value; // in a short frame: stale content of the mailbox
  frames[frame_count++] = p;
}

static void add_parameter_write (uint16_t dlc, float value)
{
  CANpacket p (0x402, dlc);
  p.data_h[0] = 0x2007; // VARIO_TC
  p.data_b[2] = 1;
  p.data_f[1] = value;
  frames[frame_count++] = p;
}

static void add_all (uint16_t dlc, float value)
{
  add_value (SYSWIDECONFIG_ITEM_ID_MC, dlc, value);
  add_value (SYSWIDECONFIG_ITEM_ID_BUGS, dlc, value);
  add_value (SYSWIDECONFIG_ITEM_ID_QNH, dlc, value);
  add_value (SYSWIDECONFIG_ITEM_ID_BALLAST_FRACTION, dlc, value);
  add_parameter_write (dlc, value);
}

int main (int argc, char **argv)
{
  const char *scenario = argc > 1 ? argv[1] : "";
  unsigned expected_messages = 0, expected_writes = 0;
  if (! strcmp (scenario, "full_frames"))
    {
      add_all (8, 1.0f);
      add_value (SYSWIDECONFIG_ITEM_ID_VARIO_MODE, 3, 0.0f);
      expected_messages = 5;
      expected_writes = 1;
    }
  else if (! strcmp (scenario, "short_frames"))
    {
      add_all (2, 1.0f);
      add_all (4, 1.0f);
      add_value (SYSWIDECONFIG_ITEM_ID_VARIO_MODE, 2, 0.0f);
    }
  else if (! strcmp (scenario, "not_finite"))
    {
      add_all (8, NAN);
      add_all (8, INFINITY);
    }
  else if (! strcmp (scenario, "tilt_in_flight"))
    {
      host_airborne = true; // new angles are not even stored
      stored_value = 0.1f;
      has_value = true;
      add_parameter_write (8, 0.2f);
      frames[frame_count - 1].data_h[0] = 0x2000; // SENS_TILT_ROLL
      add_parameter_write (8, 3.0f); // VARIO_TC is still accepted
      expected_writes = 1;
    }
  else if (! strcmp (scenario, "denormal"))
    {
      add_all (8, 1e-40f);
    }
  else if (! strcmp (scenario, "tilt_angle"))
    {
      // the same angle again, then a new one, then a "get" frame without the
      // get/set byte
      stored_value = 0.1f;
      has_value = true;
      for (float angle : { 0.1f, 0.2f, 0.2f })
	{
	  add_parameter_write (8, angle);
	  frames[frame_count - 1].data_h[0] = 0x2000; // SENS_TILT_ROLL
	}
      add_parameter_write (2, 0.5f);
      expected_writes = 3;
    }
  else
    return 2;
  unsigned expected_restarts = ! strcmp (scenario, "tilt_angle") ? 1 : 0;

  try { CAN_listener_task_runnable (0); } catch (done &) {}

  bool ok = (parameter_setting_queue.count == expected_messages) && (eeprom_writes == expected_writes)
      && (sensor_orientation_changed.sets == expected_restarts);
  printf ("%s: %s (%u settings, %u EEPROM writes)\n", scenario, ok ? "ok" : "FAILED",
	  parameter_setting_queue.count, eeprom_writes);
  return ! ok;
}

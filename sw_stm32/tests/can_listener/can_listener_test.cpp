// The listener task gets a list of CAN frames; afterwards the test looks at
// what it passed on.
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "can_listener_host.cpp"

unsigned eeprom_writes;
flag sensor_orientation_changed;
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
  else
    return 2;

  try { CAN_listener_task_runnable (0); } catch (done &) {}

  bool ok = (parameter_setting_queue.count == expected_messages) && (eeprom_writes == expected_writes);
  printf ("%s: %s (%u settings, %u EEPROM writes)\n", scenario, ok ? "ok" : "FAILED",
	  parameter_setting_queue.count, eeprom_writes);
  return ! ok;
}

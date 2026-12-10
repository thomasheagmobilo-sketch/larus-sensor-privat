// A "get setting" request over CAN for a value that was never stored. The
// listener task is an endless loop: if it returns, the target jumps to address
// 0 (FreeRTOS task functions must not return) and the sensor faults.
#include <stdio.h>
#include <string.h>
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

static CANpacket frames[40];
static unsigned frame_count, next_frame;
struct done {};
bool host_receive (CANpacket &item)
{
  if (next_frame >= frame_count)
    throw done ();
  item = frames[next_frame++];
  return true;
}

static unsigned answers;
static float answered_value;
bool CAN_enqueue (const CANpacket &p, unsigned)
{
  ++answers;
  answered_value = p.data_f[1];
  return true;
}

static void add_get (uint16_t item)
{
  CANpacket p (0x402, 3);
  p.data_h[0] = item;
  p.data_b[2] = 0; // get
  frames[frame_count++] = p;
}

static void add_mc (float value)
{
  CANpacket p (0x402, 8);
  p.data_h[0] = SYSWIDECONFIG_ITEM_ID_MC;
  p.data_f[1] = value;
  frames[frame_count++] = p;
}

int main (int argc, char **argv)
{
  const char *scenario = argc > 1 ? argv[1] : "";
  unsigned expected_answers = 0;
  if (! strcmp (scenario, "stored"))
    {
      has_value = true;
      stored_value = 30.0f;
      add_get (0x2007); // VARIO_TC
      expected_answers = 1;
    }
  else if (! strcmp (scenario, "never_stored"))
    add_get (0x2007);
  else if (! strcmp (scenario, "all_never_stored"))
    for (uint16_t id = 0x2000; id < 0x2000 + 17; ++id) // a display reads the whole list
      add_get (id);
  else
    return 2;
  add_mc (1.5f); // must still arrive

  bool task_returned = false;
  try { CAN_listener_task_runnable (0); task_returned = true; } catch (done &) {}

  bool ok = ! task_returned && (answers == expected_answers) && (parameter_setting_queue.count == 1)
      && (expected_answers == 0 || answered_value == stored_value);
  printf ("%s: %s (task %s, %u answers, %u later settings)\n", scenario, ok ? "ok" : "FAILED",
	  task_returned ? "RETURNED" : "running", answers, parameter_setting_queue.count);
  return ! ok;
}

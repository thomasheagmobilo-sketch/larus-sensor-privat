// The real IMU driver task (xSense/mti1.cpp) and the real NMEA task
// (Communication/NMEA_Output.cpp) run side by side on a simulated clock. The
// simulated MTi stops delivering: attitude, vario and wind must not be sent
// any more.
#include <stdio.h>
#include <string>
#include <vector>
#include "firmware_stubs.h"

uint32_t system_state;
measurement_data_t observations;
coordinates_t coordinates = { SAT_FIX };
state_vector_t state_vector;
bool dump_sensor_readings;
USBD_HandleTypeDef hUsbDeviceFS;
Mutex GNSS_data_guard;

static void (*imu_task) (void *), (*nmea_task) (void *);
void host_register_task (const char *name, void (*code) (void *))
{
  (strcmp (name, "IMU") ? nmea_task : imu_task) = code;
}

// --- the simulated MTi-1 ----------------------------------------------------
static uint64_t t_fail = sim::FOREVER, t_back = sim::FOREVER;
static bool only_data_missing; // still answers commands, but no measurements
static bool measuring;
static int pending; // 0 nothing, 1 configuration reply, 2 measurement, 3 other message
static uint64_t pending_at;

static bool failed (uint64_t t) { return t >= t_fail && t < t_back; }
static bool silent (uint64_t t) { return failed (t) && ! only_data_missing; }

static void answer (int what, unsigned after) { pending = what; pending_at = sim::now + after; }

bool host_drdy_wait (unsigned ticks)
{
  bool comes = pending && ! silent (sim::now) && pending_at <= sim::now + ticks
      && ! (pending == 2 && failed (pending_at));
  if (comes)
    {
      if (pending_at > sim::now)
	sim::block (pending_at - sim::now);
      return true;
    }
  sim::block (ticks);
  return false;
}

GPIO_PinState HAL_GPIO_ReadPin (int, uint16_t)
{
  return silent (sim::now) ? GPIO_PIN_RESET : GPIO_PIN_SET; // wake-up message after reset
}

static const uint8_t configuration[] =
  { 0x40, 0x20, 0x00, 0x64, 0x80, 0x20, 0x00, 0x64, 0xC0, 0x20, 0x00, 0x64, 0xE0, 0x20, 0xFF, 0xFF };

void MtsspInterface::readPipeStatus (uint16_t &notification, uint16_t &measurement)
{
  notification = (pending == 1) ? 2 + sizeof (configuration) : 0;
  measurement = (pending == 2) ? 0x30 : 0;
  if (pending == 3) // an acknowledge without content
    {
      if (measuring)
	answer (2, 10);
      else
	pending = 0;
    }
}

void MtsspInterface::readFromPipe (uint8_t *buffer, uint16_t size, int)
{
  memset (buffer, 0, size);
  if (pending == 1)
    memcpy (buffer + 2, configuration, sizeof (configuration));
  else
    {
      buffer[2] = 0x40; buffer[0x11] = 0x80; buffer[0x20] = 0xC0;
    }
  if (measuring)
    answer (2, 10); // 100 Hz
  else
    pending = 0;
}

void MtsspInterface::sendXbusMessage (XbusMessage *message)
{
  switch (message->m_id)
    {
    case XMID_ReqOutputConfig: measuring = false; answer (1, 2); break;
    case XMID_GotoMeasurement: measuring = true; answer (3, 2); break;
    default: measuring = false; answer (3, 2); break;
    }
}

// --- the outputs ------------------------------------------------------------
struct block { uint64_t t; std::string text; };
static std::vector<block> sent;
static unsigned usart_inits;
static uint64_t first_measurement = sim::FOREVER;

void USART_1_Init (void) { ++usart_inits; }
bool USART_1_transmit_DMA (uint8_t *data, unsigned size)
{
  if (size == 0)
    return false; // HAL_UART_Transmit_DMA() refuses an empty block
  sent.push_back ({ sim::now, std::string ((char *) data, size) });
  return true;
}

void sync_communicator (void)
{
  if (first_measurement == sim::FOREVER)
    first_measurement = sim::now;
}
static bool data_there (void) { return first_measurement != sim::FOREVER; }
void suspend (void) { sim::block (sim::FOREVER, data_there); }

// --- the scenarios ----------------------------------------------------------
static unsigned count (uint64_t from, uint64_t to, const char *what)
{
  unsigned n = 0;
  for (const block &b : sent)
    if (b.t >= from && b.t < to && b.text.find (what) != std::string::npos)
      ++n;
  return n;
}

static int failures;
static void check (bool ok, const char *what, unsigned got)
{
  printf ("  %s %s (%u)\n", ok ? "ok    " : "FAILED", what, got);
  failures += ! ok;
}

int main (int argc, char **argv)
{
  std::string scenario = argc > 1 ? argv[1] : "";
  if (scenario == "stall")
    t_fail = 5000;
  else if (scenario == "recovers")
    t_fail = 5000, t_back = 12000;
  else if (scenario == "answers_without_data")
    t_fail = 5000, only_data_missing = true;
  else if (scenario != "running")
    return 2;

  sim::add (imu_task);
  sim::add (nmea_task);
  sim::run (20000);

  // 30 ms: DRDY timeout of the driver; the last good block may still be on its way
  const uint64_t gone = 5030;
  check (count (0, 5000, "FAST") >= 15, "attitude/vario blocks before 5 s", count (0, 5000, "FAST"));
  check (usart_inits == 1, "serial port initialisations", usart_inits);
  if (scenario == "running")
    check (count (5000, 20000, "FAST") >= 58, "attitude/vario blocks 5..20 s", count (5000, 20000, "FAST"));
  else
    {
      uint64_t back = scenario == "recovers" ? 12000 : 20001;
      check (count (gone, back, "FAST") == 0, "attitude/vario blocks while the IMU is gone", count (gone, back, "FAST"));
      check (count (gone, back, "SLOW") >= 4, "GNSS blocks while the IMU is gone", count (gone, back, "SLOW"));
      check (count (gone, back, "SLOW+imu") == 0, "slow blocks that still claim a working IMU", count (gone, back, "SLOW+imu"));
      if (scenario == "recovers")
	check (count (13000, 20000, "FAST") >= 27, "attitude/vario blocks after the return", count (13000, 20000, "FAST"));
    }
  printf ("%s: %s\n", scenario.c_str (), failures ? "FAILED" : "ok");
  return failures != 0;
}

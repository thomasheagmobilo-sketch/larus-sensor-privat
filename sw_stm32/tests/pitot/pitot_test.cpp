// Host test for Drivers/Custom/i2c1_sensors.cpp: what happens to the airspeed
// pressure when reading the pitot sensor fails?
//
//   single_error   one failed read: the last value stays
//   dead_sensor    every read fails: zero and "sensor missing" within 1 s
//   recovers       after a dead phase the value comes back
#include <stdio.h>
#include <string.h>
#include "pitot_host.cpp" // the driver, its task function is static

I2C_HandleTypeDef hi2c1;
observations_t observations;
uint32_t system_state;

static unsigned now_ms, fail_from, fail_to; // reads fail in this window
static unsigned single_failures;
static float lowest_while_flying = 1e9f;
static unsigned missing_since;
struct finished {};

static void advance (unsigned ms);
I2C_StatusTypeDef I2C_Init (I2C_HandleTypeDef *) { return I2C_OK; }
I2C_StatusTypeDef I2C_Read (I2C_HandleTypeDef *, uint16_t, uint8_t *data, uint16_t)
{
  if (now_ms >= fail_from && now_ms < fail_to)
    {
      advance (100); // the I2C time out of the driver
      return I2C_ERROR;
    }
  if (single_failures && now_ms >= 1000)
    {
      --single_failures;
      return I2C_ERROR;
    }
  uint16_t raw = 1638 + 1000;
  data[0] = raw >> 8;
  data[1] = raw & 0xff;
  return I2C_OK;
}
static void advance (unsigned ms)
{
  now_ms += ms;
  if (now_ms > 500 && observations.pitot_pressure < lowest_while_flying)
    lowest_while_flying = observations.pitot_pressure;
  if (now_ms > 500 && ! (system_state & PITOT_SENSOR_AVAILABLE) && observations.pitot_pressure == 0.0f
      && missing_since == 0)
    missing_since = now_ms;
  if (now_ms > 5000)
    throw finished ();
}
void delay (unsigned ms) { advance (ms); }
void host_period (void) { advance (10); }

int main (int argc, char **argv)
{
  const char *which = argc > 1 ? argv[1] : "";
  if (strcmp (which, "single_error") == 0)
    single_failures = 1;
  else if (strcmp (which, "dead_sensor") == 0)
    fail_from = 1000, fail_to = 100000;
  else if (strcmp (which, "recovers") == 0)
    fail_from = 1000, fail_to = 3000;
  else
    return 2;
  try { runnable (0); } catch (finished &) {}

  bool available = system_state & PITOT_SENSOR_AVAILABLE;
  bool ok;
  if (strcmp (which, "single_error") == 0)
    ok = lowest_while_flying > 500.0f && available;
  else if (strcmp (which, "dead_sensor") == 0)
    ok = ! available && observations.pitot_pressure == 0.0f && missing_since > 0 && missing_since <= 1750; // zero ~500 ms after the sensor died, seen after the 200 ms restart delay
  else
    ok = available && observations.pitot_pressure > 500.0f;
  printf ("%s %-14s lowest %.0f Pa, missing since %u ms\n", ok ? "PASS" : "FAIL", which,
	  lowest_while_flying, missing_since);
  return ok ? 0 : 1;
}

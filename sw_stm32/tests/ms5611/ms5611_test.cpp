// A simulated MS5611 behind the I2C functions, fed with the example
// coefficients of the data sheet.
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "ms5611_host.cpp"

I2C_HandleTypeDef hi2c2;

static uint16_t prom[8] = { 0, 40127, 36924, 23317, 23282, 33464, 28312, 0 };
static uint32_t d1 = 9085466, d2 = 8569150;
static uint8_t last_command;
static int fail_prom_word = -1;

I2C_StatusTypeDef I2C_Write (I2C_HandleTypeDef *, uint16_t, uint8_t *data, uint16_t)
{
  if ((data[0] & 0xE0) == 0x40) // conversion
    last_command = data[0];
  return I2C_OK;
}

I2C_StatusTypeDef I2C_ReadRegister (I2C_HandleTypeDef *, uint16_t, uint16_t reg, uint16_t, uint8_t *data, uint16_t size)
{
  if (reg >= 0xA0)
    {
      int word = (reg - 0xA0) / 2;
      if (word == fail_prom_word)
        return I2C_ERROR;
      data[0] = prom[word] >> 8;
      data[1] = prom[word] & 0xff;
      return I2C_OK;
    }
  uint32_t value = (last_command & 0x10) ? d2 : d1;
  for (int i = 0; i < size; ++i)
    data[i] = value >> (8 * (size - 1 - i));
  return I2C_OK;
}

static unsigned crc4 (void) // application note AN520
{
  uint16_t word[8];
  memcpy (word, prom, sizeof(word));
  word[7] &= 0xFF00;
  unsigned rem = 0;
  for (int i = 0; i < 16; ++i)
    {
      rem ^= (i & 1) ? (word[i >> 1] & 0xff) : (word[i >> 1] >> 8);
      for (int bit = 0; bit < 8; ++bit)
        rem = (rem & 0x8000) ? ((rem << 1) ^ 0x3000) & 0xffff : (rem << 1) & 0xffff;
    }
  return (rem >> 12) & 0xf;
}

//! raw pressure value that yields the given pressure at the data sheet temperature
static uint32_t raw_for (double pascal)
{
  int64_t dT = (int64_t) d2 - ((int64_t) prom[5] << 8);
  int64_t off = ((int64_t) prom[2] << 16) + ((dT * prom[4]) >> 7);
  int64_t sens = ((int64_t) prom[1] << 15) + ((dT * prom[3]) >> 8);
  return (uint32_t) ((pascal * 32768.0 + off) * 2097152.0 / sens);
}

static int failures;
static void check (bool ok, const char *what)
{
  if (! ok)
    {
      printf ("FAILED: %s\n", what);
      ++failures;
    }
}

int main (int argc, char **argv)
{
  const char *scenario = argc > 1 ? argv[1] : "";
  prom[7] = crc4 ();
  MS5611 sensor (0xEE);
  memset ((void *) &sensor, 0, sizeof(sensor));

  if (! strcmp (scenario, "datasheet"))
    {
      check (sensor.initialize (), "initialize");
      check (fabsf (sensor.get_pressure () - 100009.0f) < 3.0f, "pressure 1000.09 hPa");
      check (fabsf (sensor.get_temperature () - 20.07f) < 0.02f, "temperature 20.07 C");
    }
  else if (! strcmp (scenario, "prom_read_error"))
    {
      fail_prom_word = 3;
      check (! sensor.initialize (), "initialize reports the failure");
      fail_prom_word = -1;
      check (sensor.initialize (), "the retry works");
    }
  else if (! strcmp (scenario, "bad_crc"))
    {
      prom[2] ^= 0x0100;
      check (! sensor.initialize (), "wrong checksum: false, no reset");
    }
  else if (! strcmp (scenario, "range"))
    {
      check (sensor.initialize (), "initialize");
      const double accepted[] = { 15000.0, 26000.0, 108000.0 };
      for (double pascal : accepted)
        {
          d1 = raw_for (pascal);
          sensor.update (); // temperature
          sensor.update (); // pressure
          check (fabs (sensor.get_pressure () - pascal) < 20.0, "pressure inside 100..1100 hPa accepted");
        }
      float before = sensor.get_pressure ();
      d1 = 0;
      sensor.update ();
      sensor.update ();
      check (sensor.get_pressure () == before, "implausible value ignored");
    }
  else
    return 2;

  printf ("%s: %s\n", scenario, failures ? "FAILED" : "ok");
  return failures != 0;
}

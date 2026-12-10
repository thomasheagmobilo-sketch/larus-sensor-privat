// Host test for Core/Src/watchdog_handler.cpp: when does the watchdog task stop
// feeding the WWDG, and when does it restart the sensor for a new SD card?
// One call of host_round() is one 40 ms period of the task.
//
//   normal           no crash, card stays: always fed, no restart
//   crash            after a crash it is fed for 2 s more, then never again
//   card_bounce      "no card" for less than 1 s: no restart
//   card_inserted    card absent for 1 s, then inserted: restart
//   card_in_flight   inserted in flight: restart only 2 s after the landing
#include <stdio.h>
#include <string.h>
#include <functional>
#include "stm32f4xx_hal.h"
#include "FreeRTOS_wrapper.h"

void watchdog_runnable (void *);

char *crashfile;
bool host_airborne;
static bool card_present = true;
static unsigned rounds, feeds, last_feed;
static std::function<void (void)> step;
struct restart {};
struct finished {};

void reset_by_watchdog (const char *) { throw restart (); }
extern "C" void handle_watchdog_trigger (void) {}
GPIO_PinState HAL_GPIO_ReadPin (void *, uint32_t pin)
{
  return (pin == GPIO_PIN_13 && card_present) ? GPIO_PIN_SET : GPIO_PIN_RESET;
}
HAL_StatusTypeDef HAL_WWDG_Refresh (WWDG_HandleTypeDef *)
{
  ++feeds;
  last_feed = rounds;
  return HAL_OK;
}
void host_round (void)
{
  ++rounds;
  if (rounds > 1000)
    throw finished ();
  step ();
}

//! @return the round the sensor was restarted in, 0 if it was not
static unsigned run (std::function<void (void)> s)
{
  step = s;
  rounds = feeds = last_feed = 0;
  try { watchdog_runnable (0); }
  catch (restart &) { return rounds; }
  catch (finished &) { }
  return 0;
}

int main (int argc, char **argv)
{
  const char *which = argc > 1 ? argv[1] : "";
  bool ok = false;
  unsigned r = 0;
  if (strcmp (which, "normal") == 0)
    {
      r = run ([] {});
      ok = r == 0 && last_feed == 1000;
    }
  else if (strcmp (which, "crash") == 0)
    {
      static char name[] = "x";
      r = run ([] { if (rounds == 100) crashfile = name; });
      ok = r == 0 && last_feed == 149; // rounds 100..149: 2 s
    }
  else if (strcmp (which, "card_bounce") == 0)
    {
      r = run ([] { card_present = ! (rounds >= 100 && rounds < 124); });
      ok = r == 0;
    }
  else if (strcmp (which, "card_inserted") == 0)
    {
      r = run ([] { card_present = ! (rounds >= 100 && rounds < 125); });
      ok = r == 125;
    }
  else if (strcmp (which, "card_in_flight") == 0)
    {
      r = run ([] { card_present = ! (rounds >= 100 && rounds < 200);
		    host_airborne = rounds < 500; });
      ok = r == 550; // 2 s after the landing, the calibration is saved by then
    }
  else
    return 2;
  printf ("%s %-16s restart in round %u, last feed %u\n", ok ? "PASS" : "FAIL", which, r, last_feed);
  return ok ? 0 : 1;
}

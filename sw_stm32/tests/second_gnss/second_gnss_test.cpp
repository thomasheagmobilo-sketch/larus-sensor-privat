// The driver task runs against a simulated clock; the second receiver sends
// only during given time windows.
#include <stdio.h>
#include <string.h>
#include "d_gnss_host.cpp"

GNSS_type GNSS;
Mutex GNSS_data_guard;

static TickType_t now;
static unsigned state;
static TickType_t silent_from = 0xffffffff, silent_until = 0xffffffff, stop_at;
static TickType_t cleared_at, back_at;
static unsigned clears;
struct done {};

static bool receiver_sends (void) { return ! ((now >= silent_from) && (now < silent_until)); }

TickType_t xTaskGetTickCount (void)
{
  if (now >= stop_at)
    throw done ();
  return now;
}
BaseType_t xTaskNotifyWait (uint32_t, uint32_t, uint32_t *, TickType_t timeout)
{
  if (receiver_sends ())
    {
      now += 2;
      return pdTRUE;
    }
  now += timeout;
  return 0;
}
void delay (TickType_t t) { now += t; }
void update_system_state_set (unsigned bits)
{
  if (! (state & bits) && cleared_at && ! back_at)
    back_at = now;
  state |= bits;
}
void update_system_state_clear (unsigned bits)
{
  state &= ~bits;
  ++clears;
  if (! cleared_at)
    cleared_at = now;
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

static void run (TickType_t until)
{
  stop_at = until;
  try { USART_4_runnable (0); } catch (done &) {}
}

int main (int argc, char **argv)
{
  const char *scenario = argc > 1 ? argv[1] : "";
  if (! strcmp (scenario, "receiving"))
    {
      run (10000);
      check (GNSS.heading_valid && (state & D_GNSS_AVAILABLE) && (clears == 0), "heading stays valid");
    }
  else if (! strcmp (scenario, "goes_silent"))
    {
      silent_from = 3000;
      run (10000);
      check (! GNSS.heading_valid && ! (state & D_GNSS_AVAILABLE), "heading withdrawn");
      check ((cleared_at > 3800) && (cleared_at < 4500), "after about one second");
    }
  else if (! strcmp (scenario, "never_starts"))
    {
      silent_from = 0;
      run (5000);
      check (! GNSS.heading_valid && ! (state & D_GNSS_AVAILABLE), "never valid");
    }
  else if (! strcmp (scenario, "recovers"))
    {
      silent_from = 3000;
      silent_until = 6000;
      run (10000);
      check (GNSS.heading_valid && (state & D_GNSS_AVAILABLE), "valid again");
      check ((back_at >= 6000) && (back_at < 6500), "soon after the receiver is back");
    }
  else
    return 2;

  printf ("%s: %s (cleared at %u, back at %u)\n", scenario, failures ? "FAILED" : "ok",
	  (unsigned) cleared_at, (unsigned) back_at);
  return failures != 0;
}

// The real CAN driver sends against a model of the bxCAN. Each frame carries
// the number of the output cycle it belongs to and a running number, so that
// the test sees what the display receives, and when.
#include <stdio.h>
#include <stdlib.h>
#include <string>
#include <vector>
#include "candriver.h"
#include "generic_CAN_driver.h"

extern "C" void CAN1_TX_IRQHandler (void);
extern "C" void CAN1_SCE_IRQHandler (void);
bool CAN_send (const CANpacket &p, unsigned max_delay);
void can_driver_t::reset (void) {} // declared, never used by the firmware

// --- the model --------------------------------------------------------------
CAN_TypeDef host_CAN1;

struct frame { uint64_t t; unsigned cycle, number; };
static std::vector<frame> received; // by the other CAN node

enum bus_t { BUS_OK, BUS_STUCK, BUS_NO_PARTNER };
static bus_t bus = BUS_OK;
static unsigned frame_time = 130; // us, 8 bytes at 1 Mbit/s
static bool requested[3];
static int on_air = -1;
static uint64_t done_at;
static bool in_isr, error_pending;
static uint64_t error_at;

namespace sim
{
  uint64_t now;
  void (*before_queue_send) (void);

  void interrupts (void)
  {
    if (in_isr)
      return;
    in_isr = true;
    for (unsigned n = 0; ; ++n)
      {
	if (n > 1000)
	  host_assert ("interrupt storm", 0);
	if (error_pending && (host_CAN1.IER.value & CAN_IER_ERRIE))
	  {
	    error_pending = false;
	    CAN1_SCE_IRQHandler ();
	  }
	else if ((host_CAN1.IER.value & CAN_IT_TX_MAILBOX_EMPTY)
	    && (host_CAN1.TSR & (CAN_TSR_RQCP0 | CAN_TSR_RQCP1 | CAN_TSR_RQCP2)))
	  CAN1_TX_IRQHandler ();
	else
	  break;
      }
    in_isr = false;
  }
}

static TimerCallbackFunction_t timer_callback;
static uint64_t timer_period, timer_at;
timer::timer (TickType_t period, TimerCallbackFunction_t callback, bool)
{
  timer_callback = callback;
  timer_period = period * 1000ull;
}
void timer::start_from_ISR (void) { timer_at = sim::now + timer_period; }

void host_TIR::operator|= (uint32_t v)
{
  value |= v;
  if (v == CAN_TI0R_TXRQ)
    {
      requested[box] = true;
      host_CAN1.TSR &= ~((CAN_TSR_TME0 << box) | (CAN_TSR_RQCP0 << (8 * box)));
    }
}

// identical IDs: the lowest mailbox number goes first
static int next_mailbox (void)
{
  int best = -1;
  uint32_t id = ~0u;
  for (int i = 0; i < 3; ++i)
    if (requested[i] && (host_CAN1.sTxMailBox[i].TIR.value >> 21) < id)
      best = i, id = host_CAN1.sTxMailBox[i].TIR.value >> 21;
  return best;
}

void sim::advance (uint64_t us)
{
  const uint64_t end = now + us;
  while (now < end)
    {
      now += 10;
      if (error_at && now >= error_at)
	error_at = 0, error_pending = true;
      if (timer_at && now >= timer_at)
	{
	  timer_at = 0;
	  timer_callback (0);
	}
      if (bus == BUS_OK)
	{
	  if (on_air < 0 && (on_air = next_mailbox ()) >= 0)
	    done_at = now + frame_time;
	  if (on_air >= 0 && now >= done_at)
	    {
	      host_TxMailbox &m = host_CAN1.sTxMailBox[on_air];
	      received.push_back ({ now, m.TDLR, m.TDHR });
	      requested[on_air] = false;
	      host_CAN1.TSR |= (CAN_TSR_TME0 << on_air) | (CAN_TSR_RQCP0 << (8 * on_air));
	      on_air = -1;
	    }
	}
      else
	on_air = -1; // retransmitted for ever
      interrupts ();
    }
}

static unsigned hal_inits;
HAL_StatusTypeDef HAL_CAN_DeInit (CAN_HandleTypeDef *h)
{
  // master reset: pending transmissions are gone, interrupts off
  for (int i = 0; i < 3; ++i)
    {
      requested[i] = false;
      host_CAN1.sTxMailBox[i] = host_TxMailbox ();
      host_CAN1.sTxMailBox[i].TIR.box = i;
    }
  on_air = -1;
  host_CAN1.TSR = CAN_TSR_TME0 | CAN_TSR_TME1 | CAN_TSR_TME2;
  host_CAN1.IER.value = 0;
  error_pending = false;
  h->State = 0;
  return HAL_OK;
}
HAL_StatusTypeDef HAL_CAN_Init (CAN_HandleTypeDef *h) { h->State = 1; ++hal_inits; return HAL_OK; }
HAL_StatusTypeDef HAL_CAN_ConfigFilter (CAN_HandleTypeDef *h, CAN_FilterTypeDef *)
{ return h->State == 1 || h->State == 2 ? HAL_OK : HAL_ERROR; }
HAL_StatusTypeDef HAL_CAN_Start (CAN_HandleTypeDef *h)
{ if (h->State != 1) return HAL_ERROR; h->State = 2; return HAL_OK; }
HAL_StatusTypeDef HAL_CAN_ActivateNotification (CAN_HandleTypeDef *h, uint32_t it)
{ if (h->State != 1 && h->State != 2) return HAL_ERROR; host_CAN1.IER.value |= it; return HAL_OK; }

void host_assert (const char *file, int line)
{
  printf ("  FAILED reset of the sensor: %s:%d\n", file, line);
  exit (1);
}

static void bus_error (void)
{
  error_pending = true;
  sim::interrupts ();
}

// --- helpers ----------------------------------------------------------------
static unsigned refused;
static void send_cycle (unsigned cycle, unsigned count, unsigned first = 0)
{
  for (unsigned i = first; i < first + count; ++i)
    {
      CANpacket p (0x120, 8);
      p.data_w[0] = cycle;
      p.data_w[1] = i;
      if (! CAN_send (p, 1))
	++refused;
    }
}

static unsigned count (unsigned cycle, uint64_t from = 0, uint64_t to = ~0ull)
{
  unsigned n = 0;
  for (const frame &f : received)
    if (f.cycle == cycle && f.t >= from && f.t < to)
      ++n;
  return n;
}

static int failures;
static void check (bool ok, const char *what, unsigned got)
{
  printf ("  %s %s (%u)\n", ok ? "ok    " : "FAILED", what, got);
  failures += ! ok;
}

static bool error_hit;
static void error_before_the_queue (void)
{
  if (! error_hit)
    {
      error_hit = true;
      bus_error ();
    }
}

int main (int argc, char **argv)
{
  std::string scenario = argc > 1 ? argv[1] : "";

  if (scenario == "burst" || scenario == "burst_busy_bus")
    {
      // 23 places (3 mailboxes + 20): the display settings plus one output cycle
      if (scenario == "burst_busy_bus")
	frame_time = 700; // other nodes share the bus, still < 2 ticks per frame
      unsigned lost_worst = 0;
      for (unsigned phase = 0; phase < 1000; phase += 70) // position in the tick
	{
	  received.clear ();
	  sim::advance (100000 - sim::now % 1000 + phase);
	  send_cycle (1, 60);
	  sim::advance (100000);
	  if (60 - count (1) > lost_worst)
	    lost_worst = 60 - count (1);
	}
      check (lost_worst == 0, "frames of a burst of 60 lost, worst case", lost_worst);
      check (refused == 0, "frames refused", refused);
    }
  else if (scenario == "stuck_bus")
    {
      bus = BUS_STUCK; // the bus is held dominant, no error interrupt yet
      uint64_t start = sim::now;
      send_cycle (1, 30);
      unsigned took = (sim::now - start) / 1000;
      check (refused == 7, "frames refused: 30 - 3 mailboxes - 20 queue", refused);
      check (took <= 7 * 2, "ms spent, 2 per refused frame at most", took);
      bus = BUS_OK;
      sim::advance (20000);
      check (count (1) == 23, "queued frames delivered afterwards", count (1));
      send_cycle (2, 40);
      sim::advance (20000);
      check (count (2) == 40, "the driver works as before", count (2));
    }
  else if (scenario == "error_while_waiting")
    {
      bus = BUS_STUCK;
      send_cycle (1, 23);
      // the error interrupt comes while the next sender waits for a place
      error_at = sim::now + 300;
      send_cycle (1, 1, 23);
      check (error_at == 0, "error interrupt during the wait", error_at == 0);
      check (! CAN_driver.ready (), "driver locked after the error", ! CAN_driver.ready ());
      check (host_CAN1.IER.value == 0, "interrupt enable register stays 0", host_CAN1.IER.value);
      bus = BUS_OK;
      sim::advance (10100000);
      check (CAN_driver.ready (), "driver ready again after 10 s", CAN_driver.ready ());
      send_cycle (2, 40);
      sim::advance (20000);
      check (count (2) == 40, "frames of the first cycle after the pause", count (2));
    }
  else if (scenario == "no_old_frames" || scenario == "repeated_errors")
    {
      const unsigned errors = scenario == "repeated_errors" ? 3 : 1;
      for (unsigned e = 0; e < errors; ++e)
	{
	  const unsigned old = 10 * e + 1, fresh = 10 * e + 2;
	  bus = BUS_STUCK;
	  send_cycle (old, 23); // mailboxes and queue full
	  bus_error ();
	  for (unsigned i = 0; i < 99; ++i) // the output goes on at 10 Hz
	    {
	      sim::advance (100000);
	      send_cycle (old, 5);
	    }
	  sim::advance (200000); // the pause ends, then the bus works again
	  bus = BUS_OK;
	  uint64_t restart = sim::now;
	  send_cycle (fresh, 20);
	  sim::advance (100000);
	  send_cycle (fresh, 20, 20);
	  sim::advance (100000);
	  check (count (old) == 0, "frames from before the error that arrive", count (old));
	  check (count (fresh, restart) == 40, "current frames that arrive", count (fresh, restart));
	}
      check (hal_inits == 1 + errors, "initialisations of the controller", hal_inits);
    }
  else if (scenario == "error_while_queueing")
    {
      // the error interrupt comes between the "ready?" check and the queue
      bus = BUS_STUCK;
      send_cycle (1, 3); // mailboxes full
      sim::before_queue_send = error_before_the_queue;
      send_cycle (1, 20, 3);
      sim::before_queue_send = 0;
      sim::advance (9900000);
      bus = BUS_OK;
      sim::advance (200000);
      uint64_t restart = sim::now;
      send_cycle (2, 30);
      sim::advance (100000);
      check (count (1, restart) == 0, "old frames after the pause", count (1, restart));
      check (count (2) == 30, "current frames", count (2));
    }
  else if (scenario == "replug_in_pause")
    {
      // the display is unplugged: no acknowledge. It comes back in the pause
      bus = BUS_NO_PARTNER;
      send_cycle (1, 23);
      bus_error ();
      sim::advance (5000000);
      bus = BUS_OK;
      uint64_t back = sim::now;
      sim::advance (4000000);
      // only what the controller already held may go out: the three mailboxes
      check (count (1, back) <= 3, "5 s old frames after the reconnect", count (1, back));
      sim::advance (2000000);
      send_cycle (2, 30);
      sim::advance (100000);
      check (count (1) <= 3, "old frames in total", count (1));
      check (count (2) == 30, "current frames", count (2));
    }
  else
    return 2;

  printf ("%s: %s\n", scenario.c_str (), failures ? "FAILED" : "ok");
  return failures != 0;
}

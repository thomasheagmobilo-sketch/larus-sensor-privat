// A full queue must cost frames, not reset the sensor (ASSERT).
#include <stdio.h>
#include <string.h>
#include "host.h"

static unsigned asserts;
void host_assert (void) { ++asserts; }
host_driver_t CAN_driver;

// receive FIFO 0 of the bxCAN: RFOM0 releases the oldest frame
static unsigned pending, next_id;
#define CAN_RF0R_FMP0 0x3u
#define CAN_RF0R_RFOM0 0x20u
struct host_RF0R
{
  operator uint32_t () const { return pending > 3 ? 3 : pending; }
  void operator= (uint32_t v) { if ((v & CAN_RF0R_RFOM0) && pending) { --pending; ++next_id; } }
};
struct host_mailbox
{
  struct id_t { operator uint32_t () const { return next_id << 21; } } RIR;
  uint32_t RDTR = 8, RDLR = 0, RDHR = 0;
};
static struct { host_RF0R RF0R; host_mailbox sFIFOMailBox[1]; } host_can;
#define CANx (&host_can)

static volatile uint32_t CAN_RX_dropped; // defined outside the cut part
namespace isr
{
#include "rx_isr.inc"
}
#include "distributor_host.cpp"

struct finished {};
static unsigned to_distribute;
void host_driver_t::receive (CANpacket &p)
{
  if (to_distribute == 0) throw finished ();
  p = CANpacket { (uint16_t) (0x100 + (20 - to_distribute--)), 8, { 0, 0 } };
}

int main (int argc, char **argv)
{
  const char *which = argc > 1 ? argv[1] : "rx_interrupt";
  bool ok;
  if (! strcmp (which, "rx_interrupt"))
    {
      pending = 60; // burst while the distributor task is preempted
      next_id = 0;
      isr::CAN1_RX0_IRQHandler ();
      auto &q = CAN_driver.RX_queue.items;
      ok = asserts == 0 && pending == 0 && q.size () == 40 && q.front ().id == 0 && q.back ().id == 39;
      printf ("%s %-12s resets %u, queued %u of 60, left in FIFO %u\n", ok ? "PASS" : "FAIL", which, asserts,
              (unsigned) q.size (), pending);
    }
  else
    {
      static Queue<CANpacket> slow (10), healthy (30);
      subscribe_CAN_messages (CAN_distributor_entry { 0x700, 0x100, &slow });
      subscribe_CAN_messages (CAN_distributor_entry { 0x700, 0x100, &healthy });
      to_distribute = 20;
      try { CAN_RX_task_code (0); } catch (finished &) {}
      ok = asserts == 0 && slow.items.size () == 10 && healthy.items.size () == 20;
      printf ("%s %-12s resets %u, slow subscriber %u of 20, healthy subscriber %u of 20\n", ok ? "PASS" : "FAIL",
              which, asserts, (unsigned) slow.items.size (), (unsigned) healthy.items.size ());
    }
  return ! ok;
}

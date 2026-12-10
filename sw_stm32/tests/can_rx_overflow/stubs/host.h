#pragma once
#include <stdint.h>
#include <deque>
#define COMMON
#define CAN_RX_ERROR_REPORT 1 // as in Core/Inc/system_configuration.h
#define RUN_CAN_DISTRIBUTION_TEST 0
#define NO_WAIT 0
void host_assert (void);
#define ASSERT(x) do { if (!(x)) host_assert (); } while (0)
struct CANpacket { uint16_t id; uint16_t dlc; uint32_t data_w[2]; };
template <typename T> class Queue
{
public:
  Queue (unsigned n) : length (n) {}
  bool send (const T &t, unsigned) { return send_from_ISR (t); }
  bool send_from_ISR (const T &t) { if (items.size () >= length) return false; items.push_back (t); return true; }
  std::deque<T> items;
  unsigned length;
};
struct CAN_distributor_entry { uint16_t ID_mask; uint16_t ID_value; Queue<CANpacket> *queue; };
class Task { public: Task (void (*) (void *), const char *) {} };
inline void can_bridge_tap (const CANpacket &, unsigned) {}
struct host_driver_t
{
  Queue<CANpacket> RX_queue { 40 };
  void receive (CANpacket &p);
};
extern host_driver_t CAN_driver;

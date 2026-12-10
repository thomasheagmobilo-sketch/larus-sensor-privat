#pragma once
#include <stdint.h>
#include <deque>
#define COMMON
#define __ALIGNED(x)
#define NO_WAIT 0u
#define INFINITE_WAIT 0xffffffffu
#define MAG_CALCULATOR_PRIORITY 1
#define COMMON_BLOCK 0
#define COMMON_SIZE 0
#define portMPU_REGION_READ_WRITE 0
struct finished {};
extern unsigned host_blocked; // sends that would have waited for the calculator
template <typename T> class Queue
{
public:
  Queue (unsigned n) : length (n) {}
  bool send (const T &t, unsigned wait = INFINITE_WAIT)
  {
    if (items.size () < length) { items.push_back (t); return true; }
    if (wait != NO_WAIT) ++host_blocked;
    return false;
  }
  bool receive (T &t, unsigned = INFINITE_WAIT)
  {
    if (items.empty ()) throw finished ();
    t = items.front ();
    items.pop_front ();
    return true;
  }
  std::deque<T> items;
  unsigned length;
};
struct magnetic_calculation_data_t { int dummy; };
struct compass_calibrator_3D_t
{
  compass_calibrator_3D_t (magnetic_calculation_data_t &) : calls (0), result (false) {}
  bool calculate (void) { ++calls; return result; }
  unsigned calls;
  bool result;
};
#define MAG_CALIBRATION_DONE 1u
#define EXT_MAG_CALIBRATION_DONE 2u
void signal_logger_event (uint32_t event);
struct TaskParameters_t
{
  void (*code) (void *); const char *name; int stack; void *parameter; int priority; uint32_t *buffer;
  struct { void *base; unsigned size; int access; } regions[3];
};
struct RestrictedTask
{
  RestrictedTask (const TaskParameters_t &p);
};

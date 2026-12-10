// The parts of the firmware around NMEA_Output.cpp and GNSS.cpp. The NMEA
// formatter, the data structures and the GNSS decoder are the real ones.
#pragma once
#include <stdint.h>
#include <string.h>
#include <assert.h>
#include <math.h>
#include "sim.h" // from tests/imu_stall

#ifndef COMMON
#define COMMON
#endif
#ifndef ROM
#define ROM const
#endif
#define __ALIGNED(x) __attribute__ ((aligned (x)))
#ifndef ASSERT
#define ASSERT(x) assert (x)
#endif

#define COMMON_BLOCK 0
#define COMMON_SIZE 0
#define portMPU_REGION_READ_WRITE 0
#define portPRIVILEGE_BIT 0x80000000u
#define NO_WAIT 0
#define taskENTER_CRITICAL() ((void) 0)
#define taskEXIT_CRITICAL() ((void) 0)
struct TaskParameters_t
{
  void (*code) (void *); const char *name; unsigned stack; void *parameter; unsigned priority; void *buffer;
  struct { const void *base; unsigned long size; unsigned flags; } regions[3];
};
void host_register_task (const char *name, void (*code) (void *));
struct RestrictedTask { RestrictedTask (const TaskParameters_t &p) { host_register_task (p.name, p.code); } };
inline void delay (unsigned ticks) { sim::block (ticks); }
void suspend (void);
struct synchronous_timer
{
  synchronous_timer (unsigned p) : period (p), next (sim::now + p) {}
  void sync (void) { sim::block (next - sim::now); next += period; }
  unsigned period; uint64_t next;
};
// not recursive: locking twice would hang the task
class Mutex
{
public:
  bool lock (unsigned = 0) { assert (! locked); locked = true; return true; }
  void release (void) { assert (locked); locked = false; }
  bool locked = false;
};
template <typename T> class Queue
{
public:
  bool receive (T &, unsigned) { return false; }
};

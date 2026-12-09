// Host stub: the Mutex GNSS.cpp uses. It is not recursive in FreeRTOS, so
// locking it twice from one task would hang the GNSS driver: abort instead.
#pragma once
#include <stdlib.h>
class Mutex
{
public:
  bool lock (unsigned = 0)
  {
    if (locked)
      abort ();
    locked = true;
    ++locks;
    return true;
  }
  void release (void)
  {
    if (! locked)
      abort ();
    locked = false;
  }
  bool locked = false;
  unsigned locks = 0;
};

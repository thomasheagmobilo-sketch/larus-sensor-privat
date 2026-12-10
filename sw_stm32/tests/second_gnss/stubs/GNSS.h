#pragma once
#include <stdint.h>
typedef int GNSS_Result;
enum { GNSS_HAVE_FIX = 1, GNSS_NO_FIX = 2 };
struct uBlox_relpos_NED { uint8_t data[64]; };
class GNSS_type
{
public:
  bool heading_valid = false;
  void clear_heading (void) { heading_valid = false; }
  GNSS_Result update_delta_F9x (const uint8_t *) { heading_valid = true; return GNSS_HAVE_FIX; }
};
extern GNSS_type GNSS;

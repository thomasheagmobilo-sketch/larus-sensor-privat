// CAN values sent by CAN_output(): track range, pressure with QNH-delta,
// D-GNSS heading datagrams
#include <stdio.h>
#include <math.h>
#include <map>
#include "CAN_output.h"

static std::map<unsigned, CANpacket> sent;
bool CAN_enqueue( const CANpacket &p, unsigned) { sent[p.id] = p; return true; }
bool CAN_send( const CANpacket &p, unsigned) { sent[p.id] = p; return true; }
uint32_t UNIQUE_ID[4];
uint32_t system_state;

static unsigned failures;
static void check( bool ok, const char * what)
{
  if( not ok)
    {
      printf( "FAILED: %s\n", what);
      ++failures;
    }
}

int main( void)
{
  measurement_data_t m = {};
  D_GNSS_coordinates_t c = {};
  state_vector_t x = {};
  x.ground_track = -1.5707963f; // west
  m.static_pressure = 90174.6f; // raw reading, 300 Pa above the corrected one
  x.pressure_altitude = 1000.0f;
  CAN_output( m, c, x, true);
  check( fabsf( sent[0x144].data_f[0] - 4.712389f) < 1e-4f, "track 0 .. 2 pi");
  check( fabsf( sent[0x126].data_f[0] - 89874.6f) < 3.0f, "pressure with QNH-delta");
  check( sent.count( 0x147) == 0, "no heading without D-GNSS");

  sent.clear();
  c.sat_fix_type = SAT_FIX | SAT_HEADING;
  c.relPosNED[0] = 0.6f, c.relPosNED[1] = 0.8f;
  c.relPosHeading = 0.9273f;
  CAN_output( m, c, x, true);
  check( sent.count( 0x147) && sent[0x147].data_f[0] == 0.9273f, "D-GNSS heading sent");
  check( sent.count( 0x149) && fabsf( sent[0x149].data_f[1] - 1.0f) < 1e-5f, "baseline length");
  check( sent.count( 0x146) == 0, "no accuracy without SUPPORT_D_GNSS_ACCURACY");

  printf( "%u failed\n", failures);
  return failures != 0;
}

// NMEA input from UART1: real NMEA_listener.cpp, bytes fed from a string.
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string>
#include <vector>
#include "generic_CAN_driver.h"

void NMEA_listener_task_runnable( void *);

static std::string input;
static size_t position;
static std::vector<CANpacket> sent;
struct end_of_input {};

bool UART1_Receive( uint8_t * byte, uint32_t)
{
  if( position >= input.size())
    throw end_of_input();
  *byte = (uint8_t) input[position++];
  return true;
}
bool CAN_enqueue( const CANpacket & p, uint32_t) { sent.push_back( p); return true; }

static void run( const std::string &data)
{
  input = data; position = 0; sent.clear();
  try { NMEA_listener_task_runnable( 0); } catch( end_of_input &) {}
}

static std::string sentence( const std::string &body)
{
  unsigned sum = 0;
  for( unsigned char c : body) sum ^= c;
  char tail[8];
  snprintf( tail, sizeof( tail), "*%02X\r\n", sum);
  return "$" + body + tail;
}

static int failures;
static void check( bool ok, const char * what) { if( ! ok) { ++failures; printf( "FAIL %s\n", what); } }

int main( int argc, char ** argv)
{
  std::string scenario = argc > 1 ? argv[1] : "";
  if( scenario == "values")
    {
      run( sentence( "PLARS,H,MC,1.5"));
      check( sent.size() == 1 && fabsf( sent[0].data_f[1] - 1.5f) < 1e-5f, "MC value");
    }
  else if( scenario == "after_cut_sentence")
    {
      run( "$XY*4" + sentence( "PLARS,H,MC,1.5")); // sentence cut off in its checksum
      check( sent.size() == 1, "valid sentence after a cut one is processed");
    }
  else if( scenario == "non_finite")
    {
      for( const char * v : { "1e999", "-1e999", "0e99" })
	for( const char * name : { "MC", "BAL", "BUGS", "QNH" })
	  {
	    run( sentence( std::string( "PLARS,H,") + name + "," + v));
	    for( auto &p : sent)
	      check( isfinite( p.data_f[1]), "no NaN / infinity on CAN");
	  }
    }
  else if( scenario == "unreadable")
    {
      for( const char * name : { "MC", "BAL", "BUGS", "QNH" })
	for( const char * v : { "", "abc", " 1013", "-", "." })
	  {
	    run( sentence( std::string( "PLARS,H,") + name + "," + v));
	    check( sent.empty(), "nothing forwarded for an unreadable value");
	  }
      for( const char * v : { "0", "500", "1500" })
	{
	  run( sentence( std::string( "PLARS,H,QNH,") + v));
	  check( sent.empty(), "implausible QNH not forwarded");
	}
      run( sentence( "PLARS,H,QNH,1013.25"));
      check( sent.size() == 1 && fabsf( sent[0].data_f[1] - 101325.0f) < 1.0f, "good QNH");
      run( sentence( "PLARS,H,MC,.5"));
      check( sent.size() == 1, "value starting with a point");
    }
  else if( scenario == "random")
    {
      const char * pieces[] = { "$", "*", "PLARS,H,", "MC,", "BAL,", "BUGS,", "QNH,", "CIR,", "g,s0", "e", "-", ".", "9", "0", ",", "\r\n", "\0", "\xff" };
      srand( 1);
      for( unsigned n = 0; n < 200000; ++n)
	{
	  std::string body;
	  for( unsigned k = rand() % 24; k; --k)
	    body += pieces[rand() % 18];
	  run( (rand() & 1) ? sentence( body) : body);
	  for( auto &p : sent)
	    if( p.data_h[0] != SYSWIDECONFIG_ITEM_ID_VARIO_MODE && ! isfinite( p.data_f[1]))
	      { check( false, "no NaN / infinity on CAN (random)"); n = 200000; break; }
	}
    }
  else
    return 2;
  return failures ? 1 : 0;
}

// write_EEPROM_dump() must return true only if the complete dump reached the
// card and the file was closed. Every single f_write() is made to fail in turn.
#include "host.h"
#include "dump_part.inc"

static int writes, fail_write, closes;
static bool fail_open, fail_close, write_short;

FRESULT f_open (FIL *, const char *, int) { return fail_open ? FR_DISK_ERR : FR_OK; }
FRESULT f_write (FIL *, const void *, UINT n, UINT *written)
{
  bool hit = ++writes == fail_write;
  *written = (hit) ? (write_short ? n - 1 : 0) : n; // short: card full, FR_OK
  return (hit && ! write_short) ? FR_DISK_ERR : FR_OK;
}
FRESULT f_close (FIL *) { ++closes; return fail_close ? FR_DISK_ERR : FR_OK; }

static bool dump (void) { writes = closes = 0; return write_EEPROM_dump ("eeprom/x"); }

int main (int argc, char **argv)
{
  const char *which = argc > 1 ? argv[1] : "success";
  int wrong = 0, runs = 0;
  bool result = dump ();
  int total = writes;
  if (! strcmp (which, "success"))
    {
      runs = 1;
      wrong = ! (result == true && closes == 1);
    }
  else if (! strcmp (which, "open_fails"))
    {
      fail_open = true;
      runs = 1;
      wrong = ! (dump () == false && writes == 0);
    }
  else if (! strcmp (which, "close_fails"))
    {
      fail_close = true;
      runs = 1;
      wrong = ! (dump () == false);
    }
  else
    {
      write_short = ! strcmp (which, "short_write");
      for (fail_write = 1; fail_write <= total; ++fail_write, ++runs)
        if (dump () != false || closes != 1 || writes != fail_write) // reported, closed, stopped
          {
            if (wrong++ < 3)
              printf ("  write %d of %d failed: result %s, %d writes attempted\n", fail_write, total,
                      "wrong or not stopped", writes);
          }
    }
  printf ("%s %-12s %d of %d cases wrong (%d writes per dump)\n", wrong ? "FAIL" : "PASS", which, wrong, runs, total);
  return wrong != 0;
}

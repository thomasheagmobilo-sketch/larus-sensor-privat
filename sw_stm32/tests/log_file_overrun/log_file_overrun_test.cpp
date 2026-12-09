// Host test for the SD card log buffer
// (Communication/flexible_log_file_implementation.cpp).
//
// The communicator task fills one half of the buffer while the uSD task
// writes the other half to the card. A card that is too slow (a latency
// peak) used to hit an ASSERT and reset the sensor in flight. Here the
// "card" is written only when the scenario calls flush_buffer().
//
//   card_keeps_up         every half is written in time: the file holds
//                         all data in order.
//   overrun_high_half     the high half is full while the low half is
//                         still being written: no ASSERT, the input is
//                         blocked, the file holds all data up to there.
//   overrun_low_half      the same after a wrap-around.
//   reopen_after_overrun  the next file is logged normally again.
//   close_with_pending_half   close() while a full half still waits to be
//                         written (the card was slow, e.g. in f_sync, when
//                         a landing was detected): no data is lost.
//   stale_signal_new_file  flush_buffer() with nothing to write (a stale
//                         notification from the previous file) is no error.

#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

#include "fatfs.h"
#include "common.h"
#include "flexible_log_file_implementation.h"

GPIO_TypeDef host_gpio;

static std::vector<uint32_t> card; // content of the log file
static bool file_open;

FRESULT f_open (FIL *, const TCHAR *, uint8_t)
{
  card.clear ();
  file_open = true;
  return FR_OK;
}
FRESULT f_write (FIL *, const void *data, UINT bytes, UINT *written)
{
  const uint32_t *words = (const uint32_t *) data;
  card.insert (card.end (), words, words + bytes / sizeof (uint32_t));
  *written = bytes;
  return FR_OK;
}
FRESULT f_sync (FIL *) { return FR_OK; }
FRESULT f_close (FIL *)
{
  file_open = false;
  return FR_OK;
}

static unsigned signals;
static void sync_logger (void) { ++signals; }

enum { BUFFER_WORDS = 16, HALF = BUFFER_WORDS / 2 };
static uint32_t buffer[BUFFER_WORDS];

// the global write_block() flexible_log_file_t::append_record() calls
static flexible_log_file_implementation_t *the_file;
bool write_block (uint32_t *begin, uint32_t size_words)
{
  return the_file->write_block (begin, size_words);
}

static int failures;
static void check (bool ok, const std::string &what)
{
  printf ("%s %s\n", ok ? "  ok  " : "  FAIL", what.c_str ());
  if (! ok)
    ++failures;
}

static uint32_t next_word;
static bool write_words (flexible_log_file_implementation_t &file, unsigned count)
{
  bool ok = true;
  while (count--)
    {
      uint32_t word = ++next_word;
      ok &= file.write_block (&word, 1);
    }
  return ok;
}

static bool card_holds_words (uint32_t first, uint32_t last)
{
  if (card.size () != last - first + 1)
    {
      printf ("       card holds %zu words, expected %u\n", card.size (), last - first + 1);
      return false;
    }
  for (uint32_t i = 0; i < card.size (); ++i)
    if (card[i] != first + i)
      return false;
  return true;
}

static void start (flexible_log_file_implementation_t &file)
{
  the_file = &file;
  next_word = 0;
  signals = 0;
  check (file.open ((char *) "test.lrsx"), "file opened");
}

static void card_keeps_up (void)
{
  flexible_log_file_implementation_t file (buffer, BUFFER_WORDS, sync_logger);
  start (file);
  for (unsigned i = 0; i < 5 * HALF + 3; ++i)
    {
      write_words (file, 1);
      if (signals)
	{
	  signals = 0;
	  check (file.flush_buffer (), "half written");
	}
    }
  file.block_input ();
  file.close ();
  check (! file.overrun_detected (), "no overrun");
  check (card_holds_words (1, 5 * HALF + 3), "all words in order");
}

static void overrun_high_half (void)
{
  flexible_log_file_implementation_t file (buffer, BUFFER_WORDS, sync_logger);
  start (file);
  check (write_words (file, HALF), "low half filled");
  check (signals == 1, "uSD task signalled");
  // the card is busy: the low half is not written before the high half is full
  check (! write_words (file, HALF), "overrun reported");
  check (file.overrun_detected (), "overrun detected");
  check (! file.is_open (), "input blocked");
  check (! write_words (file, 3), "further words refused");
  uint32_t record[4] = { 1, 2, 3, 4 };
  file.append_record (BASIC_SENSOR_DATA, record, 4); // silently dropped
  check (file.flush_buffer (), "pending low half written");
  file.close ();
  check (card_holds_words (1, 2 * HALF), "both halves written in order");
}

static void overrun_low_half (void)
{
  flexible_log_file_implementation_t file (buffer, BUFFER_WORDS, sync_logger);
  start (file);
  write_words (file, HALF);
  check (file.flush_buffer (), "low half written");
  write_words (file, HALF); // wraps around
  check (! write_words (file, HALF), "overrun reported");
  check (file.overrun_detected (), "overrun detected");
  check (file.flush_buffer (), "pending high half written");
  file.close ();
  check (card_holds_words (1, 3 * HALF), "all halves written in order");
}

static void reopen_after_overrun (void)
{
  flexible_log_file_implementation_t file (buffer, BUFFER_WORDS, sync_logger);
  start (file);
  write_words (file, 2 * HALF);
  check (file.overrun_detected (), "overrun detected");
  file.flush_buffer ();
  file.close ();

  start (file);
  check (! file.overrun_detected (), "overrun cleared by open()");
  check (file.get_overrun_count () == 1, "overrun counted");
  for (unsigned i = 0; i < 3 * HALF + 2; ++i)
    {
      check (write_words (file, 1), "word accepted") ;
      if (signals)
	{
	  signals = 0;
	  file.flush_buffer ();
	}
    }
  file.block_input ();
  file.close ();
  check (card_holds_words (1, 3 * HALF + 2), "all words in order");
}

static void close_with_pending_half (void)
{
  flexible_log_file_implementation_t file (buffer, BUFFER_WORDS, sync_logger);
  start (file);
  write_words (file, HALF);       // low half full, the uSD task is still busy
  write_words (file, 3);          // and the next words go to the high half
  file.block_input ();
  file.close ();                  // landing detected before flush_buffer() ran
  check (card_holds_words (1, HALF + 3), "pending half and partial half written in order");

  start (file);
  write_words (file, HALF);
  file.flush_buffer ();           // low half written in time
  write_words (file, HALF);       // high half full and pending now,
  write_words (file, 2);          // low half is filling again
  file.block_input ();
  file.close ();
  check (card_holds_words (1, 2 * HALF + 2), "pending high half and partial low half written in order");
}

static void stale_signal_new_file (void)
{
  flexible_log_file_implementation_t file (buffer, BUFFER_WORDS, sync_logger);
  start (file);
  write_words (file, HALF);
  file.block_input ();
  file.close ();                  // the signal of the full half stays pending

  start (file);                   // new file: the logger takes the stale signal
  check (file.flush_buffer (), "flush without a pending half is not a failure");
  write_words (file, HALF);
  check (file.flush_buffer (), "next half written normally");
  file.block_input ();
  file.close ();
  check (card_holds_words (1, HALF), "new file holds only its own data");
}

int main (int argc, char **argv)
{
  const char *which = argc > 1 ? argv[1] : "all";
  bool all = strcmp (which, "all") == 0;
  struct { const char *name; void (*run) (void); } scenarios[] =
    {
      { "card_keeps_up", card_keeps_up },
      { "overrun_high_half", overrun_high_half },
      { "overrun_low_half", overrun_low_half },
      { "reopen_after_overrun", reopen_after_overrun },
      { "close_with_pending_half", close_with_pending_half },
      { "stale_signal_new_file", stale_signal_new_file },
    };
  for (auto &s : scenarios)
    if (all || strcmp (which, s.name) == 0)
      {
	printf ("%s\n", s.name);
	s.run ();
      }
  return failures ? 1 : 0;
}

// A "boot" runs what the uSD task runs at start-up. read_software_update()
// returning true and the copy routine both end in a reset.
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <unistd.h>
#include "host.h"

uint32_t running_version = 1;
uint8_t mem_buffer[MEM_BUFSIZE];
std::map<std::string, std::vector<uint8_t> > card;
int words_until_program_error = -1;
bool flash_unlocked;
int settings_lock_depth, programmed_without_lock;

// a task writing a setting while the update task sleeps: it needs the settings
// lock and leaves the flash locked
void delay (unsigned)
{
  if (settings_lock_depth == 0)
    flash_unlocked = false;
}

#include "boot_part.inc"
#include "staging_part.inc"

struct reset {};
static bool copy_routine_works = true;
static unsigned copy_calls;
void host_copy_routine (void)
{
  ++copy_calls;
  if (copy_routine_works)
    running_version = firmware_image_sw_version ((const uint8_t *) 0x08060000);
  throw reset ();
}

//! boots until the firmware keeps running, returns the number of resets
static unsigned boot (void)
{
  unsigned resets = 0;
  for (; resets < 20; ++resets)
    {
      try
        {
          jump_to_pending_flash_update_if_any ();
          erase_flash_staging_area_if_needed ();
          if (! read_software_update ())
            return resets;
        }
      catch (reset &) {}
    }
  return resets;
}

static std::vector<uint8_t> image (uint32_t version, uint32_t app_size)
{
  const uint32_t app_offset = 4096;
  std::vector<uint8_t> file (app_offset + app_size);
  for (size_t i = 0; i < file.size (); ++i)
    file[i] = (uint8_t) (i * 7 + version);
  const uint64_t magic = 0x1c8073ab20853579;
  memcpy (&file[0], &magic, 8);
  file[20] = 1; file[21] = 1; file[22] = 1; file[23] = 0;
  for (int i = 0; i < 4; ++i)
    {
      file[27 - i] = version >> (8 * i);
      file[32 + i] = (0x08060000u + app_offset) >> (8 * i);
      file[36 + i] = app_size >> (8 * i);
    }
  uint32_t crc = wlan_link_crc32_hw_compute (&file[12], file.size () - 12);
  memcpy (&file[8], &crc, 4);
  return file;
}

static int failures;
static void check (bool ok, const char *what)
{
  if (! ok)
    {
      printf ("FAILED: %s\n", what);
      ++failures;
    }
}

int main (int argc, char **argv)
{
  const char *scenario = argc > 1 ? argv[1] : "";

  // 640 KB "flash" from sector 7 to the end of the EEPROM sectors
  const size_t size = 0xA0000;
  int memory = memfd_create ("flash", 0);
  if (memory < 0 || ftruncate (memory, size))
    return 3;
  for (uintptr_t base : { (uintptr_t) 0x60000, (uintptr_t) 0x08060000 })
    if (mmap ((void *) base, size, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_FIXED_NOREPLACE, memory, 0) != (void *) base)
      {
        perror ("mmap");
        return 3;
      }
  memset ((void *) 0x08060000, 0xff, size);
  uint8_t *behind_staging = (uint8_t *) 0x080C0000; // EEPROM
  memset (behind_staging, 0x5a, 0x40000);

  firmware_update_retry_marker = 0x55aa55aa; // random content after power-on

  if (! strcmp (scenario, "normal"))
    {
      card["upd2.bin"] = image (2, 200000);
      unsigned resets = boot ();
      check (running_version == 2, "version 2 installed");
      check (copy_calls == 1, "one copy");
      check (resets == 2, "two resets");
      check (card.empty (), "image removed from the card");
    }
  else if (! strcmp (scenario, "second_update"))
    {
      card["upd2.bin"] = image (2, 200000);
      boot ();
      card["upd3.bin"] = image (3, 210000);
      boot (); // a warm reset: the marker is still there
      check (running_version == 3, "version 3 installed without a power cycle");
      check (card.empty (), "images removed");
    }
  else if (! strcmp (scenario, "copy_rejects"))
    {
      copy_routine_works = false;
      card["upd2.bin"] = image (2, 200000);
      unsigned resets = boot ();
      check (resets < 5, "no reboot loop");
      check (copy_calls == 1, "copy routine called once");
      check (card.count ("upd2.bin") == 1, "image kept");
      copy_routine_works = true;
      firmware_update_retry_marker = 0x55aa55aa; // power cycle
      boot ();
      check (running_version == 2, "works after a power cycle");
    }
  else if (! strcmp (scenario, "program_error"))
    {
      words_until_program_error = 10000;
      card["upd2.bin"] = image (2, 200000);
      unsigned resets = boot ();
      check (resets == 0, "no reset after a flash error");
      check (copy_calls == 0, "no copy");
      words_until_program_error = -1;
      boot ();
      check (running_version == 2, "next boot succeeds");
    }
  else if (! strcmp (scenario, "too_big"))
    {
      card["upd2.bin"] = image (2, 400000);
      unsigned resets = boot ();
      check (resets == 0, "no reset");
      check (card.count ("upd2.bin.bad") == 1, "set aside");
      bool untouched = true;
      for (unsigned i = 0; i < 0x40000; ++i)
        untouched &= behind_staging[i] == 0x5a;
      check (untouched, "EEPROM area untouched");
    }
  else if (! strcmp (scenario, "truncated"))
    {
      card["upd2.bin"] = image (2, 200000);
      card["upd2.bin"].resize (100000);
      unsigned resets = boot ();
      check (resets == 0, "no reset");
      check (card.count ("upd2.bin.bad") == 1, "set aside");
      check (running_version == 1, "old firmware keeps running");
    }
  else
    return 2;

  check (programmed_without_lock == 0, "flash programmed only under the settings lock");
  check (! flash_unlocked && settings_lock_depth == 0, "flash and lock released");

  printf ("%s: %s\n", scenario, failures ? "FAILED" : "ok");
  return failures != 0;
}

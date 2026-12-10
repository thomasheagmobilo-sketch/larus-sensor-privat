// read_software_update() runs below the watchdog task while it checks the CRC
// of the staged image (00e1a6f): the check takes about as long as the watchdog
// window has to spare. The stubs of tests/firmware_update, but with the task
// priorities of the firmware and with the priority recorded.
#include <stdio.h>
#include <sys/mman.h>
#include <unistd.h>

#define uSD_handler_task unused_task
#define wlan_link_crc32_hw_compute plain_crc32
#include "host.h"
#undef uSD_handler_task
#undef wlan_link_crc32_hw_compute
#undef LOGGER_PRIORITY
#undef WATCHDOG_TASK_PRIORITY
#define LOGGER_PRIORITY 4		// STANDARD_TASK_PRIORITY + 3
#define WATCHDOG_TASK_PRIORITY 3	// STANDARD_TASK_PRIORITY + 2

static int priority = LOGGER_PRIORITY, crc_priority = -1;
static struct { void set_priority (int p) { priority = p; } } uSD_handler_task;
static uint32_t wlan_link_crc32_hw_compute (const uint8_t *data, uint32_t size)
{
  crc_priority = priority;
  return plain_crc32 (data, size);
}

uint32_t running_version = 1;
uint8_t mem_buffer[MEM_BUFSIZE];
std::map<std::string, std::vector<uint8_t> > card;
int words_until_program_error = -1;
bool flash_unlocked;
int settings_lock_depth, programmed_without_lock;
uint32_t firmware_update_retry_marker;
void delay (unsigned) {}
void host_copy_routine (void) {}

#include "crc_part.inc"
#include "staging_part.inc"

int main (void)
{
  // the flash is visible at 0x60000 (alias) and at 0x08060000, as on the target
  int memory = memfd_create ("flash", 0);
  if (memory < 0 || ftruncate (memory, 0x60000))
    return 3;
  for (uintptr_t base : { (uintptr_t) 0x60000, (uintptr_t) 0x08060000 })
    if (mmap ((void *) base, 0x60000, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_FIXED_NOREPLACE, memory, 0) != (void *) base)
      return 3;
  memset ((void *) 0x08060000, 0xff, 0x60000);

  std::vector<uint8_t> file (4096 + 200000, 0x11);
  const uint64_t magic = 0x1c8073ab20853579;
  memcpy (&file[0], &magic, 8);
  file[20] = 1; file[21] = 1; file[22] = 1; file[23] = 0;
  for (int i = 0; i < 4; ++i)
    {
      file[27 - i] = 2 >> (8 * i);
      file[32 + i] = (0x08060000u + 4096) >> (8 * i);
      file[36 + i] = 200000 >> (8 * i);
    }
  uint32_t crc = plain_crc32 (&file[12], file.size () - 12);
  memcpy (&file[8], &crc, 4);
  card["upd2.bin"] = file;

  bool staged = read_software_update ();
  bool ok = staged && crc_priority >= 0 && crc_priority < WATCHDOG_TASK_PRIORITY && priority == LOGGER_PRIORITY;
  printf ("%s staged %d, CRC check at priority %d (watchdog %d), afterwards %d\n",
	  ok ? "PASS" : "FAIL", staged, crc_priority, WATCHDOG_TASK_PRIORITY, priority);
  return ok ? 0 : 1;
}

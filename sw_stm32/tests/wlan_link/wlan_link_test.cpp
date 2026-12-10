// The real WLAN link tasks (Communication/wlan_link_handler.cpp) against a
// simulated ESP32 and SD card in memory. A third task stands for the flight
// logger: it wants the SD lock (the real fatfs_access.cpp) at take-off.
#include <stdio.h>
#include <map>
#include <set>
#include <string>
#include <vector>
#include "firmware_stubs.h"
#include "fatfs_access.h"
#include "wlan_link_protocol.h"

bool logging_active, logging_paused_by_user, logging_force_start, logging_stopped_sd_full,
  logger_directory_created, sd_card_mounted = true, crashfile, host_airborne;
SPI_HandleTypeDef hspi2;
DMA_HandleTypeDef hdma_spi2_rx, hdma_spi2_tx;

static void (*handler_task) (void *), (*prefetch_task) (void *);
void host_register_task (const char *name, void (*code) (void *))
{
  (strcmp (name, "WLAN_LINK") ? prefetch_task : handler_task) = code;
}

// --- the card ---------------------------------------------------------------
typedef std::vector<uint8_t> bytes;
static std::map<std::string, bytes> files;
static std::set<std::string> directories = { "logger" };
static bool sync_fails;

FRESULT f_open (FIL *f, const char *name, uint8_t mode)
{
  if (mode & FA_CREATE_ALWAYS)
    files[name].clear ();
  if (! files.count (name))
    return FR_NO_FILE;
  f->file = &files[name];
  f->pos = 0;
  return FR_OK;
}
FRESULT f_close (FIL *) { return FR_OK; }
FRESULT f_read (FIL *f, void *to, UINT size, UINT *done)
{
  bytes &b = *(bytes *) f->file;
  *done = f->pos >= b.size () ? 0 : (UINT) (b.size () - f->pos < size ? b.size () - f->pos : size);
  if (*done)
    memcpy (to, b.data () + f->pos, *done);
  f->pos += *done;
  return FR_OK;
}
FRESULT f_write (FIL *f, const void *from, UINT size, UINT *done)
{
  bytes &b = *(bytes *) f->file;
  if (b.size () < f->pos + size)
    b.resize (f->pos + size);
  memcpy (b.data () + f->pos, from, size);
  f->pos += size;
  *done = size;
  return FR_OK;
}
FRESULT f_lseek (FIL *f, FSIZE_t pos) { f->pos = pos; return FR_OK; }
FRESULT f_sync (FIL *) { return sync_fails ? FR_DISK_ERR : FR_OK; }
FSIZE_t f_size (FIL *f) { return ((bytes *) f->file)->size (); }
FRESULT f_unlink (const char *name)
{
  return (files.erase (name) || directories.erase (name)) ? FR_OK : FR_NO_FILE; // removes empty directories too
}
FRESULT f_stat (const char *name, FILINFO *info)
{
  info->fattrib = directories.count (name) ? AM_DIR : 0;
  return (files.count (name) || directories.count (name)) ? FR_OK : FR_NO_FILE;
}

// --- the ESP32 --------------------------------------------------------------
struct request { uint64_t at; uint8_t type; uint32_t sequence; bytes payload; uint32_t length; bool corrupt; };
struct response { uint32_t to_request; uint8_t type; uint8_t reason; bytes payload; };
static std::vector<request> script;
static std::vector<response> responses;
static unsigned next_request;
static uint8_t *rx_target, *tx_source;
static uint16_t rx_size;
static bool payload_due;

HAL_StatusTypeDef HAL_SPI_Receive_DMA (SPI_HandleTypeDef *, uint8_t *data, uint16_t size)
{
  rx_target = data; rx_size = size; tx_source = 0;
  return HAL_OK;
}
HAL_StatusTypeDef HAL_SPI_TransmitReceive_DMA (SPI_HandleTypeDef *, uint8_t *tx, uint8_t *, uint16_t)
{
  tx_source = tx;
  return HAL_OK;
}

BaseType_t xTaskNotifyWait (uint32_t, uint32_t, uint32_t *value, TickType_t ticks)
{
  *value = WLAN_LINK_SPI2_NOTIFY_FULL_COMPLETE;
  if (tx_source) // the ESP32 clocks out the response
    {
      wlan_link_frame_header_t h;
      memcpy (&h, tx_source, sizeof (h));
      response r = { h.sequence_no, h.frame_type, 0, bytes (tx_source + 16, tx_source + 16 + h.payload_length) };
      if (h.frame_type == WLAN_FRAME_NACK)
	r.reason = r.payload[4];
      responses.push_back (r);
      tx_source = 0;
      sim::block (1);
      return pdTRUE;
    }
  if (payload_due)
    {
      const request &q = script[next_request - 1];
      assert (rx_size == q.payload.size ());
      memcpy (rx_target, q.payload.data (), rx_size);
      payload_due = false;
      return pdTRUE;
    }
  if (next_request < script.size () && script[next_request].at <= sim::now + ticks)
    {
      const request &q = script[next_request++];
      if (q.at > sim::now)
	sim::block (q.at - sim::now);
      wlan_link_frame_header_t h;
      memset (&h, 0, sizeof (h));
      h.frame_type = q.type;
      h.sequence_no = q.sequence;
      h.payload_length = q.length;
      h.header_crc16 = wlan_link_crc16_ccitt ((const uint8_t *) &h, 12) ^ (q.corrupt ? 0x55 : 0);
      memcpy (rx_target, &h, sizeof (h));
      payload_due = ! q.payload.empty () && ! q.corrupt;
      return pdTRUE;
    }
  sim::block (ticks);
  return pdFALSE;
}

static unsigned reboots;
void reset_by_watchdog (const char *) { ++reboots; sim::block (sim::FOREVER); }

// --- the flight logger ------------------------------------------------------
static uint64_t logger_wants_at = 5000, logger_got_at = sim::FOREVER;
static void logger_task (void *)
{
  delay (logger_wants_at);
  fatfs_lock ();
  logger_got_at = sim::now;
  suspend (); // keeps it for the flight
}

// --- requests ---------------------------------------------------------------
static uint32_t crc_of (const uint8_t *data, size_t size)
{
  bytes b (data, data + size);
  b.resize ((size + 3) & ~(size_t) 3);
  return wlan_link_crc32_update (wlan_link_crc32_init (), b.data (), b.size ());
}
static void send (uint64_t at, uint8_t type, bytes payload = bytes (), uint32_t sequence = 0)
{
  uint32_t length = payload.size ();
  if (type == WLAN_FRAME_UPLOAD_CHUNK)
    {
      uint32_t crc = crc_of (payload.data (), payload.size ());
      payload.insert (payload.end (), (uint8_t *) &crc, (uint8_t *) &crc + 4);
    }
  script.push_back ({ at, type, sequence ? sequence : (type == WLAN_FRAME_UPLOAD_CHUNK ? 0 : (uint32_t) script.size () + 100), payload, length, false });
}
static bytes word (uint32_t v) { return bytes ((uint8_t *) &v, (uint8_t *) &v + 4); }
static bytes name_field (const char *name)
{
  bytes b (WLAN_LINK_MAX_FILENAME, 0);
  memcpy (b.data (), name, strlen (name));
  return b;
}
static const char *IMAGE = "larus_test.bin";
static bytes image (void) { bytes b (1000); for (unsigned i = 0; i < b.size (); ++i) b[i] = i * 7; return b; }
static void upload_begin (uint64_t at)
{
  bytes p = word (1000), n = name_field (IMAGE);
  p.insert (p.end (), n.begin (), n.end ());
  send (at, WLAN_FRAME_UPLOAD_BEGIN, p);
  send (at + 100, WLAN_FRAME_UPLOAD_CHUNK, image ());
}
static void upload_end (uint64_t at) { send (at, WLAN_FRAME_UPLOAD_END, word (crc_of (image ().data (), 1000))); }
static void polling (uint64_t from, uint64_t to) // status and microphone page, once a second
{
  for (uint64_t t = from; t < to; t += 1000)
    {
      send (t, WLAN_FRAME_STATUS_REQUEST);
      send (t + 500, WLAN_FRAME_MICROPHONE_REQUEST);
    }
}

// --- checks -----------------------------------------------------------------
static int failures;
static void check (bool ok, const char *what)
{
  printf ("  %s %s\n", ok ? "ok    " : "FAILED", what);
  failures += ! ok;
}
static bool all_answered (void)
{
  unsigned expected = 0;
  for (const request &q : script)
    expected += ! q.corrupt;
  return responses.size () == expected;
}
static void takeoff (void *) { delay (1500); host_airborne = true; }

int main (int argc, char **argv)
{
  std::string s = argc > 1 ? argv[1] : "";
  bool take_off = false;
  uint64_t end = 20000;

  if (s == "upload")
    upload_begin (1000), upload_end (2000);
  else if (s == "takeoff_during_upload")
    upload_begin (1000), upload_end (2000), take_off = true, logger_wants_at = 1500;
  else if (s == "upload_sync_error")
    upload_begin (1000), upload_end (2000), sync_fails = true;
  else if (s == "download")
    {
      for (unsigned i = 0; i < 6000; ++i)
	files["logger/a.lrsx"].push_back (i * 11);
      send (1000, WLAN_FRAME_DOWNLOAD_BEGIN, name_field ("a.lrsx"));
      send (1100, WLAN_FRAME_DOWNLOAD_CHUNK_REQUEST, word (0));
      send (1200, WLAN_FRAME_DOWNLOAD_CHUNK_REQUEST, word (1));
      send (1300, WLAN_FRAME_DOWNLOAD_END);
    }
  else if (s == "empty_file_download")
    {
      files["logger/empty.lrsx"];
      send (1001, WLAN_FRAME_DOWNLOAD_BEGIN, name_field ("empty.lrsx"));
      send (1005, WLAN_FRAME_DOWNLOAD_END);
      send (3000, WLAN_FRAME_STATUS_REQUEST);
    }
  else if (s == "download_begin_repeated")
    {
      files["logger/a.lrsx"] = image ();
      send (1001, WLAN_FRAME_DOWNLOAD_BEGIN, name_field ("a.lrsx"));
      send (1005, WLAN_FRAME_DOWNLOAD_BEGIN, name_field ("a.lrsx"));
      send (3000, WLAN_FRAME_DOWNLOAD_CHUNK_REQUEST, word (0));
      send (3100, WLAN_FRAME_DOWNLOAD_END);
    }
  else if (s == "abandoned_upload_with_polling")
    {
      upload_begin (1000); // then the phone is gone, the web server keeps polling
      polling (2000, 90000);
      end = 90000;
    }
  else if (s == "abandoned_download_with_polling")
    {
      files["logger/a.lrsx"] = image ();
      send (1000, WLAN_FRAME_DOWNLOAD_BEGIN, name_field ("a.lrsx"));
      polling (2000, 90000);
      end = 90000;
    }
  else if (s == "broken_header")
    {
      send (1000, WLAN_FRAME_STATUS_REQUEST);
      script.back ().corrupt = true;
      send (2000, WLAN_FRAME_STATUS_REQUEST);
    }
  else if (s == "format_in_flight")
    {
      upload_begin (1000), take_off = true, logger_wants_at = 1500;
      send (2000, WLAN_FRAME_FORMAT_REQUEST, word (WLAN_LINK_FORMAT_CONFIRMATION_TOKEN));
    }
  else if (s == "format_paused_stuck_airborne")
    {
      logging_paused_by_user = true, host_airborne = true, logger_wants_at = 1000000;
      upload_begin (1000); // abandoned
      send (2000, WLAN_FRAME_FORMAT_REQUEST, word (WLAN_LINK_FORMAT_CONFIRMATION_TOKEN));
    }
  // a delete was refused before as well (card busy), here only the reason matters
  else if (s == "delete_in_flight")
    {
      files["logger/a.lrsx"] = image ();
      send (1000, WLAN_FRAME_DOWNLOAD_BEGIN, name_field ("a.lrsx"));
      take_off = true, logger_wants_at = 1500;
      send (2000, WLAN_FRAME_DELETE_REQUEST, name_field ("a.lrsx"));
    }
  else if (s == "delete_logger_directory")
    send (1000, WLAN_FRAME_ROOT_DELETE_REQUEST, name_field ("logger"));
  else
    return 2;

  sim::add (handler_task);
  sim::add (prefetch_task);
  sim::add (logger_task);
  if (take_off)
    sim::add (takeoff);
  sim::run (end);

  if (s == "upload")
    {
      check (all_answered () && responses.back ().type == WLAN_FRAME_ACK, "upload acknowledged");
      check (reboots == 1 && files[IMAGE] == image (), "image stored, restart for the update");
    }
  else if (s == "takeoff_during_upload")
    {
      check (reboots == 0, "no restart in flight");
      check (all_answered () && responses.back ().type == WLAN_FRAME_NACK
	     && responses.back ().reason == WLAN_NACK_LOGGING_ACTIVE, "upload end refused");
      check (logger_got_at < 3000, "logger gets the SD card");
    }
  else if (s == "format_paused_stuck_airborne")
    check (all_answered () && responses.back ().type == WLAN_FRAME_ACK, "format accepted while logging is stopped");
  else if (s == "format_in_flight" || s == "delete_in_flight")
    {
      check (all_answered () && responses.back ().type == WLAN_FRAME_NACK
	     && responses.back ().reason == WLAN_NACK_LOGGING_ACTIVE, "refused: took off during the transfer");
      if (s == "delete_in_flight")
	check (files.count ("logger/a.lrsx") == 1, "file still there");
    }
  else if (s == "upload_sync_error")
    {
      check (reboots == 0, "no restart with an image that is not on the card");
      check (all_answered () && responses.back ().type == WLAN_FRAME_NACK, "upload end refused");
    }
  else if (s == "download")
    {
      bytes got;
      for (unsigned i = 1; i <= 2 && i < responses.size (); ++i)
	if (responses[i].payload.size () > 8)
	  got.insert (got.end (), responses[i].payload.begin () + 8, responses[i].payload.end ());
      check (all_answered () && got == files["logger/a.lrsx"], "file transferred");
      check (logger_got_at == 5000, "logger gets the SD card");
    }
  else if (s == "empty_file_download" || s == "download_begin_repeated")
    {
      check (all_answered (), "every request answered, the link task does not hang");
      check (logger_got_at == 5000, "logger gets the SD card");
    }
  else if (s.compare (0, 9, "abandoned") == 0)
    {
      printf ("  logger got the SD card at %lld ms\n", logger_got_at == sim::FOREVER ? -1ll : (long long) logger_got_at);
      check (logger_got_at < 40000, "abandoned session releases the SD card");
    }
  else if (s == "broken_header")
    check (responses.size () == 1 && responses[0].to_request == script[1].sequence, "no answer to the broken header, next request served");
  else
    {
      check (directories.count ("logger") == 1, "directory logger still there");
      check (responses.size () == 1 && responses[0].type == WLAN_FRAME_NACK, "request refused");
    }
  printf ("%s: %s\n", s.c_str (), failures ? "FAILED" : "ok");
  return failures != 0;
}

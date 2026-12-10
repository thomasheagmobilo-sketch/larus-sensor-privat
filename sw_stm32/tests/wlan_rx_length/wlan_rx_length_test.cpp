// Host test for wlan_link_rx_length() (Communication/wlan_link_handler.h):
// the payload length from a request header (checked by its CRC16, but
// written by the ESP32) must never let a frame through whose payload plus
// trailing CRC32 doesn't fit into rx_payload_buffer. Before, the sum was
// formed first: payload_length 0xfffffffc + 4 wrapped around to 0, the
// frame was accepted without receiving a payload, and handle_upload_chunk()
// / handle_can_exchange() then read about 4 GB behind the buffer.

#include <stdio.h>
#include "wlan_link_handler.h"
#include "wlan_link_protocol.h" // WLAN_LINK_CHUNK_SIZE

static const uint32_t BUFFER = WLAN_LINK_CHUNK_SIZE + 4u; // rx_payload_buffer
static int failures;

static void expect (uint32_t payload_length, uint32_t trailer, bool fits, uint32_t bytes = 0)
{
  uint32_t received = 0xdeadbeef;
  bool result = wlan_link_rx_length (payload_length, trailer, BUFFER, received);
  bool ok = (result == fits) && (! fits || received == bytes);
  printf ("%s payload_length 0x%08x + %u: %s", ok ? "  ok  " : "  FAIL", payload_length, trailer,
	  result ? "accepted" : "rejected");
  if (result)
    printf (", %u bytes", received);
  printf ("\n");
  if (! ok)
    ++failures;
}

int main (void)
{
  expect (0, 0, true, 0);                          // e.g. STATUS_REQUEST
  expect (0, 4, true, 4);                          // empty CAN_EXCHANGE
  expect (WLAN_LINK_CHUNK_SIZE, 4, true, BUFFER);  // full UPLOAD_CHUNK
  expect (BUFFER, 0, true, BUFFER);
  expect (WLAN_LINK_CHUNK_SIZE + 1, 4, false);
  expect (BUFFER + 1, 0, false);
  expect (0xfffffffcu, 4, false);                  // wrapped to 0 before
  expect (0xfffffffdu, 4, false);                  // wrapped to 1 before
  expect (0xffffffffu, 4, false);
  expect (0xffffffffu, 0, false);
  expect (0, BUFFER + 1, false);
  // fixed size requests: nothing shorter or longer reaches a handler
  const struct { uint8_t type; uint32_t size; } fixed[] =
    { { WLAN_FRAME_UPLOAD_BEGIN, 52 }, { WLAN_FRAME_UPLOAD_END, 4 }, { WLAN_FRAME_DELETE_REQUEST, 48 },
      { WLAN_FRAME_ROOT_DELETE_REQUEST, 48 }, { WLAN_FRAME_DOWNLOAD_BEGIN, 48 },
      { WLAN_FRAME_ROOT_DOWNLOAD_BEGIN, 48 }, { WLAN_FRAME_LIST_REQUEST, 4 },
      { WLAN_FRAME_ROOT_LIST_REQUEST, 4 }, { WLAN_FRAME_DOWNLOAD_CHUNK_REQUEST, 4 },
      { WLAN_FRAME_FORMAT_REQUEST, 4 } };
  for (const auto &f : fixed)
    if (! wlan_link_request_length_ok (f.type, f.size) || wlan_link_request_length_ok (f.type, 0)
	|| wlan_link_request_length_ok (f.type, f.size - 1) || wlan_link_request_length_ok (f.type, f.size + 1))
      {
	printf ("  FAIL length check of frame type 0x%02x\n", f.type);
	++failures;
      }
  if (! wlan_link_request_length_ok (WLAN_FRAME_STATUS_REQUEST, 0))
    ++failures;

  return failures ? 1 : 0;
}

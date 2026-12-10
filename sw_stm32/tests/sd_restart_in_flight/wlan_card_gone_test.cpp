// A WLAN request has seen the card and waits for the SD lock; the holder takes
// the card away (pulled, or set up anew) before releasing it: the request must
// be refused (00e1a6f). Simulation and requests of tests/wlan_link.
#define main wlan_link_test_main
#include "wlan_link_test.cpp"
#undef main

static void card_task (void *)
{
  delay (990);
  fatfs_lock ();
  delay (15); // the request arrives at 1000 ms and waits for the lock
  sd_card_mounted = false;
  fatfs_unlock ();
}

int main (int argc, char **argv)
{
  std::string s = argc > 1 ? argv[1] : "";
  files["logger/a.lrsx"] = image ();
  if (s == "list_card_gone")
    send (1000, WLAN_FRAME_LIST_REQUEST, bytes (sizeof (wlan_link_list_request_payload_t), 0));
  else if (s == "download_card_gone")
    send (1000, WLAN_FRAME_DOWNLOAD_BEGIN, name_field ("a.lrsx"));
  else if (s == "upload_card_gone")
    {
      bytes p = word (1000), n = name_field (IMAGE);
      p.insert (p.end (), n.begin (), n.end ());
      send (1000, WLAN_FRAME_UPLOAD_BEGIN, p);
    }
  else if (s == "delete_card_gone")
    send (1000, WLAN_FRAME_DELETE_REQUEST, name_field ("a.lrsx"));
  else if (s == "format_card_gone")
    send (1000, WLAN_FRAME_FORMAT_REQUEST, word (WLAN_LINK_FORMAT_CONFIRMATION_TOKEN));
  else
    return 2;

  sim::add (handler_task);
  sim::add (prefetch_task);
  sim::add (card_task);
  sim::run (4000);

  check (responses.size () == 1 && responses[0].type == WLAN_FRAME_NACK
	 && responses[0].reason == WLAN_NACK_SD_CARD_BUSY, "request refused: card busy");
  check (files.size () == 1 && files.count ("logger/a.lrsx"), "nothing changed on the card");
  printf ("%s: %s\n", s.c_str (), failures ? "FAILED" : "ok");
  return failures != 0;
}

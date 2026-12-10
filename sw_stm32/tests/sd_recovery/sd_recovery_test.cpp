// A failed read command must not leave the receive DMA running (every later
// read would fail), a failed write command must not leave the card waiting for
// data, and a transfer which did not complete must not stay active on the
// caller's buffer. Other transfers must not be touched. Unaligned buffers go
// through the sector by sector path and must reach the card unchanged.
//
// Card and DMA model, after the HAL sources:
// - HAL_DMA_Start_IT() needs a ready stream, HAL_DMA_Abort() a busy one.
// - A card which accepted a read command is "sending", a write command
//   "receiving", until the data is through or CMD12 arrives. CMD12 in
//   "transfer" state is an illegal command.
// - The write DMA reads the buffer when the transfer completes. The HAL passes
//   addresses as uint32_t, therefore the test is not position independent.
#include <stdio.h>
#include <string.h>
#include <deque>

extern "C" {
#include "ff_gen_drv.h"
#include "bsp_driver_sd.h"
#include "sd_diskio.h"
void __real_BSP_SD_AbortUnfinished (void) __attribute__ ((weak)); // absent in old trees
HAL_StatusTypeDef __real_HAL_SD_Abort (SD_HandleTypeDef *);
}

enum answer_t { ACCEPTED, REJECTED /* card obeys, response bad */, NO_ANSWER };
enum outcome_t { DONE, SILENT, DATA_ERROR, DONE_CARD_BUSY };

static SDIO_TypeDef sdio;
static DMA_HandleTypeDef rx, tx;
extern "C" { SD_HandleTypeDef hsd; }

static uint32_t card = HAL_SD_CARD_TRANSFER, response, tick;
static std::deque<answer_t> answers;    // to the data commands, then ACCEPTED
static bool block_length_fails;
static std::deque<outcome_t> outcomes;  // of the started transfers, then DONE
static bool in_flight;                  // data command accepted by the HAL
static bool single_unwanted;            // card sends one block nobody takes
static std::deque<uint32_t> messages;
static unsigned stops, illegal_stops, dma_aborts, unfinished_calls, sd_aborts, data_commands;
static uint8_t medium[128][BLOCKSIZE];  // the card content
static uint32_t block;                  // of the last data command
static uint32_t tx_source, tx_bytes;    // of the last transmit DMA
static unsigned misaligned;             // DMA memory addresses
static bool locked;
static unsigned lost_status;             // answers to status queries

static uint32_t command (bool read, bool multiple, uint32_t address)
{
  ++data_commands;
  block = address;
  answer_t a = ACCEPTED;
  if (! answers.empty ()) { a = answers.front (); answers.pop_front (); }
  if (card != HAL_SD_CARD_TRANSFER) return HAL_SD_ERROR_ILLEGAL_CMD;
  if (a == NO_ANSWER) return HAL_SD_ERROR_CMD_RSP_TIMEOUT;
  card = read ? HAL_SD_CARD_SENDING : HAL_SD_CARD_RECEIVING;
  if (a == ACCEPTED) { in_flight = true; return HAL_SD_ERROR_NONE; }
  single_unwanted = read && ! multiple;
  return HAL_SD_ERROR_CMD_CRC_FAIL;
}

// what the interrupts do while the driver waits for its message
static void interrupts (void)
{
  if (! in_flight) return;
  in_flight = false;
  outcome_t o = DONE;
  if (! outcomes.empty ()) { o = outcomes.front (); outcomes.pop_front (); }
  if (o == SILENT) return;
  bool read = hsd.Context & (SD_CONTEXT_READ_SINGLE_BLOCK | SD_CONTEXT_READ_MULTIPLE_BLOCK);
  bool multiple = hsd.Context & (SD_CONTEXT_READ_MULTIPLE_BLOCK | SD_CONTEXT_WRITE_MULTIPLE_BLOCK);
  DMA_HandleTypeDef *dma = read ? &rx : &tx;
  if (o == DATA_ERROR)
    {
      sdio.STA |= SDIO_FLAG_DCRCFAIL;
      HAL_SD_IRQHandler (&hsd);                 // CMD12, HAL_DMA_Abort_IT
      if (dma->State == HAL_DMA_STATE_ABORT)
        {
          dma->State = HAL_DMA_STATE_READY;     // stream disabled interrupt
          dma->XferAbortCallback (dma);
        }
      return;
    }
  dma->State = HAL_DMA_STATE_READY;             // as HAL_DMA_IRQHandler
  if (! read && block * BLOCKSIZE + tx_bytes <= sizeof (medium))
    memcpy (medium[block], (const void *) (uintptr_t) tx_source, tx_bytes);
  if (! multiple) card = HAL_SD_CARD_TRANSFER;  // before CMD12 of the others
  dma->XferCpltCallback (dma);
  if (! read)
    {
      sdio.STA |= SDIO_FLAG_DATAEND;
      HAL_SD_IRQHandler (&hsd);
    }
  if (o == DONE_CARD_BUSY) card = HAL_SD_CARD_PROGRAMMING;
}

extern "C" {

HAL_StatusTypeDef HAL_DMA_Start_IT (DMA_HandleTypeDef *h, uint32_t source,
    uint32_t destination, uint32_t words)
{
  if (h->State != HAL_DMA_STATE_READY) return HAL_BUSY;
  if ((h == &tx ? source : destination) & 3) ++misaligned;
  if (h == &tx) { tx_source = source; tx_bytes = 4 * words; }
  h->State = HAL_DMA_STATE_BUSY;
  return HAL_OK;
}
HAL_StatusTypeDef HAL_DMA_Abort (DMA_HandleTypeDef *h)
{
  if (h->State != HAL_DMA_STATE_BUSY) return HAL_ERROR;
  ++dma_aborts;
  h->State = HAL_DMA_STATE_READY;
  return HAL_OK;
}
HAL_StatusTypeDef HAL_DMA_Abort_IT (DMA_HandleTypeDef *h)
{
  if (h->State != HAL_DMA_STATE_BUSY) return HAL_ERROR;
  h->State = HAL_DMA_STATE_ABORT;
  return HAL_OK;
}
uint32_t HAL_DMA_GetError (DMA_HandleTypeDef *h) { return h->ErrorCode; }

HAL_StatusTypeDef SDIO_ConfigData (SDIO_TypeDef *s, SDIO_DataInitTypeDef *)
{
  s->DCTRL |= SDIO_DCTRL_DTEN;
  return HAL_OK;
}
uint32_t SDIO_GetResponse (SDIO_TypeDef *, uint32_t) { return response; }
uint32_t SDMMC_CmdBlockLength (SDIO_TypeDef *, uint32_t)
{
  bool fail = block_length_fails;
  block_length_fails = false;
  return fail ? HAL_SD_ERROR_CMD_CRC_FAIL : HAL_SD_ERROR_NONE;
}
uint32_t SDMMC_CmdReadSingleBlock (SDIO_TypeDef *, uint32_t a) { return command (true, false, a); }
uint32_t SDMMC_CmdReadMultiBlock (SDIO_TypeDef *, uint32_t a) { return command (true, true, a); }
uint32_t SDMMC_CmdWriteSingleBlock (SDIO_TypeDef *, uint32_t a) { return command (false, false, a); }
uint32_t SDMMC_CmdWriteMultiBlock (SDIO_TypeDef *, uint32_t a) { return command (false, true, a); }
uint32_t SDMMC_CmdStopTransfer (SDIO_TypeDef *)
{
  ++stops;
  if (card != HAL_SD_CARD_SENDING && card != HAL_SD_CARD_RECEIVING)
    {
      ++illegal_stops;
      return HAL_SD_ERROR_ILLEGAL_CMD;
    }
  card = HAL_SD_CARD_TRANSFER;
  single_unwanted = false;
  return HAL_SD_ERROR_NONE;
}
uint32_t SDMMC_CmdSendStatus (SDIO_TypeDef *, uint32_t)
{
  if (lost_status && stops == 0 && data_commands) { --lost_status; return HAL_SD_ERROR_CMD_CRC_FAIL; }
  response = card << 9;
  return HAL_SD_ERROR_NONE;
}

void __wrap_BSP_SD_AbortUnfinished (void)
{
  ++unfinished_calls;
  if (__real_BSP_SD_AbortUnfinished) __real_BSP_SD_AbortUnfinished ();
}
HAL_StatusTypeDef __wrap_HAL_SD_Abort (SD_HandleTypeDef *h)
{
  ++sd_aborts;
  return __real_HAL_SD_Abort (h);
}

int xTaskGetSchedulerState (void) { return taskSCHEDULER_RUNNING; }
void vTaskSuspendAll (void) { locked = true; }
int xTaskResumeAll (void) { locked = false; return 0; }
void vTaskDelay (uint32_t ticks)
{
  tick += ticks;
  if (single_unwanted) { single_unwanted = false; card = HAL_SD_CARD_TRANSFER; }
}
uint32_t osKernelSysTick (void) { return tick; }
int32_t osKernelRunning (void) { return 1; }
osMessageQId osMessageCreate (const int *, void *) { return &messages; }
osStatus osMessagePut (osMessageQId, uint32_t message, uint32_t)
{
  messages.push_back (message);
  return osOK;
}
osEvent osMessageGet (osMessageQId, uint32_t timeout)
{
  osEvent e = { osOK, { 0 } };
  if (messages.empty () && timeout) interrupts ();
  if (messages.empty ())
    {
      tick += timeout;
      if (timeout) e.status = osEventTimeout;
      return e;
    }
  e.status = osEventMessage;
  e.value.v = messages.front ();
  messages.pop_front ();
  return e;
}

uint8_t BSP_PlatformIsDetected (void) { return 1; }
HAL_StatusTypeDef HAL_SD_Init (SD_HandleTypeDef *h) { h->State = HAL_SD_STATE_READY; return HAL_OK; }
HAL_StatusTypeDef HAL_SD_ConfigWideBusOperation (SD_HandleTypeDef *, uint32_t) { return HAL_OK; }
HAL_StatusTypeDef HAL_SD_ReadBlocks (SD_HandleTypeDef *, uint8_t *, uint32_t, uint32_t, uint32_t) { return HAL_ERROR; }
HAL_StatusTypeDef HAL_SD_WriteBlocks (SD_HandleTypeDef *, uint8_t *, uint32_t, uint32_t, uint32_t) { return HAL_ERROR; }
HAL_StatusTypeDef HAL_SD_Erase (SD_HandleTypeDef *, uint32_t, uint32_t) { return HAL_ERROR; }
HAL_StatusTypeDef HAL_SD_GetCardInfo (SD_HandleTypeDef *, HAL_SD_CardInfoTypeDef *) { return HAL_OK; }
}

static unsigned failures;
#define CHECK(c) do { if (! (c)) { ++failures; printf ("line %d: %s\n", __LINE__, #c); } } while (0)

__attribute__ ((aligned (4))) static uint8_t buffer[4 * BLOCKSIZE + 3];

static DRESULT read (unsigned blocks, unsigned offset = 0)
{
  return SD_Driver.disk_read (0, buffer + offset, 100, blocks);
}
static DRESULT write (unsigned blocks, unsigned offset = 0)
{
  return SD_Driver.disk_write (0, buffer + offset, 100, blocks);
}

static bool all_idle (void)
{
  return hsd.State == HAL_SD_STATE_READY && rx.State == HAL_DMA_STATE_READY
      && tx.State == HAL_DMA_STATE_READY && card == HAL_SD_CARD_TRANSFER && ! locked;
}

static void check_next_transfers_work (void)
{
  CHECK (read (4) == RES_OK);
  CHECK (read (1) == RES_OK);
  CHECK (write (4) == RES_OK);
  CHECK (all_idle ());
}

// read command fails inside BSP_SD_ReadBlocks_DMA()
static void failed_command (unsigned blocks, unsigned expected_stops)
{
  CHECK (BSP_SD_ReadBlocks_DMA ((uint32_t *) buffer, 100, blocks) == MSD_ERROR);
  CHECK (rx.State == HAL_DMA_STATE_READY);      // not writing into the buffer
  CHECK (hsd.State == HAL_SD_STATE_READY);
  CHECK (sdio.DCTRL == 0);
  CHECK ((sdio.MASK & (SDIO_IT_DCRCFAIL | SDIO_IT_DTIMEOUT | SDIO_IT_RXOVERR | SDIO_IT_DATAEND)) == 0);
  CHECK ((sdio.STA & SDIO_STATIC_DATA_FLAGS) == 0);
  CHECK (stops == expected_stops);
  CHECK (illegal_stops == 0);
  CHECK (! locked);
  check_next_transfers_work ();
}

// write blocks 10.. from a buffer with this offset and look at the card
static void check_written (unsigned blocks, unsigned offset)
{
  for (unsigned i = 0; i < sizeof (buffer); ++i)
    buffer[i] = (uint8_t) (i * 7 + i / 251 + offset + blocks);
  memset (medium, 0xee, sizeof (medium));
  unsigned before = data_commands;
  CHECK (SD_Driver.disk_write (0, buffer + offset, 10, blocks) == RES_OK);
  CHECK (data_commands - before == (offset ? blocks : 1));
  CHECK (! memcmp (medium[10], buffer + offset, blocks * BLOCKSIZE));
  CHECK (medium[9][BLOCKSIZE - 1] == 0xee && medium[10 + blocks][0] == 0xee);
  CHECK (misaligned == 0);
  CHECK (all_idle ());
}

// write command fails inside BSP_SD_WriteBlocks_DMA()
static void failed_write_command (unsigned blocks, unsigned expected_stops)
{
  CHECK (BSP_SD_WriteBlocks_DMA ((uint32_t *) buffer, 100, blocks) == MSD_ERROR);
  CHECK (card == HAL_SD_CARD_TRANSFER);         // not waiting for data
  CHECK (hsd.State == HAL_SD_STATE_READY && tx.State == HAL_DMA_STATE_READY);
  CHECK ((sdio.MASK & (SDIO_IT_DCRCFAIL | SDIO_IT_DTIMEOUT | SDIO_IT_TXUNDERR | SDIO_IT_DATAEND)) == 0);
  CHECK (stops == expected_stops);
  CHECK (illegal_stops == 0);
  check_next_transfers_work ();
}

// a transfer which the driver started never completes
static void unfinished (bool reading, unsigned offset, unsigned blocks, unsigned completed_before)
{
  for (unsigned i = 0; i < completed_before; ++i) outcomes.push_back (DONE);
  outcomes.push_back (SILENT);
  CHECK ((reading ? read (blocks, offset) : write (blocks, offset)) == RES_ERROR);
  CHECK (unfinished_calls == 1);
  CHECK (sd_aborts == 1);
  CHECK (all_idle ());                          // DMA stopped, card too
  CHECK (illegal_stops == 0);
  check_next_transfers_work ();
  CHECK (unfinished_calls == 1);
}

int main (int argc, char **argv)
{
  const char *which = argc > 1 ? argv[1] : "normal";
  auto is = [which] (const char *name) { return ! strcmp (which, name); };

  sdio.STA = 0;
  hsd.Instance = &sdio;
  hsd.hdmarx = &rx;
  hsd.hdmatx = &tx;
  rx.Parent = tx.Parent = &hsd;
  rx.State = tx.State = HAL_DMA_STATE_READY;
  hsd.SdCard.CardType = CARD_SDHC_SDXC;
  hsd.SdCard.LogBlockNbr = 1000;
  if ((uintptr_t) buffer >> 32) { puts ("buffer address above 4 GB"); return 1; }
  if (SD_Driver.disk_initialize (0) != 0) { puts ("init failed"); return 1; }

  if (is ("normal"))
    {
      for (unsigned offset = 0; offset < 2; ++offset)
        for (unsigned blocks = 1; blocks <= 4; blocks += 3)
          {
            CHECK (read (blocks, offset) == RES_OK);
            CHECK (write (blocks, offset) == RES_OK);
          }
      CHECK (all_idle ());
      CHECK (stops == 2);                       // the aligned 4 block read and write
      CHECK (illegal_stops == 0 && dma_aborts == 0 && sd_aborts == 0 && unfinished_calls == 0);
      check_written (4, 0);
    }
  else if (is ("unaligned_write"))
    {
      for (unsigned offset = 1; offset < 4; ++offset)
        {
          check_written (1, offset);
          check_written (4, offset);
        }
      CHECK (stops == 0 && sd_aborts == 0 && unfinished_calls == 0);
    }
  else if (is ("write_rejected_multi"))
    {
      answers = { REJECTED };
      failed_write_command (4, 1);
    }
  else if (is ("write_rejected_single"))
    { // other than a read, one block does not end by itself
      answers = { REJECTED };
      failed_write_command (1, 1);
    }
  else if (is ("write_rejected_status_lost"))
    {
      answers = { REJECTED };
      lost_status = 1;
      CHECK (write (4) == RES_OK);
      CHECK (lost_status == 0 && illegal_stops == 0 && all_idle ());
      CHECK (tick < 30000);
    }
  else if (is ("write_rejected_diskio"))
    {
      for (unsigned offset = 0; offset < 2; ++offset)
        {
          // aligned: one more try, so a single rejection stays invisible
          answers = { REJECTED };
          unsigned before = stops;
          CHECK (write (4, offset) == (offset == 0 ? RES_OK : RES_ERROR));
          // one stop after the rejection, the successful retry ends with its own
          CHECK (stops == before + (offset == 0 ? 2 : 1) && illegal_stops == 0);
          if (offset == 0)
            {
              answers = { REJECTED, REJECTED };
              CHECK (write (4, offset) == RES_ERROR);
              CHECK (stops == before + 4 && illegal_stops == 0);
            }
          CHECK (unfinished_calls == 0 && sd_aborts == 0 && all_idle ());
          CHECK (read (1) == RES_OK && write (4, offset) == RES_OK);
          CHECK (tick < 30000);
        }
    }
  else if (is ("cmd_rejected_multi"))
    {
      answers = { REJECTED };
      failed_command (4, 1);
    }
  else if (is ("cmd_rejected_single"))
    {
      answers = { REJECTED };                   // card "sending" at that moment
      failed_command (1, 0);
    }
  else if (is ("cmd_no_answer"))
    {
      answers = { NO_ANSWER };
      failed_command (4, 0);
    }
  else if (is ("block_length_failed"))
    {
      block_length_fails = true;
      failed_command (4, 0);
    }
  else if (is ("stream_left_busy"))
    {
      rx.State = HAL_DMA_STATE_BUSY;            // HAL_DMA_Start_IT() fails
      failed_command (4, 0);
    }
  else if (is ("other_transfer_active"))
    {
      CHECK (BSP_SD_ReadBlocks_DMA ((uint32_t *) buffer, 100, 4) == MSD_OK);
      uint32_t dctrl = sdio.DCTRL, mask = sdio.MASK;
      CHECK (BSP_SD_ReadBlocks_DMA ((uint32_t *) buffer, 200, 4) == MSD_ERROR); // HAL_BUSY
      CHECK (hsd.State == HAL_SD_STATE_BUSY && rx.State == HAL_DMA_STATE_BUSY);
      CHECK (sdio.DCTRL == dctrl && sdio.MASK == mask);
      CHECK (dma_aborts == 0 && stops == 0);
      // the same through the file system driver, which did not start anything
      card = HAL_SD_CARD_TRANSFER;              // else it waits for the card
      CHECK (read (4) == RES_ERROR);
      CHECK (write (4) == RES_ERROR);
      CHECK (unfinished_calls == 0 && sd_aborts == 0 && dma_aborts == 0);
      CHECK (hsd.State == HAL_SD_STATE_BUSY && rx.State == HAL_DMA_STATE_BUSY);
      // an active write: the card is receiving and must not be stopped
      __real_HAL_SD_Abort (&hsd);
      card = HAL_SD_CARD_TRANSFER;
      stops = dma_aborts = 0;
      CHECK (BSP_SD_WriteBlocks_DMA ((uint32_t *) buffer, 100, 4) == MSD_OK);
      dctrl = sdio.DCTRL, mask = sdio.MASK;
      CHECK (BSP_SD_WriteBlocks_DMA ((uint32_t *) buffer, 200, 4) == MSD_ERROR); // HAL_BUSY
      CHECK (card == HAL_SD_CARD_RECEIVING && stops == 0 && dma_aborts == 0);
      CHECK (hsd.State == HAL_SD_STATE_BUSY && tx.State == HAL_DMA_STATE_BUSY);
      CHECK (sdio.DCTRL == dctrl && sdio.MASK == mask);
    }
  else if (is ("read_timeout"))
    unfinished (true, 0, 4, 0);
  else if (is ("read_timeout_unaligned"))
    unfinished (true, 1, 4, 1);
  else if (is ("write_timeout"))
    unfinished (false, 0, 4, 0);
  else if (is ("write_timeout_unaligned"))
    unfinished (false, 1, 4, 1);
  else if (is ("read_data_error") || is ("write_data_error"))
    { // error callback instead of a completion: the HAL has cleaned up itself
      outcomes.push_back (DATA_ERROR);
      CHECK ((is ("read_data_error") ? read (4) : write (4)) == RES_ERROR);
      CHECK (tick < 30000);                     // no waiting for the time-out
      CHECK (unfinished_calls == 1);
      CHECK (sd_aborts == 0 && stops == 1 && illegal_stops == 0);
      CHECK (all_idle ());
      check_next_transfers_work ();
    }
  else if (is ("not_started"))
    {
      for (unsigned offset = 0; offset < 2; ++offset)
        {
          answers = { NO_ANSWER };
          CHECK (read (4, offset) == RES_ERROR);
          answers = { NO_ANSWER, NO_ANSWER }; // an aligned write is tried twice
          CHECK (write (4, offset) == RES_ERROR);
          answers.clear ();
        }
      CHECK (data_commands == 5);
      CHECK (unfinished_calls == 0 && sd_aborts == 0);
      check_next_transfers_work ();
    }
  else if (is ("card_not_ready"))
    {
      card = HAL_SD_CARD_PROGRAMMING;
      CHECK (read (4) == RES_ERROR);
      CHECK (write (4) == RES_ERROR);
      CHECK (data_commands == 0 && unfinished_calls == 0 && sd_aborts == 0 && stops == 0);
    }
  else if (is ("card_stays_busy"))
    { // completion received, nothing left to abort
      outcomes.push_back (DONE_CARD_BUSY);
      CHECK (write (4) == RES_ERROR);
      CHECK (sd_aborts == 0 && stops == 1 && illegal_stops == 0);
      CHECK (hsd.State == HAL_SD_STATE_READY && tx.State == HAL_DMA_STATE_READY);
    }
  else if (is ("later_sector_not_started"))
    { // sector by sector: first sector done, second command fails
      answers = { ACCEPTED, NO_ANSWER };
      CHECK (read (4, 1) == RES_ERROR);
      CHECK (data_commands == 2);
      CHECK (sd_aborts == 0 && all_idle ());
      answers = { ACCEPTED, NO_ANSWER };
      CHECK (write (4, 1) == RES_ERROR);
      CHECK (data_commands == 4);
      CHECK (sd_aborts == 0 && all_idle ());
      check_next_transfers_work ();
    }
  else
    {
      puts ("unknown scenario");
      return 1;
    }

  printf ("%s: %s\n", which, failures ? "FAILED" : "passed");
  return failures != 0;
}

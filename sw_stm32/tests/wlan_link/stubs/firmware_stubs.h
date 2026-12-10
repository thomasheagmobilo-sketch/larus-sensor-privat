// the parts of the firmware that wlan_link_handler.cpp uses
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <assert.h>
#include "sim.h"

#define COMMON
#define ROM const
#define __ALIGNED(x) __attribute__ ((aligned (x)))
#define ASSERT(x) assert (x)

// FreeRTOS
typedef uint32_t TickType_t;
typedef long BaseType_t;
typedef uint32_t StackType_t;
#define pdTRUE 1
#define pdFALSE 0
#define pdMS_TO_TICKS(x) (x)
#define INFINITE_WAIT 0xffffffffu
#define COMMON_BLOCK 0
#define COMMON_SIZE 0
#define portMPU_REGION_READ_WRITE 0
#define WLAN_LINK_PRIORITY 4
struct TaskParameters_t
{
  void (*code) (void *); const char *name; unsigned stack; void *parameter; unsigned priority; void *buffer;
  struct { const void *base; unsigned long size; unsigned flags; } regions[3];
};
void host_register_task (const char *name, void (*code) (void *));
struct RestrictedTask { RestrictedTask (const TaskParameters_t &p) { host_register_task (p.name, p.code); } };
inline void delay (unsigned ticks) { sim::block (ticks); }
inline void suspend (void) { sim::block (sim::FOREVER); }
inline TickType_t xTaskGetTickCount (void) { return (TickType_t) sim::now; }

// binary semaphores and mutexes with real blocking
struct Semaphore;
inline Semaphore *host_waiting[8]; // per task: what it waits for
struct Semaphore
{
  unsigned max, count;
  Semaphore (unsigned m = 1, unsigned i = 0, char * = 0) : max (m), count (i) {}
  bool signal (void) { if (count >= max) return false; ++count; return true; }
  void signal_from_ISR (void) { signal (); }
  static bool available (void) { return host_waiting[sim::current] && host_waiting[sim::current]->count; }
  static bool poll (void);
  bool wait (unsigned ticks = INFINITE_WAIT);
};
// the scheduler asks on behalf of every task, not only the current one
template <int N> bool host_ready (void) { return host_waiting[N] && host_waiting[N]->count; }
inline bool Semaphore::wait (unsigned ticks)
{
  if (! count && ticks)
    {
      static bool (*const ready[4]) (void) = { host_ready<0>, host_ready<1>, host_ready<2>, host_ready<3> };
      unsigned me = sim::current;
      host_waiting[me] = this;
      sim::block (ticks == INFINITE_WAIT ? sim::FOREVER : ticks, ready[me]);
      host_waiting[me] = 0;
    }
  if (! count)
    return false;
  --count;
  return true;
}
struct Mutex
{
  Semaphore s;
  Mutex (char * = 0) : s (1, 1) {}
  bool lock (unsigned ticks = INFINITE_WAIT) { return s.wait (ticks); }
  void unlock (void) { s.signal (); }
};

// task notifications: the SPI transfers, driven by the simulated ESP32
BaseType_t xTaskNotifyWait (uint32_t, uint32_t, uint32_t *value, TickType_t ticks);
inline void xTaskNotifyStateClear (void *) {}
#define WLAN_LINK_SPI2_NOTIFY_FULL_COMPLETE 1
#define WLAN_LINK_SPI2_NOTIFY_HALF_COMPLETE 2
#define WLAN_LINK_SPI2_NOTIFY_ERROR 3

// HAL
enum HAL_StatusTypeDef { HAL_OK, HAL_ERROR };
struct SPI_InitTypeDef { int Mode, Direction, DataSize, CLKPolarity, CLKPhase, NSS, FirstBit, TIMode, CRCCalculation, CRCPolynomial, BaudRatePrescaler; };
struct SPI_HandleTypeDef { int Instance; SPI_InitTypeDef Init; int State; };
struct DMA_HandleTypeDef { int State; };
#define HAL_SPI_STATE_READY 0
#define HAL_DMA_STATE_BUSY 2
#define SPI2 2
enum { SPI_MODE_SLAVE, SPI_DIRECTION_2LINES, SPI_DATASIZE_8BIT, SPI_POLARITY_LOW, SPI_PHASE_2EDGE, SPI_NSS_SOFT,
  SPI_FIRSTBIT_MSB, SPI_TIMODE_DISABLE, SPI_CRCCALCULATION_DISABLE, SPI_BAUDRATEPRESCALER_2 };
struct GPIO_InitTypeDef { uint32_t Pin, Mode, Pull, Speed, Alternate; };
enum { GPIO_PIN_RESET, GPIO_PIN_SET };
enum { GPIO_MODE_OUTPUT_PP, GPIO_MODE_AF_PP, GPIO_MODE_IT_RISING_FALLING, GPIO_NOPULL, GPIO_PULLUP,
  GPIO_SPEED_FREQ_LOW, GPIO_SPEED_FREQ_VERY_HIGH, GPIO_AF5_SPI2 };
#define GPIOA 0
#define GPIOB 1
#define GPIO_PIN_13 0x2000
#define GPIO_PIN_14 0x4000
#define GPIO_PIN_15 0x8000
#define WLAN_LINK_READY_GPIO_Port GPIOA
#define WLAN_LINK_READY_Pin 0x0100
#define WLAN_LINK_HANDSHAKE_GPIO_Port GPIOB
#define WLAN_LINK_HANDSHAKE_Pin 0x0002
enum IRQn_Type { EXTI1_IRQn, DMA1_Stream3_IRQn, DMA1_Stream4_IRQn };
#define WLAN_LINK_CS_ISR_PRIORITY 5
#define __HAL_RCC_GPIOA_CLK_ENABLE() ((void) 0)
#define __HAL_RCC_GPIOB_CLK_ENABLE() ((void) 0)
#define __HAL_RCC_SPI2_FORCE_RESET() ((void) 0)
#define __HAL_RCC_SPI2_RELEASE_RESET() ((void) 0)
#define __HAL_SPI_CLEAR_OVRFLAG(h) ((void) 0)
#define __HAL_SPI_CLEAR_FREFLAG(h) ((void) 0)
inline void HAL_GPIO_Init (int, GPIO_InitTypeDef *) {}
inline void HAL_GPIO_WritePin (int, uint16_t, int) {}
inline int HAL_GPIO_ReadPin (int, uint16_t) { return GPIO_PIN_SET; } // chip select released
inline void HAL_GPIO_EXTI_IRQHandler (uint16_t) {}
inline void HAL_NVIC_SetPriority (IRQn_Type, int, int) {}
inline void HAL_NVIC_EnableIRQ (IRQn_Type) {}
inline int NVIC_GetActive (IRQn_Type) { return 0; }
inline int NVIC_GetPendingIRQ (IRQn_Type) { return 0; }
inline HAL_StatusTypeDef HAL_SPI_Init (SPI_HandleTypeDef *) { return HAL_OK; }
inline HAL_StatusTypeDef HAL_SPI_Abort (SPI_HandleTypeDef *) { return HAL_OK; }
inline HAL_StatusTypeDef HAL_DMA_Abort (DMA_HandleTypeDef *) { return HAL_OK; }
HAL_StatusTypeDef HAL_SPI_Receive_DMA (SPI_HandleTypeDef *, uint8_t *data, uint16_t size);
HAL_StatusTypeDef HAL_SPI_TransmitReceive_DMA (SPI_HandleTypeDef *, uint8_t *tx, uint8_t *rx, uint16_t size);
inline void register_SPI_usertask (SPI_HandleTypeDef *) {}
inline void notify_SPI2_task_from_ISR (int) {}
inline void Error_Handler (void) { assert (false); }
inline void acquire_privileges (void) {}
inline void drop_privileges (void) {}

// the CRC unit, used by the real wlan_link_protocol.cpp
struct host_CRC_t
{
  struct data_register
  {
    uint32_t crc;
    void operator= (uint32_t word)
    {
      crc ^= word;
      for (int bit = 0; bit < 32; ++bit)
	crc = (crc & 0x80000000u) ? (crc << 1) ^ 0x04C11DB7u : (crc << 1);
    }
    operator uint32_t () const { return crc; }
  } DR;
  struct control_register { data_register &dr; void operator= (uint32_t) { dr.crc = 0xffffffffu; } } CR { DR };
};
inline host_CRC_t host_CRC;
#define CRC (&host_CRC)
#define CRC_CR_RESET 1
#define __HAL_RCC_CRC_CLK_ENABLE() ((void) 0)

// FatFs, a card in memory (in the test)
typedef unsigned UINT;
typedef uint32_t DWORD;
typedef uint64_t FSIZE_t;
enum FRESULT { FR_OK, FR_DISK_ERR, FR_NO_FILE, FR_DENIED, FR_EXIST };
#define FA_READ 1
#define FA_WRITE 2
#define FA_CREATE_ALWAYS 8
#define AM_DIR 0x10
#define FM_ANY 7
#define _MAX_LFN 255
struct FIL { void *file; FSIZE_t pos; };
struct DIR { unsigned next; };
struct FILINFO { FSIZE_t fsize; uint16_t fdate, ftime; uint8_t fattrib; char fname[_MAX_LFN + 1]; };
struct FATFS { uint16_t csize, ssize; DWORD n_fatent; };
inline FATFS SDFatFS;
FRESULT f_open (FIL *, const char *, uint8_t);
FRESULT f_close (FIL *);
FRESULT f_read (FIL *, void *, UINT, UINT *);
FRESULT f_write (FIL *, const void *, UINT, UINT *);
FRESULT f_lseek (FIL *, FSIZE_t);
FRESULT f_sync (FIL *);
FSIZE_t f_size (FIL *);
FRESULT f_unlink (const char *);
FRESULT f_stat (const char *, FILINFO *);
inline FRESULT f_mkdir (const char *) { return FR_OK; }
inline FRESULT f_mkfs (const char *, uint8_t, DWORD, void *, UINT) { return FR_OK; }
inline FRESULT f_mount (FATFS *, const char *, uint8_t) { return FR_OK; }
inline FRESULT f_opendir (DIR *d, const char *) { d->next = 0; return FR_OK; }
inline FRESULT f_closedir (DIR *) { return FR_OK; }
inline FRESULT f_readdir (DIR *, FILINFO *i) { i->fname[0] = 0; return FR_OK; }
inline FRESULT f_getfree (const char *, DWORD *n, FATFS **fs) { *n = 1000; *fs = &SDFatFS; return FR_OK; }

// the rest of the firmware
extern bool logging_active, logging_paused_by_user, logging_force_start, logging_stopped_sd_full,
  logger_directory_created, sd_card_mounted, crashfile, host_airborne;
inline bool is_airborne (void) { return host_airborne; }
inline bool sd_card_has_room_for_logging (void) { return true; }
struct coordinates_t { uint8_t year, month, day, hour, minute, second; };
inline coordinates_t coordinates;
inline uint32_t firmware_update_retry_marker;
inline void write_reboot_report (const char *, FIL &) {}
void reset_by_watchdog (const char *reason);
#define GIT_TAG_DEC 1u
#define GIT_TAG_INFO "host"
#define MIC_BANDS 21
struct microphone_record_t { uint32_t record_count, ENL, status; float ENL_band_dBFS, broadband_dBFS, peak_dBFS, band_dBFS[MIC_BANDS]; };
inline int microphone_get_state (void) { return 0; }
inline bool microphone_get_latest (microphone_record_t &) { return false; }
inline uint32_t can_bridge_exchange (const uint8_t *, uint32_t, uint8_t *, uint32_t) { return 0; }
inline void can_bridge_check_idle (void) {}

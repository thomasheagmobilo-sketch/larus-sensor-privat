// Host model of what Drivers/Custom/candriver.cpp needs: the transmit side of
// the bxCAN (three mailboxes, RQCP/TME, interrupt enable register), the HAL
// state machine, a FreeRTOS queue that blocks in simulated time and the
// software timer. Time is simulated in microseconds, one tick is 1 ms.
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <deque>
#include <vector>

#define COMMON
#define ROM const
#define INFINITE_WAIT 0xffffffffu
#define NO_WAIT 0
#define STANDARD_ISR_PRIORITY 14
#define RUN_CAN_TESTER 0
#define DISABLE 0
#define ENABLE 1

void host_assert (const char *file, int line);
#define ASSERT(x) do { if (!(x)) host_assert (__FILE__, __LINE__); } while (0)

typedef void *QueueHandle_t;
typedef void *TimerHandle_t;
typedef uint32_t TickType_t;
typedef void (*TimerCallbackFunction_t) (TimerHandle_t);

namespace sim
{
  extern uint64_t now; // microseconds
  void advance (uint64_t us); //!< bus, interrupts and timer run meanwhile
  void interrupts (void);     //!< deliver what is pending and enabled
  extern void (*before_queue_send) (void); //!< preemption point
}

template <typename T> class Queue
{
public:
  Queue (unsigned n, const char * = 0) : length (n) {}
  bool send (const T &t, unsigned ticks = INFINITE_WAIT)
  {
    if (sim::before_queue_send)
      sim::before_queue_send ();
    // a wait of N ticks ends at the N-th tick from now, as on the target
    uint64_t end = (sim::now / 1000 + ticks) * 1000;
    while (items.size () >= length)
      {
	if (ticks == 0 || (ticks != INFINITE_WAIT && sim::now >= end))
	  return false;
	sim::advance (10);
	if (sim::now > 100000000)
	  host_assert ("queue wait for ever", 0);
      }
    items.push_back (t);
    return true;
  }
  bool send_from_ISR (const T &t) { if (items.size () >= length) return false; items.push_back (t); return true; }
  bool receive (T &t, unsigned) { return receive_from_ISR (t); }
  bool receive_from_ISR (T &t) { if (items.empty ()) return false; t = items.front (); items.pop_front (); return true; }
  bool reset (void) { items.clear (); return true; }
  QueueHandle_t get_queue (void) const { return 0; }
  std::deque<T> items;
  unsigned length;
};

class timer
{
public:
  timer (TickType_t period, TimerCallbackFunction_t callback, bool = true);
  void start_from_ISR (void);
};

// --- bxCAN ------------------------------------------------------------------
#define CAN_TSR_RQCP0 (1u << 0)
#define CAN_TSR_RQCP1 (1u << 8)
#define CAN_TSR_RQCP2 (1u << 16)
#define CAN_TSR_TME0  (1u << 26)
#define CAN_TSR_TME1  (1u << 27)
#define CAN_TSR_TME2  (1u << 28)
#define CAN_TI0R_TXRQ 1u
#define CAN_RI0R_IDE  4u
#define CAN_RF0R_FMP0 3u
#define CAN_RF0R_RFOM0 0x20u
#define CAN_MSR_ERRI_Msk 4u
#define CAN_IT_TX_MAILBOX_EMPTY 1u
#define CAN_IT_RX_FIFO0_MSG_PENDING 2u
#define CAN_IER_EWGIE (1u << 8)
#define CAN_IER_EPVIE (1u << 9)
#define CAN_IER_BOFIE (1u << 10)
#define CAN_IER_LECIE (1u << 11)
#define CAN_IER_ERRIE (1u << 15)

struct host_IER
{
  uint32_t value;
  operator uint32_t () const { return value; }
  void operator= (uint32_t v) { value = v; sim::interrupts (); }
  void operator|= (uint32_t v) { value |= v; sim::interrupts (); }
  void operator&= (uint32_t v) { value &= v; }
};

struct host_TIR
{
  uint32_t value;
  int box;
  operator uint32_t () const { return value; }
  void operator&= (uint32_t v) { value &= v; }
  void operator|= (uint32_t v); //!< TXRQ requests the transmission
};

struct host_TxMailbox { host_TIR TIR; uint32_t TDTR, TDLR, TDHR; };
struct host_RxMailbox { uint32_t RIR, RDTR, RDLR, RDHR; };

struct CAN_TypeDef
{
  uint32_t TSR, MSR, RF0R;
  host_IER IER;
  host_TxMailbox sTxMailBox[3];
  host_RxMailbox sFIFOMailBox[1];
};
extern CAN_TypeDef host_CAN1;
#define CAN1 (&host_CAN1)

// --- HAL --------------------------------------------------------------------
typedef enum { HAL_OK = 0, HAL_ERROR = 1 } HAL_StatusTypeDef;
struct CAN_InitTypeDef
{
  int TimeTriggeredMode, AutoBusOff, AutoWakeUp, AutoRetransmission, ReceiveFifoLocked,
      TransmitFifoPriority, Mode, SyncJumpWidth, TimeSeg1, TimeSeg2, Prescaler;
};
typedef struct { CAN_TypeDef *Instance; CAN_InitTypeDef Init; int State; } CAN_HandleTypeDef;
struct CAN_FilterTypeDef
{
  int FilterBank, FilterMode, FilterScale, FilterIdHigh, FilterIdLow, FilterMaskIdHigh,
      FilterMaskIdLow, FilterFIFOAssignment, FilterActivation, SlaveStartFilterBank;
};
struct GPIO_InitTypeDef { int Pin, Mode, Speed, Pull, Alternate; };
#define CAN_MODE_NORMAL 0
#define CAN_SJW_1TQ 0
#define CAN_BS1_4TQ 0
#define CAN_BS2_2TQ 0
#define CAN_FILTERMODE_IDMASK 0
#define CAN_FILTERSCALE_32BIT 0
#define CAN_RX_FIFO0 0
#define GPIO_PIN_0 1
#define GPIO_PIN_1 2
#define GPIO_MODE_AF_PP 0
#define GPIO_SPEED_FREQ_VERY_HIGH 0
#define GPIO_PULLUP 0
#define GPIO_AF9_CAN1 9
#define GPIOD 0
#define __HAL_RCC_CAN1_CLK_ENABLE() do {} while (0)
#define __HAL_RCC_GPIOA_CLK_ENABLE() do {} while (0)
HAL_StatusTypeDef HAL_CAN_DeInit (CAN_HandleTypeDef *);
HAL_StatusTypeDef HAL_CAN_Init (CAN_HandleTypeDef *);
HAL_StatusTypeDef HAL_CAN_ConfigFilter (CAN_HandleTypeDef *, CAN_FilterTypeDef *);
HAL_StatusTypeDef HAL_CAN_Start (CAN_HandleTypeDef *);
HAL_StatusTypeDef HAL_CAN_ActivateNotification (CAN_HandleTypeDef *, uint32_t);
inline void HAL_GPIO_Init (int, GPIO_InitTypeDef *) {}
typedef int IRQn_Type;
#define CAN1_RX0_IRQn 20
#define CAN1_TX_IRQn 19
#define CAN1_SCE_IRQn 22
inline uint32_t NVIC_GetPriorityGrouping (void) { return 0; }
inline uint32_t NVIC_EncodePriority (uint32_t, uint32_t p, uint32_t) { return p; }
inline void NVIC_SetPriority (IRQn_Type, uint32_t) {}
inline void NVIC_EnableIRQ (IRQn_Type) {}

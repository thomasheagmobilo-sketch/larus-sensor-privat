// the parts of the firmware that NMEA_Output.cpp and mti1.cpp use
#pragma once
#include <stdint.h>
#include <math.h>
#include <string.h>
#include <assert.h>
#include "sim.h"
#include "system_state.h" // the real one, lib/Output_Formatter

#define COMMON
#define ROM const
#define __ALIGNED(x) __attribute__ ((aligned (x)))
#define ASSERT(x) assert (x)

// system_configuration.h
#define RUN_MTi_1_MODULE 1
#define TRACE_ISR 0
#define ACTIVATE_USB_NMEA 1
#define ACTIVATE_USART_1_NMEA 1
#define ACTIVATE_USART_2_NMEA 1
#define ACTIVATE_BLUETOOTH_HM19 1
#define NMEA_REPORTING_PERIOD 250
#define NMEA_DECIMATION_RATIO 6
#define NMEA_USB_PRIORITY 1
#define MTI_PRIORITY 4
#define STANDARD_ISR_PRIORITY 8
#define SAT_FIX 1

// FreeRTOS
#define COMMON_BLOCK 0
#define COMMON_SIZE 0
#define portMPU_REGION_READ_WRITE 0
#define portPRIVILEGE_BIT 0x80000000u
#define NO_WAIT 0
#define taskENTER_CRITICAL() ((void) 0)
#define taskEXIT_CRITICAL() ((void) 0)
struct TaskParameters_t
{
  void (*code) (void *); const char *name; unsigned stack; void *parameter; unsigned priority; void *buffer;
  struct { const void *base; unsigned long size; unsigned flags; } regions[3];
};
void host_register_task (const char *name, void (*code) (void *));
struct RestrictedTask { RestrictedTask (const TaskParameters_t &p) { host_register_task (p.name, p.code); } };
inline void delay (unsigned ticks) { sim::block (ticks); }
void suspend (void); // the NMEA task: until the communicator has data
struct synchronous_timer
{
  synchronous_timer (unsigned p) : period (p), next (sim::now + p) {}
  void sync (void) { sim::block (next - sim::now); next += period; }
  unsigned period; uint64_t next;
};
inline void acquire_privileges (void) {}
inline void drop_privileges (void) {}
bool host_drdy_wait (unsigned ticks);
struct Semaphore
{
  Semaphore (unsigned = 1, unsigned = 0, char * = 0) {}
  bool wait (unsigned ticks) { return host_drdy_wait (ticks); }
  void signal_from_ISR (void) {}
};
struct Mutex { bool lock (unsigned = 0) { return true; } void release (void) {} };

// data
struct measurement_data_t { float acc[3], gyro[3], mag[3]; };
struct coordinates_t { uint8_t sat_fix_type; };
struct state_vector_t { float unused; };
extern measurement_data_t observations;
extern coordinates_t coordinates;
extern state_vector_t state_vector;

// NMEA formatter: only note which sentences are asked for
struct string_buffer_t { char string[1020]; unsigned length; };
inline void host_append (string_buffer_t &b, const char *s) { strcpy (b.string + b.length, s); b.length += strlen (s); }
inline void format_NMEA_string_fast (const state_vector_t &, string_buffer_t &b, bool, bool) { host_append (b, "FAST;"); }
// the default: firmware before the fix does not pass the IMU flag
inline void format_NMEA_string_slow (const measurement_data_t &, const coordinates_t &, const state_vector_t &,
				     const char *, string_buffer_t &b, bool imu_ok = true)
{ host_append (b, imu_ok ? "SLOW+imu;" : "SLOW;"); }
inline void format_sensor_dump (const measurement_data_t &, const coordinates_t &, const state_vector_t &, string_buffer_t &) {}
inline void decimate_sensor_observations (const measurement_data_t &, const state_vector_t &) {}
extern bool dump_sensor_readings;
struct parameter_setting_message { int type; float value; };
inline void format_PLARS (float, int, char *&) {}
struct host_parameter_queue { bool receive (parameter_setting_message &, unsigned) { return false; } };
inline host_parameter_queue parameter_setting_queue;
#define GIT_TAG_INFO "host"

// outputs
bool USART_1_transmit_DMA (uint8_t *data, unsigned size);
void USART_1_Init (void);
inline bool USART_2_transmit_DMA (uint8_t *, unsigned size) { return size != 0; } // HAL: size 0 is an error
inline void USART_2_Init (void) {}
inline void Bluetooth_Transmit (uint8_t *, unsigned) {}
struct USBD_HandleTypeDef { void *pClassData; };
inline void MX_USB_DEVICE_Init (void) {}
inline void USBD_CDC_SetTxBuffer (USBD_HandleTypeDef *, uint8_t *, unsigned) {}
inline void USBD_CDC_TransmitPacket (USBD_HandleTypeDef *) {}

// HAL, MTi
typedef int GPIO_PinState;
enum { GPIO_PIN_RESET, GPIO_PIN_SET };
#define GPIO_PIN_10 0x0400
#define GPIO_PIN_11 0x0800
#define GPIO_PIN_12 0x1000
#define GPIO_PIN_13 0x2000
struct GPIO_InitTypeDef { uint32_t Pin, Mode, Pull, Speed, Alternate; };
#define GPIOD 0
enum { GPIO_MODE_OUTPUT_PP, GPIO_MODE_OUTPUT_OD, GPIO_MODE_IT_RISING, GPIO_NOPULL, GPIO_SPEED_FREQ_VERY_HIGH };
#define __HAL_RCC_GPIOD_CLK_ENABLE() ((void) 0)
#define EXTI15_10_IRQn 40
inline void HAL_GPIO_Init (int, GPIO_InitTypeDef *) {}
inline void HAL_GPIO_WritePin (int, uint16_t, int) {}
GPIO_PinState HAL_GPIO_ReadPin (int port, uint16_t pin);
inline void HAL_NVIC_SetPriority (int, int, int) {}
inline void HAL_NVIC_EnableIRQ (int) {}
inline void HAL_GPIO_EXTI_IRQHandler (uint16_t) {}
#define WLAN_LINK_HANDSHAKE_Pin 0x0002
inline void wlan_link_cs_edge (void) {}
inline uint32_t __REV (uint32_t x) { return __builtin_bswap32 (x); }
#define XBUS_PREAMBLE 0xFA
#define XBUS_MASTERDEVICE 0xFF
#define XBUS_NOTIFICATION_PIPE 5
#define XBUS_MEASUREMENT_PIPE 6
enum { XMID_ReqOutputConfig = 1, XMID_GotoConfig, XMID_SetOutputConfig, XMID_GotoMeasurement };
struct XbusMessage { XbusMessage (int id) : m_id (id), m_length (0), m_data (0) {} int m_id; uint16_t m_length; uint8_t *m_data; };
struct MtsspDriverSpi {};
struct MtsspInterface
{
  MtsspInterface (MtsspDriverSpi *) {}
  void readPipeStatus (uint16_t &notification, uint16_t &measurement);
  void readFromPipe (uint8_t *buffer, uint16_t size, int pipe);
  void sendXbusMessage (XbusMessage *message);
};

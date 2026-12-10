#pragma once
// everything around the main loop of the communicator, as far as it needs it
#include <stdint.h>
#include <math.h>
#include <string.h>
#define COMMON
#define ROM const
#define __ALIGNED(x)
#define SUPPORT_D_GNSS_ACCURACY 0
#define RUN_MICROPHONE 0
#define ASSERT(x) ((void) 0)
#define STANDARD_TASK_PRIORITY 2
#define COMMUNICATOR_PRIORITY 8
#define portPRIVILEGE_BIT 0
#define COMMON_BLOCK 0
#define COMMON_SIZE 0
#define portMPU_REGION_READ_WRITE 0
#define portMPU_REGION_READ_ONLY 0
#define GIT_TAG_INFO "host"

void host_tick (void);
inline void notify_take (bool) { host_tick (); }
inline void acquire_privileges (void) {}
inline void drop_privileges (void) {}
struct TaskParameters_t
{
  void (*code) (void *); const char *name; int stack; void *pvParameters; int priority; uint32_t *buffer;
  struct { void *base; unsigned size; int access; } regions[3];
};
struct RestrictedTask
{
  RestrictedTask (const TaskParameters_t &) {}
  void set_priority (int) {}
  void resume (void) {}
  void notify_give (void) {}
};
struct Task { Task (void (*) (void *), const char *, int, void *, int) {} };
struct Semaphore { Semaphore (int, int, char *) {} void wait (void) {} };
template <typename T> struct Queue
{
  Queue (unsigned) {}
  bool send (const T &, unsigned) { return true; }
  bool receive (T &, unsigned) { return false; }
};
struct reminder_flag
{
  bool flag = false;
  void set (void) { flag = true; }
  bool test_and_reset (void) { bool f = flag; flag = false; return f; }
};

#define SAT_FIX_NONE 0
#define SAT_FIX 1
#define SAT_HEADING 2
struct GNSS_coordinates_t { double latitude, longitude; uint8_t sat_fix_type, year, month, day; float speed; };
struct D_GNSS_coordinates_t : GNSS_coordinates_t { float relPosHeading; };
struct measurement_data_t { float static_pressure, pitot_pressure; };
struct float3vector { float e[3]; };
struct state_vector_t { float dummy; };
enum GNSS_configration_t { GNSS_TYPE_NOT_DEFINED, GNSS_M9N, GNSS_F9P_F9H, GNSS_F9P_F9P, GNSS_X20D };
typedef int communicator_command_t;
struct GNSS_type
{
  GNSS_type (D_GNSS_coordinates_t &c) : coordinates (c) {}
  void clear_sat_fix_type (void) { coordinates.sat_fix_type = SAT_FIX_NONE; }
  D_GNSS_coordinates_t &coordinates;
};
extern reminder_flag GNSS_new_data_ready, write_configuration_data_now, perform_after_landing_actions;

//!< records what the navigator was told about the satellite data
void host_navigator_GNSS (const D_GNSS_coordinates_t &);
struct organizer_t
{
  void initialize_before_measurement (void) {}
  void set_GNSS_type (GNSS_configration_t) {}
  void initialize_after_first_measurement (const D_GNSS_coordinates_t &, const measurement_data_t &) {}
  void update_GNSS_data (const D_GNSS_coordinates_t &c) { host_navigator_GNSS (c); }
  void update_magnetic_induction_data (double, double) {}
  void on_new_pressure_data (float, float) {}
  void update_at_100_Hz (const measurement_data_t &, uint32_t, const float3vector &) {}
  bool on_command (communicator_command_t, const D_GNSS_coordinates_t &, const measurement_data_t &) { return false; }
  bool manage_attitude_setup_in_progress (const D_GNSS_coordinates_t &, const measurement_data_t &) { return false; }
  bool update_at_10Hz (const D_GNSS_coordinates_t &, const measurement_data_t &) { return false; }
  void report_data (state_vector_t &) {}
};

#define GNSS_AVAILABLE 1u
#define D_GNSS_AVAILABLE 2u
#define HORIZON_NOT_AVAILABLE 4u
#define EXTERNAL_MAGNETOMETER_AVAILABLE 8u
extern uint32_t system_state;
inline void update_system_state_set (uint32_t bits) { system_state |= bits; }
inline void update_system_state_clear (uint32_t bits) { system_state &= ~bits; }

enum { HORIZON, GNSS_CONFIGURATION };
float configuration (int id);
enum { CAN_COMMAND_RECEIVED = 1 };
enum { LED_STATUS1_GPIO_Port, LED_STATUS1_Pin, LED_ERROR_GPIO_Port, LED_ERROR_Pin, GPIO_PIN_RESET, GPIO_PIN_SET };
inline void HAL_GPIO_WritePin (int, int, int) {}
inline bool essential_sensors_available (bool) { return true; }
inline bool is_airborne (void) { return true; }
inline void trigger_CAN (void) {}
inline void USART_3_runnable (void *) {}
inline void USART_4_runnable (void *) {}
#define USART_3_RX_BUFFER_SIZE_ROUND_UP 256
static uint8_t USART_3_RX_buffer[256];
static RestrictedTask NMEA_task { TaskParameters_t () }, CAN_task { TaskParameters_t () };
static int temporary_mag_calculation_data;

// log file: never open
enum { FILE_FORMAT_VERSION, LARUS_DESCRIPTION, EEPROM_FILE, SENSOR_STATUS, BASIC_SENSOR_DATA, MAGNETOMETER_DATA,
  GNSS_DATA, D_GNSS_DATA, FLIGHT_EVENT, MICROPHONE_DATA };
struct flexible_log_file_implementation_t { static const uint32_t FLEXIBLE_LOG_FILE_FORMAT_VERSION = 1; };
struct host_flex_file_t { bool is_open (void) { return false; } void append_record (int, const void *, unsigned) {} };
static host_flex_file_t flex_file;
static uint8_t firmware_SHA256_digest[32];
struct EEPROM_file_system_node { uint32_t word; };
struct host_data_file_t { void store_data (int, unsigned, const float *, bool) {} };
static host_data_file_t permanent_data_file;
#define LOWEST_UNUSED_EEPROM_ID 1
template <int N> struct EEPROM_file_system
{
  EEPROM_file_system (EEPROM_file_system_node *, EEPROM_file_system_node *) {}
  void import_all_data (host_data_file_t &, bool) {}
  unsigned get_size (void) { return 0; }
};

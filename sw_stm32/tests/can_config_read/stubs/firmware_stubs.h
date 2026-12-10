// the parts of the firmware that CAN_listener.cpp uses
#pragma once
#include <stdint.h>
#define COMMON
#define ROM
#define ASSERT(x) ((void) (x))
#define CLIP(x, lo, hi) ((x) < (lo) ? (lo) : ((x) > (hi) ? (hi) : (x)))
typedef float float32_t;
typedef uint32_t TickType_t;

struct CANpacket
{
  CANpacket (uint16_t _id = 0, uint16_t _dlc = 0) : id (_id), dlc (_dlc), data_l (0) {}
  uint16_t id, dlc;
  union
  {
    uint64_t data_l;
    uint32_t data_w[2];
    uint16_t data_h[4];
    int16_t data_sh[4];
    uint8_t data_b[8];
    float data_f[2];
  };
};

bool host_receive (CANpacket &item); // the received frames, from the test

template <class T> struct Queue
{
  // limited as the real queue: nobody reads while the test frames arrive
  Queue (unsigned length = 0, const char * = 0) : capacity( length && length < 32 ? length : 32) {}
  T items[32];
  unsigned capacity;
  unsigned count = 0;
  bool send (const T &item, unsigned) { if( count >= capacity) return false; items[count++] = item; return true; }
  bool receive (T &item, unsigned) { return host_receive (item); }
};

enum EEPROM_PARAMETER_ID { SENS_TILT_ROLL, SENS_TILT_PITCH, SENS_TILT_YAW, PITOT_OFFSET, PITOT_SPAN, QNH_OFFSET,
  MAG_AUTO_CALIB, VARIO_TC, VARIO_INT_TC, WIND_TC, MEAN_WIND_TC, GNSS_CONFIGURATION, ANT_BASELENGTH,
  ANT_SLAVE_DOWN, ANT_SLAVE_RIGHT, VARIO_P_TC, HORIZON };

enum parameter_type { MC_CREADY, BUGS, QNH, VARIO_MODE, BALLAST };
struct parameter_setting_message { parameter_type type; float value; };

enum { SYSWIDECONFIG_ITEM_ID_MC = 0, SYSWIDECONFIG_ITEM_ID_BUGS, SYSWIDECONFIG_ITEM_ID_QNH,
  SYSWIDECONFIG_ITEM_ID_VARIO_MODE, SYSWIDECONFIG_ITEM_ID_BALLAST_FRACTION, CMD_MEASURE_LEFT, CMD_MEASURE_RIGHT,
  CMD_MEASURE_LEVEL, CMD_CALCULATE, CMD_TUNE, CMD_RESET_SENSOR };

enum { MEASURE_CALIB_LEFT, MEASURE_CALIB_RIGHT, MEASURE_CALIB_LEVEL, SET_SENSOR_ROTATION, FINE_TUNE_CALIB,
  TIME_CONSTANT_CHANGED, GNSS_CONFIG_CHANGED, TUNE_PRESSURE_GAUGES, HORIZON_LOCK_CHANGED };
enum { EXTERNAL_MAGNETOMETER_AVAILABLE = 1, EEPROM_CONFIGURATION_CHANGED = 2 };

struct CAN_distributor_entry { uint16_t ID_mask, ID_value; Queue<CANpacket> *queue; };
inline bool subscribe_CAN_messages (const CAN_distributor_entry &) { return true; }
bool CAN_enqueue (const CANpacket &p, unsigned); // the answers, to the test

extern unsigned eeprom_writes;
extern float stored_value; // one value for all parameters
extern bool has_value;
inline bool read_EEPROM_value (EEPROM_PARAMETER_ID, float &v) { v = stored_value; return ! has_value; } // true = error
inline bool write_EEPROM_value (EEPROM_PARAMETER_ID, float v) { ++eeprom_writes; stored_value = v; has_value = true; return true; }
inline void signal_logger_event (uint32_t) {}
inline void update_system_state_set (unsigned) {}
inline void update_system_state_clear (unsigned) {}
TickType_t xTaskGetTickCount (void);

struct flag { unsigned sets = 0; void set (void) { ++sets; } };
extern flag sensor_orientation_changed;
extern bool host_airborne;
inline bool is_airborne (void) { return host_airborne; }
extern Queue<int> communicator_command_queue;
extern float external_magnetometer[3];
extern const char *user_reset_reason;
extern bool user_initiated_reset;

#define COMMON_BLOCK 0
#define COMMON_SIZE 0
#define portMPU_REGION_READ_WRITE 0
#define WATCHDOG_TASK_PRIORITY 5
struct TaskParameters_t
{
  void (*code) (void *); const char *name; unsigned stack; void *parameter; unsigned priority; void *buffer;
  struct { const void *base; unsigned long size; unsigned flags; } regions[3];
};
struct RestrictedTask { RestrictedTask (const TaskParameters_t &) {} };

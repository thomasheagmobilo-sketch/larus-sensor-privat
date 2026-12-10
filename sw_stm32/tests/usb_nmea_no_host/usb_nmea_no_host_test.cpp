// Ten seconds of the real NMEA task.
//   computer_connected       control: the data goes out over USB
//   no_computer              no USB host: the class data is never written to
//   unplug_during_send       the cable is pulled between check and transmission
//   dump_no_computer, dump_unplug_during_send   the same for the sensor dump
#include <stdio.h>
#include <string>
#include "usb_host_model.h"

uint32_t system_state = MTI_SENSOR_AVAILABE;
measurement_data_t observations;
coordinates_t coordinates = { SAT_FIX };
state_vector_t state_vector;
bool dump_sensor_readings;
USBD_HandleTypeDef hUsbDeviceFS;
Mutex GNSS_data_guard;

static void (*nmea_task) (void *);
void host_register_task (const char *, void (*code) (void *)) { nmea_task = code; }
void suspend (void) { sim::block (10); } // until the communicator has data

static int class_data;
static bool pull_the_cable, unplug_pending;
static unsigned critical, writes_without_class_data, usb_blocks, serial_blocks;

static void usb_interrupt (void)
{
  if (unplug_pending && critical == 0)
    {
      hUsbDeviceFS.pClassData = 0; // USBD_CDC_DeInit()
      unplug_pending = false;
    }
}
void host_enter_critical (void) { ++critical; }
void host_exit_critical (void) { --critical; usb_interrupt (); }

void host_set_tx_buffer (USBD_HandleTypeDef *device, uint8_t *, unsigned)
{
  if (pull_the_cable && device->pClassData)
    unplug_pending = true, pull_the_cable = false;
  usb_interrupt (); // may hit here, after the caller's check
  if (! device->pClassData)
    ++writes_without_class_data; // on the target: to the addresses 0x208/0x210
}
void host_transmit_packet (USBD_HandleTypeDef *device)
{
  usb_interrupt ();
  if (device->pClassData)
    ++usb_blocks;
}

void USART_1_Init (void) {}
bool USART_1_transmit_DMA (uint8_t *, unsigned) { ++serial_blocks; return true; }

static void cable_task (void *)
{
  delay (5000);
  pull_the_cable = true;
}

int main (int argc, char **argv)
{
  std::string s = argc > 1 ? argv[1] : "";
  bool connected = true, unplug = false;
  if (s == "no_computer")
    connected = false;
  else if (s == "unplug_during_send")
    unplug = true;
  else if (s == "dump_no_computer")
    connected = false, dump_sensor_readings = true;
  else if (s == "dump_unplug_during_send")
    unplug = true, dump_sensor_readings = true;
  else if (s != "computer_connected")
    return 2;
  if (connected)
    hUsbDeviceFS.pClassData = &class_data;

  sim::add (nmea_task);
  if (unplug)
    sim::add (cable_task);
  sim::run (10000);

  bool ok = writes_without_class_data == 0 && serial_blocks >= 15
      && (connected ? usb_blocks >= 8 : usb_blocks == 0)
      && (! unplug || ! hUsbDeviceFS.pClassData);
  printf ("%s %s: %u writes without class data, %u USB blocks, %u serial blocks\n",
	  ok ? "PASS" : "FAIL", s.c_str (), writes_without_class_data, usb_blocks, serial_blocks);
  return ok ? 0 : 1;
}

// The real crash handling of uSD_handler.cpp with the kernel calls recorded.
#include <cstdio>
#include <cstring>
#include <set>
#include <string>

#define COMMON
#define configUSE_TRACE_FACILITY 0
#define configMAX_PRIORITIES 10
#define configMINIMAL_STACK_SIZE 128
#define LED_ERROR_GPIO_Port 0
#define LED_ERROR_Pin 0
#define GPIO_PIN_SET 1
typedef void *TaskHandle_t;

static int idle_task, sd_task, wild_task, killer_task;
void *pxCurrentTCB;
static unsigned ipsr;
static std::set<void *> stopped;
static bool watchdog_stopped;

struct end_of_task {};
static unsigned __get_IPSR (void) { return ipsr; }
static void acquire_privileges (void) {}
static void HAL_GPIO_WritePin (int, int, int) {}
static void vTaskSuspend (TaskHandle_t t) { stopped.insert (t); }
static TaskHandle_t xTaskGetIdleTaskHandle (void) { return &idle_task; }
static void suspend (void) { throw end_of_task (); }
static void secure_crash_report (bool) {}

struct RestrictedTask
{
  void *handle;
  RestrictedTask (void *h) : handle (h) {}
  RestrictedTask (void (*)(void *), const char *, int, int, int) : handle (&killer_task) {}
  TaskHandle_t get_handle (void) { return handle; }
  void notify_give (void) {}
  void notify_give_from_ISR (void) {}
  void resume_from_ISR (void) {}
  void set_priority (int) {}
  void suspend (void) { watchdog_stopped = true; }
};
static RestrictedTask uSD_handler_task (&sd_task);
static RestrictedTask watchdog_handler (nullptr);

struct { void *active_TCB; } register_dump;
char *crashfile;
int crashline;

extern bool user_initiated_reset;

#include "crash_part.cpp"

int main (int argc, char **argv)
{
  std::string s = argc > 1 ? argv[1] : "";
  void *current;
  void *expect_stopped = nullptr;
  bool expect_watchdog_stopped = false;

  if (s == "assert_in_interrupt" || s == "assert_in_interrupt_sd_task")
    {
      current = s == "assert_in_interrupt" ? (void *) &wild_task : (void *) &sd_task;
      pxCurrentTCB = current;
      ipsr = 51;
      emergency_write_crashdump ((char *) "spi.cpp", 1);
    }
  else if (s == "exception" || s == "exception_in_sd_task")
    {
      current = s == "exception" ? (void *) &wild_task : (void *) &sd_task;
      pxCurrentTCB = current;
      finish_crash_handling ();
      expect_stopped = current;
      expect_watchdog_stopped = current == &sd_task;
    }
  else if (s == "watchdog_wild_task" || s == "watchdog_idle")
    {
      current = s == "watchdog_idle" ? (void *) &idle_task : (void *) &wild_task;
      pxCurrentTCB = current;
      handle_watchdog_trigger ();
      expect_stopped = s == "watchdog_idle" ? nullptr : current;
      expect_watchdog_stopped = true;
    }
  else
    return 2;

  try { kill_amok_running_task (nullptr); }
  catch (end_of_task &) {}

  std::set<void *> expected;
  if (expect_stopped)
    expected.insert (expect_stopped);
  bool ok = stopped == expected && watchdog_stopped == expect_watchdog_stopped;
  printf ("%s: %zu task(s) stopped, watchdog task %s -> %s\n", s.c_str (), stopped.size (),
	  watchdog_stopped ? "stopped" : "running", ok ? "ok" : "FAILED");
  return ok ? 0 : 1;
}

// Host stub: one round of the watchdog loop per synchronous_timer::sync()
#pragma once
#include <stdint.h>
#include "system_configuration.h"
#define configMINIMAL_STACK_SIZE 128
inline void acquire_privileges (void) {}
inline void drop_privileges (void) {}
class Semaphore { public: Semaphore (int, int, char *) {} void wait (void) {} };
void host_round (void);
class synchronous_timer { public: synchronous_timer (unsigned) {} void sync (void) { host_round (); } };
class RestrictedTask { public: RestrictedTask (void (*)(void *), const char *, unsigned, void *, unsigned) {} };

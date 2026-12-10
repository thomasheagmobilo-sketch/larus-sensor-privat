#pragma once
#include <stdint.h>
#include "system_configuration.h"
void delay (unsigned ms);
void host_period (void);
inline void acquire_privileges (void) {}
inline void drop_privileges (void) {}
class synchronous_timer { public: synchronous_timer (unsigned) {} void sync (void) { host_period (); } };
class RestrictedTask { public: RestrictedTask (void (*)(void *), const char *, unsigned, void *, unsigned) {} };

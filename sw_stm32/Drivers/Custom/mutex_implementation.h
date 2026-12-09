#ifndef MUTEX_IMPLEMENTATION_H_
#define MUTEX_IMPLEMENTATION_H_

#include "FreeRTOS_wrapper.h"
#include "my_assert.h"
#include "system_configuration.h"

extern Mutex EEPROM_lock;

#if RECURSIVE_LOCKS

//! EEPROM lock: a real FreeRTOS recursive mutex. The same task may lock again
//! (store_data() calls retrieve_data()), other tasks wait up to MUTEX_TIMEOUT
//! and the holder inherits their priority. The former version counted the
//! nesting in one global variable and executed "bkpt 0" whenever the lock was
//! already taken, also when a second task wanted it.
class Mutex_Wrapper_Type
{
public:
  Mutex_Wrapper_Type( char * name)
 : mutex( xSemaphoreCreateRecursiveMutex())
  {
    ASSERT( mutex != 0);
    if( name != 0)
      vQueueAddToRegistry( mutex, name);
  }

  void lock( void)
  {
    bool success = xSemaphoreTakeRecursive( mutex, MUTEX_TIMEOUT) != pdFALSE;
    ASSERT( success);
  }

  void unlock( void)
  {
    xSemaphoreGiveRecursive( mutex);
  }
private:
  SemaphoreHandle_t mutex;
};

#else

class Mutex_Wrapper_Type
{
public:
  Mutex_Wrapper_Type( char * name)
 : lock_count(0),
   EEPROM_lock( name)
  {}

  void lock( void)
  {
    bool success = EEPROM_lock.lock(25);
    ASSERT( success);
  }

  void unlock( void)
  {
    EEPROM_lock.release();
  }
private:
  unsigned lock_count;
  Mutex EEPROM_lock;
};

#endif

#include "scoped_lock.h"

extern Mutex_Wrapper_Type my_mutex;
#define LOCK_SECTION() ScopedLock lock( my_mutex)

#endif /* MUTEX_IMPLEMENTATION_H_ */

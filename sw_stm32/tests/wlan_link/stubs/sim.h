// Cooperative tasks on a simulated millisecond clock.
#pragma once
#include <ucontext.h>
#include <stdint.h>

namespace sim
{
  struct task
  {
    ucontext_t context;
    void (*code) (void *);
    uint64_t deadline;
    bool (*ready) (void);
    char stack[256 * 1024];
  };
  inline uint64_t now;
  inline ucontext_t scheduler;
  inline task tasks[4];
  inline unsigned task_count, current;
  const uint64_t FOREVER = ~0ull;

  inline void entry (void) { tasks[current].code (0); tasks[current].deadline = FOREVER; tasks[current].ready = 0; swapcontext (&tasks[current].context, &scheduler); }

  inline void add (void (*code) (void *))
  {
    task &t = tasks[task_count++];
    t.code = code; t.deadline = 0; t.ready = 0;
    getcontext (&t.context);
    t.context.uc_stack.ss_sp = t.stack;
    t.context.uc_stack.ss_size = sizeof (t.stack);
    t.context.uc_link = &scheduler;
    makecontext (&t.context, entry, 0);
  }

  //!< block the calling task until ready() or until the timeout has passed
  inline bool block (uint64_t timeout, bool (*ready) (void) = 0)
  {
    task &t = tasks[current];
    t.ready = ready;
    t.deadline = timeout == FOREVER ? FOREVER : now + timeout;
    swapcontext (&t.context, &scheduler);
    return ready && ready ();
  }

  inline void run (uint64_t until)
  {
    for (;;)
      {
	int next = -1;
	for (unsigned i = 0; i < task_count && next < 0; ++i)
	  if (tasks[i].ready && tasks[i].ready ())
	    next = i;
	if (next < 0)
	  {
	    for (unsigned i = 0; i < task_count; ++i)
	      if (next < 0 || tasks[i].deadline < tasks[next].deadline)
		next = i;
	    if (next < 0 || tasks[next].deadline == FOREVER || tasks[next].deadline > until)
	      return;
	    if (tasks[next].deadline > now)
	      now = tasks[next].deadline;
	  }
	current = next;
	swapcontext (&scheduler, &tasks[next].context);
      }
  }
}

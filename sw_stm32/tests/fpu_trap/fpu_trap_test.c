// The FPU interrupt handler of Core/Src/emergency.c on an emulated Cortex-M4F:
// underflow carries on, invalid / divide by zero / overflow stay a crash.
// QEMU does not connect the FPU exception flags to the NVIC, so the test sets
// the flags by real operations and then pends an interrupt by hand.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
extern void FPU_IRQHandler(void);
void * pxCurrentTCB;
static volatile unsigned crashes;
void finish_crash_handling(void) { ++crashes; }
void emergency_write_crashdump(char *f, uint32_t l) {}
void MPU_vTaskSuspend(void *t) {}
extern uint32_t _estack; extern void _start(void);
void Reset_Handler(void)
{
  *(volatile uint32_t *)0xE000ED88 |= (0xFu << 20);
  __asm volatile ("dsb\n isb");
  _start(); for(;;);
}
void Bad(void) { printf("unexpected exception\n"); exit(2); }
__attribute__((section(".vectors"), used)) void (* const vectors[48])(void) =
{ (void (*)(void))&_estack, Reset_Handler, Bad, Bad, Bad, Bad, Bad, 0,0,0,0, Bad, Bad, 0, Bad, Bad,
  Bad,Bad,Bad,Bad,Bad, FPU_IRQHandler /* external IRQ 5 stands in for the FPU interrupt */ };
static void raise_irq(void) { *(volatile uint32_t *)0xE000E200 = 1u << 5; __asm volatile ("dsb\n isb"); }
static uint32_t fpscr(void) { uint32_t v; __asm volatile ("vmrs %0, fpscr" : "=r"(v)); return v; }
static unsigned failed;
static void run(const char *name, float a, float b, int divide, int expect_crash, int repeat)
{
  unsigned before = crashes, corrupted = 0;
  for (int i = 0; i < repeat; ++i)
    {
      volatile float x = a, y = b, result;
      register float keep __asm("s16"); keep = 1.5f; __asm volatile ("" : "+t"(keep));
      float r;
      if (divide) __asm volatile ("vdiv.f32 %0, %1, %2" : "=t"(r) : "t"(x), "t"(y));
      else        __asm volatile ("vmul.f32 %0, %1, %2" : "=t"(r) : "t"(x), "t"(y));
      raise_irq();
      __asm volatile ("" : "+t"(keep));
      result = r; (void) result;
      if (keep != 1.5f || (fpscr() & 0x8f)) ++corrupted;
    }
  int ok = (crashes - before == (expect_crash ? (unsigned)repeat : 0)) && corrupted == 0;
  failed += !ok;
  printf("%s %s: crashes %u of %d, flags left/register damaged %u\n", ok ? "PASS" : "FAIL", name, crashes - before, repeat, corrupted);
}
int main(void)
{
  setvbuf(stdout, 0, _IONBF, 0);
  *(volatile uint32_t *)0xE000E100 = 1u << 5;
  run("underflow carries on", 1e-30f, 1e-30f, 0, 0, 1000);
  run("denormal result carries on", 1e-20f, 1e-20f, 0, 0, 10);
  run("divide by zero is a crash", 1.0f, 0.0f, 1, 1, 3);
  run("invalid is a crash", 0.0f, 0.0f, 1, 1, 3);
  run("overflow is a crash", 1e30f, 1e30f, 0, 1, 3);
  run("underflow after a crash carries on", 1e-30f, 1e-30f, 0, 0, 3);
  exit(failed != 0);
}

// A tick interrupt of higher priority arriving inside the FPU handler (the HAL
// time base has priority 0, the FPU interrupt 8). SysTick stands in for it, run
// with -icount so that the arrival time sweeps through the handler.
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
static volatile uint32_t nested_pc, nested;
#define SYST_CSR (*(volatile uint32_t*)0xE000E010)
#define SYST_RVR (*(volatile uint32_t*)0xE000E014)
#define SYST_CVR (*(volatile uint32_t*)0xE000E018)
void Tick_C(uint32_t *frame)
{
  SYST_CSR = 0;
  uint32_t ipsr_stacked = frame[7] & 0x1ff;
  if (ipsr_stacked == 16 + 5) { nested = 1; nested_pc = frame[6]; }
}
__attribute__((naked)) void SysTick_Handler(void)
{ __asm volatile ("mov r0, sp\n b Tick_C"); }   // no FP use: like the HAL tick
__attribute__((section(".vectors"), used)) void (* const vectors[48])(void) =
{ (void (*)(void))&_estack, Reset_Handler, Bad, Bad, Bad, Bad, Bad, 0,0,0,0, Bad, Bad, 0, Bad, SysTick_Handler,
  Bad,Bad,Bad,Bad,Bad, FPU_IRQHandler };
static uint32_t fpscr(void) { uint32_t v; __asm volatile ("vmrs %0, fpscr" : "=r"(v)); return v; }
int main(void)
{
  setvbuf(stdout, 0, _IONBF, 0);
  *(volatile uint8_t *)0xE000E405 = 0x80;            // IRQ5 priority 8 like the firmware
  *(volatile uint32_t *)0xE000E100 = 1u << 5;
  // SysTick priority stays 0 = the HAL time base (TIM1, TICK_INT_PRIORITY 0)
  unsigned hits = 0, bad_r7 = 0, false_crash = 0, flags_left = 0;
  for (unsigned delay = 1; delay < 400; ++delay)
    {
      volatile float x = 1e-30f, y = 1e-30f; float r;
      unsigned before = crashes; nested = 0;
      register uint32_t r7v __asm("r7") = 0x200012ffu;
      __asm volatile ("" : "+r"(r7v));
      __asm volatile ("vmul.f32 %0, %1, %2" : "=t"(r) : "t"(x), "t"(y));   // underflow
      SYST_RVR = delay; SYST_CVR = 0; SYST_CSR = 7;
      *(volatile uint32_t *)0xE000E200 = 1u << 5;
      __asm volatile ("dsb\n isb\n nop\n nop");
      __asm volatile ("" : "+r"(r7v));
      uint32_t got = r7v;
      SYST_CSR = 0;
      uint32_t f = fpscr();
      if (nested)
        {
          ++hits;
          int c = crashes != before;
          if (got != 0x200012ffu || c || (f & 0x8f))
            printf("tick at handler pc %+d: r7 %08x (was 200012ff)%s%s\n",
                   (int)((nested_pc & ~1u) - ((uint32_t)FPU_IRQHandler & ~1u)), (unsigned)got,
                   c ? ", underflow reported as CRASH" : "", (f & 0x8f) ? ", flags left" : "");
          bad_r7 += got != 0x200012ffu; false_crash += c; flags_left += (f & 0x8f) != 0;
        }
      __asm volatile ("vmsr fpscr, %0" :: "r"(f & ~0x9fu));
    }
  printf("tick inside the FPU handler: %u cases; r7 of interrupted code damaged %u, false crash %u, flags left %u\n", hits, bad_r7, false_crash, flags_left);
  exit(hits == 0 || bad_r7 || false_crash || flags_left);
}

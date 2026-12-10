/** *****************************************************************************
 * @file    	emergency.c
 * @brief   	Error handling routines
 * @author  	Dr. Klaus Schaefer
 * @copyright 	Copyright 2021 Dr. Klaus Schaefer. All rights reserved.
 * @license 	This project is released under the GNU Public License GPL-3.0

    <Larus Flight Sensor Firmware>

    This program is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation, either version 3 of the License, or
    (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with this program.  If not, see <http://www.gnu.org/licenses/>.

 **************************************************************************/

#include <stdint.h>
#include "my_assert.h"
#include "stm32f407xx.h"
#include "emergency.h"
#include "embedded_memory.h"
#include "FreeRTOS.h"
#include "task.h"

void sync_logger(void );

COMMON register_dump_t register_dump;
COMMON uint32_t FPU_register_dump[32];
//! s0-s31 at the last FPU interrupt, copied to the dump only for a crash
COMMON uint32_t FPU_register_scratch[32];

/**
 * @brief  This function handles exceptions triggered by bad parameters to lib functions
 */
void assert_failed( char * file, uint32_t line)
{
  emergency_write_crashdump( file, line);
  while(1)
    vTaskSuspend( NULL);
}

extern void finish_crash_handling(void);

void analyze_fault_stack(volatile unsigned int * hardfault_args)
{
  register_dump.stacked_r0 = ((unsigned long) hardfault_args[0]);
  register_dump.stacked_r1 = ((unsigned long) hardfault_args[1]);
  register_dump.stacked_r2 = ((unsigned long) hardfault_args[2]);
  register_dump.stacked_r3 = ((unsigned long) hardfault_args[3]);

  register_dump.stacked_r12 = ((unsigned long) hardfault_args[4]);
  register_dump.stacked_lr  = ((unsigned long) hardfault_args[5]);
  register_dump.stacked_pc  = ((unsigned long) hardfault_args[6]);
  register_dump.stacked_psr = ((unsigned long) hardfault_args[7]);

  register_dump.Hard_Fault_Status = *(uint32_t *) 0xe000ed2c;
  register_dump.IPSR = __get_IPSR();
  register_dump.Bad_Memory_Address = *(int*) 0xe000ed34;
  register_dump.Memory_Fault_status    = *(uint8_t*) 0xe000ed28;
  register_dump.Bus_Fault_Address=*(uint32_t *)0xe000ed38;
  register_dump.Bus_Fault_Status =*(uint8_t *) 0xe000ed29;
  register_dump.Usage_Fault_Status_Register = * (uint16_t *)0xe000ed2a;

  extern void * pxCurrentTCB;
  register_dump.active_TCB = pxCurrentTCB;

  finish_crash_handling();
}

//!< Hand the stacked exception frame to C code. Used in naked handlers: nothing
//!< may be pushed before, or the frame is read 4 bytes off and the exception
//!< return unstacks garbage. A plain branch: the former address literals were
//!< not aligned, and HardFault jumped into nowhere. No register may be changed
//!< that the interrupted code needs back (the former "mov r5" did that).
#define PASS_FAULT_STACK( handler)		\
  __asm volatile				\
  (						\
      " tst lr, #4              \n"		\
      " ite eq                  \n"		\
      " mrseq r0, msp           \n"		\
      " mrsne r0, psp           \n"		\
      " ldr r1, [r0, #24]       \n"		\
      " b " #handler "          \n"		\
  )

//! The F4 has one interrupt for all FPU exceptions. Invalid operation, divide
//! by zero and overflow are programming errors. Underflow and denormal input
//! are harmless (any filter fed with a constant gets there): carry on.
void __attribute__((used)) FPU_fault_stack( volatile unsigned int * args, uint32_t stacked_pc, uint32_t exc_return)
{
  (void) stacked_pc;
  uint32_t live = __get_FPSCR();
  uint32_t flags = live;
  // The saved FPSCR is in the exception frame behind r0-r3, r12, lr, pc, psr
  // and s0-s15. Not via FPU->FPCAR: a tick interrupt arriving during this
  // handler moves it, and the write then hit our own stack.
  volatile unsigned int * stacked = 0;
  if( (exc_return & 0x10) == 0) // the interrupted code has an FPU context
    {
      stacked = args + 8 + 16;
      flags |= *stacked;
    }

  // clear the flags, or the FPU IRQ comes again right after the return
  __set_FPSCR( live & ~0x9f);
  if( stacked)
    *stacked &= ~0x9f;
  NVIC_ClearPendingIRQ( FPU_IRQn);

  if( (flags & 0x07) == 0 && (flags & 0x88) != 0)
    return;

  register_dump.FPU_StatusControlRegister = flags;
  for( unsigned i = 0; i < 32; ++i)
    FPU_register_dump[i] = FPU_register_scratch[i];
  analyze_fault_stack( args);
}

void __attribute__(( naked )) FPU_IRQHandler( void)
{
  __asm volatile
  (
      " movw r2, #:lower16:FPU_register_scratch \n"
      " movt r2, #:upper16:FPU_register_scratch \n"
      " vstmia r2, {s0-s31}                  \n"
      " mov r2, lr                           \n" // EXC_RETURN
  );
  PASS_FAULT_STACK( FPU_fault_stack);
}

/**
 * @brief   This function handles NMI exception.
 * @param  None
 * @retval None
 */
void __attribute__(( naked )) NMI_Handler(void)
{
  PASS_FAULT_STACK( analyze_fault_stack);
}

/**
 * @brief  This function handles Hard Fault exception.
 * @param  None
 * @retval None
 */
void __attribute__(( naked )) HardFault_Handler(void)
{
  PASS_FAULT_STACK( analyze_fault_stack);
}

/**
 * @brief  This function handles Memory Manage exception.
 * @param  None
 * @retval None
 */
void __attribute__(( naked )) MemManage_Handler(void)
{
  // If you are stranded here:
  // Check Bad_Memory_Address and Bad_Instruction_Address !
	  // 0x92 : Stack overflow (push)
	  // 0x82 : Data access error
	  // 0x81 : Instruction access error
	  // 0x10 : MPU fault while stacking
  PASS_FAULT_STACK( analyze_fault_stack);
}

/**
 * @brief  This function handles Bus Fault exception.
 * @param  None
 * @retval None
 */
void __attribute__(( naked )) BusFault_Handler(void)
{
	// bus fault status:
	// 0x92 stacking error address valid
	// 0x80 Bus_Fault_Address valid
	// 0x10 stacking error address INvalid
	// 0x08 un-stacking error
	// 0x04 imprecise error
	// 0x02 bus error during data access, size incorrect, disallowed in user mode ...
	// 0x01 branch to invalid memory, invalid EXC. return code, vector table error ...
  PASS_FAULT_STACK( analyze_fault_stack);
}

/**
 * @brief  This function handles Usage Fault exception.
 * @param  None
 * @retval None
 */
void __attribute__(( naked )) UsageFault_Handler(void)
{
  PASS_FAULT_STACK( analyze_fault_stack);
}

/**
 * @brief  This function handles Debug Monitor exception.
 * @param  None
 * @retval None
 */
void DebugMon_Handler(void)
{
}

/**
 * @brief  This function handles FreeRTOS's Stack Overflow exception.
 */
void
vApplicationStackOverflowHook(void)
{
  ASSERT(0);
}

/**
 * @brief  This function handles FreeRTOS's out of memory exception.
 */
void
vApplicationMallocFailedHook(void)
{
  ASSERT(0);
}

/**
 * @brief  This function handles FreeRTOS's out of memory exception.
 */
void __attribute__(( naked )) illegal_interrupt_vector_hook(void)
{
  PASS_FAULT_STACK( analyze_fault_stack);
}

void vApplicationReturnFromTaskProcedureHook( void)
{
	ASSERT(0);
	vTaskSuspend( NULL);
}

void abort( void)
{
  while( 1)
    ASSERT( 0);
}

#define SHORTCUT( fkt_name) \
void fkt_name(void) { while(1) { ASSERT(0);} }

//SHORTCUT( _sbrk)
SHORTCUT( _read)
//SHORTCUT( _write)
SHORTCUT( __cxa_pure_virtual)
SHORTCUT( __wrap___aeabi_unwind_cpp_pr0)

/*
 * FreeRTOS V202107.00
 * Copyright (C) 2020 Amazon.com, Inc. or its affiliates.  All Rights Reserved.
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy of
 * this software and associated documentation files (the "Software"), to deal in
 * the Software without restriction, including without limitation the rights to
 * use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of
 * the Software, and to permit persons to whom the Software is furnished to do so,
 * subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS
 * FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR
 * COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER
 * IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN
 * CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 *
 * http://www.FreeRTOS.org
 * http://aws.amazon.com/freertos
 *
 * 1 tab == 4 spaces!
 */

#ifndef FREERTOS_CONFIG_H
#define FREERTOS_CONFIG_H

/*-----------------------------------------------------------
 * Application specific definitions.
 *
 * These definitions should be adjusted for your particular hardware and
 * application requirements.
 *
 * THESE PARAMETERS ARE DESCRIBED WITHIN THE 'CONFIGURATION' SECTION OF THE
 * FreeRTOS API DOCUMENTATION AVAILABLE ON THE FreeRTOS.org WEB SITE.
 *
 * See http://www.freertos.org/a00110.html
 *----------------------------------------------------------*/

/* Scheduler Related */
#define configUSE_PREEMPTION 1
#define configENABLE_MPU 0
#if defined(MCU_stm32l072) && defined(HHKB_HYBRID)
#define configUSE_TICKLESS_IDLE 1
#else
#define configUSE_TICKLESS_IDLE 0
#endif
#define configUSE_IDLE_HOOK 1
#define configUSE_TICK_HOOK 0
#define configTICK_RATE_HZ ((TickType_t)1000)
#define configMAX_PRIORITIES 4
#if defined(MCU_stm32l072)
#define configMINIMAL_STACK_SIZE (configSTACK_DEPTH_TYPE)80
#else
#define configMINIMAL_STACK_SIZE (configSTACK_DEPTH_TYPE)128
#endif
#ifndef configTICK_TYPE_WIDTH_IN_BITS
#define configTICK_TYPE_WIDTH_IN_BITS TICK_TYPE_WIDTH_32_BITS
#endif

/* CPU clock speed – platform specific */
#if defined(MCU_nrf52840)
#define configCPU_CLOCK_HZ (64000000UL)
#elif defined(MCU_milandr)
#define configCPU_CLOCK_HZ (80000000UL)
#elif defined(MCU_baikal)
#ifndef configCPU_CLOCK_HZ
#define configCPU_CLOCK_HZ (1000000UL)
#endif
#ifndef configMTIME_BASE_ADDRESS
#define configMTIME_BASE_ADDRESS (0x0200BFF8)
#endif
#ifndef configMTIMECMP_BASE_ADDRESS
#define configMTIMECMP_BASE_ADDRESS (0x02004000)
#endif
#ifndef configISR_STACK_SIZE_WORDS
#define configISR_STACK_SIZE_WORDS (1024)
#endif
#define configUSE_NEWLIB_REENTRANT 1
#elif defined(MCU_stm32l072)
#define configCPU_CLOCK_HZ (32000000UL)
#define vPortSVCHandler SVC_Handler
#define xPortPendSVHandler PendSV_Handler
#define xPortSysTickHandler SysTick_Handler
#elif defined(MCU_stm32f072)
#define configCPU_CLOCK_HZ (48000000UL)
#define vPortSVCHandler SVC_Handler
#define xPortPendSVHandler PendSV_Handler
#define xPortSysTickHandler SysTick_Handler
#endif

#define configIDLE_SHOULD_YIELD 1

/* Synchronization Related */
#if defined(MCU_stm32l072)
// No mutex is created in an stm32l072 build: every user is an opt-in
// driver (i2c, spi, rgb, split) that this platform does not pull in, and
// TinyUSB selects osal_none because CFG_TUSB_OS is never set. Dropping
// both removes the priority-inheritance paths from the queue code. The
// two must move together: FreeRTOS.h errors if recursive mutexes are
// enabled while plain mutexes are not.
#define configUSE_MUTEXES 0
#define configUSE_RECURSIVE_MUTEXES 0
#else
#define configUSE_MUTEXES 1
#define configUSE_RECURSIVE_MUTEXES 1
#endif
#define configUSE_APPLICATION_TASK_TAG 0
#define configUSE_COUNTING_SEMAPHORES 0
#define configQUEUE_REGISTRY_SIZE 8
#define configUSE_QUEUE_SETS 0
#if defined(MCU_stm32l072)
// The HHKB scan fills most of its 1 ms period at the same priority as the USB
// and key tasks (task_internal.h). With time slicing, the tick that lands
// mid-scan round-robins the matrix task out whenever a peer is ready, which
// stretches the scan past its deadline (observed: work_max ~2x raw scan and
// a missed scan whenever the once-per-second diagnostics print). The matrix
// task already yields at the end of every loop, so peers still run each scan.
#define configUSE_TIME_SLICING 0
#else
#define configUSE_TIME_SLICING 1
#endif
#ifndef configUSE_NEWLIB_REENTRANT
#define configUSE_NEWLIB_REENTRANT 0
#endif
#define configENABLE_BACKWARD_COMPATIBILITY 0
#define configNUM_THREAD_LOCAL_STORAGE_POINTERS 0

/* System */
#define configSTACK_DEPTH_TYPE uint32_t
#define configMESSAGE_BUFFER_LENGTH_TYPE size_t

/* Memory allocation related definitions. */
#define configSUPPORT_STATIC_ALLOCATION 1
#ifndef configSUPPORT_DYNAMIC_ALLOCATION
#if defined(MCU_stm32l072)
#define configSUPPORT_DYNAMIC_ALLOCATION 0
#else
#define configSUPPORT_DYNAMIC_ALLOCATION 1
#endif
#endif
/* Dynamic module tasks need room for their stacks and FreeRTOS metadata.
 * Override at build time for boards with different RAM budgets. */
#ifndef configTOTAL_HEAP_SIZE
#if defined(MCU_baikal)
// The FreeRTOS heap resides in shared TCM. Increase this budget if needed.
#define configTOTAL_HEAP_SIZE (3 * 1024)
#elif defined(MCU_stm32f072)
// STM32F072 has 16 KiB SRAM; static task & queue allocation used across all core modules
#define configTOTAL_HEAP_SIZE (1536)
#elif defined(MCU_stm32l072)
// STM32L072 has 20 KiB SRAM; static allocation covers all core tasks & queues
#define configTOTAL_HEAP_SIZE (2 * 1024)
#else
#define configTOTAL_HEAP_SIZE (8 * 1024)
#endif
#endif
#if defined(MCU_baikal)
#define configAPPLICATION_ALLOCATED_HEAP 1
#else
#define configAPPLICATION_ALLOCATED_HEAP 0
#endif

/* Hook function related definitions. */
#define configCHECK_FOR_STACK_OVERFLOW 2
#define configUSE_MALLOC_FAILED_HOOK 1
#define configUSE_DAEMON_TASK_STARTUP_HOOK 0

/* Run time and task stats gathering related definitions. */
#define configGENERATE_RUN_TIME_STATS 0
#define configUSE_TRACE_FACILITY 0
#define configUSE_STATS_FORMATTING_FUNCTIONS 0

/* Co-routine related definitions. */
#define configUSE_CO_ROUTINES 0
#define configMAX_CO_ROUTINE_PRIORITIES 1

/* Software timer related definitions. */
#define configUSE_TIMERS 0
#define configTIMER_TASK_PRIORITY (configMAX_PRIORITIES - 1)
#define configTIMER_QUEUE_LENGTH 10
#define configTIMER_TASK_STACK_DEPTH 1024

/* Interrupt nesting behaviour configuration. */
#if defined(MCU_nrf52840)
#ifndef __NVIC_PRIO_BITS
/* nRF52 uses 3 priority bits */
#define __NVIC_PRIO_BITS 3
#endif
#define configKERNEL_INTERRUPT_PRIORITY (7 << (8 - __NVIC_PRIO_BITS))
#define configMAX_SYSCALL_INTERRUPT_PRIORITY (5 << (8 - __NVIC_PRIO_BITS))
#define configMAX_API_CALL_INTERRUPT_PRIORITY (5 << (8 - __NVIC_PRIO_BITS))

/* nrfx clock driver IRQ priority – must be below FreeRTOS max syscall priority */
#define NRFX_CLOCK_CONFIG_IRQ_PRIORITY 6

/* FreeRTOS trace macros not used by this port – define as empty */
#ifndef traceISR_ENTER
#define traceISR_ENTER()
#endif
#ifndef traceISR_EXIT
#define traceISR_EXIT()
#endif
#ifndef traceISR_EXIT_TO_SCHEDULER
#define traceISR_EXIT_TO_SCHEDULER()
#endif

/* Map FreeRTOS handlers to standard CMSIS vector table names */
#define vPortSVCHandler SVC_Handler
#define xPortPendSVHandler PendSV_Handler
#define xPortSysTickHandler SysTick_Handler
#elif defined(MCU_milandr)
#ifndef __NVIC_PRIO_BITS
#define __NVIC_PRIO_BITS 3
#endif
#define configPRIO_BITS __NVIC_PRIO_BITS
#define configLIBRARY_LOWEST_INTERRUPT_PRIORITY 7
#define configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY 5
#define configKERNEL_INTERRUPT_PRIORITY (configLIBRARY_LOWEST_INTERRUPT_PRIORITY << (8 - configPRIO_BITS))
#define configMAX_SYSCALL_INTERRUPT_PRIORITY (configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY << (8 - configPRIO_BITS))

/* Map FreeRTOS handlers to standard CMSIS vector table names */
#define vPortSVCHandler SVC_Handler
#define xPortPendSVHandler PendSV_Handler
#define xPortSysTickHandler SysTick_Handler
#elif defined(MCU_rp2350)
#ifndef __NVIC_PRIO_BITS
#define __NVIC_PRIO_BITS 4
#endif
#define configKERNEL_INTERRUPT_PRIORITY (15 << (8 - __NVIC_PRIO_BITS))
#define configMAX_SYSCALL_INTERRUPT_PRIORITY (5 << (8 - __NVIC_PRIO_BITS))
#define configMAX_API_CALL_INTERRUPT_PRIORITY (5 << (8 - __NVIC_PRIO_BITS))

#ifndef traceISR_ENTER
#define traceISR_ENTER()
#endif
#ifndef traceISR_EXIT
#define traceISR_EXIT()
#endif
#ifndef traceISR_EXIT_TO_SCHEDULER
#define traceISR_EXIT_TO_SCHEDULER()
#endif
#else
/*
#define configKERNEL_INTERRUPT_PRIORITY         [dependent of processor]
#define configMAX_SYSCALL_INTERRUPT_PRIORITY    [dependent on processor and application]
#define configMAX_API_CALL_INTERRUPT_PRIORITY   [dependent on processor and application]
*/
#endif

#ifndef traceISR_ENTER
#define traceISR_ENTER()
#endif
#ifndef traceISR_EXIT
#define traceISR_EXIT()
#endif
#ifndef traceISR_EXIT_TO_SCHEDULER
#define traceISR_EXIT_TO_SCHEDULER()
#endif

#if FREE_RTOS_KERNEL_SMP // set by the RP2040 SMP port of FreeRTOS
/* SMP port only */
#define configNUM_CORES 2
#define configTICK_CORE 0
#define configRUN_MULTIPLE_PRIORITIES 1
#define configUSE_CORE_AFFINITY 1
#endif

#if defined(MCU_rp2350)
#define configSUPPORT_PICO_SYNC_INTEROP 0
#define configSUPPORT_PICO_TIME_INTEROP 0
#define configUSE_DCP_SAVE_RESTORE 0
#define configENABLE_FPU 1
#define configENABLE_TRUSTZONE 0
#define configRUN_FREERTOS_SECURE_ONLY 1
#define configNUMBER_OF_CORES 1
#define configTICK_CORE 0
#else
/* RP2040 specific */
#define configSUPPORT_PICO_SYNC_INTEROP 0
#define configSUPPORT_PICO_TIME_INTEROP 0
#define configENABLE_FPU 0
#define configENABLE_TRUSTZONE 0
#define configRUN_FREERTOS_SECURE_ONLY 0
#define configNUMBER_OF_CORES 1
#define configTICK_CORE 0
#endif

/* Tick type width definitions for FreeRTOS ports expecting V11+ definitions */
#ifndef TICK_TYPE_WIDTH_16_BITS
#define TICK_TYPE_WIDTH_16_BITS 1
#endif
#ifndef TICK_TYPE_WIDTH_32_BITS
#define TICK_TYPE_WIDTH_32_BITS 2
#endif
#ifndef configTICK_TYPE_WIDTH_IN_BITS
#define configTICK_TYPE_WIDTH_IN_BITS TICK_TYPE_WIDTH_32_BITS
#endif

/* Lightweight assert without dragging in newlib libc abort/assert strings */
#define configASSERT(x)                                                                                                \
    if ((x) == 0) {                                                                                                    \
        portDISABLE_INTERRUPTS();                                                                                      \
        for (;;) {                                                                                                     \
            __asm volatile("nop");                                                                                     \
        }                                                                                                              \
    }

/* Set the following definitions to 1 to include the API function, or zero
to exclude the API function. */
#if defined(MCU_stm32l072)
// The HHKB matrix task raises itself around the scan (see hhkb matrix.c).
#define INCLUDE_vTaskPrioritySet 1
#else
#define INCLUDE_vTaskPrioritySet 0
#endif
#define INCLUDE_uxTaskPriorityGet 0
#define INCLUDE_vTaskDelete 0
#define INCLUDE_vTaskSuspend 1
#define INCLUDE_vTaskDelayUntil 1
#define INCLUDE_vTaskDelay 1
#define INCLUDE_xTaskGetSchedulerState 1
#define INCLUDE_xTaskGetCurrentTaskHandle 1
#define INCLUDE_uxTaskGetStackHighWaterMark 1
#define INCLUDE_xTaskGetIdleTaskHandle 0
#define INCLUDE_eTaskGetState 0
#define INCLUDE_xTimerPendFunctionCall 0
#define INCLUDE_xTaskAbortDelay 0
#define INCLUDE_xTaskGetHandle 0
#define INCLUDE_xTaskResumeFromISR 0
#define INCLUDE_xQueueGetMutexHolder 0

/* A header file that defines trace macro can be included here. */

#endif /* FREERTOS_CONFIG_H */

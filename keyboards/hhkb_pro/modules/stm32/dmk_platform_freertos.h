#pragma once

#ifndef configCPU_CLOCK_HZ
#define configCPU_CLOCK_HZ (32000000UL)
#endif
#ifndef configTOTAL_HEAP_SIZE
#define configTOTAL_HEAP_SIZE (2 * 1024)
#endif
#ifndef vPortSVCHandler
#define vPortSVCHandler SVC_Handler
#define xPortPendSVHandler PendSV_Handler
#define xPortSysTickHandler SysTick_Handler
#endif


#ifdef HHKB_HYBRID
#define configUSE_TICKLESS_IDLE 1
#endif
#define configMINIMAL_STACK_SIZE (configSTACK_DEPTH_TYPE)80
#ifndef DMK_FREERTOS_MUTEXES
#define configUSE_MUTEXES 0
#define configUSE_RECURSIVE_MUTEXES 0
#endif
#ifndef configSUPPORT_DYNAMIC_ALLOCATION
#define configSUPPORT_DYNAMIC_ALLOCATION 0
#endif
#define INCLUDE_vTaskPrioritySet 1

// The HHKB scan fills most of its 1 ms period at the same priority as the USB
// and key tasks (task_internal.h). With time slicing, the tick that lands
// mid-scan round-robins the matrix task out whenever a peer is ready, which
// stretches the scan past its deadline (observed: work_max ~2x raw scan and
// a missed scan whenever the once-per-second diagnostics print). The matrix
// task already yields at the end of every loop, so peers still run each scan.
#define configUSE_TIME_SLICING 0

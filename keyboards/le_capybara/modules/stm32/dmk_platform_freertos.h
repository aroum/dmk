#pragma once

#ifndef configCPU_CLOCK_HZ
#define configCPU_CLOCK_HZ (48000000UL)
#endif
#ifndef configTOTAL_HEAP_SIZE
#define configTOTAL_HEAP_SIZE (1536)
#endif
#ifndef vPortSVCHandler
#define vPortSVCHandler SVC_Handler
#define xPortPendSVHandler PendSV_Handler
#define xPortSysTickHandler SysTick_Handler
#endif

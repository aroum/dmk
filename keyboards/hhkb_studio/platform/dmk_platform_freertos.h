#pragma once

#include "studio_clock.h"

#define configCPU_CLOCK_HZ STUDIO_HCLK_HZ
#define vPortSVCHandler SVC_Handler
#define xPortPendSVHandler PendSV_Handler
#define xPortSysTickHandler SysTick_Handler

#define configKERNEL_INTERRUPT_PRIORITY (15U << 4)
#define configMAX_SYSCALL_INTERRUPT_PRIORITY (5U << 4)

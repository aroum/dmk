#ifndef EXTERNAL_PLATFORM_TARGET
#error External platform target callback was not executed
#endif
#include "FreeRTOS.h"

_Static_assert(configMINIMAL_STACK_SIZE == 96, "Platform FreeRTOS header was not applied");
int external_platform_module_probe;

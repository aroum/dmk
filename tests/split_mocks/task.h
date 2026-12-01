#ifndef SPLIT_TEST_TASK_H
#define SPLIT_TEST_TASK_H
#include "FreeRTOS.h"
#ifdef MATRIX_SCAN_IRQ
TaskHandle_t xTaskGetCurrentTaskHandle(void);
void vTaskNotifyGiveFromISR(TaskHandle_t task, BaseType_t *woken);
uint32_t ulTaskNotifyTake(BaseType_t clear, TickType_t timeout);
#endif
#endif

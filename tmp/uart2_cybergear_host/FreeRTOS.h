#pragma once
#include "mock_can.h"
#define configSTACK_DEPTH_TYPE uint32_t
#define __attribute__(x)
typedef void (*TaskFunction_t)(void *);
TickType_t xTaskGetTickCount(void);
BaseType_t xQueueReset(QueueHandle_t);
BaseType_t xQueuePeek(QueueHandle_t, void *, TickType_t);

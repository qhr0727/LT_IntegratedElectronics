/* Host-only FreeRTOS types for the synchronous SPI tests. */
#ifndef TEST_FREERTOS_H
#define TEST_FREERTOS_H

#include <stdint.h>

typedef int BaseType_t;
typedef uint32_t TickType_t;

#define pdTRUE                 1
#define pdFALSE                0
#define portMAX_DELAY          UINT32_MAX
#define configTICK_RATE_HZ     1000U
#define portTICK_PERIOD_MS     1U

BaseType_t xPortIsInsideInterrupt(void);

#endif

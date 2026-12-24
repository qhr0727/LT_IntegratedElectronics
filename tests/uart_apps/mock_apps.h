/** @brief APP 集成测试边界。实际运行调度器、DMA 和中断由板测覆盖。 */
#ifndef MOCK_APPS_H
#define MOCK_APPS_H

#include "mock_instance_freertos.h"

#define portTICK_PERIOD_MS 1U
#define pdMS_TO_TICKS(ms) (ms)
#define taskYIELD() ((void)0)

TickType_t xTaskGetTickCount(void);
BaseType_t xTaskNotifyGive(TaskHandle_t task);
uint32_t ulTaskNotifyTake(BaseType_t clear, TickType_t wait);
UBaseType_t uxTaskGetStackHighWaterMark(TaskHandle_t task);
void vTaskSuspend(TaskHandle_t task);
QueueHandle_t xQueueCreateStatic(UBaseType_t count, UBaseType_t size, uint8_t *data, StaticQueue_t *q);
BaseType_t xQueueSend(QueueHandle_t q, const void *item, TickType_t wait);
BaseType_t xQueueReceive(QueueHandle_t q, void *item, TickType_t wait);
UBaseType_t uxQueueMessagesWaiting(QueueHandle_t q);

#endif

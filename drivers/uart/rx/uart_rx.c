/**
 * @file uart_rx.c
 * @brief 静态接收对象注册、异步启停请求和任务入口检查。
 */
#include "uart_registry.h"
#include "uart_rx_internal.h"
#include "uart_rx_backend.h"
#include "uart_rx_frontend.h"

bool UartRx_Init(const UartRx_Resources *resources, const UartRx_Config *config)
{
    if ((config == NULL) || (resources == NULL) || (config->taskName == NULL) ||
        (config->taskEntry == NULL) || (config->priority >= configMAX_PRIORITIES) ||
        (xTaskGetSchedulerState() != taskSCHEDULER_NOT_STARTED))
    {
        return false;
    }
    UartBinding *port = UartHw_Find(config->channel);
    if ((port == NULL) || (port->rx != NULL) ||
        (!port->hardware.fullDuplex && (port->tx != NULL)) ||
        !UartRegistry_CheckRx(resources))
    {
        return false;
    }

    UartRx_Object *rx = resources->object;
    /* 注册检查已确认存储有效且容量在 1 至 RING_BUFFER_MAX_SIZE 之间。 */
    ring_buf_init(&rx->ring, (uint32_t)resources->capacity, resources->ring);
    SemaphoreHandle_t wake = xSemaphoreCreateBinaryStatic(resources->wake);
    if ((wake == NULL) ||
        !UartRxFrontend_Init(&rx->frontend, &port->hardware, &rx->ring, resources->dma, wake, rx))
    {
        return false;
    }
    UartRxBackend_Init(&rx->backend, &rx->ring, wake);
    rx->task = xTaskCreateStatic(config->taskEntry, config->taskName, resources->words,
                                 config->taskArgument, config->priority, resources->stack,
                                 resources->task);
    if (rx->task == NULL)
    {
        UartRxFrontend_Release(&rx->frontend);
        return false;
    }
    port->rx = resources;
    return true;
}

/** @brief 只返回已完成静态注册的对象，通道绑定在调度开始后保持不变。 */
static UartRx_Object *Find(uint16_t channel)
{
    const UartBinding *port = UartHw_Find(channel);
    return ((port != NULL) && (port->rx != NULL)) ? port->rx->object : NULL;
}

bool UartRx_Start(uint16_t channel)
{
    UartRx_Object *rx = Find(channel);
    return (rx != NULL) && UartRxBackend_RequestStart(&rx->backend);
}

bool UartRx_Stop(uint16_t channel)
{
    UartRx_Object *rx = Find(channel);
    return (rx != NULL) && UartRxBackend_RequestStop(&rx->backend, &rx->frontend);
}

UartRx_State UartRx_GetState(uint16_t channel)
{
    const UartRx_Object *rx = Find(channel);
    return (rx != NULL) ? UartRxBackend_GetState(&rx->backend) : UART_RX_UNINITIALIZED;
}

void UartRx_Process(uint16_t channel, UartRx_ParseFn parse, void *context)
{
    UartRx_Object *rx = Find(channel);
    if ((rx != NULL) && (parse != NULL) && (xTaskGetCurrentTaskHandle() == rx->task))
    {
        UartRxBackend_Process(&rx->backend, &rx->frontend, parse, context);
    }
}

void UartRx_HandleInterrupt(UartRx_Object *rx, UartRx_Event event, BaseType_t *woken)
{
    if (!UartRxFrontend_HandleInterrupt(&rx->frontend, event, woken))
    {
        UartRxBackend_RequestStopFromISR(&rx->backend, woken);
    }
}

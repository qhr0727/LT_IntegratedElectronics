/**
 * @file uart_rx.c
 * @brief 按 UART 硬件实例号注册接收对象，分派任务请求和中断事件。
 * @details 每路接收对象由上层静态分配。前端负责硬件控制和中断采集，
 *          后端负责启停状态和任务中的数据解析。
 */

#include "uart.h"

#include <stddef.h>

#include "Lpuart_Uart_Ip.h"
#include "uart_rx_backend.h"
#include "uart_rx_frontend.h"

/** @brief 静态描述在调度器启动前注册，运行期间仅按实例号读取。 */
static const UartRx_Resources *s_rxByInstance[LPUART_INSTANCE_COUNT];

static UartRx_Object *UartRx_Find(uint8_t uartInstance)
{
    if ((uartInstance >= LPUART_INSTANCE_COUNT) || (NULL == s_rxByInstance[uartInstance]))
    {
        return NULL;
    }
    return s_rxByInstance[uartInstance]->object;
}

/** @brief 初始化 ring 和内核对象前排除重复注册，避免覆盖已运行实例的存储。 */
static bool UartRx_ResourcesUnique(const UartRx_Resources *resources)
{
    uint32_t index;

    for (index = 0U; index < LPUART_INSTANCE_COUNT; ++index)
    {
        const UartRx_Resources *prev = s_rxByInstance[index];

        if ((NULL != prev) && ((resources->object == prev->object) ||
            (resources->ring == prev->ring) || (resources->ringData == prev->ringData) ||
            (resources->wake == prev->wake) || (resources->stack == prev->stack) ||
            (resources->taskStorage == prev->taskStorage)))
        {
            return false;
        }
    }
    return true;
}

/** @brief 任务创建成功后才允许启停和中断分派。调用方的配置可在返回后释放。 */
bool UartRx_Init(const UartRx_Resources *resources, const UartRx_Config *config)
{
    UartRx_Object *object;
    SemaphoreHandle_t wake;

    if ((NULL == resources) || (NULL == config) || (NULL == config->taskEntry) ||
        (NULL == config->taskName) || (config->priority >= configMAX_PRIORITIES) ||
        (config->uartInstance >= LPUART_INSTANCE_COUNT) ||
        (NULL != s_rxByInstance[config->uartInstance]) ||
        (taskSCHEDULER_NOT_STARTED != xTaskGetSchedulerState()))
    {
        return false;
    }
    if ((NULL == resources->object) || (NULL == resources->ring) ||
        (NULL == resources->ringData) || (NULL == resources->wake) ||
        (NULL == resources->taskStorage) || (NULL == resources->stack) ||
        (0U == resources->ringSize) || (resources->ringSize > RING_BUFFER_MAX_SIZE) ||
        (0U == resources->stackWords) || !UartRx_ResourcesUnique(resources))
    {
        return false;
    }

    object = resources->object;
    ring_buf_init(resources->ring, resources->ringSize, resources->ringData);
    wake = xSemaphoreCreateBinaryStatic(resources->wake);
    if (NULL == wake)
    {
        return false;
    }

    /* 前端在中断中唤醒后端，启停请求共用本路的同一个信号量。 */
    if (!UartRxFrontend_Init(&object->frontend, config->uartInstance, resources->ring, wake))
    {
        return false;
    }
    UartRxBackend_Init(&object->backend, resources->ring, wake);
    object->task = xTaskCreateStatic(config->taskEntry, config->taskName, resources->stackWords,
                                     config->taskArgument, config->priority, resources->stack,
                                     resources->taskStorage);
    if (NULL == object->task)
    {
        return false;
    }
    s_rxByInstance[config->uartInstance] = resources;
    return true;
}

/** @brief 提交启动请求，由接收任务在 UartRx_Process 中启动硬件。 */
bool UartRx_Start(uint8_t uartInstance)
{
    UartRx_Object *object = UartRx_Find(uartInstance);

    if (NULL == object)
    {
        return false;
    }
    return UartRxBackend_RequestStart(&object->backend);
}

/** @brief 提交停止请求并立即阻断接收，由接收任务在 UartRx_Process 中完成停收。 */
bool UartRx_Stop(uint8_t uartInstance)
{
    UartRx_Object *object = UartRx_Find(uartInstance);

    if (NULL == object)
    {
        return false;
    }
    return UartRxBackend_RequestStop(&object->backend, &object->frontend);
}

/** @brief 通过后端接口读取受临界区保护的接收状态。 */
UartRx_State UartRx_GetState(uint8_t uartInstance)
{
    UartRx_Object *object = UartRx_Find(uartInstance);

    if (NULL == object)
    {
        return UART_RX_UNINITIALIZED;
    }
    return UartRxBackend_GetState(&object->backend);
}

/**
 * @brief 将本路接收对象和解析器交给后端处理。
 * @note 未注册的实例或空解析函数会使本次调用直接返回。
 */
void UartRx_Process(uint8_t uartInstance, UartRx_ParseFn parse,
                    void *parserContext)
{
    UartRx_Object *object = UartRx_Find(uartInstance);

    if ((NULL != object) && (NULL != parse))
    {
        UartRxBackend_Process(&object->backend, &object->frontend,
                             parse, parserContext);
    }
}

/**
 * @brief 按 UART 实例号将中断事件分派给对应前端。
 * @note 分派与采集均在当前中断中执行，忽略未注册实例的事件。
 */
void UartRx_HandleInterrupt(uint8_t uartInstance, UartRxFrontend_Event event)
{
    UartRx_Object *object = UartRx_Find(uartInstance);
    BaseType_t taskWoken = pdFALSE;

    if (NULL != object)
    {
        if (UART_RX_FRONTEND_STOP_REQUIRED ==
            UartRxFrontend_HandleInterrupt(&object->frontend, event, &taskWoken))
        {
            /* 接收任务恢复执行前，先发布本路停收状态。 */
            UartRxBackend_RequestStopFromISR(&object->backend);
        }
        portYIELD_FROM_ISR(taskWoken);
    }
}

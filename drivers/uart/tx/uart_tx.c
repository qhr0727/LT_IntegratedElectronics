/**
 * @file uart_tx.c
 * @brief 静态报文池、双指针队列和独立的发送任务。HAL 负责 DMA 及线路完成判定。
 */
#include "uart_tx_internal.h"
#include "uart_hw.h"
#include "uart_registry.h"
#include <string.h>

/** @brief 按最长帧 8E2 估算线路耗时并留出调度余量。保留有限超时以便复核漏中断。 */
static TickType_t Timeout(const UartTx_Object *tx)
{
    if (tx->timeout != 0U)
    {
        return tx->timeout;
    }
    const uint32_t baud = tx->hardware->baudrate;
    const uint64_t bits = (uint64_t)tx->activeBlock->length * 12U;
    const uint64_t wireMs = (bits * 1000U + baud - 1U) / baud;
    const uint64_t waitMs = (wireMs + 25U < 50U) ? 50U : wireMs + 25U;
    const uint64_t ticks = (waitMs * configTICK_RATE_HZ + 999U) / 1000U;
    return (ticks >= portMAX_DELAY) ? (portMAX_DELAY - 1U) : (TickType_t)ticks;
}

void UartTx_HandleInterrupt(UartTx_Object *tx, bool success, BaseType_t *woken)
{
    if (tx->awaiting)
    {
        tx->success = success;
        tx->awaiting = false;
        (void)xSemaphoreGiveFromISR(tx->complete, woken);
    }
}

/** @brief 先清上次残留的通知，再开放本次通知。HAL 返回前就可能发生终止回调。 */
static hal_status_t Start(UartTx_Object *tx)
{
    const struct UartHardware *hw = tx->hardware;
    if (xSemaphoreTake(hw->mutex, portMAX_DELAY) != pdTRUE)
    {
        return HAL_STATUS_BUSY;
    }
    (void)xSemaphoreTake(tx->complete, 0U);
    tx->success = false;
    tx->awaiting = true;
    const hal_status_t result = hal_uart_send_async(hw->uart, tx->activeBlock->data,
                                                    tx->activeBlock->length);
    if (result != HAL_STATUS_OK)
    {
        tx->awaiting = false;
    }
    (void)xSemaphoreGive(hw->mutex);
    return result;
}

/**
 * @brief 只在 HAL 确认不再访问本块后返回。等待超时先复核硬件，避免漏中断导致误报。
 * @note 中止失败仍持有报文块。若中断先一步完成，沿用中断结果，不覆盖成功通知。
 */
static bool Finish(UartTx_Object *tx)
{
    const struct UartHardware *hw = tx->hardware;
    TickType_t wait = Timeout(tx);
    while (xSemaphoreTake(tx->complete, wait) != pdTRUE)
    {
        if (xSemaphoreTake(hw->mutex, portMAX_DELAY) == pdTRUE)
        {
            if (tx->awaiting && (hal_uart_finish_tx(hw->uart) == HAL_STATUS_OK))
            {
                tx->success = true;
                tx->awaiting = false;
            }
            if (tx->awaiting && (hal_uart_abort_tx(hw->uart, NULL) == HAL_STATUS_OK))
            {
                tx->awaiting = false;
            }
            (void)xSemaphoreGive(hw->mutex);
            if (!tx->awaiting)
            {
                break;
            }
        }
        wait = 1U;
    }
    return tx->success;
}

/** @brief 正常归还时队列必有空位。若操作异常，保留指针，避免漏还或重复发送。 */
static void ReturnBlock(UartTx_Object *tx, UartTx_Block *block)
{
    while (xQueueSend(tx->freeQueue, &block, 0U) != pdPASS)
    {
        vTaskDelay(1U);
    }
}

/** @brief 每次只处理队首一笔。临时拒绝时恢复队首，若回插失败则由本任务保留原指针。 */
static void TxTask(void *argument)
{
    UartTx_Object *tx = argument;
    for (;;)
    {
        if ((tx->activeBlock == NULL) &&
            (xQueueReceive(tx->readyQueue, &tx->activeBlock, portMAX_DELAY) != pdPASS))
        {
            continue;
        }

        const hal_status_t result = Start(tx);
        if ((result == HAL_STATUS_BUSY) || (result == HAL_STATUS_NOT_READY) ||
            (result == HAL_STATUS_WOULD_BLOCK))
        {
            if (xQueueSendToFront(tx->readyQueue, &tx->activeBlock, 0U) == pdPASS)
            {
                tx->activeBlock = NULL;
            }
            vTaskDelay(1U);
            continue;
        }

        const bool success = (result == HAL_STATUS_OK) && Finish(tx);
        taskENTER_CRITICAL();
        if (success)
        {
            ++tx->sent;
        }
        else
        {
            ++tx->failed;
        }
        taskEXIT_CRITICAL();
        ReturnBlock(tx, tx->activeBlock);
        tx->activeBlock = NULL;
    }
}

/** @brief 注册前填充空闲队列。失败时不发布绑定，也不在调度器启动前等待。 */
static bool CreateQueues(const UartTx_Resources *r)
{
    UartTx_Object *tx = r->object;
    tx->freeQueue = xQueueCreateStatic(r->count, sizeof(UartTx_Block *), r->freeData, r->freeQueue);
    tx->readyQueue = xQueueCreateStatic(r->count, sizeof(UartTx_Block *), r->readyData, r->readyQueue);
    tx->complete = xSemaphoreCreateBinaryStatic(r->complete);
    if ((tx->freeQueue == NULL) || (tx->readyQueue == NULL) || (tx->complete == NULL))
    {
        return false;
    }
    for (UBaseType_t i = 0; i < r->count; ++i)
    {
        UartTx_Block *block = &r->pool[i];
        if (xQueueSend(tx->freeQueue, &block, 0U) != pdPASS)
        {
            (void)xQueueReset(tx->freeQueue);
            return false;
        }
    }
    return true;
}

bool UartTx_Init(const UartTx_Resources *resources, const UartTx_Config *config)
{
    if ((config == NULL) || (config->taskName == NULL) || (config->priority >= configMAX_PRIORITIES) ||
        (config->transferTimeout == portMAX_DELAY) ||
        (xTaskGetSchedulerState() != taskSCHEDULER_NOT_STARTED))
    {
        return false;
    }
    UartBinding *port = UartHw_Find(config->channel);
    if ((port == NULL) || (port->tx != NULL) || (!port->hardware.fullDuplex && (port->rx != NULL)) ||
        !UartRegistry_CheckTx(resources))
    {
        return false;
    }
    UartTx_Object *tx = resources->object;
    *tx = (UartTx_Object){ .hardware = &port->hardware, .timeout = config->transferTimeout };
    if (!CreateQueues(resources))
    {
        return false;
    }
    tx->task = xTaskCreateStatic(TxTask, config->taskName, resources->words, tx, config->priority,
                                 resources->stack, resources->task);
    if (tx->task == NULL)
    {
        (void)xQueueReset(tx->freeQueue);
        return false;
    }
    port->tx = resources;
    return true;
}

bool UartTx_Submit(uint16_t channel, const uint8_t *data, size_t length, TickType_t timeout)
{
    UartBinding *port = UartHw_Find(channel);
    if ((port == NULL) || (port->tx == NULL) || (data == NULL) ||
        (length == 0U) || (length > UART_TX_BLOCK_CAPACITY))
    {
        return false;
    }
    /* HAL 要求每个字符的非数据位为零，不能将高位静默截掉。 */
    if (port->hardware.sevenBit)
    {
        for (size_t i = 0; i < length; ++i)
        {
            if ((data[i] & 0x80U) != 0U)
            {
                return false;
            }
        }
    }
    UartTx_Object *tx = port->tx->object;
    UartTx_Block *block;
    if (xQueueReceive(tx->freeQueue, &block, timeout) != pdPASS)
    {
        return false;
    }
    memcpy(block->data, data, length);
    block->length = length;
    if (xQueueSend(tx->readyQueue, &block, 0U) != pdPASS)
    {
        ReturnBlock(tx, block);
        return false;
    }
    return true;
}

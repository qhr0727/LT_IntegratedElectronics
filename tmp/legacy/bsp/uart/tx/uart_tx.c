/**
 * @file uart_tx.c
 * @brief 静态报文块的申请、提交、DMA 发送和归还。
 * @details 每块只归一方持有。多个提交任务从空闲队列取得独占写权，
 *          入队后由本路唯一的发送任务接管。ISR 只通知任务检查 DMA。
 */
#include "uart_tx_internal.h"

#include <stddef.h>
#include <string.h>

#include "uart.h"
#include "uart_hw.h"

#include "Dma_Ip.h"
#include "Mcal.h"
#include "OsIf.h"
#include "task.h"

/* 按 8N1 的每字符 10 位计算。DMA 等待和线路发送完成等待分别设置下限。 */
#define UART_TX_BITS_PER_CHAR (10U)
#define UART_TX_MIN_DMA_MS    (50U)
#define UART_TX_MIN_DRAIN_US  (500U)

/** @brief 每个实例拥有独立的发送队列和任务，运行期间绑定不变。 */
static const UartTx_Resources *s_txByInstance[LPUART_INSTANCE_COUNT];

static void UartTx_Task(void *argument);

static UartTx_Object *UartTx_Find(uint8_t uartInstance)
{
    if ((uartInstance >= LPUART_INSTANCE_COUNT) || (NULL == s_txByInstance[uartInstance]))
    {
        return NULL;
    }
    return s_txByInstance[uartInstance]->object;
}

/** @brief 在创建内核对象前检查队列控制块和队列存储是否存在交叉复用。 */
static bool UartTx_QueuesOverlap(const UartTx_Resources *a, const UartTx_Resources *b)
{
    return (a->freeQueue == b->freeQueue) || (a->freeQueue == b->readyQueue) ||
           (a->readyQueue == b->freeQueue) || (a->readyQueue == b->readyQueue) ||
           (a->freeData == b->freeData) || (a->freeData == b->readyData) ||
           (a->readyData == b->freeData) || (a->readyData == b->readyData);
}

/** @brief 同一路资源不得绑定到第二个实例，发送池也不能部分重叠。 */
static bool UartTx_ResourcesUnique(const UartTx_Resources *resources)
{
    uintptr_t start = (uintptr_t)resources->pool;
    uintptr_t end = (uintptr_t)&resources->pool[resources->blockCount];
    uint32_t index;

    for (index = 0U; index < LPUART_INSTANCE_COUNT; ++index)
    {
        const UartTx_Resources *prev = s_txByInstance[index];

        if (NULL == prev)
        {
            continue;
        }
        if ((resources->object == prev->object) || (resources->complete == prev->complete) ||
            (resources->stack == prev->stack) || (resources->taskStorage == prev->taskStorage) ||
            UartTx_QueuesOverlap(resources, prev) ||
            ((start < (uintptr_t)&prev->pool[prev->blockCount]) && (end > (uintptr_t)prev->pool)))
        {
            return false;
        }
    }
    return true;
}

/** @brief 归还一个独占块。空闲队列与池等长，正常归还始终有空位。 */
static bool UartTx_ReleaseBlock(UartTx_Object *self, UartTx_Block *block)
{
    return pdPASS == xQueueSend(self->freeQueue, &block, 0U);
}

/** @brief 每块初始只属于空闲队列，待发队列和完成信号量均为空。 */
static bool UartTx_CreateQueues(const UartTx_Resources *resources)
{
    UartTx_Object *object = resources->object;
    uint32_t block;

    object->freeQueue = xQueueCreateStatic(resources->blockCount, sizeof(UartTx_Block *),
                                           resources->freeData, resources->freeQueue);
    object->readyQueue = xQueueCreateStatic(resources->blockCount, sizeof(UartTx_Block *),
                                            resources->readyData, resources->readyQueue);
    object->complete = xSemaphoreCreateBinaryStatic(resources->complete);
    if ((NULL == object->freeQueue) || (NULL == object->readyQueue) || (NULL == object->complete))
    {
        return false;
    }
    for (block = 0U; block < resources->blockCount; ++block)
    {
        if (!UartTx_ReleaseBlock(object, &resources->pool[block]))
        {
            (void)xQueueReset(object->freeQueue);
            return false;
        }
    }
    return true;
}

/** @brief 检查发送配置和静态存储，填充空闲队列，最后创建发送任务并发布绑定。 */
bool UartTx_Init(const UartTx_Resources *resources, const UartTx_Config *config)
{
    const UartHardware *hardware;
    UartTx_Object *object;

    if ((NULL == resources) || (NULL == config) || (NULL == config->taskName) ||
        (config->priority >= configMAX_PRIORITIES) || (config->uartInstance >= LPUART_INSTANCE_COUNT) ||
        (NULL != s_txByInstance[config->uartInstance]) ||
        (taskSCHEDULER_NOT_STARTED != xTaskGetSchedulerState()))
    {
        return false;
    }
    hardware = UartHw_Find(config->uartInstance);
    if ((NULL == hardware) || (NULL == hardware->txDmaComplete) ||
        (0U == hardware->config->BaudRate) ||
        (LPUART_UART_IP_USING_DMA != hardware->config->TransferType) ||
        (hardware->config->TxDMAChannel == hardware->config->RxDMAChannel))
    {
        return false;
    }
    if ((NULL == resources->object) || (NULL == resources->pool) || (0U == resources->blockCount) ||
        (NULL == resources->freeQueue) || (NULL == resources->readyQueue) ||
        (NULL == resources->freeData) || (NULL == resources->readyData) ||
        (resources->freeQueue == resources->readyQueue) || (resources->freeData == resources->readyData) ||
        (NULL == resources->complete) || (NULL == resources->taskStorage) ||
        (NULL == resources->stack) || (0U == resources->stackWords) ||
        !UartTx_ResourcesUnique(resources))
    {
        return false;
    }
    if (!UartTx_CreateQueues(resources))
    {
        return false;
    }

    object = resources->object;
    object->hardware = hardware;
    object->activeBlock = NULL;
    object->awaitingDma = false;
    object->task = xTaskCreateStatic(UartTx_Task, config->taskName, resources->stackWords,
                                     object, config->priority, resources->stack, resources->taskStorage);
    if (NULL == object->task)
    {
        (void)xQueueReset(object->freeQueue);
        return false;
    }
    s_txByInstance[config->uartInstance] = resources;
    return true;
}

/** @brief 仅取块时允许阻塞。待发队列与池等长，持有一块时队列至少有一个空位。 */
bool UartTx_Submit(uint8_t uartInstance, const uint8_t *data, uint32_t length,
                   TickType_t timeout)
{
    UartTx_Object *self = UartTx_Find(uartInstance);
    UartTx_Block *block;

    if ((NULL == self) || (NULL == data) || (0U == length) ||
        (length > UART_TX_BLOCK_CAPACITY) ||
        (pdPASS != xQueueReceive(self->freeQueue, &block, timeout)))
    {
        return false;
    }

    (void)memcpy(block->data, data, length);
    block->length = (uint16_t)length;
    if (pdPASS != xQueueSend(self->readyQueue, &block, 0U))
    {
        bool released = UartTx_ReleaseBlock(self, block);

        configASSERT(released);
        (void)released;
        return false;
    }
    return true;
}

/**
 * @brief 仅本轮 DMA 完成或出错时唤醒发送任务，收尾和块回收均在任务中执行。
 * @note 新一轮启动时 RTD 会清 DONE。迟到的普通中断不能终止新一笔传输。
 *       同一次 IRQ 分派可能同时报告错误和整轮完成，只发布一次通知。
 */
void UartTx_HandleDmaInterrupt(uint8_t uartInstance)
{
    UartTx_Object *self = UartTx_Find(uartInstance);
    Dma_Ip_LogicChannelStatusType status;
    BaseType_t taskWoken = pdFALSE;

    if ((NULL == self) || !self->awaitingDma)
    {
        return;
    }
    if ((DMA_IP_STATUS_SUCCESS !=
         Dma_Ip_GetLogicChannelStatus(self->hardware->config->TxDMAChannel, &status)) ||
        (!status.Done && (0U == status.Errors) && (DMA_IP_CH_ERROR_STATE != status.ChStateValue)))
    {
        return;
    }
    self->awaitingDma = false;
    (void)xSemaphoreGiveFromISR(self->complete, &taskWoken);
    portYIELD_FROM_ISR(taskWoken);
}

/** @brief 清除上次超时后可能残留的通知，在重新允许中断前记录本次 DMA 等待状态。 */
static bool UartTx_StartDma(UartTx_Object *self, const UartTx_Block *block)
{
    Lpuart_Uart_Ip_StatusType result;

    (void)xSemaphoreTake(self->complete, 0U);
    MCAL_DATA_SYNC_BARRIER();

    /* 收发共用 CTRL 和 BAUD，启动发送时须防止 IDLE 中断同时重启接收。 */
    taskENTER_CRITICAL();
    result = Lpuart_Uart_Ip_AsyncSend(self->hardware->uartInstance, block->data, block->length);
    self->awaitingDma = (LPUART_UART_IP_STATUS_SUCCESS == result);
    taskEXIT_CRITICAL();
    return LPUART_UART_IP_STATUS_SUCCESS == result;
}

/**
 * @brief 等待 DMA 完成或出错，收到通知或等待超时后关闭 UART 发送 DMA 请求。
 * @note 按报文长度和波特率估算传输时间，向上取整到毫秒后增加 25 ms。超时时间不小于 50 ms。
 */
static void UartTx_WaitDma(UartTx_Object *self)
{
    const uint32_t baud = self->hardware->config->BaudRate;
    const uint32_t bits = self->activeBlock->length * UART_TX_BITS_PER_CHAR;
    const uint32_t timeoutMs = (bits * 1000U + baud - 1U) / baud + 25U;

    /* 正常完成和 DMA 错误共用信号量，超时也要检查通道并收尾。 */
    (void)xSemaphoreTake(self->complete, pdMS_TO_TICKS(
        (timeoutMs < UART_TX_MIN_DMA_MS) ? UART_TX_MIN_DMA_MS : timeoutMs));
    taskENTER_CRITICAL();
    self->awaitingDma = false;
    Lpuart_Uart_Ip_SetTxDmaCmd(self->hardware->base, FALSE);
    MCAL_DATA_SYNC_BARRIER();
    taskEXIT_CRITICAL();
}

/** @brief DMA 完成后，串口可能仍在发送最后一个字符。在临界区外等待 TC 置位。 */
static bool UartTx_WaitLineIdle(const UartHardware *hardware)
{
    const LPUART_Type *base = hardware->base;
    const uint32_t baud = hardware->config->BaudRate;

    /* 按两个字符的发送时间加 300 µs 计算超时时间，最小值为 500 µs。 */
    const uint32_t drainUs = (2U * UART_TX_BITS_PER_CHAR * 1000000U + baud - 1U) / baud + 300U;
    uint32_t reference = OsIf_GetCounter(LPUART_UART_IP_TIMEOUT_TYPE);
    uint32_t limit = OsIf_MicrosToTicks(
        (drainUs < UART_TX_MIN_DRAIN_US) ? UART_TX_MIN_DRAIN_US : drainUs,
        LPUART_UART_IP_TIMEOUT_TYPE);
    uint32_t elapsed = 0U;

    while (!Lpuart_Uart_Ip_GetStatusFlag(base, LPUART_UART_IP_TX_COMPLETE))
    {
        elapsed += OsIf_GetElapsed(&reference, LPUART_UART_IP_TIMEOUT_TYPE);
        if (elapsed >= limit)
        {
            return false;
        }
    }
    return true;
}

/**
 * @brief 检查 DMA 和 UART 的发送状态，确定当前发送块能否回收。
 * @details DMA 不再读取发送块后，若 RTD 仍忙，先等待串口发送完成。
 *          DMA 正常完成或通道进入错误状态时调用 RTD 回调，其他情况由 RTD 中止发送。
 * @return 可以安全回收发送块时返回 true，否则返回 false。返回值不表示报文发送成功。
 */
static bool UartTx_Finish(UartTx_Object *self)
{
    const UartHardware *hardware = self->hardware;
    const uint32_t channel = hardware->config->TxDMAChannel;
    Dma_Ip_LogicChannelStatusType status;
    Lpuart_Uart_Ip_StatusType result;

    if ((DMA_IP_STATUS_SUCCESS != Dma_Ip_GetLogicChannelStatus(channel, &status)) ||
        status.Active)
    {
        return false;
    }

    result = Lpuart_Uart_Ip_GetTransmitStatus(hardware->uartInstance, NULL_PTR);
    if (LPUART_UART_IP_STATUS_BUSY == result)
    {
        if (!UartTx_WaitLineIdle(hardware))
        {
            return false;
        }

        /* TC 已置位，在临界区内调用 RTD 完成或中止发送，避免与接收端并发修改共享寄存器。 */
        taskENTER_CRITICAL();
        if ((status.Done && (0U == status.Errors)) ||
            (DMA_IP_CH_ERROR_STATE == status.ChStateValue))
        {
            hardware->txDmaComplete();
        }
        else
        {
            (void)Lpuart_Uart_Ip_AbortSendingData(hardware->uartInstance);
        }
        taskEXIT_CRITICAL();
        result = Lpuart_Uart_Ip_GetTransmitStatus(hardware->uartInstance, NULL_PTR);
        if (LPUART_UART_IP_STATUS_BUSY == result)
        {
            return false;
        }
    }

    /* 整轮正常结束时 DREQ 已清 ERQ。错误或终止时显式关断，并在回收前复核。 */
    if (LPUART_UART_IP_STATUS_SUCCESS != result)
    {
        const Dma_Ip_LogicChannelGlobalListType disable = {DMA_IP_CH_SET_EN_HARDWARE_REQ, 0U};

        if (DMA_IP_STATUS_SUCCESS != Dma_Ip_SetLogicChannelGlobalList(channel, &disable, 1U))
        {
            return false;
        }
        MCAL_DATA_SYNC_BARRIER();
    }
    return (DMA_IP_STATUS_SUCCESS == Dma_Ip_GetLogicChannelStatus(channel, &status)) &&
           !status.Active && (0U == status.Errors) && (DMA_IP_CH_ERROR_STATE != status.ChStateValue);
}

/**
 * @brief 每次调用至多处理一条报文，优先检查上次尚未回收的发送块。
 * @note 无法确认传输结束时保留当前块，稍后重试回收。
 */
static void UartTx_Process(UartTx_Object *self)
{
    if (NULL == self->activeBlock)
    {
        if (pdPASS != xQueueReceive(self->readyQueue, &self->activeBlock, portMAX_DELAY))
        {
            return;
        }
        if (!UartTx_StartDma(self, self->activeBlock))
        {
            /* RTD 尚未接管本块。放回队首维持原提交顺序，避免忙等。 */
            BaseType_t queued = xQueueSendToFront(self->readyQueue, &self->activeBlock, 0U);

            configASSERT(pdPASS == queued);
            if (pdPASS == queued)
            {
                self->activeBlock = NULL;
            }
            vTaskDelay(1U);
            return;
        }

        UartTx_WaitDma(self);
    }

    if (UartTx_Finish(self) && UartTx_ReleaseBlock(self, self->activeBlock))
    {
        self->activeBlock = NULL;
    }
    else
    {
        vTaskDelay(1U);
    }
}

/** @brief 各路 TX 任务使用同一入口，参数始终指向该路的静态对象。 */
static void UartTx_Task(void *argument)
{
    UartTx_Object *self = argument;

    for (;;)
    {
        UartTx_Process(self);
    }
}

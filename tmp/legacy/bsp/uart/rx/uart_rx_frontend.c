/**
 * @file uart_rx_frontend.c
 * @brief 控制循环 DMA 接收，在中断中采集数据并唤醒接收任务。
 * @details UART 的 RE 控制接收器。接收 DMA 请求依次受 UART 的 RDMAE、
 *          DMAMUX 的 ENBL 和 DMA 的 ERQ 控制。阻断新请求后，
 *          仍须等待已开始的 DMA 传输结束。
 */
#include "uart_rx_frontend.h"

#include <stddef.h>

#include "Dma_Ip.h"
#include "Dma_Mux_Ip.h"
#include "Lpuart_Uart_Ip.h"
#include "Lpuart_Uart_Ip_HwAccess.h"
#include "Mcal.h"
#include "OsIf.h"

#include "ring_buffer.h"
#include "task.h"
#include "uart_hw.h"

/**
 * @brief 按硬件表中的 RX 路由更新单个 DMAMUX 通道，仅在副本中修改 ENBL 位。
 * @note RTD 配置接口不可重入。单核下由 OsIf 区分任务和 ISR，保护单路写入及同步屏障。
 */
static void UartRxFrontend_SetMux(const UartRxFrontend *self, bool enable)
{
    Dma_Mux_Ip_ChannelConfigType channel = self->hardware->rxMux;
    const Dma_Mux_Ip_ConfigType config = {1U, &channel};

    if (!enable)
    {
        channel.ConfigValue &= (uint8_t)~DMAMUX_CHCFG_ENBL_MASK;
    }
    OsIf_SuspendAllInterrupts();
    Dma_Mux_Ip_Init(&config);
    MCAL_DATA_SYNC_BARRIER();
    OsIf_ResumeAllInterrupts();
}

/**
 * @brief 清除 DMA 的 ERQ，阻止该通道继续接受硬件请求。
 * @note GlobalList 在 READY 状态也可用，避免依赖通道已进入 TRANSFER。
 *       内存屏障确保寄存器写入完成，调用方仍须等待正在进行的传输结束。
 */
static bool UartRxFrontend_DisableDma(UartRxFrontend *self)
{
    const Dma_Ip_LogicChannelGlobalListType request =
    {
        DMA_IP_CH_SET_EN_HARDWARE_REQ, 0U
    };
    Dma_Ip_ReturnType result;

    result = Dma_Ip_SetLogicChannelGlobalList(self->dmaLogicChannel, &request, 1U);
    MCAL_DATA_SYNC_BARRIER();
    return DMA_IP_STATUS_SUCCESS == result;
}

/**
 * @brief 阻断新请求后轮询 DMA 的 Active 标志，确认当前写入已结束。
 * @return 通道不再活动时返回 true，状态查询失败或等待超时时返回 false。
 */
static bool UartRxFrontend_WaitInactive(const UartRxFrontend *self)
{
    Dma_Ip_LogicChannelStatusType status;
    uint32_t reference = OsIf_GetCounter(LPUART_UART_IP_TIMEOUT_TYPE);
    uint32_t elapsed = 0U;
    uint32_t limit = OsIf_MicrosToTicks(LPUART_UART_IP_TIMEOUT_VALUE_US,
                                       LPUART_UART_IP_TIMEOUT_TYPE);
    Dma_Ip_ReturnType result;

    do
    {
        result = Dma_Ip_GetLogicChannelStatus(self->dmaLogicChannel, &status);
        if (DMA_IP_STATUS_SUCCESS != result)
        {
            return false;
        }
        if (!status.Active)
        {
            /* Active 清零只表示 DMA 已停止，通道仍可能有未清除的错误。 */
            MCAL_DATA_SYNC_BARRIER();
            return true;
        }
        elapsed += OsIf_GetElapsed(&reference, LPUART_UART_IP_TIMEOUT_TYPE);
    } while (elapsed < limit);

    return false;
}

/**
 * @brief 首次启动和 IDLE 重启前关闭请求，确认 DMA 已停稳且无错误。
 * @note RTD 先读 Errors，再读 Active。最后一次写可能在两次读取之间出错，
 *       因此停稳后须复查，确认无误后才允许补收尾部或重新配置 DMA。
 */
static bool UartRxFrontend_PrepareDma(UartRxFrontend *self)
{
    Dma_Ip_LogicChannelStatusType status;

    UartRxFrontend_SetMux(self, false);
    if (!UartRxFrontend_DisableDma(self) || !UartRxFrontend_WaitInactive(self))
    {
        return false;
    }
    if (DMA_IP_STATUS_SUCCESS != Dma_Ip_GetLogicChannelStatus(self->dmaLogicChannel, &status))
    {
        return false;
    }
    return !status.Active && (0U == status.Errors);
}

/**
 * @brief 在 RTD 启动接收后恢复循环 DMA 配置。
 * @pre DMAMUX 请求通路已关闭，DMA 通道的 ERQ 已清零。
 * @details RTD 按单次传输设置 DREQ。清除 DREQ 后，主循环结束时仍可接收硬件请求。
 *          目的地址按缓冲区长度回退，CITER 从 BITER 重装，下一轮从缓冲区起始地址写入。
 */
static bool UartRxFrontend_SetCircular(UartRxFrontend *self)
{
    /* 固定参数表由各实例共享，使用静态只读存储以减少 ISR 栈开销。 */
    static const Dma_Ip_LogicChannelTransferListType parameters[] =
    {
        {DMA_IP_CH_SET_SOURCE_SIGNED_LAST_ADDR_ADJ, 0U},
        {DMA_IP_CH_SET_DESTINATION_SIGNED_LAST_ADDR_ADJ,
         (uint32_t)(-(int32_t)UART_RX_DMA_BUFFER_SIZE)},
        {DMA_IP_CH_SET_SOURCE_MODULO, 0U},
        {DMA_IP_CH_SET_DESTINATION_MODULO, 0U},
        {DMA_IP_CH_SET_MINORLOOP_EN_SRC_OFFSET, 0U},
        {DMA_IP_CH_SET_MINORLOOP_EN_DST_OFFSET, 0U},
        {DMA_IP_CH_SET_MINORLOOP_EN_LINK, 0U},
        {DMA_IP_CH_SET_MAJORLOOP_EN_LINK, 0U},
        {DMA_IP_CH_SET_CONTROL_EN_HALF_MAJOR_INTERRUPT, 1U},
        {DMA_IP_CH_SET_CONTROL_EN_MAJOR_INTERRUPT, 1U},
        {DMA_IP_CH_SET_CONTROL_DIS_AUTO_REQUEST, 0U}
    };
    Dma_Ip_ReturnType result;

    result = Dma_Ip_SetLogicChannelTransferList(self->dmaLogicChannel,
        parameters, (uint32_t)(sizeof(parameters) / sizeof(parameters[0U])));
    return DMA_IP_STATUS_SUCCESS == result;
}

/**
 * @brief 启动循环 DMA 接收，供接收任务首次启动和 IDLE 中断重启时使用。
 * @pre 新请求已被阻断，DMA 已停止。任务在临界区内调用，IDLE 中断与接收 DMA 中断同级。
 * @details RTD 启动接收时会使能 ERQ。保持 DMAMUX 关闭，直至循环参数和采集位置
 *          均已就绪，避免硬件在配置完成前写入缓冲区。
 */
static bool UartRxFrontend_Arm(UartRxFrontend *self)
{
    Lpuart_Uart_Ip_StatusType uartResult;
    Dma_Ip_ReturnType dmaResult;

    /* 由 RTD 建立接收状态、缓冲地址和基础 TCD，保持其内部状态一致性。 */
    uartResult = Lpuart_Uart_Ip_AsyncReceive(self->hardware->uartInstance,
        self->dmaBuffer, UART_RX_DMA_BUFFER_SIZE);
    if (LPUART_UART_IP_STATUS_SUCCESS != uartResult)
    {
        return false;
    }
    if (!UartRxFrontend_DisableDma(self) || !UartRxFrontend_SetCircular(self))
    {
        return false;
    }

    /* 复位采集位置，确保循环参数与软件进度就绪后再放行请求。 */
    self->lastDmaPosition = 0U;
    MCAL_DATA_SYNC_BARRIER();
    dmaResult = Dma_Ip_SetLogicChannelCommand(self->dmaLogicChannel,
                                            DMA_IP_CH_SET_HARDWARE_REQUEST);
    if (DMA_IP_STATUS_SUCCESS != dmaResult)
    {
        return false;
    }
    UartRxFrontend_SetMux(self, true);
    return true;
}

/**
 * @brief 将 DMA 缓冲区中新增的字节复制到环形缓冲区，发生回卷时分两段复制。
 * @param[in,out] self 本路接收前端，保存上次采集结束时的 DMA 写入位置。
 * @param[out] copied 本次实际写入环形缓冲区的字节数。
 * @return 成功读取有效的 DMA 位置时返回 true。读取失败或剩余计数越界时返回 false。
 * @note DMA 在 CPU 进入临界区后仍可继续写入。写入位置相同时无法区分未写入和恰好写满一轮，
 *       中断必须在未采集的数据被覆盖前完成复制。
 */
static bool UartRxFrontend_Collect(UartRxFrontend *self, uint32_t *copied)
{
    uint32_t remaining;
    uint32_t position;
    Dma_Ip_ReturnType result;

    *copied = 0U;
    result = Dma_Ip_GetLogicChannelParam(self->dmaLogicChannel,
                                        DMA_IP_CH_GET_CURRENT_ITER_COUNT,
                                        &remaining);
    if ((DMA_IP_STATUS_SUCCESS != result) || (remaining > UART_RX_DMA_BUFFER_SIZE))
    {
        return false;
    }

    /* 每次 DMA 请求搬运一个字节。CITER 为本轮剩余字节数，计数归零和重装后的位置均为 0。 */
    position = (UART_RX_DMA_BUFFER_SIZE - remaining) % UART_RX_DMA_BUFFER_SIZE;
    MCAL_DATA_SYNC_BARRIER();
    if (position < self->lastDmaPosition)
    {
        /* 写入位置已回卷，先复制上一轮末尾的数据，再从缓冲区起始位置继续。 */
        *copied = ring_buf_put(self->ring, &self->dmaBuffer[self->lastDmaPosition],
                              UART_RX_DMA_BUFFER_SIZE - self->lastDmaPosition);
        self->lastDmaPosition = 0U;
    }
    if (position > self->lastDmaPosition)
    {
        *copied += ring_buf_put(self->ring, &self->dmaBuffer[self->lastDmaPosition],
                               position - self->lastDmaPosition);
    }

    /* 环形缓冲区空间不足时丢弃未写入的字节，仍推进采集位置，避免下次重复复制。 */
    self->lastDmaPosition = position;
    return true;
}

/** @brief 绑定本路硬件、ring 和唤醒信号量，接收硬件保持停止。 */
bool UartRxFrontend_Init(UartRxFrontend *self, uint8_t uartInstance,
                         struct ring_buf *ring, SemaphoreHandle_t wake)
{
    const UartHardware *hardware = UartHw_Find(uartInstance);

    if ((NULL == hardware) || (LPUART_UART_IP_USING_DMA != hardware->config->TransferType))
    {
        return false;
    }
    self->hardware = hardware;
    self->dmaLogicChannel = hardware->config->RxDMAChannel;
    self->ring = ring;
    self->wake = wake;
    self->lastDmaPosition = 0U;
    self->receiveAllowed = false;
    return true;
}

/** @brief 在任务中等待 DMA 停止，再进入临界区启动循环接收。 */
bool UartRxFrontend_Start(UartRxFrontend *self)
{
    bool started;

    /* 等待和复查均在任务临界区外执行。 */
    if (!UartRxFrontend_PrepareDma(self))
    {
        return false;
    }

    /* RTD 在任务中通过 OsIf 嵌套进入 FreeRTOS 临界区。外层参与嵌套计数，
     * 保证 RTD 退出内层临界区后仍屏蔽接收中断，直至完成循环配置。 */
    taskENTER_CRITICAL();
    self->receiveAllowed = true;
    started = UartRxFrontend_Arm(self);
    if (!started)
    {
        UartRxFrontend_BlockRequests(self);
    }
    taskEXIT_CRITICAL();
    return started;
}

/** @brief 立即撤销接收许可并阻断新请求，等待 DMA 停止的操作由接收任务执行。 */
void UartRxFrontend_BlockRequests(UartRxFrontend *self)
{
    LPUART_Type *base = self->hardware->base;

    /* 优先撤销接收许可，禁止后续回调发布数据或通过 IDLE 重启接收。 */
    self->receiveAllowed = false;
    UartRxFrontend_SetMux(self, false);
    Lpuart_Uart_Ip_SetRxDmaCmd(base, FALSE);

    /* 关闭接收相关中断，避免停收期间再次修改接收状态，同时保留发送控制位。 */
    base->CTRL &= ~(LPUART_CTRL_ILIE_MASK | LPUART_CTRL_RIE_MASK |
                    LPUART_CTRL_ORIE_MASK | LPUART_CTRL_NEIE_MASK |
                    LPUART_CTRL_FEIE_MASK | LPUART_CTRL_PEIE_MASK);
    Lpuart_Uart_Ip_SetReceiverCmd(base, FALSE);

    /* eDMA 出错时 RTD 可能拒绝清 ERQ。此时请求源已关闭，任务收尾时再次确认。 */
    (void)UartRxFrontend_DisableDma(self);
}

/** @brief 在任务中等待 DMA 停止，通过 RTD 终止接收并确认接收器已关闭。 */
bool UartRxFrontend_Stop(UartRxFrontend *self)
{
    Lpuart_Uart_Ip_StatusType result;

    /* RTD 在出错时可能已清除接收忙标志，Abort 会跳过硬件停收。
     * 任务收尾时再次关闭请求通路和接收器，随后检查 RE 是否清零。 */
    taskENTER_CRITICAL();
    UartRxFrontend_BlockRequests(self);
    taskEXIT_CRITICAL();

    if (!UartRxFrontend_WaitInactive(self))
    {
        return false;
    }

    /* RTD 终止接收时会读改写收发共用的 CTRL 和 BAUD。暂停任务切换，避免发送任务并发写入。
     * 保留中断响应，避免在等待当前字符结束期间屏蔽其他串口。 */
    vTaskSuspendAll();
    result = Lpuart_Uart_Ip_AbortReceivingData(self->hardware->uartInstance);
    (void)xTaskResumeAll();

    /* RTD 的接收忙标志可能已清零，仍须检查 RE，确认接收器确已关闭。 */
    if ((LPUART_UART_IP_STATUS_SUCCESS != result) ||
        Lpuart_Uart_Ip_GetReceiverCmd(self->hardware->base))
    {
        return false;
    }

    /* Abort 通常会清除 RTD 记录的 DMA 错误。若 UART 已不忙，Abort 可能直接返回，
     * 此时仅在本路 DMA 停稳且仍有错误时清错，再确认 ERQ 已关闭。 */
    if (!UartRxFrontend_DisableDma(self))
    {
        Dma_Ip_LogicChannelStatusType status;

        if ((DMA_IP_STATUS_SUCCESS != Dma_Ip_GetLogicChannelStatus(self->dmaLogicChannel, &status)) ||
            status.Active || (0U == status.Errors))
        {
            return false;
        }
        if ((DMA_IP_STATUS_SUCCESS !=
             Dma_Ip_SetLogicChannelCommand(self->dmaLogicChannel, DMA_IP_CH_CLEAR_ERROR)) ||
            !UartRxFrontend_DisableDma(self))
        {
            return false;
        }
    }

    /* 清错后 RTD 通道可处于 READY，下一次设置传输参数也会清除旧中断标志。 */
    (void)Dma_Ip_SetLogicChannelCommand(self->dmaLogicChannel,
                                      DMA_IP_CH_CLEAR_INTERRUPT_STATUS);

    /* 前端只重置 DMA 采集位置，后端在解析回调返回后清空环形缓冲区。 */
    self->lastDmaPosition = 0U;
    return true;
}

/**
 * @brief 在 ISR 中采集新增字节，接收出错或 IDLE 恢复失败时阻断本路并请求收尾。
 * @note 未停稳的 DMA 尾部不可提交。正常 IDLE 在通知任务后恢复循环接收，
 *       重启失败时沿用本次唤醒，由分发入口在中断退出前发布停收状态。
 */
UartRxFrontend_Result UartRxFrontend_HandleInterrupt(UartRxFrontend *self,
    UartRxFrontend_Event event, BaseType_t *taskWoken)
{
    uint32_t copied = 0U;
    bool stopRequired = (UART_RX_FRONTEND_RX_ERROR == event);

    /* 忽略停收后的重复错误和待决中断，避免重新放行硬件请求。 */
    if (!self->receiveAllowed)
    {
        return UART_RX_FRONTEND_HANDLED;
    }
    if (UART_RX_FRONTEND_IDLE == event)
    {
        stopRequired = !UartRxFrontend_PrepareDma(self);
    }

    /* UART 与 DMA 中断同级，采集和重启期间允许 STM0 抢占。 */
    if (!stopRequired)
    {
        stopRequired = !UartRxFrontend_Collect(self, &copied);
    }
    if ((copied > 0U) || (UART_RX_FRONTEND_IDLE == event) || stopRequired)
    {
        (void)xSemaphoreGiveFromISR(self->wake, taskWoken);
    }
    if ((UART_RX_FRONTEND_IDLE == event) && !stopRequired)
    {
        stopRequired = !UartRxFrontend_Arm(self);
    }
    if (stopRequired)
    {
        UartRxFrontend_BlockRequests(self);
    }
    return stopRequired ? UART_RX_FRONTEND_STOP_REQUIRED : UART_RX_FRONTEND_HANDLED;
}

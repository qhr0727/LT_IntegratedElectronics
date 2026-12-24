/**
 * @file frontend_current_test.c
 * @brief 通过真实 CT 回调入口验证字节采集、任务唤醒及异常停收。
 * @note UART / DMA / RTD 是边界模型，不验证真实寄存器副作用和时延。
 */
#include "uart_rx_frontend.h"
#include "uart_hw.h"
#include "tx/uart_tx_internal.h"
#include "mock_frontend_current.h"
#include "project_config.h"
#include "data_structure/ring_buffer.h"
#include "util.h"

#include <stdio.h>
#include <string.h>

#define UART1_ROUTE (DMAMUX_CHCFG_ENBL_MASK | DMA_MUX_0_LPUART1_RECEIVE)
#define UART0_ROUTE (DMAMUX_CHCFG_ENBL_MASK | DMA_MUX_0_LPUART0_RECEIVE)
#define UART2_ROUTE (DMAMUX_CHCFG_ENBL_MASK | DMA_MUX_1_LPUART2_RECEIVE)
#define UART3_ROUTE (DMAMUX_CHCFG_ENBL_MASK | DMA_MUX_1_LPUART3_RECEIVE)

LPUART_Type mock_lpuart;
LPUART_Type mock_lpuart0;
LPUART_Type mock_lpuart2;
LPUART_Type mock_lpuart3;
const Lpuart_Uart_Ip_UserConfigType Lpuart_Uart_Ip_xHwConfigPB_2 = {1U, 0U, 1U, 114942U};
/* 逻辑通道号与 DMAMUX 局部通道号刻意取不同值。 */
const Lpuart_Uart_Ip_UserConfigType Lpuart_Uart_Ip_xHwConfigPB_1 =
{
    LPUART_UART_IP_USING_DMA, 5U, 2U, 115440U
};
const Lpuart_Uart_Ip_UserConfigType Lpuart_Uart_Ip_xHwConfigPB_0 =
{
    LPUART_UART_IP_USING_DMA, 6U, 3U, 9600U
};
const Lpuart_Uart_Ip_UserConfigType Lpuart_Uart_Ip_xHwConfigPB_3 =
{
    LPUART_UART_IP_USING_DMA, 4U, 0U, 100000U
};

UART_RX_DEFINE(s_rx, 2048U, 512U);
UART_RX_DEFINE(s_rx0, 256U, 512U);
UART_RX_DEFINE(s_rx3, 256U, 512U);
#define s_ring (*s_rx.ring)
#define s_wake (*s_rx.wake)
#define s_receiver (*s_rx.object)

static void RxTask(void *argument) { (void)argument; assert(false); }
BaseType_t xTaskGetSchedulerState(void) { return taskSCHEDULER_NOT_STARTED; }
SemaphoreHandle_t xSemaphoreCreateBinaryStatic(StaticSemaphore_t *storage)
{
    memset(storage, 0, sizeof(*storage));
    return storage;
}

TaskHandle_t xTaskCreateStatic(TaskFunction_t entry, const char *name, uint32_t words,
    void *argument, UBaseType_t priority, StackType_t *stack, StaticTask_t *task)
{
    assert(entry == RxTask && name && words == 512U && !argument && priority == 5U && stack && task);
    return task;
}

static const UartRx_Config s_config = {1U, "RX1", 5U, RxTask, NULL};
static const UartRx_Config s_config0 = {0U, "RX0", 5U, RxTask, NULL};
static const UartRx_Config s_config3 = {3U, "RX3", 5U, RxTask, NULL};

static uint8_t s_muxValues[2] = {UART1_ROUTE, UART0_ROUTE};
static bool s_erq;
static bool s_dreq;
static bool s_busy;
static bool s_pendingWrite;
static bool s_dmaStuck;
static bool s_failPosition;
static bool s_stickyDmaError;
static bool s_errorDuringStatusRead;
static uint32_t s_statusReadsUntilFailure;
static bool s_failClearError;
static bool s_reStuck;
static bool s_failRearm;
static bool s_failCircular;
static uint32_t s_stopDelays;
static bool s_errorAtStart;
static bool s_errorAtAbort;
static bool s_inIsr;
static bool s_schedulerSuspended;
static Lpuart_Uart_Ip_StatusType s_rxStatus;
static uint32_t s_remaining;
static uint32_t s_destination;
static uint32_t s_emitted;
static uint32_t s_received;
static uint32_t s_armCalls;
static uint32_t s_abortCalls;
static uint32_t s_mask;
static uint32_t s_criticalDepth;
static uint32_t s_osIfDepth;
static UBaseType_t s_savedIsrMask;
static bool s_muxWritePending;
static uint32_t s_bytesAtGive;
static uint32_t s_asyncGiveCount;
static uint8_t *s_dmaBuffer;
static bool s_halfInterrupt;
static bool s_majorInterrupt;
static int32_t s_destinationLast;

/** RTD 先关闭接收，随后调用 CT 绑定的通用回调。 */
static void EndReception(Lpuart_Uart_Ip_StatusType status)
{
    s_erq = false;
    s_busy = false;
    s_rxStatus = status;
    mock_lpuart.CTRL &= ~LPUART_CTRL_RE_MASK;
    mock_lpuart.BAUD &= ~LPUART_BAUD_RDMAE_MASK;
    s_inIsr = true;
    Uart_EventCallback(1U, status == LPUART_UART_IP_STATUS_RX_IDLE_STATE
        ? LPUART_UART_IP_EVENT_IDLE_STATE : LPUART_UART_IP_EVENT_ERROR, NULL);
    s_inIsr = false;
    assert(s_mask == 0U);
}

static void WriteOne(void)
{
    s_dmaBuffer[s_destination] = (uint8_t)s_emitted;
    ++s_emitted;
    ++s_destination;
    --s_remaining;
    if (s_remaining == 0U)
    {
        s_remaining = UART_RX_DMA_BUFFER_SIZE;
        s_destination = 0U;
        if (s_dreq)
        {
            s_erq = false;
        }
    }
}

void Lpuart_Uart_Ip_Init(uint8 instance, const Lpuart_Uart_Ip_UserConfigType *config)
{
    LPUART_Type *base;
    if (instance == 2U)
    {
        assert(config == &Lpuart_Uart_Ip_xHwConfigPB_2);
        base = IP_LPUART_2;
    }
    else if (instance == 3U)
    {
        assert(config == &Lpuart_Uart_Ip_xHwConfigPB_3);
        base = IP_LPUART_3;
        /* 模拟待清的 W1C 标志，观察写入值，避免 RXINV 配置误清挂起事件。 */
        base->STAT = LPUART_STAT_BRK13_MASK | LPUART_FEATURE_STAT_REG_FLAGS_MASK;
    }
    else
    {
        assert(instance <= 1U);
        assert(config == ((instance == 1U) ? &Lpuart_Uart_Ip_xHwConfigPB_1 :
                                            &Lpuart_Uart_Ip_xHwConfigPB_0));
        base = (instance == 1U) ? IP_LPUART_1 : IP_LPUART_0;
    }
    assert(base->CTRL == 0U);
    /* 故意留下非零字段，验证 BSP 在 RTD 初始化后替换阈值并保留 ILT。 */
    base->CTRL = LPUART_CTRL_ILT_MASK | LPUART_CTRL_IDLECFG(7U);
    base->REIR = LPUART_REIR_IDTIME_MASK;
}

void Mock_Barrier(void)
{
    if (s_muxWritePending)
    {
        assert(s_mask != 0U && s_osIfDepth > 0U);
        s_muxWritePending = false;
    }
}

BaseType_t xPortIsInsideInterrupt(void)
{
    return s_inIsr ? pdTRUE : pdFALSE;
}

UBaseType_t Mock_SetMask(void)
{
    UBaseType_t previous = s_mask;
    s_mask = 1U;
    return previous;
}

void Mock_ClearMask(UBaseType_t mask)
{
    s_mask = mask;
    if (s_errorAtStart && (s_mask == 0U) && s_busy)
    {
        /* 首次开放接收中断后，启动任务尚未公布 RUNNING。 */
        assert(s_muxValues[0] == UART1_ROUTE && s_criticalDepth == 0U);
        s_errorAtStart = false;
        EndReception(LPUART_UART_IP_STATUS_FRAMING_ERROR);
    }
}

void Mock_EnterCritical(void)
{
    assert(!s_inIsr);
    s_mask = 1U;
    ++s_criticalDepth;
}

void Mock_ExitCritical(void)
{
    assert(s_criticalDepth > 0U);
    if (--s_criticalDepth == 0U)
    {
        Mock_ClearMask(0U);
    }
}

/* 任务由 FreeRTOS 维护临界区深度，中断仅在最外层保存并恢复原屏蔽值。 */
void OsIf_SuspendAllInterrupts(void)
{
    if (!s_inIsr)
    {
        Mock_EnterCritical();
    }
    else if (s_osIfDepth == 0U)
    {
        s_savedIsrMask = Mock_SetMask();
    }
    ++s_osIfDepth;
}

void OsIf_ResumeAllInterrupts(void)
{
    assert(s_osIfDepth > 0U && !s_muxWritePending);
    --s_osIfDepth;
    if (!s_inIsr)
    {
        Mock_ExitCritical();
    }
    else if (s_osIfDepth == 0U)
    {
        Mock_ClearMask(s_savedIsrMask);
    }
}

void vTaskDelay(TickType_t ticks)
{
    assert(!s_inIsr && s_criticalDepth == 0U && s_mask == 0U);
    assert(ticks == 1U);
    ++s_stopDelays;
}

void vTaskSuspendAll(void)
{
    assert(!s_schedulerSuspended && !s_inIsr && s_criticalDepth == 0U);
    s_schedulerSuspended = true;
}

BaseType_t xTaskResumeAll(void)
{
    assert(s_schedulerSuspended);
    s_schedulerSuspended = false;
    return pdFALSE;
}

void UartTx_HandleDmaInterrupt(uint8_t instance)
{
    (void)instance;
    assert(false);
}

void Lpuart_2_Uart_Ip_DmaTxCompleteCallback(void) { assert(false); }
void Lpuart_3_Uart_Ip_DmaTxCompleteCallback(void) { assert(false); }

void Lpuart_1_Uart_Ip_DmaTxCompleteCallback(void)
{
    assert(false);
}

void Lpuart_0_Uart_Ip_DmaTxCompleteCallback(void)
{
    assert(false);
}

uint32_t OsIf_GetCounter(uint32_t type)
{
    (void)type;
    return 0U;
}

uint32_t OsIf_GetElapsed(uint32_t *reference, uint32_t type)
{
    (void)type;
    ++*reference;
    return 1U;
}

uint32_t OsIf_MicrosToTicks(uint32_t microseconds, uint32_t type)
{
    (void)type;
    return microseconds;
}

void Dma_Mux_Ip_Init(const Dma_Mux_Ip_ConfigType *config)
{
    const Dma_Mux_Ip_ChannelConfigType *channel = config->pChannelConfigArr;
    assert(s_mask != 0U && s_osIfDepth > 0U && !s_muxWritePending);
    assert(config->ChannelConfigCnt == 1U);
    assert(channel->Instance == 0U);
    assert(channel->Channel == 0U);
    assert((channel->ConfigValue & 0x7FU) == DMA_MUX_0_LPUART1_RECEIVE);
    if ((channel->ConfigValue & DMAMUX_CHCFG_ENBL_MASK) != 0U)
    {
        assert(!s_dreq);
        assert(s_erq);
        assert(s_halfInterrupt && s_majorInterrupt);
        assert(s_destinationLast == -(int32_t)UART_RX_DMA_BUFFER_SIZE);
    }
    s_muxValues[channel->Channel] = channel->ConfigValue;
    s_muxWritePending = true;
}

Dma_Ip_ReturnType Dma_Ip_SetLogicChannelGlobalList(uint32_t channel,
    const Dma_Ip_LogicChannelGlobalListType *list, uint32_t count)
{
    assert(channel == 5U);
    assert(count == 1U);
    assert(list[0].Param == DMA_IP_CH_SET_EN_HARDWARE_REQ);
    if (s_stickyDmaError)
    {
        return DMA_IP_STATUS_ERROR;
    }
    s_erq = list[0].Value != 0U;
    return DMA_IP_STATUS_SUCCESS;
}

Dma_Ip_ReturnType Dma_Ip_GetLogicChannelStatus(uint32_t channel,
    Dma_Ip_LogicChannelStatusType *status)
{
    assert(channel == 5U);
    assert(s_mask == 0U && s_osIfDepth == 0U);
    if ((s_statusReadsUntilFailure > 0U) && (--s_statusReadsUntilFailure == 0U))
    {
        return DMA_IP_STATUS_ERROR;
    }
    status->Errors = s_stickyDmaError ? 1U : 0U;
    if (s_errorDuringStatusRead)
    {
        /* RTD 先读 Errors。最后一次写在读取 Active 前出错，须在停稳后复查。 */
        s_errorDuringStatusRead = false;
        s_stickyDmaError = true;
    }
    status->Active = s_pendingWrite || s_dmaStuck;
    if (s_pendingWrite)
    {
        /* 门控前已接受的一个字节，在首次 ACTIVE 查询后完成内存写入。 */
        WriteOne();
        s_pendingWrite = false;
    }
    return DMA_IP_STATUS_SUCCESS;
}

/** 首次启动和主动停收由任务保护，接收中断只在局部操作期间屏蔽。 */
static void CheckControlContext(void)
{
    assert(s_osIfDepth == 0U);
    if (s_inIsr)
    {
        assert(s_mask == 0U && s_criticalDepth == 0U);
    }
    else
    {
        assert(s_mask != 0U && s_criticalDepth > 0U);
    }
}

Dma_Ip_ReturnType Dma_Ip_SetLogicChannelTransferList(uint32_t channel,
    const Dma_Ip_LogicChannelTransferListType *list, uint32_t count)
{
    uint32_t index;
    assert(channel == 5U);
    CheckControlContext();
    assert((s_muxValues[0] & DMAMUX_CHCFG_ENBL_MASK) == 0U);
    assert(!s_erq && !s_pendingWrite);
    if (s_failCircular)
    {
        return DMA_IP_STATUS_ERROR;
    }
    for (index = 0U; index < count; ++index)
    {
        switch (list[index].Param)
        {
            case DMA_IP_CH_SET_DESTINATION_SIGNED_LAST_ADDR_ADJ:
                s_destinationLast = (int32_t)list[index].Value;
                break;
            case DMA_IP_CH_SET_CONTROL_EN_HALF_MAJOR_INTERRUPT:
                s_halfInterrupt = list[index].Value != 0U;
                break;
            case DMA_IP_CH_SET_CONTROL_EN_MAJOR_INTERRUPT:
                s_majorInterrupt = list[index].Value != 0U;
                break;
            case DMA_IP_CH_SET_CONTROL_DIS_AUTO_REQUEST:
                s_dreq = list[index].Value != 0U;
                break;
            default:
                assert(list[index].Value == 0U);
                break;
        }
    }
    return DMA_IP_STATUS_SUCCESS;
}

Dma_Ip_ReturnType Dma_Ip_SetLogicChannelCommand(uint32_t channel,
    Dma_Ip_LogicChannelCommandType command)
{
    assert(channel == 5U);
    if (command == DMA_IP_CH_SET_HARDWARE_REQUEST)
    {
        CheckControlContext();
        assert(!s_dreq);
        assert((s_muxValues[0] & DMAMUX_CHCFG_ENBL_MASK) == 0U);
        s_erq = true;
    }
    else if (command == DMA_IP_CH_CLEAR_ERROR)
    {
        assert(!s_inIsr && !s_busy && !s_pendingWrite && !s_dmaStuck);
        assert(s_stickyDmaError && (s_muxValues[0] & DMAMUX_CHCFG_ENBL_MASK) == 0U);
        if (s_failClearError)
        {
            return DMA_IP_STATUS_ERROR;
        }
        s_stickyDmaError = false;
    }
    else
    {
        assert(command == DMA_IP_CH_CLEAR_INTERRUPT_STATUS);
    }
    return DMA_IP_STATUS_SUCCESS;
}

Dma_Ip_ReturnType Dma_Ip_GetLogicChannelParam(uint32_t channel,
    Dma_Ip_LogicChannelGetParamType param, uint32_t *value)
{
    assert(channel == 5U);
    assert(param == DMA_IP_CH_GET_CURRENT_ITER_COUNT);
    assert(s_inIsr && s_mask == 0U);
    assert(!s_pendingWrite);
    if (s_failPosition)
    {
        return DMA_IP_STATUS_ERROR;
    }
    *value = s_remaining;
    return DMA_IP_STATUS_SUCCESS;
}

Lpuart_Uart_Ip_StatusType Lpuart_Uart_Ip_AsyncReceive(uint8 instance,
    uint8 *buffer, uint32 size)
{
    assert(instance == 1U);
    assert(!s_busy);
    assert(size == UART_RX_DMA_BUFFER_SIZE);
    /* RTD 退出内部 SchM 后，应恢复进入前的任务或中断屏蔽状态。 */
    CheckControlContext();
    OsIf_SuspendAllInterrupts();
    assert(s_mask != 0U);
    OsIf_ResumeAllInterrupts();
    CheckControlContext();
    assert((s_muxValues[0] & DMAMUX_CHCFG_ENBL_MASK) == 0U);
    assert(!s_pendingWrite);
    if (s_failRearm)
    {
        return LPUART_UART_IP_STATUS_ERROR;
    }
    s_dmaBuffer = buffer;
    s_remaining = size;
    s_destination = 0U;
    s_busy = true;
    s_rxStatus = LPUART_UART_IP_STATUS_BUSY;
    s_dreq = true;
    s_erq = true;
    s_halfInterrupt = false;
    s_majorInterrupt = true;
    s_destinationLast = 0;
    mock_lpuart.CTRL |= LPUART_CTRL_RE_MASK | LPUART_CTRL_ILIE_MASK;
    mock_lpuart.BAUD |= LPUART_BAUD_RDMAE_MASK;
    s_asyncGiveCount = s_wake.gives;
    ++s_armCalls;
    return LPUART_UART_IP_STATUS_SUCCESS;
}

Lpuart_Uart_Ip_StatusType Lpuart_Uart_Ip_AbortReceivingData(uint8 instance)
{
    assert(s_schedulerSuspended);
    assert(instance == 1U);
    assert(!s_pendingWrite);
    assert(!s_inIsr);
    if (s_errorAtAbort)
    {
        /* RTD 在任务中收尾时也可能同步回调 ERROR。 */
        s_rxStatus = LPUART_UART_IP_STATUS_DMA_ERROR;
        Uart_EventCallback(instance, LPUART_UART_IP_EVENT_ERROR, NULL);
    }
    s_busy = false;
    ++s_abortCalls;
    return LPUART_UART_IP_STATUS_SUCCESS;
}

Lpuart_Uart_Ip_StatusType Lpuart_Uart_Ip_GetReceiveStatus(uint8 instance, uint32 *remaining)
{
    assert(instance == 1U);
    assert(remaining == NULL);
    assert(!s_errorAtAbort);
    return s_rxStatus;
}

boolean Lpuart_Uart_Ip_GetReceiverCmd(const LPUART_Type *base)
{
    return s_reStuck || ((base->CTRL & LPUART_CTRL_RE_MASK) != 0U);
}

void Lpuart_Uart_Ip_SetRxDmaCmd(LPUART_Type *base, boolean enable)
{
    base->BAUD = enable ? base->BAUD | LPUART_BAUD_RDMAE_MASK :
                         base->BAUD & ~LPUART_BAUD_RDMAE_MASK;
}

void Lpuart_Uart_Ip_SetReceiverCmd(LPUART_Type *base, boolean enable)
{
    CheckControlContext();
    base->CTRL = enable ? base->CTRL | LPUART_CTRL_RE_MASK :
                         base->CTRL & ~LPUART_CTRL_RE_MASK;
}

BaseType_t xSemaphoreGive(SemaphoreHandle_t semaphore)
{
    BaseType_t result;
    assert(semaphore == &s_wake);
    result = semaphore->token == 0U ? pdTRUE : pdFALSE;
    semaphore->token = 1U;
    ++semaphore->gives;
    return result;
}

BaseType_t xSemaphoreGiveFromISR(SemaphoreHandle_t semaphore, BaseType_t *woken)
{
    assert(s_inIsr && s_mask == 0U);
    assert(!s_errorAtAbort);
    s_bytesAtGive = ring_buf_size_get(&s_ring);
    *woken = pdTRUE;
    return xSemaphoreGive(semaphore);
}

BaseType_t xSemaphoreTake(SemaphoreHandle_t semaphore, TickType_t ticks)
{
    (void)ticks;
    assert(semaphore == &s_wake);
    assert(semaphore->token != 0U);
    semaphore->token = 0U;
    return pdTRUE;
}

static void UnexpectedParse(void *context, const uint8_t *data, uint32_t size)
{
    (void)context;
    (void)data;
    (void)size;
    assert(!"Control operation unexpectedly dispatched bytes");
}

static void ProcessControl(void)
{
    UartRx_Process(1U, UnexpectedParse, NULL);
    assert(s_criticalDepth == 0U);
    assert(s_mask == 0U);
}

static void Register(void)
{
    Uart_InitHardware();
    assert(UartRx_Init(&s_rx, &s_config));
    assert(s_receiver.frontend.dmaLogicChannel == 5U);
}

static void Start(void)
{
    assert(UartRx_Start(1U));
    ProcessControl();
    assert(UartRx_GetState(1U) == UART_RX_RUNNING);
    assert(s_busy && s_erq && !s_dreq);
    assert(xSemaphoreTake(&s_wake, 0U) == pdTRUE);
}

static void Setup(void)
{
    Register();
    Start();
    assert(s_armCalls == 1U);
    assert(s_muxValues[1] == UART0_ROUTE);
}

static void Advance(uint32_t count)
{
    uint32_t index;
    assert(s_erq && s_busy);
    assert((s_muxValues[0] & DMAMUX_CHCFG_ENBL_MASK) != 0U);
    for (index = 0U; index < count; ++index)
    {
        WriteOne();
    }
}

static void DmaProgress(void)
{
    assert(!s_inIsr && s_mask == 0U);
    s_inIsr = true;
    Uart1_RxDma_DmaCallback();
    s_inIsr = false;
    assert(s_mask == 0U && s_osIfDepth == 0U);
}

static void Idle(void)
{
    EndReception(LPUART_UART_IP_STATUS_RX_IDLE_STATE);
}

static void ParseBytes(void *context, const uint8_t *data, uint32_t size)
{
    uint32_t index;
    assert(!s_inIsr && (s_criticalDepth == 0U));
    assert(size == *(const uint32_t *)context);
    assert(ring_buf_size_get(&s_ring) == size);
    for (index = 0U; index < size; ++index)
    {
        assert(data[index] == (uint8_t)s_received);
        ++s_received;
    }
}

static void CheckBytes(uint32_t count)
{
    assert(UartRx_GetState(1U) == UART_RX_RUNNING);
    assert(ring_buf_size_get(&s_ring) == count);
    UartRx_Process(1U, ParseBytes, &count);
    assert(ring_buf_is_empty(&s_ring));
}

/** 硬件在注册接收对象之前就应配置完成，UART3 无 REIR，不能改写该位置。 */
static void TestHardwareInit(void)
{
    Uart_InitHardware();
    assert(mock_lpuart.CTRL == (LPUART_CTRL_ILT_MASK | LPUART_CTRL_IDLECFG(3U)));
    assert(mock_lpuart0.CTRL == (LPUART_CTRL_ILT_MASK | LPUART_CTRL_IDLECFG(0U)));
    assert(mock_lpuart3.CTRL == (LPUART_CTRL_ILT_MASK | LPUART_CTRL_IDLECFG(3U)));
    assert(mock_lpuart.REIR == 0U && mock_lpuart0.REIR == 0U);
    assert(mock_lpuart2.CTRL == (LPUART_CTRL_ILT_MASK | LPUART_CTRL_IDLECFG(3U)));
    assert(mock_lpuart2.REIR == LPUART_REIR_IDTIME_MASK);
    assert(mock_lpuart3.REIR == LPUART_REIR_IDTIME_MASK);
    assert(mock_lpuart.STAT == 0U && mock_lpuart0.STAT == 0U);
#if (CONFIG_UART3_RX_INVERTED == 1)
    assert(mock_lpuart3.STAT == (LPUART_STAT_BRK13_MASK | LPUART_STAT_RXINV_MASK));
#else
    assert((mock_lpuart3.STAT & LPUART_STAT_RXINV_MASK) == 0U);
#endif
    assert(UartRx_GetState(1U) == UART_RX_UNINITIALIZED);
    assert(UartRx_GetState(0U) == UART_RX_UNINITIALIZED);
    assert(UartRx_GetState(3U) == UART_RX_UNINITIALIZED);
    assert(s_armCalls == 0U);
}

/** 两路按 UART 号绑定。UART1 的启停和 IDLE 重开只允许写入自己的路由。 */
static void TestIndependentRoutes(void)
{
    Uart_InitHardware();
    assert(UartRx_Init(&s_rx, &s_config));
    assert(UartRx_Init(&s_rx0, &s_config0));
    assert(s_receiver.frontend.dmaLogicChannel == 5U);
    assert(s_rx0.object->frontend.dmaLogicChannel == 6U);
    Start();
    Idle();
    assert(s_muxValues[0] == UART1_ROUTE && s_muxValues[1] == UART0_ROUTE);
    assert(UartRx_Stop(1U));
    ProcessControl();
    assert(s_muxValues[0] == DMA_MUX_0_LPUART1_RECEIVE && s_muxValues[1] == UART0_ROUTE);
    assert(UartRx_GetState(0U) == UART_RX_STOPPED && s_rx0.wake->gives == 0U);
}

/** UART1 和 UART3 的局部通道均为 0，只有 DMAMUX1 才能将 UART3 接至 eDMA0 CH16。 */
static void TestSensorRoutes(void)
{
    Uart_InitHardware();
    assert(UartRx_Init(&s_rx, &s_config));
    assert(UartRx_Init(&s_rx0, &s_config0));
    assert(UartRx_Init(&s_rx3, &s_config3));
    assert(s_rx3.object->frontend.dmaLogicChannel == 4U);
    assert(s_receiver.frontend.dmaLogicChannel == 5U);
    assert(s_rx0.object->frontend.dmaLogicChannel == 6U);
    assert(s_rx3.object->frontend.hardware == UartHw_Find(3U));
    assert(s_receiver.frontend.hardware == UartHw_Find(1U));

    /* 另两路停收时发生迟到中断，不应采集或中断正在工作的 UART1。 */
    Start();
    Advance(8U);
    s_inIsr = true;
    Uart3_RxDma_DmaCallback();
    Uart3_RxDma_DmaErrorCallback();
    Uart0_RxDma_DmaCallback();
    Uart0_RxDma_DmaErrorCallback();
    s_inIsr = false;
    assert(s_wake.gives == 1U && ring_buf_is_empty(&s_ring));
    assert(UartRx_GetState(0U) == UART_RX_STOPPED && s_rx0.wake->gives == 0U);
    assert(UartRx_GetState(3U) == UART_RX_STOPPED && s_rx3.wake->gives == 0U);
    Idle();
    CheckBytes(8U);
}

/** 四路 RX 门控必须使用对应实例内的通道和请求源，并启用非周期请求。 */
static void TestRxMuxTable(void)
{
    static const Dma_Mux_Ip_ChannelConfigType expected[] =
    {
        {0U, 1U, UART0_ROUTE},
        {0U, 0U, UART1_ROUTE},
        {1U, 1U, UART2_ROUTE},
        {1U, 0U, UART3_ROUTE}
    };
    uint8_t port;

    for (port = 0U; port < ARRAY_SIZE(expected); ++port)
    {
        const UartHardware *hardware = UartHw_Find(port);
        assert(hardware != NULL);
        assert(hardware->rxMux.Instance == expected[port].Instance);
        assert(hardware->rxMux.Channel == expected[port].Channel);
        assert(hardware->rxMux.ConfigValue == expected[port].ConfigValue);
    }
}

static void TestHalfFull(void)
{
    Setup();
    Advance(128U);
    DmaProgress();
    assert(s_bytesAtGive == 128U);
    Advance(128U);
    DmaProgress();
    assert(s_bytesAtGive == 256U);
    CheckBytes(256U);
    Advance(128U);
    DmaProgress();
    CheckBytes(128U);
    assert(s_armCalls == 1U);
}

static void TestIdleTail(void)
{
    Setup();
    Advance(128U);
    DmaProgress();
    Advance(17U);
    Idle();
    assert(s_armCalls == 2U);
    assert(s_bytesAtGive == 145U);
    assert(s_asyncGiveCount == s_wake.gives);
    CheckBytes(145U);
    Advance(9U);
    Idle();
    CheckBytes(9U);
    assert(s_armCalls == 3U);
    assert((mock_lpuart.CTRL & LPUART_CTRL_IDLECFG_MASK) == LPUART_CTRL_IDLECFG(3U));
}

static void TestFullThenIdle(void)
{
    Setup();
    Advance(128U);
    DmaProgress();
    Advance(128U);
    DmaProgress();
    Idle();
    assert(s_armCalls == 2U);
    CheckBytes(256U);
}

static void TestIdleThenStaleProgress(void)
{
    Setup();
    Advance(128U);
    DmaProgress();
    Advance(128U);
    Idle();
    DmaProgress();
    CheckBytes(256U);
    Advance(3U);
    DmaProgress();
    Idle();
    CheckBytes(3U);
    assert(s_armCalls == 3U);
}

static void TestDelayedProgressAcrossWrap(void)
{
    Setup();
    Advance(128U);
    DmaProgress();
    Advance(192U);
    DmaProgress();
    CheckBytes(320U);
    assert(s_receiver.frontend.lastDmaPosition == 64U);
}

static void TestStopSuppressesIdle(void)
{
    Setup();
    Advance(7U);
    assert(UartRx_Stop(1U));
    Idle();
    DmaProgress();
    assert(s_armCalls == 1U);
    assert(s_wake.gives == 2U); /* Start 和 Stop 各唤醒一次。 */
    assert(ring_buf_is_empty(&s_ring));
    ProcessControl();
    assert(UartRx_GetState(1U) == UART_RX_STOPPED);
    assert(s_abortCalls == 1U);
    assert(s_receiver.frontend.lastDmaPosition == 0U);
    assert(s_muxValues[1] == UART0_ROUTE);
}

static void TestInflightTail(void)
{
    Setup();
    Advance(15U);
    s_pendingWrite = true;
    Idle();
    CheckBytes(16U);
    assert(s_armCalls == 2U);
}

static void TestCallbackFiltering(void)
{
    UartRxFrontend other;
    Setup();
    assert(!UartRxFrontend_Init(&other, 7U, &s_ring, s_receiver.frontend.wake));
    Advance(12U);
    Uart_EventCallback(1U, LPUART_UART_IP_EVENT_RX_FULL, NULL);
    Uart_EventCallback(1U, LPUART_UART_IP_EVENT_END_TRANSFER, NULL);
    /* TX 抛出 ERROR 时，本路 RX 仍然忙，不能误停接收。 */
    s_inIsr = true;
    Uart_EventCallback(1U, LPUART_UART_IP_EVENT_ERROR, NULL);
    s_inIsr = false;
    assert(UartRx_GetState(1U) == UART_RX_RUNNING);
    assert(s_wake.token == 0U);
    assert(ring_buf_is_empty(&s_ring));
    assert(s_armCalls == 1U);
    Idle();
    CheckBytes(12U);
}

/** 各异常路径须门控并唤醒任务，停稳前不得重启。 */
static void CheckStopping(void)
{
    assert(UartRx_GetState(1U) == UART_RX_STOPPING);
    assert(!s_receiver.frontend.receiveAllowed);
    assert(!s_erq || s_stickyDmaError);
    assert((s_muxValues[0] & DMAMUX_CHCFG_ENBL_MASK) == 0U);
    assert((mock_lpuart.CTRL & LPUART_CTRL_RE_MASK) == 0U);
    assert((mock_lpuart.BAUD & LPUART_BAUD_RDMAE_MASK) == 0U);
    assert(s_wake.token == 1U);
    assert(!UartRx_Start(1U));
}

static void FinishStop(void)
{
    ProcessControl();
    assert(UartRx_GetState(1U) == UART_RX_STOPPED);
    assert(ring_buf_is_empty(&s_ring));
    assert(s_armCalls == 1U);
}

/** DMA 错误和进度同时待决时，错误优先停收，后续进度不得交付可疑字节。 */
static void TestDmaError(void)
{
    Setup();
    Advance(128U);
    s_inIsr = true;
    Uart0_RxDma_DmaErrorCallback();
    assert(s_wake.gives == 1U);
    Uart1_RxDma_DmaErrorCallback();
    Uart1_RxDma_DmaErrorCallback();
    Uart1_RxDma_DmaCallback();
    s_inIsr = false;
    CheckStopping();
    assert(s_wake.gives == 2U && ring_buf_is_empty(&s_ring));
    s_errorAtAbort = true;
    FinishStop();
    assert(s_wake.gives == 2U);
    s_errorAtAbort = false;
    Start();
}

/** 错误锁存时 RTD 拒绝清 ERQ。即使 Abort 成功也须确认请求已关断才可停稳。 */
static void TestStickyDmaError(void)
{
    Setup();
    s_stickyDmaError = true;
    s_failClearError = true;
    s_inIsr = true;
    Uart1_RxDma_DmaErrorCallback();
    s_inIsr = false;
    CheckStopping();
    assert(s_erq);
    ProcessControl();
    CheckStopping();
    assert(!s_busy && s_stickyDmaError && s_erq && s_stopDelays == 1U);
    s_failClearError = false;
    FinishStop();
    assert(!s_stickyDmaError && !s_erq);
    Start();
}

/** 启动前的最后一次状态采样出现错误，禁止调用 RTD 启动接收。 */
static void TestStartLateDmaError(void)
{
    Register();
    s_errorDuringStatusRead = true;
    assert(UartRx_Start(1U));
    ProcessControl();
    CheckStopping();
    assert(s_stickyDmaError && s_armCalls == 0U);
    ProcessControl();
    assert(UartRx_GetState(1U) == UART_RX_STOPPED && !s_stickyDmaError);
    Start();
}

/** IDLE 停稳时发现迟到的错误，尾部不能提交，也不能重开。 */
static void TestIdleLateDmaError(void)
{
    Setup();
    Advance(5U);
    s_errorDuringStatusRead = true;
    Idle();
    CheckStopping();
    assert(s_stickyDmaError && s_armCalls == 1U);
    assert(s_wake.gives == 2U && s_bytesAtGive == 0U && ring_buf_is_empty(&s_ring));
    FinishStop();
    assert(!s_stickyDmaError);
    Start();
}

/** 第一次查询已空闲，复查失败时仍须放弃尾部并停收。 */
static void TestIdleStatusRecheckFailure(void)
{
    Setup();
    Advance(5U);
    s_statusReadsUntilFailure = 2U;
    Idle();
    CheckStopping();
    assert(s_statusReadsUntilFailure == 0U && ring_buf_is_empty(&s_ring));
    FinishStop();
}

/** 读取位置失败时不能把本次中断当作没有新数据。 */
static void TestDmaPositionFailure(void)
{
    Setup();
    Advance(128U);
    s_failPosition = true;
    DmaProgress();
    CheckStopping();
    assert(ring_buf_is_empty(&s_ring));
    FinishStop();
}

/** IDLE 尾部位置无效时禁止重开，以免覆盖尚未确认的数据。 */
static void TestIdleInvalidPosition(void)
{
    Setup();
    Advance(5U);
    s_remaining = UART_RX_DMA_BUFFER_SIZE + 1U;
    Idle();
    CheckStopping();
    assert(ring_buf_is_empty(&s_ring));
    FinishStop();
}

static void TestFramingError(void)
{
    uint32_t notifications;

    Setup();
    Advance(128U);
    DmaProgress();
    assert(xSemaphoreTake(&s_wake, 0U) == pdTRUE);
    EndReception(LPUART_UART_IP_STATUS_FRAMING_ERROR);
    CheckStopping();
    /* 重复错误、迟到的半程中断及 IDLE 不可再次通知或重启。 */
    notifications = s_wake.gives;
    EndReception(LPUART_UART_IP_STATUS_FRAMING_ERROR);
    DmaProgress();
    Idle();
    assert(s_wake.gives == notifications);
    assert(ring_buf_size_get(&s_ring) == 128U);
    FinishStop();
    Start();
    assert(s_armCalls == 2U);
    s_received = s_emitted;
    Advance(7U);
    Idle();
    CheckBytes(7U);
}

/** 验证通用 ERROR 只处理 RX 错误，且每次均须显式重启。 */
static void TestReceiveErrorStatus(void)
{
    static const Lpuart_Uart_Ip_StatusType errors[] =
    {
        LPUART_UART_IP_STATUS_RX_OVERRUN, LPUART_UART_IP_STATUS_PARITY_ERROR,
        LPUART_UART_IP_STATUS_NOISE_ERROR, LPUART_UART_IP_STATUS_DMA_ERROR,
        LPUART_UART_IP_STATUS_ERROR, LPUART_UART_IP_STATUS_TIMEOUT
    };
    size_t index;

    Register();
    for (index = 0U; index < sizeof(errors) / sizeof(errors[0]); ++index)
    {
        Start();
        EndReception(errors[index]);
        CheckStopping();
        ProcessControl();
        assert(UartRx_GetState(1U) == UART_RX_STOPPED);
        assert(s_armCalls == index + 1U);
    }
}

static void TestIdleWaitTimeout(void)
{
    Setup();
    Advance(5U);
    s_dmaStuck = true;
    Idle();
    CheckStopping();
    ProcessControl();
    assert(UartRx_GetState(1U) == UART_RX_STOPPING);
    assert(s_stopDelays == 1U);
    s_dmaStuck = false;
    FinishStop();
}

static void TestIdleRearmError(void)
{
    Setup();
    Advance(5U);
    s_failRearm = true;
    Idle();
    CheckStopping();
    assert(s_wake.gives == 2U); /* Start、IDLE 各一次，重启失败不重复通知。 */
    FinishStop();
}

/** RTD 已重新启用接收器，恢复循环参数失败时仍须关断硬件并由任务终止 RTD 接收。 */
static void TestCircularRestoreError(void)
{
    Setup();
    Advance(17U);
    s_failCircular = true;
    Idle();
    CheckStopping();
    assert(s_busy && s_armCalls == 2U);
    assert(s_wake.gives == 2U);
    ProcessControl();
    assert(!s_busy && s_abortCalls == 1U);
    assert(UartRx_GetState(1U) == UART_RX_STOPPED);
    assert(ring_buf_is_empty(&s_ring));
    s_failCircular = false;
    Start();
    assert(s_armCalls == 3U);
}

static void TestErrorBeforeStartCompletion(void)
{
    Register();
    s_errorAtStart = true;
    assert(UartRx_Start(1U));
    assert(xSemaphoreTake(&s_wake, 0U) == pdTRUE);
    ProcessControl();
    assert(!s_errorAtStart);
    CheckStopping();
    FinishStop();
}

static void TestReceiverNotStopped(void)
{
    Setup();
    EndReception(LPUART_UART_IP_STATUS_FRAMING_ERROR);
    s_reStuck = true;
    ProcessControl();
    assert(UartRx_GetState(1U) == UART_RX_STOPPING);
    s_reStuck = false;
    FinishStop();
}

/** 模拟接收出错后旧 CTRL 值被写回。即使 RTD 已清除忙标志，停收后 RE 和 ILIE 也应清零。 */
static void TestStopAfterTxWriteback(void)
{
    uint32_t savedCtrl;

    Setup();
    savedCtrl = mock_lpuart.CTRL;
    EndReception(LPUART_UART_IP_STATUS_FRAMING_ERROR);
    CheckStopping();
    assert(!s_busy);
    mock_lpuart.CTRL = savedCtrl;
    FinishStop();
    assert((mock_lpuart.CTRL & (LPUART_CTRL_RE_MASK | LPUART_CTRL_ILIE_MASK)) == 0U);
    assert(s_stopDelays == 0U && s_abortCalls == 1U);
    Start();
}

static void TestErrorDuringAbort(void)
{
    Setup();
    assert(UartRx_Stop(1U));
    s_errorAtAbort = true;
    FinishStop();
    assert(s_abortCalls == 1U);
    assert(s_wake.gives == 2U);
}

/** 解析器执行时插入接收错误，已借出的数据须保留到回调返回。 */
static void ParseWithError(void *context, const uint8_t *data, uint32_t size)
{
    EndReception(LPUART_UART_IP_STATUS_FRAMING_ERROR);
    CheckStopping();
    ParseBytes(context, data, size);
    assert(s_abortCalls == 0U);
}

static void TestErrorDuringParse(void)
{
    uint32_t count = 128U;
    Setup();
    Advance(count);
    DmaProgress();
    UartRx_Process(1U, ParseWithError, &count);
    assert(s_received == count);
    assert(UartRx_GetState(1U) == UART_RX_STOPPED);
    assert(ring_buf_is_empty(&s_ring));
}

typedef struct {const char *name; void (*run)(void);} TestCase;

int main(int argc, char **argv)
{
    static const TestCase cases[] =
    {
        {"hardware-idle-config-before-registration", TestHardwareInit},
        {"independent-routes-two-uarts", TestIndependentRoutes},
        {"uart3-dmamux1-and-independent-sensor-routes", TestSensorRoutes},
        {"four-uart-rx-mux-table", TestRxMuxTable},
        {"half-full-continuous-stream", TestHalfFull},
        {"idle-tail-notify-before-rearm", TestIdleTail},
        {"full-then-idle-no-duplicate", TestFullThenIdle},
        {"idle-then-stale-progress", TestIdleThenStaleProgress},
        {"delayed-progress-crosses-wrap", TestDelayedProgressAcrossWrap},
        {"stop-suppresses-idle-rearm", TestStopSuppressesIdle},
        {"idle-waits-inflight-write", TestInflightTail},
        {"tx-error-preserves-rx-and-other-events-filtered", TestCallbackFiltering},
        {"framing-error-stop-and-explicit-restart", TestFramingError},
        {"dma-error-before-pending-progress", TestDmaError},
        {"sticky-dma-error-blocks-stop-until-erq-clears", TestStickyDmaError},
        {"start-late-dma-error", TestStartLateDmaError},
        {"idle-late-dma-error", TestIdleLateDmaError},
        {"idle-status-recheck-failure", TestIdleStatusRecheckFailure},
        {"dma-position-read-failed", TestDmaPositionFailure},
        {"idle-position-out-of-range", TestIdleInvalidPosition},
        {"receive-error-statuses", TestReceiveErrorStatus},
        {"idle-dma-still-active", TestIdleWaitTimeout},
        {"idle-rearm-failure", TestIdleRearmError},
        {"idle-circular-restore-failure", TestCircularRestoreError},
        {"rx-error-before-running-is-published", TestErrorBeforeStartCompletion},
        {"receiver-not-yet-disabled", TestReceiverNotStopped},
        {"stop-after-tx-ctrl-writeback", TestStopAfterTxWriteback},
        {"abort-callback-in-task-context", TestErrorDuringAbort},
        {"framing-error-while-parsing", TestErrorDuringParse}
    };
    size_t index;
    assert(argc == 2);
    for (index = 0U; index < sizeof(cases) / sizeof(cases[0]); ++index)
    {
        if (strcmp(argv[1], "--list") == 0)
        {
            puts(cases[index].name);
        }
        else if (strcmp(argv[1], cases[index].name) == 0)
        {
            cases[index].run();
            printf("PASS: %s\n", cases[index].name);
            return 0;
        }
    }
    return strcmp(argv[1], "--list") == 0 ? 0 : 1;
}

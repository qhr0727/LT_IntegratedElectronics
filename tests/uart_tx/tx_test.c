/**
 * @file tx_test.c
 * @brief 通过公共接口和 CT 回调验证发送顺序、所有权、超时及重复中断。
 */
#include "uart.h"
#include "rx/uart_rx_frontend.h"

#include <setjmp.h>
#include <stdio.h>
#include <string.h>

LPUART_Type mock_lpuart;
LPUART_Type mock_lpuart0;
LPUART_Type mock_lpuart2;
LPUART_Type mock_lpuart3;
const Lpuart_Uart_Ip_UserConfigType Lpuart_Uart_Ip_xHwConfigPB_2 = {1U, 4U, 5U, 114942U};
const Lpuart_Uart_Ip_UserConfigType Lpuart_Uart_Ip_xHwConfigPB_1 = {1U, 0U, 2U, 115440U};
const Lpuart_Uart_Ip_UserConfigType Lpuart_Uart_Ip_xHwConfigPB_0 = {1U, 1U, 3U, 9600U};
const Lpuart_Uart_Ip_UserConfigType Lpuart_Uart_Ip_xHwConfigPB_3 = {1U, 4U, 4U, 100000U};

UART_TX_DEFINE(s_uart1, 5U, 512U);
UART_TX_DEFINE(s_uart0, 5U, 512U);
static const UartTx_Resources *const s_ports[] = {&s_uart0, &s_uart1};

typedef struct
{
    QueueHandle_t handle;
    uint8_t *data;
    uint32_t count;
} TestQueue;

static TestQueue s_free, s_ready, s_free0, s_ready0;
#define s_wake (*s_uart1.complete)
#define s_wake0 (*s_uart0.complete)
static bool s_failTask;
static bool s_failQueue;
static bool s_failSemaphore;
static bool s_taken;
static jmp_buf s_taskExit;
static uint8_t s_port = 1U; /* 仅模拟当前指定串口的硬件传输，两个队列可同时有待发报文。 */
static Dma_Ip_LogicChannelStatusType s_dma;
static Lpuart_Uart_Ip_StatusType s_status;
static uint8_t s_bytes[256];
static uint32_t s_length;
static uint32_t s_starts;
static uint32_t s_finishes;
static uint32_t s_aborts;
static uint32_t s_tcDelay;
static bool s_failSend;
static bool s_preempt;
static bool s_noIrq;
static bool s_earlyIrq;
static bool s_busy;
static bool s_locked;
static bool s_failRead;
static bool s_request;
static TickType_t s_lastWait;
static uint32_t s_acquires;
static bool s_releaseDuringWait;

BaseType_t xTaskGetSchedulerState(void) { return taskSCHEDULER_NOT_STARTED; }

TaskHandle_t xTaskCreateStatic(TaskFunction_t entry, const char *name, uint32_t words,
    void *argument, UBaseType_t priority, StackType_t *stack, StaticTask_t *task)
{
    uint8_t byte = 1U;
    unsigned port = (strcmp(name, "TX1") == 0) ? 1U : 0U;
    const UartTx_Resources *resources = s_ports[port];

    assert(entry && priority == 3U && words == 512U);
    assert(argument == resources->object && stack == resources->stack && task == resources->taskStorage);
    assert(!UartTx_Submit((uint8_t)port, &byte, 1U, 0U));
    if (s_failTask) { return NULL; }
    task->entry = entry;
    task->argument = argument;
    return task;
}

/* 从真实任务入口执行一笔，抵达下一次阻塞取块或延时点时交回控制。 */
static void RunTx(uint8_t port)
{
    TaskHandle_t task = s_ports[port]->object->task;
    assert(task && task->entry && port == s_port);
    s_taken = s_ports[port]->object->activeBlock != NULL;
    if (setjmp(s_taskExit) == 0) { task->entry(task->argument); }
}

SemaphoreHandle_t xSemaphoreCreateBinaryStatic(StaticSemaphore_t *storage)
{
    memset(storage, 0, sizeof(*storage));
    return s_failSemaphore ? NULL : storage;
}

static TestQueue *Queue(QueueHandle_t q)
{
    if (q == s_uart1.freeQueue) { return &s_free; }
    if (q == s_uart1.readyQueue) { return &s_ready; }
    if (q == s_uart0.freeQueue) { return &s_free0; }
    assert(q == s_uart0.readyQueue);
    return &s_ready0;
}

QueueHandle_t xQueueCreateStatic(UBaseType_t count, UBaseType_t size, uint8_t *data, StaticQueue_t *q)
{
    TestQueue *queue = Queue(q);
    assert(count == 5U && size == sizeof(void *) && data);
    queue->handle = q;
    queue->data = data;
    queue->count = 0U;
    return s_failQueue ? NULL : q;
}

BaseType_t xQueueReset(QueueHandle_t q)
{
    Queue(q)->count = 0U;
    return pdPASS;
}

BaseType_t xQueueSend(QueueHandle_t q, const void *item, TickType_t wait)
{
    TestQueue *queue = Queue(q);

    assert(!s_locked && wait == 0U);
    if (queue->count == 5U || s_failSend)
    {
        s_failSend = false;
        return pdFAIL;
    }
    memcpy(queue->data + queue->count++ * sizeof(void *), item, sizeof(void *));
    return pdPASS;
}

BaseType_t xQueueSendToFront(QueueHandle_t q, const void *item, TickType_t wait)
{
    assert(q == s_ready.handle && wait == 0U && s_ready.count < 5U);
    memmove(s_ready.data + sizeof(void *), s_ready.data, sizeof(void *) * s_ready.count++);
    memcpy(s_ready.data, item, sizeof(void *));
    return pdPASS;
}

BaseType_t xQueueReceive(QueueHandle_t q, void *item, TickType_t wait)
{
    TestQueue *queue = Queue(q);

    assert(!s_locked);
    if (queue == &s_free)
    {
        s_lastWait = wait;
        ++s_acquires;
        if ((queue->count == 0U) && (wait != 0U) && s_releaseDuringWait)
        {
            /* Model one TX completion while the submitting task is blocked. */
            s_releaseDuringWait = false;
            RunTx(1U);
        }
    }
    else if (queue != &s_free0)
    {
        assert(queue == (s_port == 1U ? &s_ready : &s_ready0) && wait == portMAX_DELAY);
        if (s_taken) { longjmp(s_taskExit, 1); }
        s_taken = true;
    }
    if (queue->count == 0U)
    {
        return pdFAIL;
    }
    memcpy(item, queue->data, sizeof(void *));
    memmove(queue->data, queue->data + sizeof(void *), sizeof(void *) * --queue->count);
    if (queue == &s_free && s_preempt)
    {
        const uint8_t other = 0xB2U;

        s_preempt = false;
        assert(UartTx_Submit(1U, &other, 1U, 0U));
    }
    return pdPASS;
}

BaseType_t xSemaphoreGiveFromISR(SemaphoreHandle_t wake, BaseType_t *woken)
{
    assert(wake == (s_port == 1U ? &s_wake : &s_wake0) && !s_locked && wake->token == 0U);
    wake->token = 1U;
    ++wake->gives;
    *woken = pdTRUE;
    return pdPASS;
}

BaseType_t xSemaphoreTake(SemaphoreHandle_t wake, TickType_t wait)
{
    assert(!s_locked && wake == (s_port == 1U ? &s_wake : &s_wake0));
    if (wait != 0U && !s_noIrq)
    {
        uint32_t before = wake->gives;
        void (*done)(void) = (s_port == 1U) ? Uart1_TxDma_DmaCallback : Uart0_TxDma_DmaCallback;
        void (*other)(void) = (s_port == 1U) ? Uart0_TxDma_DmaCallback : Uart1_TxDma_DmaCallback;

        assert(s_request && wake->token == 0U);
        other();
        assert(wake->gives == before);
        if (s_port == 0U && s_length == 256U)
        {
            /* 9600 Bd、8N1 发送 256 字节约需 267 ms，不能沿用 UART1 的 50 ms。 */
            assert(wait >= 267U && wait < portMAX_DELAY);
        }
        if (s_earlyIrq)
        {
            s_earlyIrq = false;
            assert(!s_dma.Done);
            done();
            assert(wake->token == 0U && s_request);
            s_dma.Done = true;
        }
        if (s_dma.ChStateValue == DMA_IP_CH_ERROR_STATE)
        {
            void (*error)(void) = (s_port == 1U) ? Uart1_TxDma_DmaErrorCallback : Uart0_TxDma_DmaErrorCallback;
            error();
        }
        done();
        done();
        assert(wake->gives == before + 1U);
    }
    if (!wake->token)
    {
        return pdFAIL;
    }
    wake->token = 0U;
    return pdTRUE;
}

void Mock_EnterCritical(void) { assert(!s_locked); s_locked = true; }
void Mock_ExitCritical(void) { assert(s_locked); s_locked = false; }
void Mock_Barrier(void) {}
void vTaskDelay(TickType_t ticks) { assert(!s_locked && ticks == 1U); longjmp(s_taskExit, 1); }
BaseType_t xPortIsInsideInterrupt(void) { return pdFALSE; }
uint32_t OsIf_GetCounter(uint32_t type) { (void)type; return 0U; }
uint32_t OsIf_MicrosToTicks(uint32_t n, uint32_t type) { (void)type; return n; }
uint32_t OsIf_GetElapsed(uint32_t *ref, uint32_t type)
{
    (void)type;
    assert(!s_locked);
    ++*ref;
    return 1U;
}
void Lpuart_Uart_Ip_Init(uint8 port, const Lpuart_Uart_Ip_UserConfigType *config)
{
    assert(config != NULL && (port < 4U));
}
void UartRx_HandleInterrupt(uint8_t port, UartRxFrontend_Event event)
{
    (void)port;
    (void)event;
    assert(false);
}
Lpuart_Uart_Ip_StatusType Lpuart_Uart_Ip_GetReceiveStatus(uint8 port, uint32 *remaining)
{
    (void)port;
    (void)remaining;
    assert(false);
    return LPUART_UART_IP_STATUS_BUSY;
}
void Lpuart_Uart_Ip_SetTxDmaCmd(LPUART_Type *base, boolean enable)
{
    assert(s_locked && base == (s_port == 1U ? IP_LPUART_1 : IP_LPUART_0) && !enable);
    s_request = false;
}
boolean Lpuart_Uart_Ip_GetStatusFlag(const LPUART_Type *base, uint32 flag)
{
    assert(!s_locked && base == (s_port == 1U ? IP_LPUART_1 : IP_LPUART_0));
    assert(flag == LPUART_UART_IP_TX_COMPLETE);
    if (s_tcDelay == 0U)
    {
        return true;
    }
    --s_tcDelay;
    return false;
}
Dma_Ip_ReturnType Dma_Ip_GetLogicChannelStatus(uint32_t ch, Dma_Ip_LogicChannelStatusType *status)
{
    assert(ch == (s_port == 1U ? 2U : 3U));
    *status = s_dma;
    return s_failRead ? DMA_IP_STATUS_ERROR : DMA_IP_STATUS_SUCCESS;
}
Dma_Ip_ReturnType Dma_Ip_SetLogicChannelGlobalList(uint32_t ch,
    const Dma_Ip_LogicChannelGlobalListType *list, uint32_t count)
{
    assert(ch == (s_port == 1U ? 2U : 3U) && count == 1U && list->Value == 0U);
    return DMA_IP_STATUS_SUCCESS;
}
Lpuart_Uart_Ip_StatusType Lpuart_Uart_Ip_AsyncSend(uint8 port, const uint8 *data, uint32 size)
{
    assert(port == s_port && s_locked && !s_request);
    if (s_busy)
    {
        return LPUART_UART_IP_STATUS_BUSY;
    }
    assert(data == s_ports[port]->object->activeBlock->data && size == s_ports[port]->object->activeBlock->length);
    memcpy(s_bytes, data, size);
    s_length = size;
    ++s_starts;
    s_request = true;
    s_status = LPUART_UART_IP_STATUS_BUSY;
    return LPUART_UART_IP_STATUS_SUCCESS;
}
Lpuart_Uart_Ip_StatusType Lpuart_Uart_Ip_GetTransmitStatus(uint8 port, uint32 *remaining)
{
    assert(port == s_port && remaining == NULL);
    return s_status;
}
Lpuart_Uart_Ip_StatusType Lpuart_Uart_Ip_AbortSendingData(uint8 port)
{
    assert(port == s_port && s_locked && !s_dma.Active && !s_request);
    ++s_aborts;
    s_status = LPUART_UART_IP_STATUS_ABORTED;
    return LPUART_UART_IP_STATUS_SUCCESS;
}
static void Complete(uint8_t port)
{
    assert(s_locked && s_tcDelay == 0U && !s_dma.Active && !s_request);
    assert(port == s_port && s_status == LPUART_UART_IP_STATUS_BUSY && s_ports[port]->object->activeBlock != NULL);
    ++s_finishes;
    if (s_dma.ChStateValue == DMA_IP_CH_ERROR_STATE)
    {
        s_status = LPUART_UART_IP_STATUS_DMA_ERROR;
        s_dma.ChStateValue = 0U;
        Uart_EventCallback(port, LPUART_UART_IP_EVENT_ERROR, NULL);
    }
    else
    {
        s_status = LPUART_UART_IP_STATUS_SUCCESS;
        Uart_EventCallback(port, LPUART_UART_IP_EVENT_END_TRANSFER, NULL);
    }
}

void Lpuart_1_Uart_Ip_DmaTxCompleteCallback(void) { Complete(1U); }
void Lpuart_0_Uart_Ip_DmaTxCompleteCallback(void) { Complete(0U); }
void Lpuart_2_Uart_Ip_DmaTxCompleteCallback(void) { assert(false); }
void Lpuart_3_Uart_Ip_DmaTxCompleteCallback(void) { assert(false); }

/** @brief 静止态五个块必须各出现一次。 */
static void CheckPool(void)
{
    uint32_t mask = 0U;
    uint32_t index;

    assert(s_free.count == 5U && s_ready.count == 0U && s_ports[1]->object->activeBlock == NULL);
    for (index = 0U; index < 5U; ++index)
    {
        UartTx_Block *block;
        memcpy(&block, s_free.data + index * sizeof(block), sizeof(block));
        assert(block >= s_uart1.pool && block < s_uart1.pool + 5);
        mask |= 1U << (block - s_uart1.pool);
    }
    assert(mask == 31U && !s_ports[1]->object->awaitingDma && !s_locked);
}

static void CheckSubmitWait(void)
{
    uint8_t byte;
    uint32_t before;

    s_noIrq = false;
    s_dma.Done = true;
    s_tcDelay = 0U;
    for (byte = 0U; byte < 5U; ++byte)
    {
        assert(UartTx_Submit(1U, &byte, 1U, 0U));
    }
    before = s_acquires;
    assert(!UartTx_Submit(1U, NULL, 1U, portMAX_DELAY));
    assert(s_acquires == before);
    assert(!UartTx_Submit(1U, &byte, 1U, 0U));
    assert(s_lastWait == 0U && s_acquires == before + 1U);
    assert(!UartTx_Submit(1U, &byte, 1U, 7U));
    assert(s_lastWait == 7U && s_acquires == before + 2U);
    assert(s_free.count == 0U && s_ready.count == 5U);

    s_releaseDuringWait = true;
    assert(UartTx_Submit(1U, &byte, 1U, 50U));
    assert(s_lastWait == 50U && s_acquires == before + 3U && s_bytes[0] == 0U);
    ++byte;
    s_releaseDuringWait = true;
    assert(UartTx_Submit(1U, &byte, 1U, portMAX_DELAY));
    assert(s_lastWait == portMAX_DELAY && s_acquires == before + 4U && s_bytes[0] == 1U);
    for (byte = 2U; byte <= 6U; ++byte)
    {
        RunTx(1U);
        assert(s_length == 1U && s_bytes[0] == byte);
    }
    CheckPool();
}

/** UART0 和 UART1 同时排队，两路只能被各自的中断和 RTD 收尾回调处理。 */
static void CheckUart0(void)
{
    const uint8_t command[] = {0xFF, 0xAA, 0x27, 0x3D, 0x00};
    uint8_t data[UART_TX_BLOCK_CAPACITY] = {0x55};
    uint32_t before = s_wake.gives;

    assert(UartTx_Submit(1U, data, 1U, 0U));
    assert(UartTx_Submit(0U, command, sizeof(command), 0U));
    assert(UartTx_Submit(0U, data, sizeof(data), 0U));
    s_port = 0U;
    s_tcDelay = 2084U; /* 9600 Bd、8N1 最后两个字符。 */
    RunTx(0U);
    assert(s_length == sizeof(command) && memcmp(s_bytes, command, sizeof(command)) == 0);
    assert(s_wake0.gives == 1U && s_free0.count == 4U && s_ports[0]->object->activeBlock == NULL);
    RunTx(0U);
    assert(s_status == LPUART_UART_IP_STATUS_SUCCESS && s_length == sizeof(data));
    assert(s_wake0.gives == 2U && s_free0.count == 5U && s_ready0.count == 0U);
    assert(s_wake.gives == before && s_free.count == 4U && s_ready.count == 1U);
    s_port = 1U;
    RunTx(1U);
    assert(s_wake.gives == before + 1U && s_length == 1U && s_bytes[0] == 0x55U);
    CheckPool();
}

static void CheckRegistration(void)
{
    const UartTx_Config uart0 = {0U, "TX0", 3U};
    const UartTx_Config uart1 = {1U, "TX1", 3U};
    UartTx_Config candidate = uart0;
    UartTx_Resources alias = s_uart0;
    const uint8_t byte = 0xA5U;

    assert(!UartTx_Init(NULL, &uart1) && !UartTx_Init(&s_uart1, NULL));
    candidate.uartInstance = 255U;
    assert(!UartTx_Init(&s_uart0, &candidate));
    assert(!UartTx_Submit(255U, &byte, 1U, 0U));
    candidate.uartInstance = 3U; /* 本组替身故意让收发共用同一 DMA 逻辑通道。 */
    assert(!UartTx_Init(&s_uart0, &candidate));
    assert(UartTx_Init(&s_uart1, &uart1));
    CheckPool();

    assert(!UartTx_Init(&s_uart1, &uart0));
    assert(!UartTx_Init(&s_uart0, &uart1));
    alias.pool = &s_uart1.pool[1];
    alias.blockCount = 4U;
    assert(!UartTx_Init(&alias, &uart0));
    alias = s_uart0;
    alias.complete = s_uart1.complete;
    assert(!UartTx_Init(&alias, &uart0));
    alias = s_uart0;
    alias.readyQueue = s_uart1.readyQueue;
    assert(!UartTx_Init(&alias, &uart0));
    alias = s_uart0;
    alias.freeQueue = s_uart1.readyQueue;
    assert(!UartTx_Init(&alias, &uart0));
    alias = s_uart0;
    alias.readyData = s_uart1.freeData;
    assert(!UartTx_Init(&alias, &uart0));
    alias = s_uart0;
    alias.taskStorage = s_uart1.taskStorage;
    assert(!UartTx_Init(&alias, &uart0));
    s_failTask = true;
    assert(!UartTx_Init(&s_uart0, &uart0));
    assert(!UartTx_Submit(0U, &byte, 1U, 0U) && s_free0.count == 0U);
    s_failTask = false;
    s_failQueue = true;
    assert(!UartTx_Init(&s_uart0, &uart0));
    s_failQueue = false;
    s_failSemaphore = true;
    assert(!UartTx_Init(&s_uart0, &uart0));
    s_failSemaphore = false;
    s_failSend = true;
    assert(!UartTx_Init(&s_uart0, &uart0));
    assert(!UartTx_Submit(0U, &byte, 1U, 0U));
    assert(s_free0.count == 0U && s_ready0.count == 0U);
    CheckPool();
    assert(UartTx_Init(&s_uart0, &uart0));
    assert(!UartTx_Init(&s_uart0, &uart0));
    assert(s_free0.count == 5U && s_ready0.count == 0U);
    CheckPool();
}

int main(void)
{
    const uint32_t lengths[5] = {1U, 3U, 127U, 128U, 256U};
    uint8_t data[256] = {0U};
    uint32_t index;
    uint32_t started;

    Uart_InitHardware();
    Uart1_TxDma_DmaCallback();
    CheckRegistration();
    puts("PASS independent registration, duplicate object, port, pool, queues and semaphore");
    assert(!UartTx_Submit(3U, data, 1U, 0U) && !UartTx_Submit(1U, NULL, 2U, 0U));
    assert(!UartTx_Submit(1U, data, 0U, 0U) && !UartTx_Submit(1U, data, 257U, 0U));
    s_failSend = true;
    assert(!UartTx_Submit(1U, data, 1U, 0U));
    CheckPool();
    puts("PASS registration, separate RX/TX DMA channels, lengths, rollback");

    s_dma.Done = true;
    for (index = 0U; index < 5U; ++index)
    {
        memset(data, (int)index, sizeof(data));
        assert(UartTx_Submit(1U, data, lengths[index], 0U));
    }
    assert(!UartTx_Submit(1U, data, 1U, 0U));
    memset(data, 0xAA, sizeof(data));
    s_busy = true;
    RunTx(1U);
    assert(s_ready.count == 5U && s_starts == 0U);
    s_busy = false;
    s_tcDelay = 174U;
    for (index = 0U; index < 5U; ++index)
    {
        RunTx(1U);
        assert(s_length == lengths[index] && s_bytes[0] == index && s_bytes[s_length - 1U] == index);
    }
    assert(s_starts == 5U && s_finishes == 5U && s_wake.gives == 5U);
    CheckPool();
    puts("PASS queue exhaustion, copy, busy, order, delayed TC, duplicate IRQ");

    s_preempt = true;
    assert(UartTx_Submit(1U, data, 1U, 0U));
    RunTx(1U);
    assert(s_bytes[0] == 0xB2U);
    RunTx(1U);
    assert(s_bytes[0] == 0xAAU);
    CheckPool();
    puts("PASS interleaved producers");

    s_dma.ChStateValue = DMA_IP_CH_ERROR_STATE;
    s_dma.Done = false;
    assert(UartTx_Submit(1U, data, 1U, 0U));
    RunTx(1U);
    assert(s_status == LPUART_UART_IP_STATUS_DMA_ERROR && s_wake.gives == 8U);
    CheckPool();
    puts("PASS simultaneous error and completion");

    s_earlyIrq = true;
    s_dma.Done = false;
    assert(UartTx_Submit(1U, data, 3U, 0U));
    RunTx(1U);
    assert(s_status == LPUART_UART_IP_STATUS_SUCCESS && s_aborts == 0U);
    CheckPool();
    puts("PASS stale DMA interrupt while next block is in flight");

    s_noIrq = true;
    s_dma.Done = false;
    s_dma.Active = true;
    started = s_starts;
    assert(UartTx_Submit(1U, data, 3U, 0U));
    RunTx(1U);
    assert(s_free.count == 4U && s_aborts == 0U);
    s_dma.Active = false;
    s_failRead = true;
    RunTx(1U);
    assert(s_free.count == 4U);
    s_failRead = false;
    RunTx(1U);
    assert(s_aborts == 1U && s_starts == started + 1U);
    CheckPool();
    puts("PASS missing IRQ, active DMA, failed status query, safe abort");

    s_dma.Done = true;
    s_tcDelay = 501U;
    assert(UartTx_Submit(1U, data, 1U, 0U));
    RunTx(1U);
    assert(s_free.count == 4U);
    Uart1_TxDma_DmaCallback();
    RunTx(1U);
    assert(s_starts == started + 2U && s_wake.token == 0U);
    CheckPool();
    puts("PASS missed completion, TC timeout and late IRQ without retransmission");
    CheckSubmitWait();
    puts("PASS immediate, timed and indefinite free block waits, wakeup and FIFO");
    CheckUart0();
    puts("PASS UART0 low baud DMA/TC waits and concurrent UART1 queue isolation");
    return 0;
}

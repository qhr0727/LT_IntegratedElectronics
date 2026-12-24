/**
 * @file test_uart.c
 * @brief 通过公开 UART 接口驱动收发任务，按确定的顺序注入中断和超时。
 * @note 每个进程执行一个场景，只检查可观察的 API、内核对象和 HAL 行为。
 */
#include "uart.h"
#include "mock_hal.h"
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef USE_BOARD_B
enum { PORT = 3, RX_DMA = 5, TX_DMA = 4 };
#else
enum { PORT = 0, RX_DMA = 1, TX_DMA = 0, IRQ_PORT = 2 };
#endif

UART_RX_DEFINE(rx, 300, 256);
UART_TX_DEFINE(tx, 2, 256);
#ifdef HAS_IRQ_PORT
UART_RX_DEFINE(rxIrq, 12, 256);
UART_TX_DEFINE(txIrq, 1, 256);
#endif

BaseType_t mock_scheduler = taskSCHEDULER_NOT_STARTED;
TaskHandle_t mock_current;
static unsigned checks, delays, waits;
static hal_uart_t *const uart = &mock_uart[PORT];
static hal_dma_t *const dma = &mock_dma[RX_DMA];
static uint8_t source[1000], output[1024];
static size_t received;
static bool injectOnParse;
static const uint8_t *lateByte;

#define CHECK(expr)                                                              \
    do                                                                           \
    {                                                                            \
        ++checks;                                                                \
        if (!(expr))                                                             \
        {                                                                        \
            fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #expr);            \
            exit(EXIT_FAILURE);                                                  \
        }                                                                        \
    } while (0)

/** @brief 发送任务等待时，按脚本注入当前报文的终止结果。 */
typedef enum
{
    TX_OK,
    TX_ERROR,
    TX_TIMEOUT,
    TX_DUPLICATE
} TxResult;

typedef struct
{
    const uint8_t *data;
    size_t length;
    TxResult result;
} ExpectedTx;

static jmp_buf taskIdle;
static const ExpectedTx *script;
static size_t messages;
static unsigned acceptedBefore;
static const UartTx_Resources *activeTx;
static uint16_t activePort;

void mock_delay(TickType_t ticks)
{
    CHECK(ticks == 1U);
    CHECK(++delays < 100U);
}

/**
 * @brief 模拟一次阻塞。RX 只允许等待补查，TX 在等待下一条报文时退出本轮调度。
 * @note 若补查标志被错误清除，RX 会无限等待，直接在本次调用判错。
 */
void mock_wait(TickType_t ticks)
{
    CHECK(++waits < 100U);
    if (activeTx == NULL)
    {
        CHECK(ticks == 1U);
        if ((lateByte != NULL) && (dma->stable_busy == 0U))
        {
            CHECK(mock_dma_write(RX_DMA, lateByte, 1U, false) == 1U);
            lateByte = NULL;
        }
        return;
    }

    hal_uart_t *u = &mock_uart[activePort];
    if (ticks == portMAX_DELAY)
    {
        CHECK(!u->tx_busy && activeTx->readyQueue->count == 0U);
        longjmp(taskIdle, 1);
    }

    const unsigned index = u->accepted - acceptedBefore;
    CHECK(u->tx_busy && index != 0U && index <= messages);
    const ExpectedTx *expected = &script[index - 1U];
    CHECK(u->tx_size == expected->length && u->tx_data != expected->data);
    CHECK(memcmp(u->tx_data, expected->data, expected->length) == 0);
    CHECK(activeTx->freeQueue->count < activeTx->count);
    if (expected->result == TX_TIMEOUT)
    {
        return;
    }
    if (expected->result == TX_ERROR)
    {
        mock_uart_tx_event(activePort, HAL_UART_EVENT_TX_ERROR);
        return;
    }

    mock_uart_tx_event(activePort, HAL_UART_EVENT_TX_EMPTY);
    CHECK(u->tx_busy && !activeTx->complete->available);
    mock_uart_tx_event(activePort, HAL_UART_EVENT_TX_COMPLETE);
    if (expected->result == TX_DUPLICATE)
    {
        /* 直接注入一条迟到的矛盾通知，绕过替身对重复终止的过滤。 */
        const hal_uart_event_info_t stale = {
            .event = HAL_UART_EVENT_TX_ERROR, .errors = HAL_UART_ERR_TRANSFER
        };
        u->callback(u, &stale, u->user_data);
    }
}

/** @brief 执行真实发送任务，检查所有报文仅受理一次，且完成后空闲队列完整。 */
static void RunTx(const UartTx_Resources *resources, uint16_t instance,
                  const ExpectedTx *expected, size_t count)
{
    activeTx = resources;
    activePort = instance;
    script = expected;
    messages = count;
    acceptedBefore = mock_uart[instance].accepted;
    mock_current = resources->task;
    if (setjmp(taskIdle) == 0)
    {
        mock_current->entry(mock_current->arg);
        CHECK(false);
    }
    CHECK(mock_uart[instance].accepted - acceptedBefore == count);
    CHECK(resources->freeQueue->count == resources->count);
    CHECK(resources->readyQueue->count == 0U);
    activeTx = NULL;
    mock_current = rx.task;
}

static Uart_Stats Stats(void)
{
    Uart_Stats stats;
    CHECK(Uart_GetStats(0U, &stats));
    return stats;
}

/** @brief 启动时记录入口和上下文，测试由主线程按注册身份调用 UartRx_Process。 */
static void RxEntry(void *argument)
{
    (void)argument;
}

#ifdef HAS_IRQ_PORT
/** @brief 跨通道复用要在创建队列、改写存储或发布新绑定之前被拒绝。 */
static void CheckTxAliases(const char *scenario, const UartTx_Config *config)
{
    UartTx_Resources alias = txIrq;
    if (strcmp(scenario, "tx_pool") == 0)
    {
        alias.pool = &tx.pool[1];
        CHECK(!UartTx_Init(&alias, config));
    }
    else if (strcmp(scenario, "tx_queue_control") == 0)
    {
        alias.freeQueue = tx.readyQueue;
        CHECK(!UartTx_Init(&alias, config));
        alias = txIrq;
        alias.readyQueue = tx.freeQueue;
        CHECK(!UartTx_Init(&alias, config));
    }
    else if (strcmp(scenario, "tx_queue_storage") == 0)
    {
        alias.freeData = tx.readyData;
        CHECK(!UartTx_Init(&alias, config));
        alias = txIrq;
        alias.readyData = tx.freeData + 1U;
        CHECK(!UartTx_Init(&alias, config));
    }
    CHECK(tx.freeQueue->count == tx.count && tx.readyQueue->count == 0U);
}

static void CheckRxAliases(const UartRx_Config *config)
{
    UartRx_Resources alias = rxIrq;
    alias.ring = rx.ring;
    CHECK(!UartRx_Init(&alias, config));
    alias.ring = rx.ring + rx.capacity - 1U;
    CHECK(!UartRx_Init(&alias, config));
    alias.ring = rx.dma + 3U;
    CHECK(!UartRx_Init(&alias, config));
    alias = rxIrq;
    alias.dma = rx.dma;
    CHECK(!UartRx_Init(&alias, config));
    alias.dma = rx.ring;
    CHECK(!UartRx_Init(&alias, config));
    alias.dma = rxIrq.ring;
    CHECK(!UartRx_Init(&alias, config));
    alias = rxIrq;
    alias.capacity = 0U;
    CHECK(!UartRx_Init(&alias, config));
    alias.capacity = SIZE_MAX;
    CHECK(!UartRx_Init(&alias, config));
}
#endif

static void Register(const char *scenario)
{
    mock_hal_reset();
    for (size_t i = 0; i < sizeof(source); ++i)
    {
        source[i] = (uint8_t)(i % 251U);
    }
    UartRx_Config receive = {
        .channel = 0U, .taskName = "rx", .priority = 4U, .taskEntry = RxEntry, .taskArgument = output
    };
    UartTx_Config send = {
        .channel = 0U, .taskName = "tx", .priority = 4U, .transferTimeout = 3U
    };
    Uart_Stats unused;
    CHECK(UartRx_GetState(0U) == UART_RX_UNINITIALIZED && !UartRx_Start(0U));
    CHECK(!UartRx_Init(&rx, &receive) && !UartTx_Init(&tx, &send));
    CHECK(!Uart_InitHardware(12U) && !Uart_GetStats(99U, &unused));
    CHECK(Uart_InitHardware(0U) && !Uart_InitHardware(0U));
    CHECK(uart->initialized && uart->config.rx_transfer == HAL_UART_TRANSFER_MANUAL);
    CHECK(uart->config.tx_dma_channel == TX_DMA && uart->config.rx_dma_channel == HAL_UART_DMA_NONE);
    CHECK(mock_dma[TX_DMA].managed);
    CHECK(UartRx_Init(&rx, &receive) && UartTx_Init(&tx, &send));
    CHECK(!UartRx_Init(&rx, &receive) && !UartTx_Init(&tx, &send));
    CHECK(dma->initialized && dma->config.mode == HAL_DMA_MODE_CIRCULAR);
    CHECK(dma->config.irq_priority == uart->config.irq_priority);
    CHECK(rx.task->entry == RxEntry && rx.task->arg == output);

#ifdef HAS_IRQ_PORT
    CHECK(Uart_InitHardware(1U) && mock_uart[IRQ_PORT].initialized);
    const hal_uart_config_t *config = &mock_uart[IRQ_PORT].config;
    CHECK(config->parity == HAL_UART_PARITY_EVEN && config->baudrate == 9600U);
    CHECK(config->tx_transfer == HAL_UART_TRANSFER_INTERRUPT);
    receive.channel = 1U;
    send.channel = 1U;
    CHECK(!UartRx_Init(&rx, &receive) && !UartTx_Init(&tx, &send));
    CheckRxAliases(&receive);
    CheckTxAliases(scenario, &send);
    CHECK(UartTx_Init(&txIrq, &send) && UartRx_Init(&rxIrq, &receive));
#else
    (void)scenario;
    CHECK(!Uart_InitHardware(1U));
#endif
    mock_scheduler = taskSCHEDULER_RUNNING;
    mock_current = rx.task;
    CHECK(!UartRx_Stop(0U));
}

/** @brief 借用的连续段在解析返回前不可被 ISR 重用，即使环已满且要求停收。 */
static void Parse(void *context, const uint8_t *data, size_t size)
{
    CHECK(context == output && size != 0U && size <= sizeof(output) - received);
    memcpy(&output[received], data, size);
    if (injectOnParse)
    {
        injectOnParse = false;
        CHECK(mock_dma_write(RX_DMA, source, 400U, true) == 400U);
        mock_uart_irq(PORT, HAL_UART_FLAG_RX_IDLE);
        CHECK(UartRx_Stop(0U));
        CHECK(memcmp(data, &output[received], size) == 0);
    }
    received += size;
}

static void Process(void)
{
    UartRx_Process(0U, Parse, output);
}

static void Start(void)
{
    CHECK(UartRx_Start(0U));
    CHECK(UartRx_GetState(0U) == UART_RX_STARTING && !UartRx_Start(0U));
    Process();
    CHECK(UartRx_GetState(0U) == UART_RX_RUNNING);
    CHECK(uart->rx_enabled && uart->dma_request && !dma->requests_blocked);
}

static void Burst(const uint8_t *data, size_t size, bool notify)
{
    CHECK(mock_dma_write(RX_DMA, data, size, notify) == size);
    mock_uart_irq(PORT, HAL_UART_FLAG_RX_IDLE);
}

/** @brief 256 字节循环 DMA 与 300 字节软件环独立回绕，重复 IDLE 只消费一次。 */
static void RxStream(void)
{
    Start();
    Burst(source, 9U, false);
    mock_uart_irq(PORT, HAL_UART_FLAG_RX_IDLE);
    Process();
    CHECK(received == 9U && memcmp(source, output, received) == 0);
    Burst(source + 9U, 247U, true);
    Process();
    CHECK(received == 256U && memcmp(source, output, received) == 0);
    Burst(source + 256U, 190U, true);
    Process();
    CHECK(received == 300U);
    Process();
    CHECK(received == 446U && memcmp(source, output, received) == 0);
    Burst(source + 446U, 101U, false);
    Process();
    CHECK(received == 547U && memcmp(source, output, received) == 0);
    CHECK(Stats().rxDropped == 0U && Stats().rxErrors == 0U);

    CHECK(UartRx_Stop(0U));
    Process();
    Start();
    Burst(source, 20U, true);
    injectOnParse = true;
    Process();
    CHECK(UartRx_GetState(0U) == UART_RX_STOPPED);
    CHECK(Stats().rxDropped == 120U);

    Start();
    uint32_t seed = 413U;
    for (unsigned i = 0U; i < 2000U; ++i)
    {
        seed = seed * 1664525U + 1013904223U;
        const size_t length = 1U + seed % 240U;
        const uint8_t *data = source + (seed >> 12U) % 751U;
        received = 0U;
        Burst(data, length, true);
        if ((i % 5U) == 0U)
        {
            mock_uart_irq(PORT, HAL_UART_FLAG_RX_IDLE);
        }
        Process();
        if (received < length)
        {
            Process();
        }
        CHECK(received == length && memcmp(data, output, length) == 0);
    }
    CHECK(Stats().rxDropped == 120U && Stats().rxErrors == 0U);
}

/** @brief 软件进入 STOPPING 时，硬件已经阻断新数据，但禁止提前归还 DMA 缓冲。 */
static void CheckBlocked(void)
{
    CHECK(UartRx_GetState(0U) == UART_RX_STOPPING && !UartRx_Start(0U));
    CHECK(!uart->dma_request && uart->interrupts == 0U && !uart->rx_enabled);
    CHECK(dma->requests_blocked);
    CHECK(mock_dma_write(RX_DMA, source, 1U, true) == 0U);
}

static void CheckStopRetry(void)
{
    const uint32_t previous = dma->stop_calls;
    dma->stop_busy = 2U;
    CheckBlocked();
    for (unsigned retry = 0U; retry < 2U; ++retry)
    {
        Process();
        CheckBlocked();
    }
    Process();
    CHECK(UartRx_GetState(0U) == UART_RX_STOPPED);
    CHECK(dma->stop_calls == previous + 3U && received == 0U);
    Start();
}

static void RxStop(void)
{
    Start();
    Burst(source, 9U, false);
    CHECK(UartRx_Stop(0U) && !UartRx_Stop(0U));
    CHECK(dma->stop_calls == 0U);
    CheckStopRetry();
    Burst(source + 10U, 1U, false);
    Process();
    CHECK(received == 1U && output[0] == source[10] && Stats().rxErrors == 0U);
}

static void RxError(void)
{
    Start();
    mock_uart_irq(PORT, HAL_UART_FLAG_RX_ERROR);
    CheckStopRetry();
    mock_dma_event(RX_DMA, HAL_DMA_EVENT_ERROR_PENDING);
    CheckStopRetry();
    mock_dma_event(RX_DMA, HAL_DMA_EVENT_ERROR);
    CheckBlocked();
    Process();
    CHECK(UartRx_GetState(0U) == UART_RX_STOPPED);
    Start();
    CHECK(Stats().rxErrors == 3U);
}

/** @brief 模拟 DMA 正在运行时外设拒绝使能中断。回滚确认停稳前禁止重新启动。 */
static void RxRollback(void)
{
    /* 替身在没有回调时拒绝使能 IRQ，接收器和 DMA 在此之前均已打开。 */
    const hal_uart_callback_t callback = uart->callback;
    uart->callback = NULL;
    CHECK(UartRx_Start(0U));
    Process();
    uart->callback = callback;
    CHECK(dma->status.state == HAL_DMA_STATE_RUNNING && dma->stop_calls == 0U);
    CheckStopRetry();
    CHECK(Stats().rxErrors == 1U);
    Burst(source, 1U, false);
    Process();
    CHECK(received == 1U && output[0] == source[0]);
}

/** @brief 错误先于 DMA 故障中断进入状态寄存器，补查任务须主动阻断并回收。 */
static void RxProbeError(void)
{
    Start();
    mock_uart_irq(PORT, HAL_UART_FLAG_RX_IDLE);
    const unsigned before = dma->stable_calls;
    dma->status.errors = HAL_DMA_ERR_TRANSFER;
    dma->stop_busy = 1U;
    Process();
    CHECK(dma->stable_calls > before && received == 0U);
    CheckBlocked();
    Process();
    CHECK(UartRx_GetState(0U) == UART_RX_STOPPED && Stats().rxErrors == 1U);
    Start();
    Burst(source, 2U, false);
    Process();
    CHECK(received == 2U && memcmp(source, output, received) == 0);
}

/** @brief 同进度 HALF 不得取消补查。第 129 字节到达时不再产生新中断。 */
static void RxIdle(void)
{
    uart->idle_channel = RX_DMA;
    Start();
    Process();
    CHECK(received == 1U && output[0] == 0xEEU);
    mock_uart_irq(PORT, HAL_UART_FLAG_RX_IDLE);
    CHECK(mock_dma_write(RX_DMA, source, 4U, false) == 4U);
    Process();
    CHECK(received == 5U && memcmp(output + 1U, source, 4U) == 0);
    CHECK(UartRx_Stop(0U));
    Process();
    Start();
    received = 0U;
    Burst(source, 128U, false);
    mock_dma_event(RX_DMA, HAL_DMA_EVENT_HALF);
    Process();
    CHECK(received == 128U);
    lateByte = &source[128];
    Process();
    CHECK(received == 129U && memcmp(output, source, received) == 0);
}

/** @brief 连续三次 ACTIVE 期间每个节拍只重试一次，稳定后再采集尾字节。 */
static void RxActive(void)
{
    Start();
    const unsigned before = dma->stable_calls;
    dma->stable_busy = 3U;
    lateByte = source;
    mock_uart_irq(PORT, HAL_UART_FLAG_RX_IDLE);
    Process();
    CHECK(dma->stable_calls >= before + 4U && waits >= 3U);
    CHECK(received == 1U && output[0] == source[0]);

    /* CITER 已到半区，末字节尚未写完。迟到的 HALF 不得用普通快照发布旧值。 */
    CHECK(UartRx_Stop(0U));
    Process();
    Start();
    received = 0U;
    CHECK(mock_dma_write(RX_DMA, source, 128U, false) == 128U);
    rx.dma[127] = 0xFFU;
    dma->stable_busy = 3U;
    mock_uart_irq(PORT, HAL_UART_FLAG_RX_IDLE);
    mock_dma_event(RX_DMA, HAL_DMA_EVENT_HALF);
    rx.dma[127] = source[127];
    Process();
    CHECK(received == 128U && memcmp(source, output, received) == 0);
    CHECK(dma->stable_busy == 0U && Stats().rxErrors == 0U);
}

#ifdef HAS_IRQ_PORT
static void RxIrq(void)
{
    CHECK(UartRx_Start(1U));
    UartRx_Process(1U, Parse, output);
    CHECK(UartRx_GetState(1U) == UART_RX_STARTING);
    mock_current = rxIrq.task;
    UartRx_Process(1U, Parse, output);
    CHECK(UartRx_GetState(1U) == UART_RX_RUNNING);
    mock_uart_byte(IRQ_PORT, 0x41U);
    mock_uart_byte(IRQ_PORT, 0x42U);
    UartRx_Process(1U, Parse, output);
    CHECK(received == 2U && output[0] == 0x41U && output[1] == 0x42U);
    CHECK(UartRx_Stop(1U));
    CHECK(!mock_uart[IRQ_PORT].rx_enabled && mock_uart[IRQ_PORT].interrupts == 0U);
    mock_uart_byte(IRQ_PORT, 0x43U);
    UartRx_Process(1U, Parse, output);
    CHECK((mock_uart[IRQ_PORT].flags & HAL_UART_FLAG_RX_READY) == 0U);
    mock_uart[IRQ_PORT].flags |= HAL_UART_FLAG_RX_READY;
    mock_uart[IRQ_PORT].rx_data = 0x55U;
    CHECK(UartRx_Start(1U));
    UartRx_Process(1U, Parse, output);
    CHECK((mock_uart[IRQ_PORT].flags & HAL_UART_FLAG_RX_READY) == 0U);
    mock_uart_byte(IRQ_PORT, 0x33U);
    UartRx_Process(1U, Parse, output);
    CHECK(received == 3U && output[2] == 0x33U);
#ifdef SEVEN_BITS
    CHECK(mock_uart[IRQ_PORT].config.data_bits == HAL_UART_DATA_BITS_7);
    CHECK(!UartTx_Submit(1U, source + 128U, 1U, 0U));
    CHECK(txIrq.freeQueue->count == 1U);
#endif
    const ExpectedTx expected = { source, 31U, TX_OK };
    CHECK(UartTx_Submit(1U, source, 31U, 0U));
    RunTx(&txIrq, IRQ_PORT, &expected, 1U);
}
#endif

static void TxQueue(void)
{
    Start();
    CHECK(!UartTx_Submit(0U, source, 0U, 0U));
    CHECK(!UartTx_Submit(0U, source, 257U, 0U));
    CHECK(!UartTx_Submit(0U, NULL, 1U, 0U));

    uint8_t temporary[256];
    memcpy(temporary, source, sizeof(temporary));
    CHECK(UartTx_Submit(0U, temporary, sizeof(temporary), 0U));
    memset(temporary, 0, sizeof(temporary));
    CHECK(UartTx_Submit(0U, source + 8U, 9U, 0U));
    CHECK(!UartTx_Submit(0U, source, 1U, 0U));
    const ExpectedTx first[] = { { source, 256U, TX_OK }, { source + 8U, 9U, TX_ERROR } };
    RunTx(&tx, PORT, first, 2U);
    CHECK(Stats().txSent == 1U && Stats().txFailed == 1U);

    /* 第一条回调在启动函数返回前到达，下一条不可消费旧信号。 */
    uart->complete_once = true;
    CHECK(UartTx_Submit(0U, source, 6U, 0U));
    CHECK(UartTx_Submit(0U, source + 8U, 9U, 0U));
    const ExpectedTx next[] = { { source, 6U, TX_OK }, { source + 8U, 9U, TX_OK } };
    RunTx(&tx, PORT, next, 2U);
    CHECK(Stats().txSent == 3U && Stats().txFailed == 1U);

    /* 永久参数错误应当释放队首，未受理的请求无需中止。 */
    uart->reject_status = HAL_STATUS_INVALID_PARAM;
    uart->reject_attempts = 1U;
    CHECK(UartTx_Submit(0U, source, 6U, 0U));
    RunTx(&tx, PORT, NULL, 0U);
    CHECK(Stats().txSent == 3U && Stats().txFailed == 2U && uart->abort_calls == 0U);
    CHECK(uart->rx_enabled && uart->dma_request);
}

/** @brief 暂时拒绝持续超过传输等待预算，已入队的两条报文仍须按原顺序各发送一次。 */
static void TxDeferred(hal_status_t reason)
{
    const ExpectedTx expected[] = { { source, 2U, TX_OK }, { source + 8U, 9U, TX_OK } };
    uart->reject_attempts = 6U;
    uart->reject_status = reason;
    CHECK(UartTx_Submit(0U, source, 2U, 0U));
    CHECK(UartTx_Submit(0U, source + 8U, 9U, 0U));
    /* NOT_READY 分支额外模拟回插队首失败，当前报文仍由原任务持有。 */
    tx.readyQueue->reject_next = reason == HAL_STATUS_NOT_READY;
    RunTx(&tx, PORT, expected, 2U);
    CHECK(!tx.readyQueue->reject_next);
    CHECK(uart->send_calls == 8U && delays == 6U);
    CHECK(Stats().txSent == 2U && Stats().txFailed == 0U);
}

static void TxOne(TxResult result)
{
    const ExpectedTx expected = { source, 20U, result };
    CHECK(UartTx_Submit(0U, source, 20U, 0U));
    RunTx(&tx, PORT, &expected, 1U);
    CHECK(uart->send_calls == 1U);
}

static void TxFinish(void)
{
    uart->line_complete = true;
    TxOne(TX_TIMEOUT);
    CHECK(uart->finish_calls == 1U && uart->abort_calls == 0U);
    CHECK(Stats().txSent == 1U && Stats().txFailed == 0U);

    /* 等待刚超时，复核前恰好进入完成中断。复核返回 NOT_READY 时沿用完成结果。 */
    uart->complete_at_check = true;
    const ExpectedTx next = { source, 3U, TX_TIMEOUT };
    CHECK(UartTx_Submit(0U, source, 3U, 0U));
    RunTx(&tx, PORT, &next, 1U);
    CHECK(uart->finish_calls == 2U && uart->abort_calls == 0U);
    CHECK(Stats().txSent == 2U && Stats().txFailed == 0U);
}

static void TxAbort(void)
{
    Start();
    uart->abort_busy = 2U;
    TxOne(TX_TIMEOUT);
    CHECK(uart->finish_calls != 0U && uart->abort_calls == 3U);
    CHECK(Stats().txSent == 0U && Stats().txFailed == 1U);
    CHECK(uart->rx_enabled && uart->dma_request);
}

static void TxRelease(void)
{
    tx.freeQueue->reject_next = true;
    TxOne(TX_OK);
    CHECK(!tx.freeQueue->reject_next && delays == 1U);
    CHECK(Stats().txSent == 1U && Stats().txFailed == 0U);
}

static void TxDuplicate(void)
{
    TxOne(TX_DUPLICATE);
    CHECK(Stats().txSent == 1U && Stats().txFailed == 0U);
}

int main(int argc, char **argv)
{
    CHECK(argc == 2);
    const char *scenario = argv[1];
    Register(scenario);
    if (strcmp(scenario, "rx_stream") == 0) { RxStream(); }
    else if (strcmp(scenario, "rx_stop") == 0) { RxStop(); }
    else if (strcmp(scenario, "rx_error") == 0) { RxError(); }
    else if (strcmp(scenario, "rx_rollback") == 0) { RxRollback(); }
    else if (strcmp(scenario, "rx_probe_error") == 0) { RxProbeError(); }
    else if (strcmp(scenario, "rx_idle") == 0) { RxIdle(); }
    else if (strcmp(scenario, "rx_active") == 0) { RxActive(); }
    else if (strcmp(scenario, "tx_queue") == 0) { TxQueue(); }
    else if (strcmp(scenario, "tx_busy") == 0) { TxDeferred(HAL_STATUS_BUSY); }
    else if (strcmp(scenario, "tx_not_ready") == 0) { TxDeferred(HAL_STATUS_NOT_READY); }
    else if (strcmp(scenario, "tx_finish") == 0) { TxFinish(); }
    else if (strcmp(scenario, "tx_abort") == 0) { TxAbort(); }
    else if (strcmp(scenario, "tx_release") == 0) { TxRelease(); }
    else if (strcmp(scenario, "tx_duplicate") == 0) { TxDuplicate(); }
#ifdef HAS_IRQ_PORT
    else if (strcmp(scenario, "rx_irq") == 0) { RxIrq(); }
    else if ((strcmp(scenario, "tx_pool") == 0) ||
             (strcmp(scenario, "tx_queue_control") == 0) ||
             (strcmp(scenario, "tx_queue_storage") == 0))
    {
        /* 非法别名注册均已被拒绝，原通道仍可使用。 */
        TxOne(TX_OK);
    }
#endif
    else
    {
        fprintf(stderr, "Unknown scenario: %s\n", scenario);
        return EXIT_FAILURE;
    }
    printf("PASS UART%u %s (%u checks)\n", (unsigned)PORT, scenario, checks);
    return EXIT_SUCCESS;
}

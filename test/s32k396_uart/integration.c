/**
 * @file integration.c
 * @brief 链接真实 FreeRTOS 与 UART Drivers，在调度器启动前检查四路静态资源。
 */
#include "uart.h"

UART_RX_DEFINE(rx0, 512, 512);
UART_RX_DEFINE(rx1, 512, 512);
UART_RX_DEFINE(rx2, 512, 512);
UART_RX_DEFINE(rx3, 512, 512);
UART_TX_DEFINE(tx0, 4, 384);
UART_TX_DEFINE(tx1, 4, 384);
UART_TX_DEFINE(tx2, 4, 384);
UART_TX_DEFINE(tx3, 4, 384);

static void Parse(void *arg, const uint8_t *data, size_t count)
{
    (void)arg;
    (void)data;
    (void)count;
}

static void RxTask(void *arg)
{
    for (;;)
    {
        UartRx_Process((uint16_t)(uintptr_t)arg, Parse, NULL);
    }
}

static bool InsideDmaRegion(const void *ptr)
{
    return ((uintptr_t)ptr >= 0x20460000U) && ((uintptr_t)ptr < 0x2046FF00U) &&
           (((uintptr_t)ptr & 31U) == 0U);
}

/**
 * @brief 创建真实的内核对象，检查任务数量、缓冲区位置及初始状态。
 * @return 返回 8 表示成功，其余结果的十位表示失败步骤，个位表示逻辑通道。
 */
uint32_t check_init(void)
{
    /* 资源名按物理实例编号，数组下标按 Empty 板表的逻辑通道排列。 */
    static const UartRx_Resources * const rx[] = { &rx0, &rx1, &rx3, &rx2 };
    static const UartTx_Resources * const tx[] = { &tx0, &tx1, &tx3, &tx2 };
    for (uint16_t c = 0; c < sizeof(rx) / sizeof(rx[0]); ++c)
    {
        const UartRx_Config receive = {
            .channel = c, .taskName = "port_rx", .priority = 5U,
            .taskEntry = RxTask, .taskArgument = (void *)(uintptr_t)c
        };
        const UartTx_Config send = {
            .channel = c, .taskName = "port_tx", .priority = 3U, .transferTimeout = 0U
        };
        if (!InsideDmaRegion(rx[c]->dma) || !InsideDmaRegion(tx[c]->pool)) { return 10U + c; }
        if (!Uart_InitHardware(c)) { return 20U + c; }
        if (c != 0U)
        {
            /* 每次只替换一个缓冲地址。失败后必须仍能用本路原资源完成注册。 */
            UartRx_Resources alias = *rx[c];
            alias.ring = rx[0]->ring + rx[0]->capacity - 1U;
            if (UartRx_Init(&alias, &receive)) { return 70U + c; }
            alias.ring = rx[c]->ring;
            alias.dma = rx[0]->dma;
            if (UartRx_Init(&alias, &receive)) { return 80U + c; }
            alias.dma = rx[c]->ring;
            if (UartRx_Init(&alias, &receive)) { return 90U + c; }
            alias = *rx[c];
            alias.object = rx[0]->object;
            if (UartRx_Init(&alias, &receive)) { return 170U + c; }

            /* 每项资源须单独检查，错误注册不能覆盖已经运行的其他通道。 */
            UartTx_Resources shared = *tx[c];
            shared.pool = tx[0]->pool;
            if (UartTx_Init(&shared, &send)) { return 100U + c; }
            shared = *tx[c];
            shared.freeQueue = tx[0]->readyQueue;
            if (UartTx_Init(&shared, &send)) { return 110U + c; }
            shared = *tx[c];
            shared.readyQueue = tx[0]->freeQueue;
            if (UartTx_Init(&shared, &send)) { return 120U + c; }
            shared = *tx[c];
            shared.freeData = tx[0]->readyData;
            if (UartTx_Init(&shared, &send)) { return 130U + c; }
            shared = *tx[c];
            shared.readyData = tx[0]->freeData;
            if (UartTx_Init(&shared, &send)) { return 140U + c; }
            shared = *tx[c];
            shared.object = tx[0]->object;
            if (UartTx_Init(&shared, &send)) { return 150U + c; }

            /* 缩小为一块，首地址不同但仍复用了另一路池尾部的完整报文块。 */
            shared = *tx[c];
            shared.pool = &tx[0]->pool[tx[0]->count - 1U];
            shared.count = 1U;
            if (UartTx_Init(&shared, &send)) { return 160U + c; }
        }
        if (!UartRx_Init(rx[c], &receive)) { return 30U + c; }
        if (!UartTx_Init(tx[c], &send)) { return 40U + c; }
        if (!UartRx_Start(c)) { return 50U + c; }
        if (UartRx_GetState(c) != UART_RX_STARTING) { return 60U + c; }
    }
    return (uint32_t)uxTaskGetNumberOfTasks();
}

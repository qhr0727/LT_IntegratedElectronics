/**
 * @file uart_registry.c
 * @brief 统一核对静态存储区间并汇总诊断信息。收发对象由各自的注册入口发布。
 * @note 注册阶段按平坦地址空间比较范围。只检查资源描述，不访问尚未初始化的对象。
 */
#include "uart_registry.h"
#include "uart_hw.h"

typedef struct
{
    const void *address;
    size_t bytes;
} Region;

/** @brief 先检查乘法范围，再计算字节数。长度为零的区间将在注册时被拒绝。 */
static Region Array(const void *address, size_t count, size_t width)
{
    return (Region){ address, (count <= SIZE_MAX / width) ? count * width : 0U };
}

enum { MAX_REGIONS = 10 };  /**< 取两种静态资源描述所需区间数的较大值。 */

static size_t RxRegions(const UartRx_Resources *r, Region *out)
{
    size_t n = 0U;
    out[n++] = (Region){ r, sizeof(*r) };
    out[n++] = (Region){ r->task, sizeof(*r->task) };
    out[n++] = Array(r->stack, r->words, sizeof(*r->stack));
    out[n++] = (Region){ r->object, sizeof(*r->object) };
    out[n++] = (Region){ r->wake, sizeof(*r->wake) };
    out[n++] = (Region){ r->ring, r->capacity };
    out[n++] = (Region){ r->dma, UART_RX_DMA_BUFFER_SIZE };
    return n;
}

static size_t TxRegions(const UartTx_Resources *r, Region *out)
{
    size_t n = 0U;
    out[n++] = (Region){ r, sizeof(*r) };
    out[n++] = (Region){ r->task, sizeof(*r->task) };
    out[n++] = Array(r->stack, r->words, sizeof(*r->stack));
    out[n++] = (Region){ r->object, sizeof(*r->object) };
    out[n++] = (Region){ r->complete, sizeof(*r->complete) };
    out[n++] = Array(r->pool, r->count, sizeof(*r->pool));
    out[n++] = (Region){ r->freeQueue, sizeof(*r->freeQueue) };
    out[n++] = (Region){ r->readyQueue, sizeof(*r->readyQueue) };
    out[n++] = Array(r->freeData, r->count, sizeof(UartTx_Block *));
    out[n++] = Array(r->readyData, r->count, sizeof(UartTx_Block *));
    return n;
}

/** @brief 用起点之差判断部分重叠，避免计算区间末地址时发生回绕。 */
static bool Overlap(Region a, Region b)
{
    const uintptr_t x = (uintptr_t)a.address;
    const uintptr_t y = (uintptr_t)b.address;
    return (x <= y) ? ((y - x) < a.bytes) : ((x - y) < b.bytes);
}

static bool Disjoint(const Region *a, size_t count, const Region *b, size_t otherCount)
{
    for (size_t i = 0; i < count; ++i)
    {
        for (size_t j = 0; j < otherCount; ++j)
        {
            if (Overlap(a[i], b[j]))
            {
                return false;
            }
        }
    }
    return true;
}

/** @brief 同一路两个方向也要比较，防止队列初始化覆盖正在使用的信号量或缓冲区。 */
static bool Available(const Region *regions, size_t count)
{
    for (size_t i = 0; i < count; ++i)
    {
        if ((regions[i].address == NULL) || (regions[i].bytes == 0U) ||
            ((regions[i].bytes - 1U) > UINTPTR_MAX - (uintptr_t)regions[i].address) ||
            !Disjoint(&regions[i], 1U, regions, i))
        {
            return false;
        }
    }
    Region other[MAX_REGIONS];
    for (size_t i = 0; i < UartHw_Count(); ++i)
    {
        const UartBinding *port = UartHw_Find((uint16_t)i);
        if (port == NULL)
        {
            continue;
        }
        const UartRx_Resources *rx = port->rx;
        const UartTx_Resources *tx = port->tx;
        if (((rx != NULL) && !Disjoint(regions, count, other, RxRegions(rx, other))) ||
            ((tx != NULL) && !Disjoint(regions, count, other, TxRegions(tx, other))))
        {
            return false;
        }
    }
    return true;
}

bool UartRegistry_CheckRx(const UartRx_Resources *resources)
{
    Region regions[MAX_REGIONS];
    return (resources != NULL) && (resources->capacity <= RING_BUFFER_MAX_SIZE) &&
           Available(regions, RxRegions(resources, regions));
}

bool UartRegistry_CheckTx(const UartTx_Resources *resources)
{
    Region regions[MAX_REGIONS];
    return (resources != NULL) && Available(regions, TxRegions(resources, regions));
}

bool Uart_GetStats(uint16_t channel, Uart_Stats *stats)
{
    const UartBinding *port = UartHw_Find(channel);
    if ((port == NULL) || (stats == NULL))
    {
        return false;
    }
    taskENTER_CRITICAL();
    *stats = (Uart_Stats){ 0 };
    if (port->rx != NULL)
    {
        stats->rxDropped = port->rx->object->frontend.dropped;
        stats->rxErrors = port->rx->object->backend.errors;
    }
    if (port->tx != NULL)
    {
        stats->txSent = port->tx->object->sent;
        stats->txFailed = port->tx->object->failed;
    }
    taskEXIT_CRITICAL();
    return true;
}

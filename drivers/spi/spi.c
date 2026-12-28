/**
 * @file spi.c
 * @brief SPI 任务同步、异步事务和设备参数。持锁完成选设备、收发、超时复核和清理。
 */
#include "spi_internal.h"
#include <string.h>

static bool InTask(void)
{
    return (xPortIsInsideInterrupt() == pdFALSE) &&
           (xTaskGetSchedulerState() == taskSCHEDULER_RUNNING);
}

static void Unlock(SpiBus *bus)
{
    (void)xSemaphoreGive(bus->mutex);
    taskENTER_CRITICAL();
    --bus->users;
    taskEXIT_CRITICAL();
}

/* 用户计数保护等待中的互斥量。异步请求在两次调用间保留设备，不跨调用持有 RTOS 锁。 */
static Spi_Status Lock(SpiDevice *dev, TickType_t wait, bool syncTransfer)
{
    if (dev == NULL) { return SPI_INVALID_PARAM; }
    if (!InTask()) { return SPI_NOT_READY; }
    Spi_Status status = SPI_OK;
    taskENTER_CRITICAL();
    SpiBus *bus = dev->bus;
    if (bus == NULL) { status = SPI_NOT_INITIALIZED; }
    else if (bus->managing || (bus->asyncDevice != NULL)) { status = SPI_BUSY; }
    else if (bus->releasing) { status = SPI_NOT_READY; }
    else { ++bus->users; }
    taskEXIT_CRITICAL();
    if (status != SPI_OK) { return status; }
    if (xSemaphoreTake(bus->mutex, wait) != pdTRUE)
    {
        taskENTER_CRITICAL();
        if (syncTransfer) { ++dev->stats.timeouts; }
        --bus->users;
        taskEXIT_CRITICAL();
        return syncTransfer ? SPI_TIMEOUT : SPI_BUSY;
    }
    /* 等锁期间另一个任务可能恰好提交了异步请求。 */
    if (bus->asyncDevice != NULL)
    {
        Unlock(bus);
        return SPI_BUSY;
    }
    return SPI_OK;
}

Spi_Status Spi_Reset(uint16_t channel)
{
    SpiDevice *dev = SpiHw_Find(channel);
    Spi_Status status = Lock(dev, 0U, false);
    if (status != SPI_OK) { return status; }
    status = SpiHw_Reset(dev->bus) ? SPI_OK : SPI_ERROR;
    Unlock(dev->bus);
    return status;
}

Spi_Status Spi_GetState(uint16_t channel, Spi_State *state)
{
    const SpiDevice *dev = SpiHw_Find(channel);
    if ((dev == NULL) || (state == NULL)) { return SPI_INVALID_PARAM; }
    if (!InTask()) { return SPI_NOT_READY; }
    taskENTER_CRITICAL();
    const SpiBus *bus = dev->bus;
    if (bus != NULL)
    {
        if (bus->managing) { *state = SPI_STATE_BUSY; }
        else if (bus->needsReset || bus->releasing) { *state = SPI_STATE_FAULT; }
        else if ((bus->asyncDevice == dev) && (bus->owner != NULL) && !bus->waiting)
        {
            *state = SPI_STATE_RESULT_READY;
        }
        else if ((bus->users != 0U) || (bus->asyncDevice != NULL)) { *state = SPI_STATE_BUSY; }
        else { *state = SPI_STATE_IDLE; }
    }
    taskEXIT_CRITICAL();
    return (bus == NULL) ? SPI_NOT_INITIALIZED : SPI_OK;
}

Spi_Status Spi_GetStats(uint16_t channel, Spi_Stats *stats)
{
    const SpiDevice *dev = SpiHw_Find(channel);
    if ((dev == NULL) || (stats == NULL)) { return SPI_INVALID_PARAM; }
    if (!InTask()) { return SPI_NOT_READY; }
    taskENTER_CRITICAL();
    const bool bound = dev->bus != NULL;
    if (bound) { *stats = dev->stats; }
    taskEXIT_CRITICAL();
    return bound ? SPI_OK : SPI_NOT_INITIALIZED;
}

Spi_Status Spi_GetConfig(uint16_t channel, Spi_Config *config)
{
    const SpiDevice *dev = SpiHw_Find(channel);
    if ((dev == NULL) || (config == NULL)) { return SPI_INVALID_PARAM; }
    if (!InTask()) { return SPI_NOT_READY; }
    taskENTER_CRITICAL();
    const bool bound = dev->bus != NULL;
    const hal_spi_device_config_t p = dev->profile;
    taskEXIT_CRITICAL();
    if (!bound) { return SPI_NOT_INITIALIZED; }
    /* HAL 和 Driver 的模式编号均为 CPOL:CPHA 两位编码。 */
    *config = (Spi_Config){
        .maxHz = p.max_hz, .mode = (Spi_Mode)p.mode, .dummyData = p.dummy_data,
        .frame = {
            .dataBits = p.frame.data_bits,
            .bitOrder = (p.frame.bit_order == HAL_SPI_MSB_FIRST) ? SPI_MSB_FIRST : SPI_LSB_FIRST
        }
    };
    return SPI_OK;
}

Spi_Status Spi_GetBaudrate(uint16_t channel, uint32_t *actualHz)
{
    if (actualHz == NULL) { return SPI_INVALID_PARAM; }
    SpiDevice *dev = SpiHw_Find(channel);
    Spi_Status status = Lock(dev, 0U, false);
    if (status != SPI_OK) { return status; }
    status = SpiHw_Select(dev->bus, &dev->profile);
    if (status == SPI_OK) { status = Spi_MapStatus(hal_spi_get_baudrate(dev->bus->hal, actualHz)); }
    Unlock(dev->bus);
    return status;
}

/* 单项修改也在锁内取当前值，避免覆盖另一任务刚刚更新的其他参数。 */
enum { SET_HZ = 1U, SET_MODE = 2U, SET_FRAME = 4U, SET_DUMMY = 8U };

static Spi_Status Configure(uint16_t channel, const Spi_Config *cfg, unsigned fields)
{
    if ((cfg == NULL) || (((fields & SET_HZ) != 0U) && (cfg->maxHz == 0U)) ||
        (((fields & SET_MODE) != 0U) && ((unsigned)cfg->mode > SPI_MODE_3)) ||
        (((fields & SET_FRAME) != 0U) && ((cfg->frame.dataBits == 0U) ||
                                         ((unsigned)cfg->frame.bitOrder > SPI_LSB_FIRST))))
    {
        return SPI_INVALID_PARAM;
    }
    SpiDevice *dev = SpiHw_Find(channel);
    Spi_Status status = Lock(dev, 0U, false);
    if (status != SPI_OK) { return status; }
    hal_spi_device_config_t next = dev->profile;
    if ((fields & SET_HZ) != 0U) { next.max_hz = cfg->maxHz; }
    if ((fields & SET_MODE) != 0U) { next.mode = (hal_spi_mode_t)cfg->mode; }
    if ((fields & SET_FRAME) != 0U)
    {
        next.frame.data_bits = cfg->frame.dataBits;
        next.frame.bit_order = (cfg->frame.bitOrder == SPI_MSB_FIRST) ? HAL_SPI_MSB_FIRST : HAL_SPI_LSB_FIRST;
    }
    if ((fields & SET_DUMMY) != 0U) { next.dummy_data = cfg->dummyData; }
    status = (next.max_hz > dev->limitHz) ? SPI_NOT_SUPPORTED : SpiHw_Select(dev->bus, &next);
    if (status == SPI_OK)
    {
        taskENTER_CRITICAL();
        dev->profile = next;
        taskEXIT_CRITICAL();
    }
    Unlock(dev->bus);
    return status;
}

Spi_Status Spi_Configure(uint16_t channel, const Spi_Config *config)
{
    return Configure(channel, config, SET_HZ | SET_MODE | SET_FRAME | SET_DUMMY);
}

Spi_Status Spi_SetBaudrate(uint16_t channel, uint32_t maxHz)
{
    return Configure(channel, &(Spi_Config){ .maxHz = maxHz }, SET_HZ);
}

Spi_Status Spi_SetMode(uint16_t channel, Spi_Mode mode)
{
    return Configure(channel, &(Spi_Config){ .mode = mode }, SET_MODE);
}

Spi_Status Spi_SetFrame(uint16_t channel, const Spi_Frame *frame)
{
    if (frame == NULL) { return SPI_INVALID_PARAM; }
    return Configure(channel, &(Spi_Config){ .frame = *frame }, SET_FRAME);
}

/**
 * @brief 超时边界允许中断先完成。取消等待后再读硬件，迟到中断不再唤醒任务。
 * @note 仅在 HAL 已归还缓冲区时保留有效的接收长度。
 */
static Spi_Status Finish(SpiBus *bus, size_t length, size_t *received, bool discard)
{
    taskENTER_CRITICAL();
    const bool pending = bus->waiting;
    bus->waiting = false;
    hal_spi_status_t result = bus->result;
    taskEXIT_CRITICAL();

    if (pending && (hal_spi_get_status(bus->hal, &result) != HAL_STATUS_OK))
    {
        (void)SpiHw_Reset(bus);
        return SPI_ERROR;
    }

    const bool inFlight = result.state == HAL_SPI_STATE_BUSY;
    if (inFlight || (result.state == HAL_SPI_STATE_ERROR_PENDING))
    {
        const hal_status_t aborted = hal_spi_abort(bus->hal);
        hal_spi_status_t latest;
        if (hal_spi_get_status(bus->hal, &latest) == HAL_STATUS_OK)
        {
            /* 超时复核与 abort 之间仍可能完成，以最终状态为准。 */
            latest.errors |= result.errors;
            result = latest;
        }
        if (aborted == HAL_STATUS_OK)
        {
            result.state = HAL_SPI_STATE_ABORTED;
        }
        else if ((result.state != HAL_SPI_STATE_COMPLETE) && (result.state != HAL_SPI_STATE_ERROR))
        {
            if (!SpiHw_Reset(bus)) { return SPI_ERROR; }
            result.state = HAL_SPI_STATE_ABORTED;
        }
    }
    if (result.state == HAL_SPI_STATE_ERROR)
    {
        if (!SpiHw_Reset(bus)) { return SPI_ERROR; }
    }
    else if ((result.state != HAL_SPI_STATE_COMPLETE) && (result.state != HAL_SPI_STATE_ABORTED))
    {
        (void)SpiHw_Reset(bus);
        return SPI_ERROR;
    }
    if (result.transferred > length) { return SPI_ERROR; }
    *received = result.transferred;
    if (result.state == HAL_SPI_STATE_COMPLETE)
    {
        return ((result.errors == 0U) && (*received == length)) ? SPI_OK : SPI_ERROR;
    }
    if (result.errors != 0U)
    {
        return (result.errors & HAL_SPI_ERR_TIMEOUT) != 0U ? SPI_TIMEOUT : SPI_ERROR;
    }
    if (inFlight && (result.state == HAL_SPI_STATE_ABORTED))
    {
        return discard ? SPI_OK : SPI_TIMEOUT;
    }
    return SPI_ERROR;
}

static Spi_Status Start(SpiDevice *dev, const Spi_Segment *segments, size_t count,
                        size_t length, TimeOut_t *start, TickType_t *wait)
{
    SpiBus *bus = dev->bus;
    if (length > bus->maxBytes) { return SPI_NOT_SUPPORTED; }
    /* 必须先确认上次 DMA 已经停止，之后才允许写入静态收发区。 */
    Spi_Status status = SpiHw_Select(bus, &dev->profile);
    if (status != SPI_OK) { return status; }
    bool hasTx = false, hasRx = false, fill = false;
    size_t pos = 0U;
    for (size_t i = 0U; i < count; ++i)
    {
        const Spi_Segment *s = &segments[i];
        if (s->tx != NULL)
        {
            hasTx = true;
            memcpy(bus->tx + pos, s->tx, s->length);
        }
        else
        {
            fill = true;
            if (count > 1U) { memset(bus->tx + pos, (uint8_t)dev->profile.dummy_data, s->length); }
        }
        hasRx |= s->rx != NULL;
        pos += s->length;
    }
    if (hasTx && fill && (dev->profile.frame.data_bits != 8U)) { return SPI_NOT_SUPPORTED; }
    (void)xSemaphoreTake(bus->done, 0U);
    if ((*wait != 0U) && (xTaskCheckForTimeOut(start, wait) != pdFALSE)) { return SPI_TIMEOUT; }

    /* 中断可以在 HAL 返回前到达。旧的信号量已清空，本次只接受一次通知。 */
    bus->waiting = true;
    const hal_status_t rc = hal_spi_transfer_async(bus->hal, hasTx ? bus->tx : NULL,
                                                   hasRx ? bus->rx : NULL, length);
    if (rc == HAL_STATUS_OK) { return SPI_OK; }
    bus->waiting = false;
    /* 例如 TX DMA 启动失败时，RX DMA 可能尚未停稳。无法确认时也必须隔离缓冲区。 */
    hal_spi_status_t current;
    if ((rc == HAL_STATUS_ERROR) || (hal_spi_get_status(bus->hal, &current) != HAL_STATUS_OK) ||
        (current.state == HAL_SPI_STATE_ERROR_PENDING) || (current.state == HAL_SPI_STATE_ERROR) ||
        (current.state == HAL_SPI_STATE_BUSY))
    {
        if (!SpiHw_Reset(bus)) { return SPI_ERROR; }
    }
    return Spi_MapStatus(rc);
}

static void Record(SpiDevice *dev, Spi_Status status, size_t bytes, bool discard)
{
    taskENTER_CRITICAL();
    dev->stats.bytes += (uint32_t)bytes;
    if (discard) { ++dev->stats.aborted; }
    else if (status == SPI_OK) { ++dev->stats.completed; }
    else if (status == SPI_TIMEOUT) { ++dev->stats.timeouts; }
    else if (status == SPI_ERROR) { ++dev->stats.failed; }
    taskEXIT_CRITICAL();
}

/* 仅向各段交付 HAL 已确认的前缀，rx 为空的段仍然占用时钟和返回计数。 */
static void Deliver(const SpiBus *bus, const Spi_Segment *segments, size_t count, size_t received)
{
    size_t offset = 0U;
    for (size_t i = 0U; (i < count) && (offset < received); ++i)
    {
        const size_t left = received - offset;
        const size_t n = (segments[i].length < left) ? segments[i].length : left;
        if (segments[i].rx != NULL) { memcpy(segments[i].rx, bus->rx + offset, n); }
        offset += n;
    }
}

static Spi_Status Transfer(uint16_t channel, const Spi_Segment *segments, size_t count,
                           TickType_t timeout, size_t *transferred, bool async)
{
    if (transferred != NULL) { *transferred = 0U; }
    if ((segments == NULL) || (count == 0U) || (count > SPI_TRANSFER_CAPACITY))
    {
        return SPI_INVALID_PARAM;
    }
    size_t length = 0U;
    for (size_t i = 0U; i < count; ++i)
    {
        const Spi_Segment *s = &segments[i];
        if ((s->length == 0U) || (s->length > SPI_TRANSFER_CAPACITY - length) ||
            ((s->length - 1U) > UINTPTR_MAX - (uintptr_t)s->tx) ||
            ((s->length - 1U) > UINTPTR_MAX - (uintptr_t)s->rx))
        {
            return SPI_INVALID_PARAM;
        }
        length += s->length;
    }
    if (!InTask()) { return SPI_NOT_READY; }
    TimeOut_t start;
    vTaskSetTimeOutState(&start);
    SpiDevice *dev = SpiHw_Find(channel);
    Spi_Status status = Lock(dev, timeout, !async);
    if (status != SPI_OK) { return status; }

    SpiBus *bus = dev->bus;
    size_t received = 0U;
    status = Start(dev, segments, count, length, &start, &timeout);
    if ((status == SPI_OK) && async)
    {
        bus->owner = xTaskGetCurrentTaskHandle();
        bus->asyncRx = segments[0].rx;
        bus->asyncLength = length;
        taskENTER_CRITICAL();
        bus->asyncDevice = dev;
        taskEXIT_CRITICAL();
        Unlock(bus);
        return SPI_OK;
    }
    if (status == SPI_OK)
    {
        if (xTaskCheckForTimeOut(&start, &timeout) != pdFALSE) { timeout = 0U; }
        (void)xSemaphoreTake(bus->done, timeout);
        status = Finish(bus, length, &received, false);
        Deliver(bus, segments, count, received);
        if (transferred != NULL) { *transferred = received; }
    }
    Record(dev, status, received, false);
    Unlock(bus);
    return status;
}

Spi_Status Spi_TransferSegments(uint16_t channel, const Spi_Segment *segments, size_t segmentCount,
                                TickType_t timeout, size_t *transferred)
{
    return Transfer(channel, segments, segmentCount, timeout, transferred, false);
}

Spi_Status Spi_Transfer(uint16_t channel, const uint8_t *tx, uint8_t *rx, size_t length,
                        TickType_t timeout, size_t *transferred)
{
    const Spi_Segment segment = { tx, rx, length };
    return Transfer(channel, &segment, 1U, timeout, transferred, false);
}

Spi_Status Spi_TransferAsync(uint16_t channel, const uint8_t *tx, uint8_t *rx, size_t length)
{
    const Spi_Segment segment = { tx, rx, length };
    return Transfer(channel, &segment, 1U, 0U, NULL, true);
}

static Spi_Status Collect(uint16_t channel, TickType_t timeout, size_t *transferred, bool discard)
{
    if (transferred != NULL) { *transferred = 0U; }
    SpiDevice *dev = SpiHw_Find(channel);
    if (dev == NULL) { return SPI_INVALID_PARAM; }
    if (!InTask()) { return SPI_NOT_READY; }

    /* asyncDevice 保持到数据交付完毕，其他任务不能插入传输、重配或释放总线。 */
    taskENTER_CRITICAL();
    SpiBus *bus = dev->bus;
    const bool owned = (bus != NULL) && (bus->asyncDevice == dev) &&
                       (bus->owner == xTaskGetCurrentTaskHandle());
    /* 收尾期间保留总线，但结果不再可领取。waiting 只管理中断通知。 */
    if (owned) { bus->owner = NULL; }
    taskEXIT_CRITICAL();
    if (bus == NULL) { return SPI_NOT_INITIALIZED; }
    if (!owned) { return SPI_NOT_READY; }

    (void)xSemaphoreTake(bus->done, timeout);
    size_t received = 0U;
    const Spi_Status status = Finish(bus, bus->asyncLength, &received, discard);
    if (!discard)
    {
        if ((bus->asyncRx != NULL) && (received != 0U)) { memcpy(bus->asyncRx, bus->rx, received); }
        if (transferred != NULL) { *transferred = received; }
    }
    Record(dev, status, discard ? 0U : received, discard && (status == SPI_OK));
    taskENTER_CRITICAL();
    bus->asyncRx = NULL;
    bus->asyncDevice = NULL;
    taskEXIT_CRITICAL();
    return status;
}

Spi_Status Spi_Wait(uint16_t channel, TickType_t timeout, size_t *transferred)
{
    return Collect(channel, timeout, transferred, false);
}

Spi_Status Spi_Abort(uint16_t channel)
{
    return Collect(channel, 0U, NULL, true);
}

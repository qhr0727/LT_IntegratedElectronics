/**
 * @file spi_hw.c
 * @brief 唯一读取 SPI 板表的源文件，绑定逻辑通道，逐项转换 Board 和 HAL 参数。
 */
#include "spi_internal.h"
#include "board_spi_config.h"

#ifndef BOARD_SPI_BUS_COUNT
#define BOARD_SPI_BUS_COUNT BOARD_SPI_COUNT
#endif
_Static_assert(BOARD_SPI_BUS_COUNT > 0 && BOARD_SPI_BUS_COUNT <= BOARD_SPI_COUNT,
               "Check the number of physical SPI controllers");
_Static_assert(SPI_TRANSFER_CAPACITY > 0, "SPI requires a nonempty staging buffer");

static SpiDevice s_devices[BOARD_SPI_COUNT];
static SpiBus s_buses[BOARD_SPI_BUS_COUNT];
static bool s_bindingChange; /* 仅串行化板表绑定/释放，其他总线仍能收发。 */

SpiDevice *SpiHw_Find(uint16_t channel)
{
    return (channel < BOARD_SPI_COUNT) ? &s_devices[channel] : NULL;
}

Spi_Status Spi_MapStatus(hal_status_t status)
{
    switch (status)
    {
        case HAL_STATUS_OK:            return SPI_OK;
        case HAL_STATUS_INVALID_PARAM: return SPI_INVALID_PARAM;
        case HAL_STATUS_NOT_SUPPORTED: return SPI_NOT_SUPPORTED;
        case HAL_STATUS_BUSY:          return SPI_BUSY;
        case HAL_STATUS_NOT_READY:     return SPI_NOT_READY;
        case HAL_STATUS_TIMEOUT:
        case HAL_STATUS_WOULD_BLOCK:   return SPI_TIMEOUT;
        default:                       return SPI_ERROR;
    }
}

static hal_pin_t MapPin(board_pin_t pin)
{
    const board_pin_t unused = BOARD_PIN_UNUSED;
    if ((pin.port == unused.port) && (pin.pin == unused.pin))
    {
        return (hal_pin_t)HAL_PIN_UNUSED;
    }
    return (hal_pin_t){ .port = pin.port, .pin = pin.pin };
}

/** @brief 仅 BOARD_DMA_NONE 选择中断。通道 0 有效，收发方向不能共用 DMA 通道。 */
static bool MapBoard(const board_spi_config_t *board, hal_spi_config_t *config)
{
    const int16_t tx = board->tx_dma_channel;
    const int16_t rx = board->rx_dma_channel;
    if ((board->max_hz == 0U) || (board->frame.data_bits == 0U) ||
        ((tx < 0) && (tx != BOARD_DMA_NONE)) || ((rx < 0) && (rx != BOARD_DMA_NONE)) ||
        ((tx >= 0) && (tx == rx)) ||
        (board->irq_priority < configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY) ||
        (board->irq_priority > configLIBRARY_LOWEST_INTERRUPT_PRIORITY))
    {
        return false;
    }
    *config = (hal_spi_config_t){
        .sck_pin = MapPin(board->sck_pin),
        .miso_pin = MapPin(board->miso_pin),
        .mosi_pin = MapPin(board->mosi_pin),
        .cs_pin = MapPin(board->cs_pin),
        .tx_dma_channel = (tx == BOARD_DMA_NONE) ? HAL_SPI_DMA_NONE : tx,
        .rx_dma_channel = (rx == BOARD_DMA_NONE) ? HAL_SPI_DMA_NONE : rx,
        .tx_transfer = (tx == BOARD_DMA_NONE) ? HAL_SPI_TRANSFER_INTERRUPT : HAL_SPI_TRANSFER_DMA,
        .rx_transfer = (rx == BOARD_DMA_NONE) ? HAL_SPI_TRANSFER_INTERRUPT : HAL_SPI_TRANSFER_DMA,
        .irq_priority = board->irq_priority,
        .max_hz = board->max_hz,
        .frame.data_bits = board->frame.data_bits,
        .cs_active_high = board->cs_active_high,
        .dummy_data = board->dummy_data
    };
    switch (board->role)
    {
        case BOARD_SPI_ROLE_MASTER: config->role = HAL_SPI_ROLE_MASTER; break;
        case BOARD_SPI_ROLE_SLAVE:  config->role = HAL_SPI_ROLE_SLAVE; break;
        default: return false;
    }
    switch (board->mode)
    {
        case BOARD_SPI_MODE_0: config->mode = HAL_SPI_MODE_0; break;
        case BOARD_SPI_MODE_1: config->mode = HAL_SPI_MODE_1; break;
        case BOARD_SPI_MODE_2: config->mode = HAL_SPI_MODE_2; break;
        case BOARD_SPI_MODE_3: config->mode = HAL_SPI_MODE_3; break;
        default: return false;
    }
    switch (board->frame.bit_order)
    {
        case BOARD_SPI_MSB_FIRST: config->frame.bit_order = HAL_SPI_MSB_FIRST; break;
        case BOARD_SPI_LSB_FIRST: config->frame.bit_order = HAL_SPI_LSB_FIRST; break;
        default: return false;
    }
    return true;
}

bool SpiHw_Reset(SpiBus *bus)
{
    bus->needsReset = hal_spi_reset(bus->hal) != HAL_STATUS_OK;
    return !bus->needsReset;
}

Spi_Status SpiHw_Select(SpiBus *bus, const hal_spi_device_config_t *profile)
{
    if (bus->needsReset && !SpiHw_Reset(bus)) { return SPI_ERROR; }
    const hal_status_t status = hal_spi_select_device(bus->hal, profile);
    if (status == HAL_STATUS_ERROR) { bus->needsReset = true; }
    return Spi_MapStatus(status);
}

static bool SamePin(board_pin_t a, board_pin_t b)
{
    return (a.port == b.port) && (a.pin == b.pin);
}

static bool SameBus(const board_spi_config_t *a, const board_spi_config_t *b)
{
    return (a->role == BOARD_SPI_ROLE_MASTER) && (b->role == BOARD_SPI_ROLE_MASTER) &&
           SamePin(a->sck_pin, b->sck_pin) && SamePin(a->miso_pin, b->miso_pin) &&
           SamePin(a->mosi_pin, b->mosi_pin) && (a->irq_priority == b->irq_priority) &&
           (a->tx_dma_channel == b->tx_dma_channel) && (a->rx_dma_channel == b->rx_dma_channel);
}

/* 仅绑定管理者调用。回调注册失败且 HAL 暂时无法释放时保留原实例，防止丢失句柄。 */
static SpiBus *FindBus(uint16_t instance)
{
    SpiBus *available = NULL;
    for (size_t i = 0U; i < BOARD_SPI_BUS_COUNT; ++i)
    {
        SpiBus *bus = &s_buses[i];
        if (bus->hal == NULL) { available = bus; }
        else if (bus->instance == instance) { return bus; }
    }
    return available;
}

static Spi_Status OpenBus(SpiBus *bus, uint16_t instance, const hal_spi_config_t *config)
{
    if (bus->hal != NULL)
    {
        if (hal_spi_deinit(bus->hal) != HAL_STATUS_OK) { return SPI_ERROR; }
        bus->hal = NULL;
    }

    hal_spi_capabilities_t caps;
    hal_status_t status = hal_spi_get_capabilities(instance, &caps);
    if (status != HAL_STATUS_OK) { return Spi_MapStatus(status); }
    if (caps.max_transfer_bytes == 0U) { return SPI_NOT_SUPPORTED; }

    bus->instance = instance;
    bus->maxBytes = caps.max_transfer_bytes;
    bus->mutex = xSemaphoreCreateMutexStatic(&bus->mutexStorage);
    if (bus->mutex == NULL) { return SPI_ERROR; }
    bus->done = xSemaphoreCreateBinaryStatic(&bus->doneStorage);
    if (bus->done == NULL)
    {
        vSemaphoreDelete(bus->mutex);
        bus->mutex = NULL;
        return SPI_ERROR;
    }

    /* HAL 在申请硬件前检查完整配置，驱动只做板表转换、RTOS 限制和设备冲突检查。 */
    status = hal_spi_init(instance, config, &bus->hal);
    if (status == HAL_STATUS_OK)
    {
        status = hal_spi_register_callback(bus->hal, Spi_OnEvent, bus);
        if (status != HAL_STATUS_OK)
        {
            if (hal_spi_deinit(bus->hal) == HAL_STATUS_OK) { bus->hal = NULL; }
            else { status = HAL_STATUS_ERROR; }
        }
    }
    if (status != HAL_STATUS_OK)
    {
        vSemaphoreDelete(bus->done);
        vSemaphoreDelete(bus->mutex);
        bus->done = NULL;
        bus->mutex = NULL;
    }
    return Spi_MapStatus(status);
}

static Spi_Status Attach(SpiBus *bus, const board_spi_config_t *board, SpiDevice *next)
{
    hal_spi_config_t cfg;
    if (!MapBoard(board, &cfg)) { return SPI_INVALID_PARAM; }
    for (size_t i = 0U; i < BOARD_SPI_COUNT; ++i)
    {
        const board_spi_config_t *peer = &board_spi_configs[i];
        if (s_devices[i].bus == NULL) { continue; }
        if (SamePin(peer->cs_pin, board->cs_pin)) { return SPI_BUSY; }
        if ((s_devices[i].bus == bus) && !SameBus(board, peer)) { return SPI_INVALID_PARAM; }
    }

    *next = (SpiDevice){
        .bus = bus, .limitHz = cfg.max_hz,
        .profile = {
            .cs_pin = cfg.cs_pin, .cs_active_high = cfg.cs_active_high,
            .mode = cfg.mode, .frame = cfg.frame, .max_hz = cfg.max_hz, .dummy_data = cfg.dummy_data
        }
    };
    if (bus->mutex == NULL) { return OpenBus(bus, board->instance, &cfg); }
    if (bus->releasing) { return SPI_NOT_READY; }
    if (bus->needsReset && !SpiHw_Reset(bus)) { return SPI_ERROR; }
    return Spi_MapStatus(hal_spi_add_device(bus->hal, &next->profile));
}

static Spi_Status Detach(SpiBus *bus, SpiDevice *dev)
{
    if (bus->needsReset && !SpiHw_Reset(bus)) { return SPI_ERROR; }
    for (size_t i = 0U; i < BOARD_SPI_COUNT; ++i)
    {
        SpiDevice *peer = &s_devices[i];
        if ((peer == dev) || (peer->bus != bus)) { continue; }
        /* 移除当前设备前切换到保留的片选，移除失败时两路绑定都仍然有效。 */
        const Spi_Status status = SpiHw_Select(bus, &peer->profile);
        if (status != SPI_OK) { return status; }
        return Spi_MapStatus(hal_spi_remove_device(bus->hal, dev->profile.cs_pin));
    }
    const hal_status_t result = hal_spi_deinit(bus->hal);
    if (result != HAL_STATUS_OK)
    {
        /* BUSY 既可能是硬件暂忙，也可能是释放部分 DMA 后失败。后者只允许重试释放。 */
        hal_spi_status_t current;
        bus->releasing = (result != HAL_STATUS_BUSY) ||
                         (hal_spi_get_status(bus->hal, &current) != HAL_STATUS_OK) ||
                         (current.state == HAL_SPI_STATE_ERROR);
        return Spi_MapStatus(result);
    }
    vSemaphoreDelete(bus->done);
    vSemaphoreDelete(bus->mutex);
    bus->mutex = NULL;
    bus->done = NULL;
    bus->hal = NULL;
    bus->releasing = false;
    return SPI_OK;
}

/* 临界区只保护绑定发布和用户计数。创建内核对象、切换/释放片选均在临界区外。 */
static Spi_Status ChangeBinding(uint16_t channel, bool attach)
{
    SpiDevice *dev = SpiHw_Find(channel);
    if (dev == NULL) { return SPI_INVALID_PARAM; }
    if (xPortIsInsideInterrupt() != pdFALSE) { return SPI_NOT_READY; }
    const BaseType_t scheduler = xTaskGetSchedulerState();
    if ((scheduler != taskSCHEDULER_NOT_STARTED) && (scheduler != taskSCHEDULER_RUNNING))
    {
        return SPI_NOT_READY;
    }
    const bool running = scheduler == taskSCHEDULER_RUNNING;
    const board_spi_config_t *board = &board_spi_configs[channel];
    Spi_Status status = SPI_OK;
    SpiBus *bus = NULL;
    if (running) { taskENTER_CRITICAL(); }
    if (s_bindingChange || (attach && (dev->bus != NULL))) { status = SPI_BUSY; }
    else if (!attach && (dev->bus == NULL)) { status = SPI_NOT_INITIALIZED; }
    else
    {
        bus = attach ? FindBus(board->instance) : dev->bus;
        if (bus == NULL) { status = SPI_NOT_SUPPORTED; }
        else if ((bus->users != 0U) || (bus->asyncDevice != NULL)) { status = SPI_BUSY; }
        else
        {
            bus->managing = true;
            s_bindingChange = true;
        }
    }
    if (running) { taskEXIT_CRITICAL(); }
    if (status != SPI_OK) { return status; }

    SpiDevice next = {0};
    status = attach ? Attach(bus, board, &next) : Detach(bus, dev);
    if (running) { taskENTER_CRITICAL(); }
    if (status == SPI_OK) { *dev = next; }
    bus->managing = false;
    s_bindingChange = false;
    if (running) { taskEXIT_CRITICAL(); }
    return status;
}

Spi_Status Spi_InitHardware(uint16_t channel)
{
    return ChangeBinding(channel, true);
}

Spi_Status Spi_DeinitHardware(uint16_t channel)
{
    return ChangeBinding(channel, false);
}

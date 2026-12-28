/**
 * @file spi_hw.c
 * @brief 唯一读取 SPI 板表的源文件，绑定逻辑通道，逐项转换 Board 和 HAL 参数。
 */
#include "spi_internal.h"
#include "board_spi_config.h"

static SpiBinding s_bindings[BOARD_SPI_COUNT];

SpiBinding *SpiHw_Find(uint16_t channel)
{
    return (channel < BOARD_SPI_COUNT) ? &s_bindings[channel] : NULL;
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

/** @brief 按能力掩码初筛，具体资源与组合交给 HAL 初始化时核实。 */
static bool Supported(const hal_spi_config_t *config, const hal_spi_capabilities_t *caps)
{
    return (caps->max_transfer_bytes != 0U) &&
           ((caps->role_mask & (1UL << config->role)) != 0U) &&
           ((caps->mode_mask & (1UL << config->mode)) != 0U) &&
           (config->frame.data_bits < 32U) &&
           ((caps->data_bits_mask & (1UL << config->frame.data_bits)) != 0U) &&
           ((caps->bit_order_mask & (1UL << config->frame.bit_order)) != 0U) &&
           ((caps->tx_transfer_mask & (1UL << config->tx_transfer)) != 0U) &&
           ((caps->rx_transfer_mask & (1UL << config->rx_transfer)) != 0U) &&
           (!config->cs_active_high || caps->cs_active_high);
}

Spi_Status Spi_InitHardware(uint16_t channel)
{
    SpiBinding *binding = SpiHw_Find(channel);
    if (binding == NULL) { return SPI_INVALID_PARAM; }
    if ((xPortIsInsideInterrupt() != pdFALSE) ||
        (xTaskGetSchedulerState() != taskSCHEDULER_NOT_STARTED))
    {
        return SPI_NOT_READY;
    }
    if (binding->mutex != NULL) { return SPI_BUSY; }
    /* 上次注册失败且硬件未能释放，先重试回滚，不向任务发布未就绪的通道。 */
    if (binding->hal != NULL)
    {
        if (hal_spi_deinit(binding->hal) != HAL_STATUS_OK) { return SPI_ERROR; }
        binding->hal = NULL;
    }

    const board_spi_config_t *board = &board_spi_configs[channel];
    hal_spi_config_t config;
    if (!MapBoard(board, &config)) { return SPI_INVALID_PARAM; }
    hal_spi_capabilities_t caps;
    hal_status_t status = hal_spi_get_capabilities(board->instance, &caps);
    if (status != HAL_STATUS_OK) { return Spi_MapStatus(status); }
    if (!Supported(&config, &caps)) { return SPI_NOT_SUPPORTED; }

    SemaphoreHandle_t mutex = xSemaphoreCreateMutexStatic(&binding->mutexStorage);
    if (mutex == NULL) { return SPI_ERROR; }
    binding->done = xSemaphoreCreateBinaryStatic(&binding->doneStorage);
    if (binding->done == NULL)
    {
        vSemaphoreDelete(mutex);
        return SPI_ERROR;
    }
    status = hal_spi_init(board->instance, &config, &binding->hal);
    if (status == HAL_STATUS_OK)
    {
        status = hal_spi_register_callback(binding->hal, Spi_OnEvent, binding);
        if (status != HAL_STATUS_OK)
        {
            if (hal_spi_deinit(binding->hal) == HAL_STATUS_OK) { binding->hal = NULL; }
            else { status = HAL_STATUS_ERROR; }
        }
    }
    if (status != HAL_STATUS_OK)
    {
        vSemaphoreDelete(binding->done);
        binding->done = NULL;
        vSemaphoreDelete(mutex);
        return Spi_MapStatus(status);
    }
    binding->maxBytes = caps.max_transfer_bytes;
    binding->mutex = mutex;
    return SPI_OK;
}

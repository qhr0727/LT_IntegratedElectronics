/** @file sr5e1_spi_config.c  SR5E1 SPI ownership, timing and configuration. */
#include "sr5e1_spi_internal.h"

#define SPI_MASTER_MAX_HZ 50000000U

/* DMAMUX1 request sources from the SR5E1 SDK's dmamux.h. */
#define SPI4_RX_REQUEST 106U
#define SPI4_TX_REQUEST 107U

hal_spi_t SR5E1_SPI4;

hal_status_t hal_spi_get_capabilities(uint16_t instance, hal_spi_capabilities_t *caps)
{
    if ((instance != SR5E1_SPI_INSTANCE) || (caps == NULL)) { return HAL_STATUS_INVALID_PARAM; }
    const uint32_t transfers = (1UL << HAL_SPI_TRANSFER_INTERRUPT) | (1UL << HAL_SPI_TRANSFER_DMA);
    *caps = (hal_spi_capabilities_t){
        .role_mask = 1UL << HAL_SPI_ROLE_MASTER,
        .mode_mask = 0xFU, .data_bits_mask = 1UL << 8U,
        .bit_order_mask = (1UL << HAL_SPI_MSB_FIRST) | (1UL << HAL_SPI_LSB_FIRST),
        .tx_transfer_mask = transfers, .rx_transfer_mask = transfers,
        .cs_active_high = true, .max_transfer_bytes = SR5E1_SPI_CAPACITY
    };
    return HAL_STATUS_OK;
}

static bool ValidDirection(hal_spi_transfer_t transfer, int16_t channel)
{
    return ((transfer == HAL_SPI_TRANSFER_INTERRUPT) && (channel == HAL_SPI_DMA_NONE)) ||
           ((transfer == HAL_SPI_TRANSFER_DMA) && (channel >= 0));
}

static bool DedicatedCs(hal_pin_t pin)
{
    return (pin.port == 6U) && (pin.pin == 8U);
}

static sr5e1_spi_cs_t *FindCs(hal_spi_t *spi, hal_pin_t pin)
{
    for (size_t i = 0U; i < SR5E1_SPI_MAX_DEVICES; ++i)
    {
        sr5e1_spi_cs_t *cs = &spi->devices[i];
        if (cs->bound && (cs->pin.port == pin.port) && (cs->pin.pin == pin.pin)) { return cs; }
    }
    return NULL;
}

/* PG8 is reserved by the port and preloaded high before switching SCK to AF5.
 * Other CS pins share the GPIO HAL's pin ownership and saved-state mechanism. */
static hal_status_t AcquireCs(hal_spi_t *spi, const hal_spi_config_t *cfg)
{
    if (FindCs(spi, cfg->cs_pin) != NULL) { return HAL_STATUS_BUSY; }
    for (size_t i = 0U; i < SR5E1_SPI_MAX_DEVICES; ++i)
    {
        sr5e1_spi_cs_t *cs = &spi->devices[i];
        if (cs->bound) { continue; }
        hal_gpio_t *gpio = NULL;
        if (!DedicatedCs(cfg->cs_pin))
        {
            const hal_gpio_config_t output = {
                .direction = HAL_GPIO_OUTPUT, .pull = HAL_GPIO_PULL_NONE,
                .type = HAL_GPIO_PUSH_PULL, .speed = HAL_GPIO_SPEED_VERY_HIGH,
                .initial_level = cfg->cs_active_high ? HAL_GPIO_LOW : HAL_GPIO_HIGH
            };
            const hal_status_t status = hal_gpio_init(cfg->cs_pin, &output, &gpio);
            if (status != HAL_STATUS_OK) { return status; }
        }
        *cs = (sr5e1_spi_cs_t){
            .pin = cfg->cs_pin, .gpio = gpio, .active_high = cfg->cs_active_high, .bound = true
        };
        if (spi->selected == NULL) { spi->selected = cs; }
        return HAL_STATUS_OK;
    }
    return HAL_STATUS_BUSY;
}

static hal_status_t ReleaseCs(sr5e1_spi_cs_t *cs)
{
    if (cs->gpio != NULL)
    {
        const hal_status_t status = hal_gpio_deinit(cs->gpio);
        if (status != HAL_STATUS_OK) { return status; }
    }
    *cs = (sr5e1_spi_cs_t){0};
    return HAL_STATUS_OK;
}

bool SR5E1_SpiDriveCs(const hal_spi_t *spi, bool asserted)
{
    const sr5e1_spi_cs_t *cs = spi->selected;
    if (cs->gpio == NULL)
    {
        SR5E1_SpiChipSelect(asserted);
        return true;
    }
    const hal_gpio_level_t level = (asserted == cs->active_high) ? HAL_GPIO_HIGH : HAL_GPIO_LOW;
    const hal_status_t result = hal_gpio_write(cs->gpio, level);
    SR5E1_Barrier();
    return result == HAL_STATUS_OK;
}

static hal_status_t Validate(const hal_spi_config_t *cfg)
{
    if ((cfg->max_hz == 0U) || ((unsigned)cfg->mode > HAL_SPI_MODE_3) ||
        ((unsigned)cfg->role > HAL_SPI_ROLE_SLAVE) || (cfg->frame.data_bits == 0U) ||
        ((unsigned)cfg->frame.bit_order > HAL_SPI_LSB_FIRST) ||
        !ValidDirection(cfg->tx_transfer, cfg->tx_dma_channel) ||
        !ValidDirection(cfg->rx_transfer, cfg->rx_dma_channel) ||
        ((cfg->tx_dma_channel >= 0) && (cfg->tx_dma_channel == cfg->rx_dma_channel)) ||
        !SR5E1_ValidPriority(cfg->irq_priority))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    if ((cfg->role != HAL_SPI_ROLE_MASTER) || (DedicatedCs(cfg->cs_pin) && cfg->cs_active_high) ||
        (cfg->frame.data_bits != 8U))
    {
        return HAL_STATUS_NOT_SUPPORTED;
    }
    if ((cfg->dummy_data > UINT8_MAX) ||
        (cfg->sck_pin.port != 6U) || (cfg->sck_pin.pin != 5U) ||
        (cfg->miso_pin.port != 6U) || (cfg->miso_pin.pin != 6U) ||
        (cfg->mosi_pin.port != 6U) || (cfg->mosi_pin.pin != 7U) ||
        ((cfg->cs_pin.port == 6U) && (cfg->cs_pin.pin >= 5U) && (cfg->cs_pin.pin <= 7U)))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    return HAL_STATUS_OK;
}

/* Compare before division so that truncation cannot admit an overclocked SCK. */
static hal_status_t BuildControl(const hal_spi_config_t *cfg, uint32_t *control, uint32_t *actual)
{
    const hal_status_t valid = Validate(cfg);
    if (valid != HAL_STATUS_OK) { return valid; }
    const uint32_t clock = SR5E1_SpiClockHz(SR5E1_SPI_INSTANCE);
    if (clock == 0U) { return HAL_STATUS_NOT_READY; }
    const uint32_t limit = cfg->max_hz < SPI_MASTER_MAX_HZ ? cfg->max_hz : SPI_MASTER_MAX_HZ;
    for (uint32_t br = 0U; br < 8U; ++br)
    {
        const uint32_t divisor = 2UL << br;
        if ((uint64_t)clock <= (uint64_t)limit * divisor)
        {
            uint32_t cr1 = SPI_CR1_MSTR | SPI_CR1_SSM | SPI_CR1_SSI | (br << SPI_CR1_BR_Pos);
            if (((unsigned)cfg->mode & 2U) != 0U) { cr1 |= SPI_CR1_CPOL; }
            if (((unsigned)cfg->mode & 1U) != 0U) { cr1 |= SPI_CR1_CPHA; }
            if (cfg->frame.bit_order == HAL_SPI_LSB_FIRST) { cr1 |= SPI_CR1_LSBFIRST; }
            *control = cr1 | SPI_CR1_SPE;
            *actual = clock / divisor;
            return HAL_STATUS_OK;
        }
    }
    return HAL_STATUS_NOT_SUPPORTED;
}

/* This port owns all CR1/CR2 bits. Program the 8-bit FIFO threshold with SPE clear. */
static bool Program(uint32_t cr1)
{
    const uint32_t cr2 = (7UL << SPI_CR2_DS_Pos) | SPI_CR2_FRXTH;
    SPI4->CR1 &= ~SPI_CR1_SPE;
    SPI4->CR2 = cr2;
    SPI4->CR1 = cr1;
    SR5E1_Barrier();
    return (SPI4->CR1 == cr1) && (SPI4->CR2 == cr2);
}

static hal_status_t ConfigureDma(hal_spi_t *spi, bool tx)
{
    hal_dma_t *dma = tx ? spi->tx_dma : spi->rx_dma;
    if (dma == NULL) { return HAL_STATUS_OK; }
    const hal_dma_config_t config = {
        .mode = HAL_DMA_MODE_NORMAL, .width = HAL_DMA_WIDTH_8,
        .direction = tx ? HAL_DMA_MEMORY_TO_PERIPHERAL : HAL_DMA_PERIPHERAL_TO_MEMORY,
        .peripheral = { .address = (uintptr_t)&SPI4->DR,
                        .request = tx ? SPI4_TX_REQUEST : SPI4_RX_REQUEST },
        .irq_priority = spi->config.irq_priority
    };
    return hal_dma_config_channel(dma, &config);
}

static hal_status_t AcquireDma(hal_spi_t *spi, bool tx)
{
    const int16_t channel = tx ? spi->config.tx_dma_channel : spi->config.rx_dma_channel;
    if (channel == HAL_SPI_DMA_NONE) { return HAL_STATUS_OK; }
    hal_dma_capabilities_t caps;
    hal_status_t status = hal_dma_get_capabilities((uint16_t)channel, &caps);
    if (status != HAL_STATUS_OK) { return status; }
    if (!caps.width_8 || (caps.max_count < SR5E1_SPI_CAPACITY) ||
        !(tx ? caps.memory_to_peripheral : caps.peripheral_to_memory))
    {
        return HAL_STATUS_NOT_SUPPORTED;
    }
    hal_dma_t **slot = tx ? &spi->tx_dma : &spi->rx_dma;
    status = hal_dma_init((uint16_t)channel, slot);
    if (status == HAL_STATUS_OK) { status = ConfigureDma(spi, tx); }
    if (status == HAL_STATUS_OK)
    {
        status = hal_dma_register_callback(*slot, SR5E1_SpiDmaCallback, spi);
    }
    return status;
}

static hal_status_t ReleaseDma(hal_dma_t **slot)
{
    if (*slot == NULL) { return HAL_STATUS_OK; }
    const hal_status_t result = hal_dma_deinit(*slot);
    if (result == HAL_STATUS_OK) { *slot = NULL; }
    return result;
}

hal_status_t hal_spi_init(uint16_t instance, const hal_spi_config_t *config, hal_spi_t **handle)
{
    if ((instance != SR5E1_SPI_INSTANCE) || (config == NULL) || (handle == NULL))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    uint32_t cr1, actual;
    hal_status_t result = BuildControl(config, &cr1, &actual);
    if (result != HAL_STATUS_OK) { return result; }
    if (!SR5E1_TimeReady()) { return HAL_STATUS_NOT_READY; }

    const uint32_t key = SR5E1_Lock();
    hal_spi_t *spi = &SR5E1_SPI4;
    if (spi->initialized)
    {
        SR5E1_Unlock(key);
        return HAL_STATUS_BUSY;
    }
    *spi = (hal_spi_t){ .config = *config, .actual_hz = actual };
    result = AcquireDma(spi, false);
    if (result == HAL_STATUS_OK) { result = AcquireDma(spi, true); }
    if (result == HAL_STATUS_OK) { result = AcquireCs(spi, config); }
    bool irq_owned = false;
    if (result == HAL_STATUS_OK)
    {
        irq_owned = SR5E1_EnableIrq(SPI4_IRQn, Vector110, config->irq_priority);
        if (!irq_owned || !SR5E1_SpiReady(instance) || !SR5E1_SpiConfigurePins(instance) ||
            !SR5E1_SpiReset(instance))
        {
            result = HAL_STATUS_NOT_READY;
        }
        else if (!Program(cr1))
        {
            SPI4->CR1 = 0U;
            result = HAL_STATUS_ERROR;
        }
    }
    if (result == HAL_STATUS_OK)
    {
        spi->initialized = true;
        *handle = spi;
    }
    else
    {
        if (irq_owned) { SR5E1_DisableIrq(SPI4_IRQn, Vector110); }
        if (spi->selected != NULL) { (void)ReleaseCs(spi->selected); }
        (void)ReleaseDma(&spi->tx_dma);
        (void)ReleaseDma(&spi->rx_dma);
        *spi = (hal_spi_t){0};
    }
    SR5E1_Unlock(key);
    return result;
}

hal_status_t hal_spi_deinit(hal_spi_t *spi)
{
    if (!SR5E1_SpiValid(spi)) { return HAL_STATUS_INVALID_PARAM; }
    const uint32_t key = SR5E1_Lock();
    hal_status_t result = HAL_STATUS_BUSY;
    if (!SR5E1_SpiBusy(spi))
    {
        result = ReleaseDma(&spi->tx_dma);
        if (result == HAL_STATUS_OK) { result = ReleaseDma(&spi->rx_dma); }
        for (size_t i = 0U; (result == HAL_STATUS_OK) && (i < SR5E1_SPI_MAX_DEVICES); ++i)
        {
            if (spi->devices[i].bound) { result = ReleaseCs(&spi->devices[i]); }
        }
        if (result == HAL_STATUS_OK)
        {
            SR5E1_DisableIrq(SPI4_IRQn, Vector110);
            SPI4->CR2 = 0U;
            SPI4->CR1 = 0U;
            *spi = (hal_spi_t){0};
        }
        else
        {
            /* One stream may already have been returned. Never let reset
             * turn a partially released DMA binding into interrupt mode. */
            spi->releasing = true;
            spi->status.state = HAL_SPI_STATE_ERROR;
            spi->status.errors |= spi->tx_dma != NULL ? HAL_SPI_ERR_TX_DMA :
                                  spi->rx_dma != NULL ? HAL_SPI_ERR_RX_DMA : HAL_SPI_ERR_TRANSFER;
        }
    }
    SR5E1_Unlock(key);
    return result;
}

/* Called after both streams have stopped. Re-arm the configuration of faulted DMA. */
hal_status_t SR5E1_SpiRestore(hal_spi_t *spi)
{
    uint32_t cr1, actual;
    hal_status_t status = BuildControl(&spi->config, &cr1, &actual);
    if (status != HAL_STATUS_OK) { return status; }
    if (!SR5E1_SpiReset(SR5E1_SPI_INSTANCE) || !Program(cr1))
    {
        return HAL_STATUS_ERROR;
    }
    spi->actual_hz = actual;
    status = ConfigureDma(spi, false);
    if (status == HAL_STATUS_OK) { status = ConfigureDma(spi, true); }
    return status;
}

static hal_status_t Update(hal_spi_t *spi, const hal_spi_config_t *cfg)
{
    sr5e1_spi_cs_t *cs = FindCs(spi, cfg->cs_pin);
    if ((cs == NULL) || (cs->active_high != cfg->cs_active_high)) { return HAL_STATUS_INVALID_PARAM; }
    uint32_t cr1, actual;
    hal_status_t result = BuildControl(cfg, &cr1, &actual);
    if (result != HAL_STATUS_OK) { return result; }
    const uint32_t key = SR5E1_Lock();
    if (SR5E1_SpiBusy(spi)) { result = HAL_STATUS_BUSY; }
    else if (spi->status.state == HAL_SPI_STATE_ERROR) { result = HAL_STATUS_NOT_READY; }
    else
    {
        const uint32_t previous = SPI4->CR1;
        /* Avoid toggling SPE when only the destination or fill value changes. */
        if ((previous == cr1) || Program(cr1))
        {
            spi->actual_hz = actual;
            spi->config = *cfg;
            spi->selected = cs;
        }
        else
        {
            if (!Program(previous))
            {
                spi->status.state = HAL_SPI_STATE_ERROR;
                spi->status.errors |= HAL_SPI_ERR_TRANSFER;
            }
            result = HAL_STATUS_ERROR;
        }
    }
    SR5E1_Unlock(key);
    return result;
}

static hal_spi_config_t DeviceConfig(const hal_spi_t *spi, const hal_spi_device_config_t *device)
{
    hal_spi_config_t cfg = spi->config;
    cfg.cs_pin = device->cs_pin;
    cfg.cs_active_high = device->cs_active_high;
    cfg.mode = device->mode;
    cfg.frame = device->frame;
    cfg.max_hz = device->max_hz;
    cfg.dummy_data = device->dummy_data;
    return cfg;
}

hal_status_t hal_spi_add_device(hal_spi_t *spi, const hal_spi_device_config_t *device)
{
    if (!SR5E1_SpiValid(spi) || (device == NULL)) { return HAL_STATUS_INVALID_PARAM; }
    const hal_spi_config_t cfg = DeviceConfig(spi, device);
    uint32_t cr1, actual;
    hal_status_t result = BuildControl(&cfg, &cr1, &actual);
    if (result != HAL_STATUS_OK) { return result; }
    const uint32_t key = SR5E1_Lock();
    if (SR5E1_SpiBusy(spi)) { result = HAL_STATUS_BUSY; }
    else if (spi->status.state == HAL_SPI_STATE_ERROR) { result = HAL_STATUS_NOT_READY; }
    else { result = AcquireCs(spi, &cfg); }
    SR5E1_Unlock(key);
    return result;
}

hal_status_t hal_spi_select_device(hal_spi_t *spi, const hal_spi_device_config_t *device)
{
    if (!SR5E1_SpiValid(spi) || (device == NULL)) { return HAL_STATUS_INVALID_PARAM; }
    const hal_spi_config_t cfg = DeviceConfig(spi, device);
    return Update(spi, &cfg);
}

hal_status_t hal_spi_remove_device(hal_spi_t *spi, hal_pin_t cs_pin)
{
    if (!SR5E1_SpiValid(spi)) { return HAL_STATUS_INVALID_PARAM; }
    sr5e1_spi_cs_t *cs = FindCs(spi, cs_pin);
    if (cs == NULL) { return HAL_STATUS_INVALID_PARAM; }
    const uint32_t key = SR5E1_Lock();
    hal_status_t result;
    if (SR5E1_SpiBusy(spi) || (cs == spi->selected)) { result = HAL_STATUS_BUSY; }
    else if (spi->status.state == HAL_SPI_STATE_ERROR) { result = HAL_STATUS_NOT_READY; }
    else { result = ReleaseCs(cs); }
    SR5E1_Unlock(key);
    return result;
}

hal_status_t hal_spi_set_baudrate(hal_spi_t *spi, uint32_t max_hz)
{
    if (!SR5E1_SpiValid(spi)) { return HAL_STATUS_INVALID_PARAM; }
    hal_spi_config_t cfg = spi->config;
    cfg.max_hz = max_hz;
    return Update(spi, &cfg);
}

hal_status_t hal_spi_get_baudrate(const hal_spi_t *spi, uint32_t *actual_hz)
{
    if (!SR5E1_SpiValid(spi) || (actual_hz == NULL)) { return HAL_STATUS_INVALID_PARAM; }
    *actual_hz = spi->actual_hz;
    return HAL_STATUS_OK;
}

hal_status_t hal_spi_set_mode(hal_spi_t *spi, hal_spi_mode_t mode)
{
    if (!SR5E1_SpiValid(spi)) { return HAL_STATUS_INVALID_PARAM; }
    hal_spi_config_t cfg = spi->config;
    cfg.mode = mode;
    return Update(spi, &cfg);
}

hal_status_t hal_spi_config_frame(hal_spi_t *spi, const hal_spi_frame_config_t *frame)
{
    if (!SR5E1_SpiValid(spi) || (frame == NULL)) { return HAL_STATUS_INVALID_PARAM; }
    hal_spi_config_t cfg = spi->config;
    cfg.frame = *frame;
    return Update(spi, &cfg);
}

hal_status_t hal_spi_get_config(const hal_spi_t *spi, hal_spi_config_t *config)
{
    if (!SR5E1_SpiValid(spi) || (config == NULL)) { return HAL_STATUS_INVALID_PARAM; }
    *config = spi->config;
    return HAL_STATUS_OK;
}

hal_status_t hal_spi_register_callback(hal_spi_t *spi, hal_spi_callback_t callback, void *user_data)
{
    if (!SR5E1_SpiValid(spi) || (callback == NULL)) { return HAL_STATUS_INVALID_PARAM; }
    const uint32_t key = SR5E1_Lock();
    hal_status_t result = HAL_STATUS_BUSY;
    if (!spi->releasing && !SR5E1_SpiBusy(spi) && (spi->callback == NULL))
    {
        spi->callback = callback;
        spi->context = user_data;
        result = HAL_STATUS_OK;
    }
    SR5E1_Unlock(key);
    return result;
}

hal_status_t hal_spi_unregister_callback(hal_spi_t *spi)
{
    if (!SR5E1_SpiValid(spi)) { return HAL_STATUS_INVALID_PARAM; }
    const uint32_t key = SR5E1_Lock();
    hal_status_t result = HAL_STATUS_BUSY;
    if (!spi->releasing && !SR5E1_SpiBusy(spi))
    {
        spi->callback = NULL;
        spi->context = NULL;
        result = HAL_STATUS_OK;
    }
    SR5E1_Unlock(key);
    return result;
}

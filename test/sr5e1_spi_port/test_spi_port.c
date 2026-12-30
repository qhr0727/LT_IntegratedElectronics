/** Exercise the real SPI4 port with controlled register and DMA events. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "board_spi_config.h"
#include "hal_dma.h"
#include "hal_gpio.h"
#include "hal_spi.h"
#include "sr5e1_internal.h"
#include "sr5e1xx.h"
#include "sr5e1_spi_internal.h"
#if defined(SPI_DRIVER_INTEGRATION)
#include "spi.h"
#include "task.h"
#include "semphr.h"
#endif

enum { RX_DMA = 8, TX_DMA = 9, PRIORITY = 4 };
SPI_TypeDef test_spi4;
static void (*s_irq)(void);
static bool s_selected;
static unsigned s_pulses;
static unsigned s_events;
static hal_spi_event_info_t s_last;
static uint32_t s_clock = 150000000U;
static bool s_fail_reset;
static unsigned s_reset_attempts;
static uint8_t s_rx_fifo[3];
static size_t s_fifo_count;
static size_t s_read_count;

uint32_t SR5E1_Lock(void) { return 0U; }
void SR5E1_Unlock(uint32_t key) { (void)key; }
void SR5E1_Barrier(void) {}
bool SR5E1_ValidPriority(uint8_t priority) { return priority < 16U; }
bool SR5E1_TimeReady(void) { return true; }
uint32_t SR5E1_NowUs(void) { static uint32_t us; return us++; }
uint32_t SR5E1_SpiClockHz(uint16_t instance) { return instance == 4U ? s_clock : 0U; }
bool SR5E1_SpiReady(uint16_t instance) { return instance == 4U; }
bool SR5E1_SpiConfigurePins(uint16_t instance) { return instance == 4U; }
bool SR5E1_SpiReset(uint16_t instance)
{
    if (instance != 4U) return false;
    ++s_reset_attempts;
    if (s_fail_reset) return false;
    s_fifo_count = 0U;
    test_spi4 = (SPI_TypeDef){ .SR = SPI_SR_TXE };
    return true;
}

static void RecordCs(bool asserted)
{
    if (asserted)
    {
        assert(!s_selected);
        assert((SPI4->CR1 & SPI_CR1_SPE) != 0U);
        assert((SPI4->CR2 & (SPI_CR2_TXEIE | SPI_CR2_TXDMAEN)) == 0U);
        s_read_count = 0U;
        ++s_pulses;
    }
    else if (s_selected)
    {
        /* On errors and cancellation, even a partial frame must stop before CS rises. */
        assert((SPI4->SR & (SPI_SR_BSY | SPI_SR_FTLVL)) == 0U);
    }
    s_selected = asserted;
}

/* PG8 and GPIO-backed selects share one SCK. Assert that only the intended
 * device is being driven, including during stop and reset recovery. */
struct hal_gpio
{
    bool owned;
    hal_gpio_level_t idle;
    hal_gpio_level_t level;
};

static hal_gpio_t s_gpio[16];
static hal_gpio_t *s_active_gpio;
static bool s_fail_write;

void SR5E1_SpiChipSelect(bool asserted)
{
    assert(s_active_gpio == NULL);
    RecordCs(asserted);
}

hal_status_t hal_gpio_init(hal_pin_t pin, const hal_gpio_config_t *config, hal_gpio_t **gpio)
{
    if ((pin.port != 7U) || (pin.pin >= 16U)) { return HAL_STATUS_INVALID_PARAM; }
    if (s_gpio[pin.pin].owned) { return HAL_STATUS_BUSY; }
    assert(config->direction == HAL_GPIO_OUTPUT && config->type == HAL_GPIO_PUSH_PULL);
    *gpio = &s_gpio[pin.pin];
    **gpio = (hal_gpio_t){ .owned = true, .idle = config->initial_level, .level = config->initial_level };
    return HAL_STATUS_OK;
}

hal_status_t hal_gpio_deinit(hal_gpio_t *gpio)
{
    assert(gpio->owned && gpio != s_active_gpio && gpio->level == gpio->idle);
    gpio->owned = false;
    return HAL_STATUS_OK;
}

hal_status_t hal_gpio_write(hal_gpio_t *gpio, hal_gpio_level_t level)
{
    assert(gpio->owned);
    if (s_fail_write) { return HAL_STATUS_ERROR; }
    const bool asserted = level != gpio->idle;
    if (s_selected) { assert(s_active_gpio == gpio); }
    RecordCs(asserted);
    s_active_gpio = asserted ? gpio : NULL;
    gpio->level = level;
    return HAL_STATUS_OK;
}

bool SR5E1_EnableIrq(int32_t irq, void (*handler)(void), uint8_t priority)
{
    assert(irq == SPI4_IRQn && handler != NULL && priority == PRIORITY);
    s_irq = handler;
    return true;
}

void SR5E1_DisableIrq(int32_t irq, void (*handler)(void))
{
    assert(irq == SPI4_IRQn && handler == s_irq);
    s_irq = NULL;
}

uint8_t SR5E1_SpiModelRead(void)
{
    assert((SPI4->SR & SPI_SR_RXNE) != 0U);
    ++s_read_count;
    const uint8_t data = (uint8_t)SPI4->DR;
    SPI4->SR &= ~(SPI_SR_RXNE | SPI_SR_FRLVL);
    if (s_fifo_count != 0U) --s_fifo_count;
    if (s_fifo_count != 0U)
    {
        SPI4->DR = s_rx_fifo[s_fifo_count - 1U];
        SPI4->SR |= SPI_SR_RXNE | (s_fifo_count == 1U ? (1U << 9U) : (2U << 9U));
    }
    return data;
}

static void ReceiveFifo(const uint8_t *bytes, size_t length)
{
    assert(s_selected && (SPI4->CR2 & SPI_CR2_RXNEIE) != 0U);
    assert(s_fifo_count == 0U && length > 0U && length <= sizeof(s_rx_fifo));
    for (size_t i = 0U; i < length; ++i) s_rx_fifo[length - 1U - i] = bytes[i];
    s_fifo_count = length;
    SPI4->DR = bytes[0];
    SPI4->SR = SPI_SR_TXE | SPI_SR_RXNE | (length == 1U ? (1U << 9U) : (2U << 9U));
    s_irq();
    assert(s_fifo_count == 0U && (SPI4->SR & SPI_SR_RXNE) == 0U);
}

void SR5E1_SpiModelWrite(uint8_t value)
{
    assert(s_selected && (SPI4->SR & SPI_SR_TXE) != 0U);
    assert((SPI4->CR2 & (SPI_CR2_RXDMAEN | SPI_CR2_RXNEIE)) != 0U);
    SPI4->DR = value;
    SPI4->SR = SPI_SR_BSY;
}

/* The controllable DMA model keeps the original descriptor until stop or completion. */
struct hal_dma
{
    bool allocated;
    bool in_callback;
    bool stop_busy;
    bool deinit_busy;
    hal_dma_config_t config;
    hal_dma_transfer_t transfer;
    hal_dma_status_t status;
    hal_dma_callback_t callback;
    void *context;
};

static hal_dma_t s_dma[16];
static bool s_fail_tx_start;
static const uint8_t *s_clean_tx;
static void *s_clean_rx;
static size_t s_tx_size, s_tx_started;

void SCB_CleanDCache_by_Addr(void *address, int32_t size)
{
    assert(!s_selected && size > 0 && ((uintptr_t)address % 32U) == 0U);
    s_clean_tx = address;
    s_tx_size = (size_t)size;
    s_tx_started = 0U;
}

void SCB_CleanInvalidateDCache_by_Addr(void *address, int32_t size)
{
    assert(!s_selected && size > 0 && ((uintptr_t)address % 32U) == 0U);
    s_clean_rx = address;
}

void SCB_InvalidateDCache_by_Addr(void *address, int32_t size)
{
    assert(s_dma[RX_DMA].status.state == HAL_DMA_STATE_COMPLETE);
    assert(address == s_dma[RX_DMA].transfer.dst && (size_t)size >= s_dma[RX_DMA].transfer.count);
}

hal_status_t hal_dma_get_capabilities(uint16_t channel, hal_dma_capabilities_t *caps)
{
    if (channel >= 16U) return HAL_STATUS_INVALID_PARAM;
    *caps = (hal_dma_capabilities_t){ .memory_to_peripheral = true, .peripheral_to_memory = true,
                                    .width_8 = true, .remaining = true, .max_count = UINT16_MAX };
    return HAL_STATUS_OK;
}

hal_status_t hal_dma_init(uint16_t channel, hal_dma_t **handle)
{
    if (channel >= 16U) return HAL_STATUS_INVALID_PARAM;
    if (s_dma[channel].allocated) return HAL_STATUS_BUSY;
    s_dma[channel] = (hal_dma_t){ .allocated = true };
    *handle = &s_dma[channel];
    return HAL_STATUS_OK;
}

hal_status_t hal_dma_deinit(hal_dma_t *dma)
{
    assert(dma->allocated && !dma->in_callback && dma->status.state != HAL_DMA_STATE_RUNNING);
    if (dma->deinit_busy) return HAL_STATUS_BUSY;
    *dma = (hal_dma_t){0};
    return HAL_STATUS_OK;
}

hal_status_t hal_dma_config_channel(hal_dma_t *dma, const hal_dma_config_t *config)
{
    assert(dma->allocated && !dma->in_callback && dma->status.state != HAL_DMA_STATE_RUNNING);
    assert(config->mode == HAL_DMA_MODE_NORMAL && config->width == HAL_DMA_WIDTH_8);
    assert(!config->notify_half && config->irq_priority == PRIORITY);
    assert(config->peripheral.address == (uintptr_t)&SPI4->DR);
    const bool tx = config->direction == HAL_DMA_MEMORY_TO_PERIPHERAL;
    assert(tx || config->direction == HAL_DMA_PERIPHERAL_TO_MEMORY);
    assert(config->peripheral.request == (tx ? 107U : 106U));
    dma->config = *config;
    dma->status = (hal_dma_status_t){ HAL_DMA_STATE_READY, 0U };
    return HAL_STATUS_OK;
}

hal_status_t hal_dma_register_callback(hal_dma_t *dma, hal_dma_callback_t callback, void *context)
{
    assert(dma->allocated && callback != NULL);
    dma->callback = callback;
    dma->context = context;
    return HAL_STATUS_OK;
}

hal_status_t hal_dma_unregister_callback(hal_dma_t *dma)
{
    assert(dma->allocated && !dma->in_callback);
    dma->callback = NULL;
    return HAL_STATUS_OK;
}

hal_status_t hal_dma_start(hal_dma_t *dma, const hal_dma_transfer_t *transfer)
{
    assert(dma->allocated && transfer->count != 0U && dma->callback != NULL);
    assert(dma->status.state == HAL_DMA_STATE_READY || dma->status.state == HAL_DMA_STATE_COMPLETE);
    const bool tx = dma->config.direction == HAL_DMA_MEMORY_TO_PERIPHERAL;
    assert((transfer->src != NULL) == tx && (transfer->dst == NULL) == tx);
    assert((SPI4->CR2 & (SPI_CR2_TXDMAEN | SPI_CR2_RXDMAEN)) == 0U);
    if (tx)
    {
        assert(s_clean_tx != NULL && s_tx_started <= s_tx_size);
        assert(transfer->src == s_clean_tx + s_tx_started);
        assert(transfer->count <= s_tx_size - s_tx_started);
        if (s_tx_started != 0U)
        {
            /* Only TX DMA with RX IRQ can be rearmed under an active CS. */
            assert(s_selected && !s_dma[RX_DMA].allocated);
            assert(dma->status.state == HAL_DMA_STATE_COMPLETE);
            assert(s_read_count == s_tx_started);
        }
        else assert(!s_selected);
        if (s_fail_tx_start) return HAL_STATUS_ERROR;
        s_tx_started += transfer->count;
    }
    else
    {
        assert(!s_selected && transfer->dst == s_clean_rx);
        s_clean_rx = NULL;
    }
    dma->transfer = *transfer;
    dma->status = (hal_dma_status_t){ HAL_DMA_STATE_RUNNING, 0U };
    return HAL_STATUS_OK;
}

hal_status_t hal_dma_block_requests(hal_dma_t *dma)
{
    return dma->status.state == HAL_DMA_STATE_RUNNING ? HAL_STATUS_OK : HAL_STATUS_NOT_READY;
}

hal_status_t hal_dma_stop(hal_dma_t *dma)
{
    if (dma->in_callback || dma->stop_busy) return HAL_STATUS_BUSY;
    if (dma->status.state != HAL_DMA_STATE_RUNNING) return HAL_STATUS_NOT_READY;
    dma->status.state = dma->status.errors ? HAL_DMA_STATE_ERROR : HAL_DMA_STATE_READY;
    return HAL_STATUS_OK;
}

hal_status_t hal_dma_get_status(const hal_dma_t *dma, hal_dma_status_t *status)
{
    *status = dma->status;
    return HAL_STATUS_OK;
}

hal_status_t hal_dma_get_remaining(const hal_dma_t *dma, size_t *remaining)
{
    if (dma->status.state == HAL_DMA_STATE_COMPLETE) *remaining = 0U;
    else if (dma->status.state == HAL_DMA_STATE_RUNNING) *remaining = dma->transfer.count;
    else return HAL_STATUS_NOT_READY;
    return HAL_STATUS_OK;
}

hal_status_t hal_dma_get_stable_remaining(const hal_dma_t *dma, size_t *remaining)
{
    return hal_dma_get_remaining(dma, remaining);
}

static void DmaEvent(unsigned channel, hal_dma_event_t event)
{
    hal_dma_t *dma = &s_dma[channel];
    assert(dma->status.state == HAL_DMA_STATE_RUNNING && dma->callback != NULL);
    if (event == HAL_DMA_EVENT_COMPLETE) dma->status.state = HAL_DMA_STATE_COMPLETE;
    else
    {
        dma->status.errors = HAL_DMA_ERR_TRANSFER;
        if (event == HAL_DMA_EVENT_ERROR) dma->status.state = HAL_DMA_STATE_ERROR;
    }
    dma->in_callback = true;
    dma->callback(dma, event, dma->status.errors, dma->context);
    dma->in_callback = false;
}

static hal_spi_config_t Config(bool tx_dma, bool rx_dma)
{
    return (hal_spi_config_t){
        .sck_pin = {6U, 5U}, .miso_pin = {6U, 6U}, .mosi_pin = {6U, 7U}, .cs_pin = {6U, 8U},
        .tx_dma_channel = tx_dma ? TX_DMA : HAL_SPI_DMA_NONE,
        .rx_dma_channel = rx_dma ? RX_DMA : HAL_SPI_DMA_NONE,
        .tx_transfer = tx_dma ? HAL_SPI_TRANSFER_DMA : HAL_SPI_TRANSFER_INTERRUPT,
        .rx_transfer = rx_dma ? HAL_SPI_TRANSFER_DMA : HAL_SPI_TRANSFER_INTERRUPT,
        .role = HAL_SPI_ROLE_MASTER, .irq_priority = PRIORITY, .mode = HAL_SPI_MODE_0,
        .frame = { 8U, HAL_SPI_MSB_FIRST }, .max_hz = 15000000U, .dummy_data = 0xAAU
    };
}

static void Notify(hal_spi_t *spi, const hal_spi_event_info_t *event, void *context)
{
    assert(context == &s_events);
    hal_spi_status_t status;
    assert(hal_spi_get_status(spi, &status) == HAL_STATUS_OK);
    assert(status.errors == event->errors && status.transferred == event->transferred);
    if (event->event == HAL_SPI_EVENT_COMPLETE)
    {
        assert(!s_selected && status.state == HAL_SPI_STATE_COMPLETE && status.errors == 0U);
        assert((SPI4->SR & (SPI_SR_BSY | SPI_SR_FRLVL | SPI_SR_FTLVL)) == 0U);
    }
    ++s_events;
    s_last = *event;
}

static hal_spi_t *Open(bool tx_dma, bool rx_dma)
{
    hal_spi_t *spi = NULL;
    hal_spi_config_t config = Config(tx_dma, rx_dma);
    assert(hal_spi_init(4U, &config, &spi) == HAL_STATUS_OK);
    assert(spi != NULL && !s_selected && s_irq != NULL);
    assert(s_dma[TX_DMA].allocated == tx_dma && s_dma[RX_DMA].allocated == rx_dma);
    assert(hal_spi_register_callback(spi, Notify, &s_events) == HAL_STATUS_OK);
    return spi;
}

static void Close(hal_spi_t *spi)
{
    assert(hal_spi_deinit(spi) == HAL_STATUS_OK);
    assert(!s_selected && s_irq == NULL);
    for (size_t i = 0U; i < 16U; ++i) assert(!s_dma[i].allocated && !s_gpio[i].owned);
}

static void CheckBoard(void)
{
    assert(BOARD_SPI_COUNT >= 1U);
    const board_spi_config_t *board = &board_spi_configs[0];
    assert(board->instance == 4U && board->irq_priority == PRIORITY);
    assert(board->sck_pin.port == 6U && board->sck_pin.pin == 5U);
    assert(board->miso_pin.port == 6U && board->miso_pin.pin == 6U);
    assert(board->mosi_pin.port == 6U && board->mosi_pin.pin == 7U);
    assert(board->cs_pin.port == 6U && board->cs_pin.pin == 8U && !board->cs_active_high);
    assert(board->role == BOARD_SPI_ROLE_MASTER && board->mode == BOARD_SPI_MODE_0);
    assert(board->frame.data_bits == 8U && board->frame.bit_order == BOARD_SPI_MSB_FIRST);
    assert(board->dummy_data == 0U);
#if defined(SPI_DRIVER_INTEGRATION)
    assert(board->max_hz == 15000000U); /* Shared-bus test fixture. */
#else
    assert(BOARD_SPI_COUNT == 1U && board->max_hz == 20000000U);
#endif
    assert(board->tx_dma_channel == BOARD_DMA_NONE && board->rx_dma_channel == BOARD_DMA_NONE);
}

static void CheckInit(void)
{
    hal_spi_capabilities_t caps;
    assert(hal_spi_get_capabilities(3U, &caps) == HAL_STATUS_INVALID_PARAM);
    assert(hal_spi_get_capabilities(4U, &caps) == HAL_STATUS_OK);
    assert(caps.cs_active_high);
    assert((caps.mode_mask & 0xFU) == 0xFU && (caps.data_bits_mask & (1U << 8U)) != 0U);
    assert((caps.tx_transfer_mask & 3U) == 3U && (caps.rx_transfer_mask & 3U) == 3U);

    hal_spi_config_t config = Config(true, true);
    hal_spi_t *spi = NULL;
    config.tx_dma_channel = config.rx_dma_channel;
    assert(hal_spi_init(4U, &config, &spi) == HAL_STATUS_INVALID_PARAM);
    config.tx_dma_channel = HAL_SPI_DMA_NONE;
    assert(hal_spi_init(4U, &config, &spi) == HAL_STATUS_INVALID_PARAM);
    config = Config(true, true);
    config.cs_pin.pin = 7U;
    assert(hal_spi_init(4U, &config, &spi) != HAL_STATUS_OK);
    config = Config(true, true);
    config.role = HAL_SPI_ROLE_SLAVE;
    assert(hal_spi_init(4U, &config, &spi) == HAL_STATUS_NOT_SUPPORTED);
    config = Config(true, true);
    /* Whichever DMA is claimed first, a conflict must not leak the other one. */
    for (uint16_t busy = RX_DMA; busy <= TX_DMA; ++busy)
    {
        hal_dma_t *owner = NULL;
        assert(hal_dma_init(busy, &owner) == HAL_STATUS_OK);
        assert(hal_spi_init(4U, &config, &spi) == HAL_STATUS_BUSY);
        assert(owner->allocated && spi == NULL && s_irq == NULL && !s_selected);
        assert(!s_dma[busy == RX_DMA ? TX_DMA : RX_DMA].allocated);
        assert(hal_dma_deinit(owner) == HAL_STATUS_OK);
    }
}

static void CheckConfig(void)
{
    hal_spi_t *spi = Open(true, true);
    hal_spi_config_t cfg;
    uint32_t hz = 0U;
    assert(hal_spi_get_baudrate(spi, &hz) == HAL_STATUS_OK && hz == 9375000U);
    assert(hal_spi_get_config(spi, &cfg) == HAL_STATUS_OK && cfg.max_hz == 15000000U);
    assert(hal_spi_set_baudrate(spi, 20000000U) == HAL_STATUS_OK);
    assert(hal_spi_get_baudrate(spi, &hz) == HAL_STATUS_OK && hz == 18750000U);
    assert(hal_spi_set_baudrate(spi, 9375000U) == HAL_STATUS_OK);
    assert(hal_spi_get_baudrate(spi, &hz) == HAL_STATUS_OK && hz == 9375000U);
    assert(hal_spi_set_baudrate(spi, 5000000U) == HAL_STATUS_OK);
    assert(hal_spi_get_baudrate(spi, &hz) == HAL_STATUS_OK && hz == 4687500U);
    assert(((SPI4->CR1 & SPI_CR1_BR) >> SPI_CR1_BR_Pos) == 4U);
    assert(hal_spi_set_baudrate(spi, 0U) == HAL_STATUS_INVALID_PARAM);
    assert(hal_spi_set_baudrate(spi, 585937U) == HAL_STATUS_NOT_SUPPORTED);
    assert(hal_spi_get_config(spi, &cfg) == HAL_STATUS_OK && cfg.max_hz == 5000000U);
    for (uint32_t mode = 0U; mode < 4U; ++mode)
    {
        assert(hal_spi_set_mode(spi, (hal_spi_mode_t)mode) == HAL_STATUS_OK);
        assert((SPI4->CR1 & (SPI_CR1_CPOL | SPI_CR1_CPHA)) == mode);
        assert(hal_spi_get_config(spi, &cfg) == HAL_STATUS_OK && cfg.mode == mode);
    }
    hal_spi_frame_config_t frame = {8U, HAL_SPI_LSB_FIRST};
    assert(hal_spi_config_frame(spi, &frame) == HAL_STATUS_OK);
    assert((SPI4->CR1 & SPI_CR1_LSBFIRST) != 0U);
    assert((SPI4->CR2 & SPI_CR2_DS) == (7U << SPI_CR2_DS_Pos));
    assert((SPI4->CR2 & SPI_CR2_FRXTH) != 0U);
    const uint32_t cr1 = SPI4->CR1;
    const uint32_t cr2 = SPI4->CR2;
    frame.data_bits = 16U;
    assert(hal_spi_config_frame(spi, &frame) == HAL_STATUS_NOT_SUPPORTED);
    assert(hal_spi_set_mode(spi, (hal_spi_mode_t)4) == HAL_STATUS_INVALID_PARAM);
    SPI4->SR |= SPI_SR_BSY;
    assert(hal_spi_set_baudrate(spi, 15000000U) == HAL_STATUS_BUSY);
    SPI4->SR &= ~SPI_SR_BSY;
    assert(SPI4->CR1 == cr1 && SPI4->CR2 == cr2);
    assert(hal_spi_reset(spi) == HAL_STATUS_OK);
    assert(SPI4->CR1 == cr1 && SPI4->CR2 == cr2);
    assert(hal_spi_get_config(spi, &cfg) == HAL_STATUS_OK);
    assert(cfg.mode == HAL_SPI_MODE_3 && cfg.frame.bit_order == HAL_SPI_LSB_FIRST);
    assert(cfg.max_hz == 5000000U && cfg.frame.data_bits == 8U);
    assert(cfg.tx_dma_channel == TX_DMA && cfg.rx_dma_channel == RX_DMA);
    Close(spi);

    /* A fractional SCK just above the limit must select the next divider. */
    s_clock = 150000001U;
    spi = Open(true, true);
    assert(hal_spi_set_baudrate(spi, 9375000U) == HAL_STATUS_OK);
    assert(((SPI4->CR1 & SPI_CR1_BR) >> SPI_CR1_BR_Pos) == 4U);
    Close(spi);
    s_clock = 150000000U;
}

static void CheckDevices(void)
{
    hal_spi_t *spi = Open(false, false);
    const hal_spi_device_config_t first = {
        .cs_pin = {6U, 8U}, .mode = HAL_SPI_MODE_0, .frame = {8U, HAL_SPI_MSB_FIRST},
        .max_hz = 15000000U, .dummy_data = 0xAAU
    };
    const hal_spi_device_config_t other = {
        .cs_pin = {7U, 1U}, .mode = HAL_SPI_MODE_3, .frame = {8U, HAL_SPI_LSB_FIRST},
        .max_hz = 5000000U, .dummy_data = 0x21U, .cs_active_high = true
    };
    const unsigned pulses = s_pulses;
    const uint32_t saved = SPI4->CR1;
    hal_spi_config_t cfg;
    hal_spi_device_config_t invalid = first;
    invalid.cs_active_high = true;
    assert(hal_spi_add_device(spi, &invalid) == HAL_STATUS_NOT_SUPPORTED);
    assert(hal_spi_add_device(spi, &first) == HAL_STATUS_BUSY);
    assert(hal_spi_select_device(spi, &other) == HAL_STATUS_INVALID_PARAM);
    s_gpio[1].owned = true;       /* An independent GPIO user already owns PH1. */
    assert(hal_spi_add_device(spi, &other) == HAL_STATUS_BUSY);
    assert(s_gpio[1].owned);
    s_gpio[1].owned = false;
    assert(hal_spi_add_device(spi, &other) == HAL_STATUS_OK);
    assert(hal_spi_add_device(spi, &other) == HAL_STATUS_BUSY);
    assert(s_gpio[1].owned && s_gpio[1].level == HAL_GPIO_LOW && SPI4->CR1 == saved);
    invalid = other;
    invalid.cs_active_high = false;
    assert(hal_spi_select_device(spi, &invalid) == HAL_STATUS_INVALID_PARAM);
    invalid = other;
    invalid.frame.data_bits = 16U;
    assert(hal_spi_select_device(spi, &invalid) == HAL_STATUS_NOT_SUPPORTED);
    assert(hal_spi_get_config(spi, &cfg) == HAL_STATUS_OK && cfg.cs_pin.pin == 8U);
    assert(hal_spi_select_device(spi, &other) == HAL_STATUS_OK);
    assert(hal_spi_get_config(spi, &cfg) == HAL_STATUS_OK && cfg.cs_pin.pin == 1U);
    assert(cfg.cs_active_high && cfg.mode == HAL_SPI_MODE_3 && cfg.dummy_data == 0x21U);
    const uint32_t mode3 = SPI_CR1_CPOL | SPI_CR1_CPHA | SPI_CR1_LSBFIRST;
    assert((SPI4->CR1 & mode3) == mode3 && ((SPI4->CR1 & SPI_CR1_BR) >> SPI_CR1_BR_Pos) == 4U);
    assert(s_pulses == pulses && !s_selected);
    assert(hal_spi_remove_device(spi, other.cs_pin) == HAL_STATUS_BUSY);

    uint8_t rx = 0U;
    assert(hal_spi_transfer_async(spi, NULL, &rx, 1U) == HAL_STATUS_OK);
    assert(s_active_gpio == &s_gpio[1] && s_gpio[1].level == HAL_GPIO_HIGH);
    assert(hal_spi_select_device(spi, &first) == HAL_STATUS_BUSY);
    assert(hal_spi_remove_device(spi, first.cs_pin) == HAL_STATUS_BUSY);
    SPI4->SR = SPI_SR_TXE;
    s_irq();
    assert(SPI4->DR == other.dummy_data);
    SPI4->DR = 0xACU;
    SPI4->SR = SPI_SR_RXNE;
    s_irq();
    assert(!s_selected && s_pulses == pulses + 1U && s_gpio[1].level == HAL_GPIO_LOW && rx == 0xACU);
    assert(hal_spi_select_device(spi, &first) == HAL_STATUS_OK && SPI4->CR1 == saved);
    assert(hal_spi_transfer_async(spi, NULL, &rx, 1U) == HAL_STATUS_OK);
    assert(s_selected && s_active_gpio == NULL && s_gpio[1].level == HAL_GPIO_LOW);
    assert(hal_spi_abort(spi) == HAL_STATUS_OK && !s_selected);
    assert(hal_spi_remove_device(spi, other.cs_pin) == HAL_STATUS_OK && !s_gpio[1].owned);
    assert(hal_spi_select_device(spi, &other) == HAL_STATUS_INVALID_PARAM);
    /* Reuse the free slot and then detach the original device. A new owner
     * of the same slot must not inherit a stale selection or a stale GPIO. */
    assert(hal_spi_add_device(spi, &other) == HAL_STATUS_OK);
    assert(hal_spi_select_device(spi, &other) == HAL_STATUS_OK);
    assert(hal_spi_remove_device(spi, first.cs_pin) == HAL_STATUS_OK);
    assert(hal_spi_select_device(spi, &first) == HAL_STATUS_INVALID_PARAM);
    hal_spi_device_config_t third = first;
    third.cs_pin = (hal_pin_t){7U, 2U};
    assert(hal_spi_add_device(spi, &third) == HAL_STATUS_OK && s_gpio[2].level == HAL_GPIO_HIGH);
    assert(hal_spi_select_device(spi, &third) == HAL_STATUS_OK);
    assert(hal_spi_transfer_async(spi, NULL, &rx, 1U) == HAL_STATUS_OK);
    assert(s_active_gpio == &s_gpio[2] && s_gpio[2].level == HAL_GPIO_LOW);
    assert(s_gpio[1].level == HAL_GPIO_LOW);
    assert(hal_spi_abort(spi) == HAL_STATUS_OK && !s_selected && s_gpio[2].level == HAL_GPIO_HIGH);
    Close(spi);

    /* An ordinary GPIO can also be the first device. Do not leak it on init failure. */
    cfg = Config(true, true);
    cfg.cs_pin = other.cs_pin;
    spi = NULL;
    s_fail_reset = true;
    assert(hal_spi_init(4U, &cfg, &spi) == HAL_STATUS_NOT_READY && !s_gpio[1].owned);
    s_fail_reset = false;
    assert(hal_spi_init(4U, &cfg, &spi) == HAL_STATUS_OK && s_gpio[1].level == HAL_GPIO_HIGH);
    assert(hal_spi_register_callback(spi, Notify, &s_events) == HAL_STATUS_OK);
    assert(hal_spi_add_device(spi, &first) == HAL_STATUS_OK);
    s_fail_write = true;
    assert(hal_spi_transfer_async(spi, NULL, &rx, 1U) == HAL_STATUS_ERROR && !s_selected);
    assert((SPI4->CR2 & (SPI_CR2_TXDMAEN | SPI_CR2_RXDMAEN)) == 0U);
    s_fail_write = false;
    assert(hal_spi_reset(spi) == HAL_STATUS_OK);
    assert(hal_spi_transfer_async(spi, NULL, &rx, 1U) == HAL_STATUS_OK);
    assert(s_active_gpio == &s_gpio[1] && s_gpio[1].level == HAL_GPIO_LOW);
    s_fail_write = true;
    DmaEvent(RX_DMA, HAL_DMA_EVENT_COMPLETE);
    DmaEvent(TX_DMA, HAL_DMA_EVENT_COMPLETE);
    assert(s_selected && s_last.event == HAL_SPI_EVENT_ERROR_PENDING);
    assert(hal_spi_select_device(spi, &first) == HAL_STATUS_BUSY);
    s_fail_write = false;
    assert(hal_spi_reset(spi) == HAL_STATUS_OK && !s_selected && s_gpio[1].level == HAL_GPIO_HIGH);
    assert(hal_spi_select_device(spi, &first) == HAL_STATUS_OK);
    Close(spi);
}

static void CheckTransfer(bool tx_dma, bool rx_dma, bool rx_first)
{
    hal_spi_t *spi = Open(tx_dma, rx_dma);
    const uint8_t tx[] = { 0xD2U, 0x01U, 0x47U };
    const uint8_t response[] = { 0x70U, 0xACU, 0x5BU };
    uint8_t rx[sizeof(tx)] = {0};
    const unsigned initial_events = s_events;
    const unsigned initial_pulses = s_pulses;
    assert(hal_spi_transfer_async(spi, tx, rx, 0U) == HAL_STATUS_INVALID_PARAM);
    assert(hal_spi_transfer_async(spi, rx, rx + 1, 2U) == HAL_STATUS_INVALID_PARAM);
    assert(!s_selected && s_pulses == initial_pulses);
    assert(hal_spi_transfer_async(spi, tx, rx, sizeof(tx)) == HAL_STATUS_OK);
    assert(s_selected && s_pulses == initial_pulses + 1U);
    assert((SPI4->CR2 & (SPI_CR2_TXDMAEN | SPI_CR2_TXEIE)) ==
           (tx_dma ? SPI_CR2_TXDMAEN : SPI_CR2_TXEIE));
    assert((SPI4->CR2 & (SPI_CR2_RXDMAEN | SPI_CR2_RXNEIE)) ==
           (rx_dma ? SPI_CR2_RXDMAEN : SPI_CR2_RXNEIE));
    assert(hal_spi_deinit(spi) == HAL_STATUS_BUSY);
    assert(hal_spi_set_mode(spi, HAL_SPI_MODE_1) == HAL_STATUS_BUSY);
    assert(hal_spi_transfer_async(spi, tx, rx, sizeof(tx)) == HAL_STATUS_BUSY);
    if (tx_dma)
    {
        assert(s_dma[TX_DMA].transfer.count == sizeof(tx));
        assert(memcmp(s_dma[TX_DMA].transfer.src, tx, sizeof(tx)) == 0);
    }
    if (rx_dma) assert(s_dma[RX_DMA].transfer.count == sizeof(rx));

    for (size_t i = 0U; i < sizeof(tx); ++i)
    {
        if (!tx_dma)
        {
            SPI4->SR = SPI_SR_TXE;
            s_irq();
            assert((uint8_t)SPI4->DR == tx[i]);
        }
        SPI4->SR = SPI_SR_BSY;
        if (tx_dma && !rx_first && i + 1U == sizeof(tx))
        {
            DmaEvent(TX_DMA, HAL_DMA_EVENT_COMPLETE);
            assert(hal_spi_set_baudrate(spi, 5000000U) == HAL_STATUS_BUSY);
        }
        assert(s_selected && s_events == initial_events);
        SPI4->SR = SPI_SR_TXE;
        if (rx_dma)
        {
            ((uint8_t *)s_dma[RX_DMA].transfer.dst)[i] = response[i];
            if (i + 1U == sizeof(tx)) DmaEvent(RX_DMA, HAL_DMA_EVENT_COMPLETE);
        }
        else
        {
            SPI4->DR = response[i];
            SPI4->SR = SPI_SR_RXNE;
            s_irq();
        }
    }
    if (tx_dma && rx_first)
    {
        assert(s_selected && s_events == initial_events);
        DmaEvent(TX_DMA, HAL_DMA_EVENT_COMPLETE);
    }
    assert(!s_selected && s_pulses == initial_pulses + 1U && s_events == initial_events + 1U);
    assert(s_last.event == HAL_SPI_EVENT_COMPLETE && s_last.transferred == sizeof(tx));
    assert(memcmp(rx, response, sizeof(rx)) == 0);
    assert((SPI4->CR2 & (SPI_CR2_TXDMAEN | SPI_CR2_RXDMAEN | SPI_CR2_TXEIE | SPI_CR2_RXNEIE)) == 0U);
    SPI4->SR = SPI_SR_TXE;
    s_irq();
    assert(s_events == initial_events + 1U);
    Close(spi);
}

static void CheckMixedSegments(bool rx_first, bool fail_second)
{
    hal_spi_t *spi = Open(true, false);
    const uint8_t tx[] = {0x81U, 0x24U, 0x36U, 0x43U, 0x1CU, 0x19U, 0xF3U};
    const uint8_t response[] = {0x95U, 0x1DU, 0x6FU, 0xCCU, 0x9FU, 0x2DU, 0xABU};
    uint8_t rx[sizeof(tx)] = {0};
    const unsigned initial = s_events;
    const unsigned pulses = s_pulses;
    assert(hal_spi_transfer_async(spi, tx, rx, sizeof(tx)) == HAL_STATUS_OK);
    for (size_t offset = 0U; offset < sizeof(tx); offset += 3U)
    {
        const size_t length = offset == 6U ? 1U : 3U;
        const hal_dma_t *dma = &s_dma[TX_DMA];
        assert(s_selected && s_pulses == pulses + 1U && s_events == initial);
        assert(dma->status.state == HAL_DMA_STATE_RUNNING && dma->transfer.count == length);
        assert((SPI4->CR2 & SPI_CR2_TXDMAEN) != 0U);
        assert(s_tx_started == offset + length && s_read_count == offset);
        assert(memcmp(dma->transfer.src, tx + offset, length) == 0);
        s_fail_tx_start = fail_second;
        if (rx_first)
        {
            ReceiveFifo(response + offset, length);
            assert(dma->status.state == HAL_DMA_STATE_RUNNING);
        }
        else
        {
            DmaEvent(TX_DMA, HAL_DMA_EVENT_COMPLETE);
            assert(dma->status.state == HAL_DMA_STATE_COMPLETE);
        }
        assert(s_selected && s_events == initial && s_tx_started == offset + length);
        if (rx_first) DmaEvent(TX_DMA, HAL_DMA_EVENT_COMPLETE);
        else ReceiveFifo(response + offset, length);
        assert(s_read_count == offset + length);
        if (fail_second)
        {
            s_fail_tx_start = false;
            assert(s_tx_started == 3U && s_events == initial + 1U && !s_selected);
            assert(s_last.event == HAL_SPI_EVENT_ERROR_PENDING && s_last.transferred == 3U);
            assert((s_last.errors & HAL_SPI_ERR_TX_DMA) != 0U);
            assert(hal_spi_reset(spi) == HAL_STATUS_OK);
            assert(memcmp(rx, response, 3U) == 0 && rx[3] == 0U);
            break;
        }
    }
    if (!fail_second)
    {
        assert(s_last.event == HAL_SPI_EVENT_COMPLETE && s_last.transferred == sizeof(tx));
        assert(s_tx_started == sizeof(tx) && s_read_count == sizeof(rx));
        assert(memcmp(rx, response, sizeof(rx)) == 0);
    }
    s_irq();
    assert(s_pulses == pulses + 1U && !s_selected && s_events == initial + 1U);
    Close(spi);
}

static void CheckPartialRelease(void)
{
    hal_spi_t *spi = Open(true, true);
    s_dma[RX_DMA].deinit_busy = true;
    assert(hal_spi_deinit(spi) == HAL_STATUS_BUSY);
    assert(!s_dma[TX_DMA].allocated && s_dma[RX_DMA].allocated);
    assert(hal_spi_reset(spi) == HAL_STATUS_NOT_READY);
    const uint8_t tx = 1U;
    uint8_t rx = 0U;
    const unsigned pulses = s_pulses;
    assert(hal_spi_transfer_async(spi, &tx, &rx, 1U) != HAL_STATUS_OK);
    assert(!s_selected && s_pulses == pulses);
    s_dma[RX_DMA].deinit_busy = false;
    Close(spi);
}

static void CheckBusyStop(bool fault, bool fail_reset)
{
    hal_spi_t *spi = Open(false, false);
    const uint8_t tx = 0x42U;
    uint8_t rx = 0U;
    const unsigned initial = s_events;
    const unsigned attempts = s_reset_attempts;
    assert(hal_spi_transfer_async(spi, &tx, &rx, 1U) == HAL_STATUS_OK);
    SPI4->SR = SPI_SR_TXE;
    s_irq();
    assert(s_selected && SPI4->DR == tx);
    s_fail_reset = fail_reset;
    if (fault)
    {
        SPI4->SR = SPI_SR_OVR | SPI_SR_BSY;
        s_irq();
        assert(s_events == initial + 1U && s_last.event != HAL_SPI_EVENT_COMPLETE);
        assert((s_last.errors & HAL_SPI_ERR_OVERRUN) != 0U);
    }
    else
    {
        SPI4->SR = (1U << 11U); /* TX FIFO non-empty even with BSY clear. */
        const hal_status_t result = hal_spi_abort(spi);
        assert((result == HAL_STATUS_OK) == !fail_reset);
        assert(s_events == initial);
    }
    assert(s_reset_attempts > attempts && s_selected == fail_reset);
    if (fail_reset)
    {
        hal_spi_status_t status;
        assert(hal_spi_get_status(spi, &status) == HAL_STATUS_OK);
        assert(status.state == HAL_SPI_STATE_ERROR_PENDING && (status.errors & HAL_SPI_ERR_TRANSFER));
        assert((SPI4->SR & (SPI_SR_BSY | SPI_SR_FTLVL)) != 0U);
        assert(hal_spi_transfer_async(spi, &tx, &rx, 1U) != HAL_STATUS_OK);
        assert(s_selected);
        s_fail_reset = false;
    }
    assert(hal_spi_reset(spi) == HAL_STATUS_OK && !s_selected);
    assert(s_events == initial + (fault ? 1U : 0U));
    Close(spi);
}

static void CheckIrqFault(void)
{
    hal_spi_t *spi = Open(false, false);
    const unsigned initial = s_events;
    uint8_t rx = 0U;
    assert(hal_spi_transfer_async(spi, NULL, &rx, 1U) == HAL_STATUS_OK);
    SPI4->SR = SPI_SR_TXE;
    s_irq();
    assert((uint8_t)SPI4->DR == 0xAAU);
    SPI4->SR = SPI_SR_OVR;
    s_irq();
    assert(s_events == initial + 1U && s_last.event != HAL_SPI_EVENT_COMPLETE);
    assert((s_last.errors & HAL_SPI_ERR_OVERRUN) != 0U);
    assert(hal_spi_reset(spi) == HAL_STATUS_OK && !s_selected);
    const uint8_t tx = 0x36U;
    assert(hal_spi_transfer_async(spi, &tx, NULL, 1U) == HAL_STATUS_OK);
    SPI4->SR = SPI_SR_TXE;
    s_irq();
    assert((uint8_t)SPI4->DR == tx);
    SPI4->SR = SPI_SR_TXE | SPI_SR_RXNE;
    s_irq();
    assert(s_events == initial + 2U && s_last.event == HAL_SPI_EVENT_COMPLETE);
    assert(s_last.transferred == 1U && !s_selected);
    assert(hal_spi_unregister_callback(spi) == HAL_STATUS_OK);
    assert(hal_spi_transfer_async(spi, &tx, &rx, 1U) == HAL_STATUS_NOT_READY);
    Close(spi);
}

static void CheckDmaRecovery(void)
{
    hal_spi_t *spi = Open(true, true);
    uint8_t tx = 1U, rx = 0U;
    const unsigned initial = s_events;
    const unsigned pulses = s_pulses;
    s_fail_tx_start = true;
    assert(hal_spi_transfer_async(spi, &tx, &rx, 1U) != HAL_STATUS_OK);
    assert(!s_selected && s_pulses == pulses && s_events == initial);
    assert(s_dma[RX_DMA].status.state == HAL_DMA_STATE_READY);

    /* TX rejected after arming RX. The RX stream may take time to stop. */
    s_dma[RX_DMA].stop_busy = true;
    assert(hal_spi_transfer_async(spi, &tx, &rx, 1U) == HAL_STATUS_ERROR);
    hal_spi_status_t status;
    assert(hal_spi_get_status(spi, &status) == HAL_STATUS_OK);
    assert(status.state == HAL_SPI_STATE_ERROR_PENDING && !s_selected);
    assert(hal_spi_abort(spi) == HAL_STATUS_BUSY);
    assert(hal_spi_transfer_async(spi, &tx, &rx, 1U) == HAL_STATUS_BUSY);
    s_dma[RX_DMA].stop_busy = false;
    assert(hal_spi_abort(spi) == HAL_STATUS_OK);
    assert(s_events == initial && s_pulses == pulses);
    s_fail_tx_start = false;
    assert(hal_spi_transfer_async(spi, &tx, &rx, 1U) == HAL_STATUS_OK);
    assert(hal_spi_abort(spi) == HAL_STATUS_OK);
    assert(s_events == initial && !s_selected);
    assert(hal_spi_transfer_async(spi, &tx, &rx, 1U) == HAL_STATUS_OK);
    s_dma[RX_DMA].stop_busy = true;
    DmaEvent(RX_DMA, HAL_DMA_EVENT_ERROR_PENDING);
    assert(s_events == initial + 1U && s_last.event == HAL_SPI_EVENT_ERROR_PENDING);
    assert((s_last.errors & HAL_SPI_ERR_RX_DMA) != 0U);
    assert((SPI4->CR2 & (SPI_CR2_RXDMAEN | SPI_CR2_TXDMAEN)) == 0U);
    assert(hal_spi_abort(spi) == HAL_STATUS_BUSY);
    assert(hal_spi_transfer_async(spi, &tx, &rx, 1U) != HAL_STATUS_OK);
    s_dma[RX_DMA].stop_busy = false;
    assert(hal_spi_reset(spi) == HAL_STATUS_OK && !s_selected);
    Close(spi);
}

static void CheckDrain(void)
{
    hal_spi_t *spi = Open(true, true);
    uint8_t tx = 1U, rx = 0U;
    const unsigned initial = s_events;
    assert(hal_spi_transfer_async(spi, &tx, &rx, 1U) == HAL_STATUS_OK);
    *(uint8_t *)s_dma[RX_DMA].transfer.dst = 0x34U;
    SPI4->SR = SPI_SR_BSY | SPI_SR_TXE;
    DmaEvent(TX_DMA, HAL_DMA_EVENT_COMPLETE);
    DmaEvent(RX_DMA, HAL_DMA_EVENT_COMPLETE);
    assert(s_events == initial && s_selected && (SPI4->CR2 & SPI_CR2_TXEIE) != 0U);
    s_irq();
    assert(s_events == initial && s_selected);
    SPI4->SR = SPI_SR_TXE | (1U << 11U); /* One byte still in TX FIFO. */
    s_irq();
    assert(s_events == initial && s_selected);
    SPI4->SR = SPI_SR_TXE;
    s_irq();
    assert(s_events == initial + 1U && s_last.event == HAL_SPI_EVENT_COMPLETE);
    assert(!s_selected && rx == 0x34U);

    assert(hal_spi_transfer_async(spi, &tx, &rx, 1U) == HAL_STATUS_OK);
    SPI4->SR = SPI_SR_BSY | SPI_SR_TXE;
    DmaEvent(RX_DMA, HAL_DMA_EVENT_COMPLETE);
    DmaEvent(TX_DMA, HAL_DMA_EVENT_COMPLETE);
    for (unsigned i = 0U; i < 300U; ++i) s_irq();
    assert(s_events == initial + 2U && s_last.event == HAL_SPI_EVENT_ERROR_PENDING);
    assert(s_last.errors == HAL_SPI_ERR_TIMEOUT && !s_selected);
    assert((SPI4->CR2 & SPI_CR2_TXEIE) == 0U);
    assert(hal_spi_reset(spi) == HAL_STATUS_OK && !s_selected);
    Close(spi);
}

static void CheckDmaBuffers(void)
{
    hal_spi_t *spi = Open(true, true);
    hal_spi_capabilities_t caps;
    assert(hal_spi_get_capabilities(4U, &caps) == HAL_STATUS_OK);
    uint8_t data[SR5E1_SPI_CAPACITY + 1U] = {0};
    assert(caps.max_transfer_bytes == sizeof(data) - 1U);
    const unsigned initial = s_pulses;
    assert(hal_spi_transfer_async(spi, NULL, data, sizeof(data)) != HAL_STATUS_OK);
    assert(!s_selected && s_pulses == initial);
    const size_t count = caps.max_transfer_bytes;
    assert(hal_spi_transfer_async(spi, NULL, data, count) == HAL_STATUS_OK);
    assert(s_dma[TX_DMA].transfer.count == count && s_dma[RX_DMA].transfer.count == count);
    const uint8_t *dummy = s_dma[TX_DMA].transfer.src;
    for (size_t i = 0U; i < count; ++i) assert(dummy[i] == 0xAAU);
    memset(s_dma[RX_DMA].transfer.dst, 0x39, count);
    DmaEvent(TX_DMA, HAL_DMA_EVENT_COMPLETE);
    DmaEvent(RX_DMA, HAL_DMA_EVENT_COMPLETE);
    assert(s_last.event == HAL_SPI_EVENT_COMPLETE && s_last.transferred == count);
    for (size_t i = 0U; i < count; ++i) assert(data[i] == 0x39U);
    assert(data[count] == 0U && !s_selected);
    Close(spi);
}

#if defined(SPI_DRIVER_INTEGRATION)
/* Test the public driver against real SPI4 code. Only RTOS timing, the wire
 * and physical resources are modelled. PH8 is a fictitious second device. */
bool in_isr;
unsigned critical_depth;
BaseType_t scheduler = taskSCHEDULER_NOT_STARTED;
TickType_t ticks;
TaskHandle_t current_task = &ticks;

BaseType_t xSemaphoreTake(SemaphoreHandle_t sem, TickType_t wait)
{
    assert(sem && !in_isr);
    if (!sem->available && wait)
    {
        assert(!sem->mutex && !critical_depth);
        assert(s_selected && s_active_gpio == &s_gpio[8]);
        in_isr = true;
        SPI4->SR = SPI_SR_TXE;
        s_irq();
        assert(SPI4->DR == 0x91U);
        const uint8_t reply[] = {0U, 0x12U, 0x34U};
        for (unsigned i = 0; i < sizeof(reply); ++i)
        {
            if (i != 0U) { assert(SPI4->DR == 0xffU); }
            ReceiveFifo(&reply[i], 1U);
        }
        in_isr = false;
        assert(!s_selected);
    }
    if (!sem->available) { return pdFALSE; }
    sem->available = false;
    return pdTRUE;
}

static void CheckDriver(void)
{
    const unsigned initial = s_pulses;
    assert(Spi_InitHardware(1U) == SPI_OK);
    assert(Spi_InitHardware(0U) == SPI_OK);
    scheduler = taskSCHEDULER_RUNNING;
    uint32_t hz;
    assert(Spi_GetBaudrate(0U, &hz) == SPI_OK && hz == 9375000U);
    assert(Spi_GetBaudrate(1U, &hz) == SPI_OK && hz == 4687500U);
    assert(Spi_SetBaudrate(1U, 1U) == SPI_NOT_SUPPORTED);
    assert(s_pulses == initial);
    const uint8_t command = 0x91U;
    uint8_t bytes[2] = {0};
    const Spi_Segment read[] = {{&command, NULL, 1U}, {NULL, bytes, 2U}};
    for (unsigned i = 0; i < 2; ++i)
    {
        assert(Spi_TransferAsync(0U, &command, NULL, 1U) == SPI_OK);
        assert(s_selected && !s_active_gpio && s_gpio[8].level == HAL_GPIO_LOW);
        assert((SPI4->CR1 & (SPI_CR1_CPOL | SPI_CR1_CPHA | SPI_CR1_LSBFIRST)) == 0U);
        assert(Spi_SetMode(1U, SPI_MODE_0) == SPI_BUSY);
        assert(Spi_Wait(0U, 0U, NULL) == SPI_TIMEOUT && !s_selected);
        size_t n = 0U;
        assert(Spi_TransferSegments(1U, read, 2U, 10U, &n) == SPI_OK);
        assert(n == 3U && bytes[0] == 0x12U && bytes[1] == 0x34U);
        const uint32_t mode = SPI_CR1_CPOL | SPI_CR1_CPHA | SPI_CR1_LSBFIRST;
        assert((SPI4->CR1 & mode) == mode && s_pulses == initial + 2U * (i + 1U));
    }
    assert(Spi_DeinitHardware(1U) == SPI_OK && !s_gpio[8].owned);
    assert(Spi_DeinitHardware(0U) == SPI_OK && !s_irq && !critical_depth);
}
#endif

int main(void)
{
    CheckBoard();
    CheckInit();
    CheckConfig();
    CheckDevices();
    CheckTransfer(false, false, false);
    CheckTransfer(false, true, false);
    CheckTransfer(true, false, false);
    CheckTransfer(true, true, false);
    CheckTransfer(true, true, true);
    CheckMixedSegments(false, false);
    CheckMixedSegments(true, false);
    CheckMixedSegments(false, true);
    CheckMixedSegments(true, true);
    CheckPartialRelease();
    CheckBusyStop(false, false);
    CheckBusyStop(true, false);
    CheckBusyStop(false, true);
    CheckBusyStop(true, true);
    CheckIrqFault();
    CheckDmaRecovery();
    CheckDrain();
    CheckDmaBuffers();
#if defined(SPI_DRIVER_INTEGRATION)
    CheckDriver();
#endif
    puts("SR5E1 SPI register-model checks passed");
    return 0;
}

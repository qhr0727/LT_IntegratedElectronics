/**
 * @file hal_spi_config.c
 * @brief S32K396 176 LQFP 的 LPSPI1 主机、时钟、引脚及软件片选。
 */
#include "s32k396_spi.h"
#include "S32K39_MC_ME.h"
#include "S32K39_SIUL2.h"

#ifndef S32K396_AIPS_SLOW_HZ
#define S32K396_AIPS_SLOW_HZ 40000000U
#endif

enum { SOUT_PAD = 18, SCK_PAD = 19, SIN_PAD = 20, SIN_INPUT = 239, OUTPUT_ALT = 4 };
#define SPI_PAD_MUX (SIUL2_MSCR_SSS_0_MASK | SIUL2_MSCR_SSS_1_MASK | \
                     SIUL2_MSCR_SSS_2_MASK | SIUL2_MSCR_SSS_3_MASK)

hal_spi_t S32_Spi1;

hal_status_t hal_spi_get_capabilities(uint16_t instance, hal_spi_capabilities_t *caps)
{
    if ((instance >= LPSPI_INSTANCE_COUNT) || (caps == NULL)) { return HAL_STATUS_INVALID_PARAM; }
    if (instance != 1U) { return HAL_STATUS_NOT_SUPPORTED; }
    *caps = (hal_spi_capabilities_t){
        .role_mask = 1U << HAL_SPI_ROLE_MASTER, .mode_mask = 0xFU,
        .data_bits_mask = 1U << 8U,
        .bit_order_mask = (1U << HAL_SPI_MSB_FIRST) | (1U << HAL_SPI_LSB_FIRST),
        .tx_transfer_mask = 1U << HAL_SPI_TRANSFER_INTERRUPT,
        .rx_transfer_mask = 1U << HAL_SPI_TRANSFER_INTERRUPT,
        .cs_active_high = true, .max_transfer_bytes = SPI_MAX_BYTES
    };
    return HAL_STATUS_OK;
}

bool S32_SpiClockReady(void)
{
    return ((IP_MC_ME->PRTN1_COFB1_STAT & MC_ME_PRTN1_COFB1_STAT_BLOCK42_MASK) != 0U) &&
           ((IP_MC_ME->PRTN1_COFB2_STAT & MC_ME_PRTN1_COFB2_STAT_BLOCK87_MASK) != 0U);
}

static bool ValidDirection(hal_spi_transfer_t method, int16_t channel)
{
    return ((method == HAL_SPI_TRANSFER_INTERRUPT) && (channel == HAL_SPI_DMA_NONE)) ||
           ((method == HAL_SPI_TRANSFER_DMA) && (channel >= 0));
}

static hal_status_t ValidateBus(const hal_spi_config_t *cfg)
{
    if (((unsigned)cfg->role > HAL_SPI_ROLE_SLAVE) || !S32_ValidPriority(cfg->irq_priority) ||
        !ValidDirection(cfg->tx_transfer, cfg->tx_dma_channel) ||
        !ValidDirection(cfg->rx_transfer, cfg->rx_dma_channel) ||
        ((cfg->tx_dma_channel >= 0) && (cfg->tx_dma_channel == cfg->rx_dma_channel)))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    if ((cfg->role != HAL_SPI_ROLE_MASTER) ||
        (cfg->tx_transfer != HAL_SPI_TRANSFER_INTERRUPT) ||
        (cfg->rx_transfer != HAL_SPI_TRANSFER_INTERRUPT) ||
        (cfg->sck_pin.port != 0U) || (cfg->sck_pin.pin != SCK_PAD) ||
        (cfg->miso_pin.port != 0U) || (cfg->miso_pin.pin != SIN_PAD) ||
        (cfg->mosi_pin.port != 0U) || (cfg->mosi_pin.pin != SOUT_PAD))
    {
        return HAL_STATUS_NOT_SUPPORTED;
    }
    return HAL_STATUS_OK;
}

/* S32K39 用 CCR1 分别设置两个半周期。向上取整总分频，避免整数截断导致超频。 */
static hal_status_t MakeTiming(const hal_spi_config_t *cfg, SpiTiming *timing)
{
    if ((cfg->max_hz == 0U) || ((unsigned)cfg->mode > HAL_SPI_MODE_3) ||
        (cfg->frame.data_bits == 0U) || ((unsigned)cfg->frame.bit_order > HAL_SPI_LSB_FIRST) ||
        (cfg->dummy_data > UINT8_MAX))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    if (cfg->frame.data_bits != 8U) { return HAL_STATUS_NOT_SUPPORTED; }

    uint32_t divider = 1U + (S32K396_AIPS_SLOW_HZ - 1U) / cfg->max_hz;
    if (divider < 2U) { divider = 2U; }
    uint32_t prescale = 0U;
    while (divider > 257U)
    {
        if (prescale == 7U) { return HAL_STATUS_NOT_SUPPORTED; }
        divider = (divider + 1U) / 2U;
        ++prescale;
    }
    const uint32_t setup = (divider - 1U) / 2U;
    const uint32_t hold = (divider - 2U) / 2U;
    *timing = (SpiTiming){
        .ccr = LPSPI_CCR_PCSSCK(setup) | LPSPI_CCR_SCKPCS(hold),
        .ccr1 = LPSPI_CCR1_SCKSET(setup) | LPSPI_CCR1_SCKHLD(hold) |
                LPSPI_CCR1_PCSPCS(hold) | LPSPI_CCR1_SCKSCK(divider - 2U),
        .tcr = LPSPI_TCR_PRESCALE(prescale) | LPSPI_TCR_FRAMESZ(7U) |
               LPSPI_TCR_CPOL((unsigned)cfg->mode >> 1U) | LPSPI_TCR_CPHA((unsigned)cfg->mode & 1U) |
               LPSPI_TCR_LSBF(cfg->frame.bit_order == HAL_SPI_LSB_FIRST),
        .actualHz = S32K396_AIPS_SLOW_HZ / (divider << prescale)
    };
    return HAL_STATUS_OK;
}

/* 采用 RTD 7.0.1 的整模块复位方式清空 FIFO。软件 CS 覆盖整个请求，硬件逐字节结束帧。 */
bool S32_SpiProgram(const SpiTiming *timing)
{
    IP_LPSPI_1->IER = 0U;
    IP_LPSPI_1->CR = LPSPI_CR_RST_MASK;
    IP_LPSPI_1->CR = 0U;
    IP_LPSPI_1->DER = 0U;
    IP_LPSPI_1->CFGR1 = LPSPI_CFGR1_MASTER_MASK;
    IP_LPSPI_1->FCR = 0U;
    IP_LPSPI_1->CCR = timing->ccr;
    IP_LPSPI_1->CCR1 = timing->ccr1;
    IP_LPSPI_1->CR = LPSPI_CR_MEN_MASK;
    IP_LPSPI_1->TCR = timing->tcr;
    S32_Barrier();
    return ((IP_LPSPI_1->CR & LPSPI_CR_MEN_MASK) != 0U) &&
           (IP_LPSPI_1->CCR1 == timing->ccr1) &&
           ((IP_LPSPI_1->SR & (LPSPI_SR_REF_MASK | LPSPI_SR_TEF_MASK)) == 0U);
}

static bool OutputAvailable(uint32_t pad)
{
    return ((pad & SIUL2_MSCR_SMC_MASK) == 0U) &&
           (((pad & SIUL2_MSCR_OBE_MASK) == 0U) || ((pad & SPI_PAD_MUX) == OUTPUT_ALT));
}

static bool ConnectPads(hal_spi_t *spi)
{
    spi->oldSck = IP_SIUL2->MSCR[SCK_PAD];
    spi->oldSin = IP_SIUL2->MSCR[SIN_PAD];
    spi->oldSout = IP_SIUL2->MSCR[SOUT_PAD];
    spi->oldInput = IP_SIUL2->IMCR[SIN_INPUT];
    IP_SIUL2->MSCR[SIN_PAD] = SIUL2_MSCR_IBE_MASK;
    IP_SIUL2->IMCR[SIN_INPUT] = (spi->oldInput & ~SIUL2_IMCR_SSS_MASK) | SIUL2_IMCR_SSS(3U);
    IP_SIUL2->MSCR[SOUT_PAD] = SIUL2_MSCR_OBE_MASK | OUTPUT_ALT;
    IP_SIUL2->MSCR[SCK_PAD] = SIUL2_MSCR_OBE_MASK | OUTPUT_ALT;
    S32_Barrier();
    return (IP_SIUL2->MSCR[SCK_PAD] == (SIUL2_MSCR_OBE_MASK | OUTPUT_ALT)) &&
           (IP_SIUL2->MSCR[SOUT_PAD] == (SIUL2_MSCR_OBE_MASK | OUTPUT_ALT)) &&
           (IP_SIUL2->MSCR[SIN_PAD] == SIUL2_MSCR_IBE_MASK) &&
           ((IP_SIUL2->IMCR[SIN_INPUT] & SIUL2_IMCR_SSS_MASK) == SIUL2_IMCR_SSS(3U));
}

static void RestorePads(const hal_spi_t *spi)
{
    IP_SIUL2->MSCR[SCK_PAD] = spi->oldSck;
    IP_SIUL2->MSCR[SOUT_PAD] = spi->oldSout;
    IP_SIUL2->IMCR[SIN_INPUT] = spi->oldInput;
    IP_SIUL2->MSCR[SIN_PAD] = spi->oldSin;
    S32_Barrier();
}

static SpiSelect *Find(hal_spi_t *spi, hal_pin_t pin)
{
    for (size_t i = 0U; i < SPI_DEVICE_COUNT; ++i)
    {
        SpiSelect *cs = &spi->devices[i];
        if ((cs->gpio != NULL) && (cs->pin.port == pin.port) && (cs->pin.pin == pin.pin))
        {
            return cs;
        }
    }
    return NULL;
}

static hal_status_t Bind(hal_spi_t *spi, const hal_spi_config_t *cfg)
{
    if (Find(spi, cfg->cs_pin) != NULL) { return HAL_STATUS_BUSY; }
    const hal_gpio_config_t output = {
        .direction = HAL_GPIO_OUTPUT, .pull = HAL_GPIO_PULL_NONE,
        .type = HAL_GPIO_PUSH_PULL, .speed = HAL_GPIO_SPEED_HIGH,
        .initial_level = cfg->cs_active_high ? HAL_GPIO_LOW : HAL_GPIO_HIGH
    };
    for (size_t i = 0U; i < SPI_DEVICE_COUNT; ++i)
    {
        SpiSelect *cs = &spi->devices[i];
        if (cs->gpio != NULL) { continue; }
        const hal_status_t status = hal_gpio_init(cfg->cs_pin, &output, &cs->gpio);
        if (status != HAL_STATUS_OK) { return status; }
        cs->pin = cfg->cs_pin;
        cs->activeHigh = cfg->cs_active_high;
        if (spi->selected == NULL) { spi->selected = cs; }
        return HAL_STATUS_OK;
    }
    return HAL_STATUS_BUSY;
}

static hal_status_t Open(hal_spi_t *spi, const hal_spi_config_t *cfg, const SpiTiming *timing)
{
    if (spi->selected != NULL) { return HAL_STATUS_BUSY; }
    if (!S32_SpiClockReady()) { return HAL_STATUS_NOT_READY; }
    if (((IP_LPSPI_1->CR & LPSPI_CR_MEN_MASK) != 0U) || (IP_LPSPI_1->IER != 0U) ||
        (IP_LPSPI_1->DER != 0U) || !OutputAvailable(IP_SIUL2->MSCR[SCK_PAD]) ||
        !OutputAvailable(IP_SIUL2->MSCR[SOUT_PAD]) ||
        ((IP_SIUL2->MSCR[SIN_PAD] & (SIUL2_MSCR_OBE_MASK | SIUL2_MSCR_SMC_MASK)) != 0U))
    {
        return HAL_STATUS_BUSY;
    }
    if (!S32_TryEnableIrq(LPSPI1_IRQn, cfg->irq_priority, S32_Spi1_Irq))
    {
        return HAL_STATUS_NOT_READY;
    }
    const hal_status_t status = Bind(spi, cfg);
    if (status != HAL_STATUS_OK)
    {
        S32_DisableIrq(LPSPI1_IRQn);
        return status;
    }
    const bool programmed = S32_SpiProgram(timing);
    if (!programmed || !ConnectPads(spi))
    {
        if (programmed) { RestorePads(spi); }
        IP_LPSPI_1->CR = LPSPI_CR_RST_MASK;
        IP_LPSPI_1->CR = 0U;
        S32_DisableIrq(LPSPI1_IRQn);
        (void)hal_gpio_deinit(spi->selected->gpio);
        *spi = (hal_spi_t){0};
        return HAL_STATUS_ERROR;
    }
    spi->config = *cfg;
    spi->timing = *timing;
    return HAL_STATUS_OK;
}

hal_status_t hal_spi_init(uint16_t instance, const hal_spi_config_t *cfg, hal_spi_t **handle)
{
    if ((instance >= LPSPI_INSTANCE_COUNT) || (cfg == NULL) || (handle == NULL))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    if (instance != 1U) { return HAL_STATUS_NOT_SUPPORTED; }
    SpiTiming timing;
    hal_status_t status = ValidateBus(cfg);
    if (status != HAL_STATUS_OK) { return status; }
    status = MakeTiming(cfg, &timing);
    if (status != HAL_STATUS_OK) { return status; }
    const uint32_t key = S32_Lock();
    status = Open(&S32_Spi1, cfg, &timing);
    if (status == HAL_STATUS_OK) { *handle = &S32_Spi1; }
    S32_Unlock(key);
    return status;
}

hal_status_t hal_spi_deinit(hal_spi_t *spi)
{
    if (!Spi_Valid(spi)) { return HAL_STATUS_INVALID_PARAM; }
    const uint32_t key = S32_Lock();
    hal_status_t status = HAL_STATUS_OK;
    if (Spi_Busy(spi)) { status = HAL_STATUS_BUSY; }
    else if (!S32_SpiClockReady()) { status = HAL_STATUS_NOT_READY; }
    else
    {
        if (!spi->releasing)
        {
            IP_LPSPI_1->IER = 0U;
            S32_DisableIrq(LPSPI1_IRQn);
            IP_LPSPI_1->CR = LPSPI_CR_RST_MASK;
            IP_LPSPI_1->CR = 0U;
            RestorePads(spi);
            spi->releasing = true;
        }
        for (size_t i = 0U; i < SPI_DEVICE_COUNT; ++i)
        {
            SpiSelect *cs = &spi->devices[i];
            if (cs->gpio == NULL) { continue; }
            status = hal_gpio_deinit(cs->gpio);
            if (status != HAL_STATUS_OK) { break; }
            cs->gpio = NULL;
        }
        if (status == HAL_STATUS_OK) { *spi = (hal_spi_t){0}; }
        else { spi->status.state = HAL_SPI_STATE_ERROR; }
    }
    S32_Unlock(key);
    return status;
}

static hal_status_t Editable(const hal_spi_t *spi)
{
    if (!Spi_Valid(spi)) { return HAL_STATUS_INVALID_PARAM; }
    if (Spi_Busy(spi)) { return HAL_STATUS_BUSY; }
    if (spi->releasing || (spi->status.state == HAL_SPI_STATE_ERROR)) { return HAL_STATUS_NOT_READY; }
    return HAL_STATUS_OK;
}

static hal_status_t Apply(hal_spi_t *spi, const hal_spi_config_t *cfg, bool add)
{
    SpiTiming timing;
    const hal_status_t status = MakeTiming(cfg, &timing);
    if (status != HAL_STATUS_OK) { return status; }
    if (!S32_SpiClockReady()) { return HAL_STATUS_NOT_READY; }
    if (add) { return Bind(spi, cfg); }
    SpiSelect *cs = Find(spi, cfg->cs_pin);
    if ((cs == NULL) || (cs->activeHigh != cfg->cs_active_high)) { return HAL_STATUS_INVALID_PARAM; }
    if (((timing.ccr1 != spi->timing.ccr1) || (timing.tcr != spi->timing.tcr)) &&
        !S32_SpiProgram(&timing))
    {
        spi->status.state = HAL_SPI_STATE_ERROR;
        spi->status.errors |= HAL_SPI_ERR_TRANSFER;
        return HAL_STATUS_ERROR;
    }
    spi->selected = cs;
    spi->config = *cfg;
    spi->timing = timing;
    return HAL_STATUS_OK;
}

static hal_status_t Device(hal_spi_t *spi, const hal_spi_device_config_t *device, bool add)
{
    if (device == NULL) { return HAL_STATUS_INVALID_PARAM; }
    const hal_status_t status = Editable(spi);
    if (status != HAL_STATUS_OK) { return status; }
    hal_spi_config_t cfg = spi->config;
    cfg.cs_pin = device->cs_pin;
    cfg.cs_active_high = device->cs_active_high;
    cfg.max_hz = device->max_hz;
    cfg.mode = device->mode;
    cfg.frame = device->frame;
    cfg.dummy_data = device->dummy_data;
    return Apply(spi, &cfg, add);
}

hal_status_t hal_spi_add_device(hal_spi_t *spi, const hal_spi_device_config_t *device)
{
    return Device(spi, device, true);
}

hal_status_t hal_spi_select_device(hal_spi_t *spi, const hal_spi_device_config_t *device)
{
    return Device(spi, device, false);
}

hal_status_t hal_spi_remove_device(hal_spi_t *spi, hal_pin_t pin)
{
    const hal_status_t status = Editable(spi);
    if (status != HAL_STATUS_OK) { return status; }
    SpiSelect *cs = Find(spi, pin);
    if (cs == NULL) { return HAL_STATUS_INVALID_PARAM; }
    if (cs == spi->selected) { return HAL_STATUS_BUSY; }
    const hal_status_t result = hal_gpio_deinit(cs->gpio);
    if (result == HAL_STATUS_OK) { cs->gpio = NULL; }
    return result;
}

hal_status_t hal_spi_set_baudrate(hal_spi_t *spi, uint32_t max_hz)
{
    const hal_status_t status = Editable(spi);
    if (status != HAL_STATUS_OK) { return status; }
    hal_spi_config_t cfg = spi->config;
    cfg.max_hz = max_hz;
    return Apply(spi, &cfg, false);
}

hal_status_t hal_spi_get_baudrate(const hal_spi_t *spi, uint32_t *actual_hz)
{
    if (!Spi_Valid(spi) || (actual_hz == NULL)) { return HAL_STATUS_INVALID_PARAM; }
    *actual_hz = spi->timing.actualHz;
    return HAL_STATUS_OK;
}

hal_status_t hal_spi_set_mode(hal_spi_t *spi, hal_spi_mode_t mode)
{
    const hal_status_t status = Editable(spi);
    if (status != HAL_STATUS_OK) { return status; }
    hal_spi_config_t cfg = spi->config;
    cfg.mode = mode;
    return Apply(spi, &cfg, false);
}

hal_status_t hal_spi_config_frame(hal_spi_t *spi, const hal_spi_frame_config_t *frame)
{
    if (frame == NULL) { return HAL_STATUS_INVALID_PARAM; }
    const hal_status_t status = Editable(spi);
    if (status != HAL_STATUS_OK) { return status; }
    hal_spi_config_t cfg = spi->config;
    cfg.frame = *frame;
    return Apply(spi, &cfg, false);
}

hal_status_t hal_spi_get_config(const hal_spi_t *spi, hal_spi_config_t *cfg)
{
    if (!Spi_Valid(spi) || (cfg == NULL)) { return HAL_STATUS_INVALID_PARAM; }
    *cfg = spi->config;
    return HAL_STATUS_OK;
}

hal_status_t hal_spi_register_callback(hal_spi_t *spi, hal_spi_callback_t callback, void *context)
{
    if (callback == NULL) { return HAL_STATUS_INVALID_PARAM; }
    const hal_status_t status = Editable(spi);
    if (status != HAL_STATUS_OK) { return status; }
    if (spi->callback != NULL) { return HAL_STATUS_BUSY; }
    spi->context = context;
    spi->callback = callback;
    return HAL_STATUS_OK;
}

hal_status_t hal_spi_unregister_callback(hal_spi_t *spi)
{
    if (!Spi_Valid(spi)) { return HAL_STATUS_INVALID_PARAM; }
    if (Spi_Busy(spi)) { return HAL_STATUS_BUSY; }
    if (spi->releasing) { return HAL_STATUS_NOT_READY; }
    spi->callback = NULL;
    spi->context = NULL;
    return HAL_STATUS_OK;
}

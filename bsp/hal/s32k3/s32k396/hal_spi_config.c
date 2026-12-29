/**
 * @file hal_spi_config.c
 * @brief S32K396 176 LQFP 的 LPSPI0/1 主机、时钟、引脚及软件片选。
 */
#include "s32k396_spi.h"
#include "S32K39_MC_ME.h"
#include "S32K39_SIUL2.h"

#ifndef S32K396_AIPS_PLAT_HZ
#define S32K396_AIPS_PLAT_HZ 80000000U
#endif
#ifndef S32K396_AIPS_SLOW_HZ
#define S32K396_AIPS_SLOW_HZ 40000000U
#endif

#define SPI_PAD_MUX (SIUL2_MSCR_SSS_0_MASK | SIUL2_MSCR_SSS_1_MASK | \
                     SIUL2_MSCR_SSS_2_MASK | SIUL2_MSCR_SSS_3_MASK)

hal_spi_t S32_Spi[SPI_BUS_COUNT];

static void Spi0Irq(void) { S32_SpiInterrupt(&S32_Spi[0]); }
static void Spi1Irq(void) { S32_SpiInterrupt(&S32_Spi[1]); }

/* 176 LQFP。LPSPI0 选 Fast 焊盘并回读 SCK，LPSPI1 保留原有 PTA 路由。 */
static const SpiRoute s_routes[SPI_BUS_COUNT] = {
    {
        .base = IP_LPSPI_0, .clockHz = S32K396_AIPS_PLAT_HZ, .maxHz = 20000000U,
        .gate = MC_ME_PRTN1_COFB2_STAT_BLOCK86_MASK, .irq = LPSPI0_IRQn, .isr = Spi0Irq,
        .sck = 107U, .sin = 106U, .sout = 108U, .outputAlt = 6U,
        .sinInput = 230U, .sinSelect = 4U, .sckInput = 229U, .sckSelect = 5U,
        .csSetupUs = 1U  /* Empty 板 LPSPI0 接 LAN8651，片选由 GPIO 驱动。 */
    },
    {
        .base = IP_LPSPI_1, .clockHz = S32K396_AIPS_SLOW_HZ, .maxHz = 10000000U,
        .gate = MC_ME_PRTN1_COFB2_STAT_BLOCK87_MASK, .irq = LPSPI1_IRQn, .isr = Spi1Irq,
        .sck = 19U, .sin = 20U, .sout = 18U, .outputAlt = 4U,
        .sinInput = 239U, .sinSelect = 3U
    }
};

hal_status_t hal_spi_get_capabilities(uint16_t instance, hal_spi_capabilities_t *caps)
{
    if ((instance >= LPSPI_INSTANCE_COUNT) || (caps == NULL)) { return HAL_STATUS_INVALID_PARAM; }
    if (instance >= SPI_BUS_COUNT) { return HAL_STATUS_NOT_SUPPORTED; }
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

bool S32_SpiClockReady(const SpiRoute *route)
{
    return ((IP_MC_ME->PRTN1_COFB1_STAT & MC_ME_PRTN1_COFB1_STAT_BLOCK42_MASK) != 0U) &&
           ((IP_MC_ME->PRTN1_COFB2_STAT & route->gate) != 0U);
}

static bool ValidDirection(hal_spi_transfer_t method, int16_t channel)
{
    return ((method == HAL_SPI_TRANSFER_INTERRUPT) && (channel == HAL_SPI_DMA_NONE)) ||
           ((method == HAL_SPI_TRANSFER_DMA) && (channel >= 0));
}

static bool MatchPad(hal_pin_t pin, uint16_t pad)
{
    return (pin.port == pad / 32U) && (pin.pin == pad % 32U);
}

static hal_status_t ValidateBus(const SpiRoute *route, const hal_spi_config_t *cfg)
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
        !MatchPad(cfg->sck_pin, route->sck) || !MatchPad(cfg->miso_pin, route->sin) ||
        !MatchPad(cfg->mosi_pin, route->sout))
    {
        return HAL_STATUS_NOT_SUPPORTED;
    }
    return HAL_STATUS_OK;
}

/* S32K39 用 CCR1 分别设置两个半周期。向上取整总分频，避免整数截断导致超频。 */
static hal_status_t MakeTiming(const SpiRoute *route, const hal_spi_config_t *cfg, SpiTiming *timing)
{
    if ((cfg->max_hz == 0U) || ((unsigned)cfg->mode > HAL_SPI_MODE_3) ||
        (cfg->frame.data_bits == 0U) || ((unsigned)cfg->frame.bit_order > HAL_SPI_LSB_FIRST) ||
        (cfg->dummy_data > UINT8_MAX))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    if (cfg->frame.data_bits != 8U) { return HAL_STATUS_NOT_SUPPORTED; }

    const uint32_t limit = (cfg->max_hz < route->maxHz) ? cfg->max_hz : route->maxHz;
    uint32_t divider = 1U + (route->clockHz - 1U) / limit;
    uint32_t prescale = 0U;
    while (divider > 256U)
    {
        if (prescale == 7U) { return HAL_STATUS_NOT_SUPPORTED; }
        divider = (divider + 1U) / 2U;
        ++prescale;
    }
    /* 取偶数分频保证 50% 占空比。表 50 要求 PCSSCK 和 SCKPCS 至少为 3。 */
    divider += divider & 1U;
    const uint32_t half = divider / 2U - 1U;
    const uint32_t pcs = (half < 3U) ? 3U : half;
    *timing = (SpiTiming){
        .ccr = LPSPI_CCR_PCSSCK(pcs) | LPSPI_CCR_SCKPCS(pcs),
        .ccr1 = LPSPI_CCR1_SCKSET(half) | LPSPI_CCR1_SCKHLD(half) |
                LPSPI_CCR1_PCSPCS(half) | LPSPI_CCR1_SCKSCK(divider - 2U),
        .tcr = LPSPI_TCR_PRESCALE(prescale) | LPSPI_TCR_FRAMESZ(7U) |
               LPSPI_TCR_CPOL((unsigned)cfg->mode >> 1U) | LPSPI_TCR_CPHA((unsigned)cfg->mode & 1U) |
               LPSPI_TCR_LSBF(cfg->frame.bit_order == HAL_SPI_LSB_FIRST),
        .actualHz = route->clockHz / (divider << prescale)
    };
    return HAL_STATUS_OK;
}

/* 采用 RTD 7.0.1 的整模块复位方式清空 FIFO。软件 CS 覆盖整个请求，硬件逐字节结束帧。 */
bool S32_SpiProgram(const SpiRoute *route, const SpiTiming *timing)
{
    LPSPI_Type *const base = route->base;
    const uint32_t cfgr1 = LPSPI_CFGR1_MASTER_MASK |
        ((route->sckSelect != 0U) ? LPSPI_CFGR1_SAMPLE_MASK : 0U);
    base->IER = 0U;
    base->CR = LPSPI_CR_RST_MASK;
    base->CR = 0U;
    base->DER = 0U;
    base->CFGR1 = cfgr1;
    base->FCR = 0U;
    base->CCR = timing->ccr;
    base->CCR1 = timing->ccr1;
    base->CR = LPSPI_CR_MEN_MASK;
    base->TCR = timing->tcr;
    S32_Barrier();
    return ((base->CR & LPSPI_CR_MEN_MASK) != 0U) &&
           (base->CFGR1 == cfgr1) && (base->CCR1 == timing->ccr1) &&
           ((base->SR & (LPSPI_SR_REF_MASK | LPSPI_SR_TEF_MASK)) == 0U);
}

static bool OutputAvailable(uint32_t pad, uint16_t alt)
{
    return ((pad & SIUL2_MSCR_SMC_MASK) == 0U) &&
           (((pad & SIUL2_MSCR_OBE_MASK) == 0U) || ((pad & SPI_PAD_MUX) == alt));
}

static bool ConnectPads(hal_spi_t *spi)
{
    const SpiRoute *const r = spi->route;
    const bool feedback = r->sckSelect != 0U;
    const uint32_t out = SIUL2_MSCR_OBE_MASK | r->outputAlt | (feedback ? SIUL2_MSCR_DSE_MASK : 0U);
    const uint32_t clock = out | (feedback ? SIUL2_MSCR_IBE_MASK : 0U);
    spi->oldSck = IP_SIUL2->MSCR[r->sck];
    spi->oldSin = IP_SIUL2->MSCR[r->sin];
    spi->oldSout = IP_SIUL2->MSCR[r->sout];
    spi->oldInput = IP_SIUL2->IMCR[r->sinInput];
    IP_SIUL2->MSCR[r->sin] = SIUL2_MSCR_IBE_MASK;
    IP_SIUL2->IMCR[r->sinInput] = (spi->oldInput & ~SIUL2_IMCR_SSS_MASK) | SIUL2_IMCR_SSS(r->sinSelect);
    if (feedback)
    {
        spi->oldClockInput = IP_SIUL2->IMCR[r->sckInput];
        IP_SIUL2->IMCR[r->sckInput] = (spi->oldClockInput & ~SIUL2_IMCR_SSS_MASK) |
                                    SIUL2_IMCR_SSS(r->sckSelect);
    }
    IP_SIUL2->MSCR[r->sout] = out;
    IP_SIUL2->MSCR[r->sck] = clock;
    S32_Barrier();
    return (IP_SIUL2->MSCR[r->sck] == clock) && (IP_SIUL2->MSCR[r->sout] == out) &&
           (IP_SIUL2->MSCR[r->sin] == SIUL2_MSCR_IBE_MASK) &&
           ((IP_SIUL2->IMCR[r->sinInput] & SIUL2_IMCR_SSS_MASK) == SIUL2_IMCR_SSS(r->sinSelect)) &&
           (!feedback || ((IP_SIUL2->IMCR[r->sckInput] & SIUL2_IMCR_SSS_MASK) == SIUL2_IMCR_SSS(r->sckSelect)));
}

static void RestorePads(const hal_spi_t *spi)
{
    const SpiRoute *const r = spi->route;
    IP_SIUL2->MSCR[r->sck] = spi->oldSck;
    IP_SIUL2->MSCR[r->sout] = spi->oldSout;
    IP_SIUL2->IMCR[r->sinInput] = spi->oldInput;
    IP_SIUL2->MSCR[r->sin] = spi->oldSin;
    if (r->sckSelect != 0U) { IP_SIUL2->IMCR[r->sckInput] = spi->oldClockInput; }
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

static hal_status_t Open(uint16_t instance, const hal_spi_config_t *cfg, const SpiTiming *timing)
{
    hal_spi_t *const spi = &S32_Spi[instance];
    const SpiRoute *const route = &s_routes[instance];
    LPSPI_Type *const base = route->base;
    if (spi->selected != NULL) { return HAL_STATUS_BUSY; }
    if (!S32_SpiClockReady(route)) { return HAL_STATUS_NOT_READY; }
    if (((base->CR & LPSPI_CR_MEN_MASK) != 0U) || (base->IER != 0U) ||
        (base->DER != 0U) || !OutputAvailable(IP_SIUL2->MSCR[route->sck], route->outputAlt) ||
        !OutputAvailable(IP_SIUL2->MSCR[route->sout], route->outputAlt) ||
        ((IP_SIUL2->MSCR[route->sin] & (SIUL2_MSCR_OBE_MASK | SIUL2_MSCR_SMC_MASK)) != 0U))
    {
        return HAL_STATUS_BUSY;
    }
    if (!S32_TryEnableIrq(route->irq, cfg->irq_priority, route->isr))
    {
        return HAL_STATUS_NOT_READY;
    }
    const hal_status_t status = Bind(spi, cfg);
    if (status != HAL_STATUS_OK)
    {
        S32_DisableIrq(route->irq);
        return status;
    }
    spi->route = route;
    const bool programmed = S32_SpiProgram(route, timing);
    if (!programmed || !ConnectPads(spi))
    {
        if (programmed) { RestorePads(spi); }
        base->CR = LPSPI_CR_RST_MASK;
        base->CR = 0U;
        S32_DisableIrq(route->irq);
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
    if (instance >= SPI_BUS_COUNT) { return HAL_STATUS_NOT_SUPPORTED; }
    SpiTiming timing;
    const SpiRoute *const route = &s_routes[instance];
    hal_status_t status = ValidateBus(route, cfg);
    if (status != HAL_STATUS_OK) { return status; }
    status = MakeTiming(route, cfg, &timing);
    if (status != HAL_STATUS_OK) { return status; }
    const uint32_t key = S32_Lock();
    status = Open(instance, cfg, &timing);
    if (status == HAL_STATUS_OK) { *handle = &S32_Spi[instance]; }
    S32_Unlock(key);
    return status;
}

hal_status_t hal_spi_deinit(hal_spi_t *spi)
{
    if (!Spi_Valid(spi)) { return HAL_STATUS_INVALID_PARAM; }
    const uint32_t key = S32_Lock();
    hal_status_t status = HAL_STATUS_OK;
    if (Spi_Busy(spi)) { status = HAL_STATUS_BUSY; }
    else if (!S32_SpiClockReady(spi->route)) { status = HAL_STATUS_NOT_READY; }
    else
    {
        if (!spi->releasing)
        {
            const SpiRoute *const route = spi->route;
            LPSPI_Type *const base = route->base;
            base->IER = 0U;
            S32_DisableIrq(route->irq);
            base->CR = LPSPI_CR_RST_MASK;
            base->CR = 0U;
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
    const SpiRoute *const route = spi->route;
    const hal_status_t status = MakeTiming(route, cfg, &timing);
    if (status != HAL_STATUS_OK) { return status; }
    if (!S32_SpiClockReady(route)) { return HAL_STATUS_NOT_READY; }
    if (add) { return Bind(spi, cfg); }
    SpiSelect *cs = Find(spi, cfg->cs_pin);
    if ((cs == NULL) || (cs->activeHigh != cfg->cs_active_high)) { return HAL_STATUS_INVALID_PARAM; }
    if (((timing.ccr1 != spi->timing.ccr1) || (timing.tcr != spi->timing.tcr)) &&
        !S32_SpiProgram(route, &timing))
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

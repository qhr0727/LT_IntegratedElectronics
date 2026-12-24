/**
 * @file hal_uart_config.c
 * @brief S32K396 串口能力、时钟分频、引脚复用及实例生命周期。
 * @note 只操作此平台已核实的 176 LQFP 路由。引脚由上层传入，移植层验证信号和复用号。
 */
#include "s32k396_uart.h"
#include "S32K39_SIUL2.h"

#ifndef S32K396_AIPS_PLAT_HZ
#define S32K396_AIPS_PLAT_HZ 80000000U
#endif
#ifndef S32K396_AIPS_SLOW_HZ
#define S32K396_AIPS_SLOW_HZ 40000000U
#endif

#define OPTION(x) (1UL << (x))

typedef struct
{
    LPUART_Type *base;
    uint32_t clock;
    uint8_t txPad, rxPad;
    uint8_t txAlt, rxAlt;
    uint8_t input;
    uint8_t mux, txRequest, rxRequest;
    uint32_t txSlew, rxSlew; /**< 各焊盘的 MSCR.SRC 位，仅在支持该字段时置位。 */
} UartRoute;

/* 按物理实例索引。MSCR 下标为端口号 × 32 + 引脚号，input 为 RX 的 IMCR 下标。 */
static const UartRoute s_routes[4] = {
    [0] = { IP_LPUART_0, S32K396_AIPS_PLAT_HZ, 33, 32, 2, 2, 187, 0, 37, 38, 0U, 0U },
    [1] = { IP_LPUART_1, S32K396_AIPS_PLAT_HZ, 97, 96, 8, 9, 188, 0, 39, 40, 0U, 0U },
    [2] = { IP_LPUART_2, S32K396_AIPS_SLOW_HZ, 103, 104, 2, 9, 189, 1, 38, 39,
            SIUL2_MSCR_SRC_MASK, SIUL2_MSCR_SRC_MASK },
    [3] = { IP_LPUART_3, S32K396_AIPS_SLOW_HZ, 83, 84, 10, 7, 190, 1, 40, 41, SIUL2_MSCR_SRC_MASK, 0U }
};
static hal_uart_t s_uart[4];

bool Uart_Valid(const hal_uart_t *uart)
{
    for (size_t i = 0; i < 4U; ++i)
    {
        if (uart == &s_uart[i])
        {
            return uart->base != NULL;
        }
    }
    return false;
}

hal_status_t hal_uart_get_capabilities(uint16_t instance, hal_uart_capabilities_t *caps)
{
    if ((instance >= 4U) || (caps == NULL))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    if (s_routes[instance].base == NULL)
    {
        return HAL_STATUS_NOT_SUPPORTED;
    }
    const uint32_t modes = OPTION(HAL_UART_TRANSFER_POLLING) | OPTION(HAL_UART_TRANSFER_INTERRUPT) |
                           OPTION(HAL_UART_TRANSFER_MANUAL);
    *caps = (hal_uart_capabilities_t){
        .data_bits_mask = OPTION(HAL_UART_DATA_BITS_7) | OPTION(HAL_UART_DATA_BITS_8),
        .stop_bits_mask = OPTION(HAL_UART_STOP_BITS_1) | OPTION(HAL_UART_STOP_BITS_2),
        .parity_mask = OPTION(HAL_UART_PARITY_NONE) | OPTION(HAL_UART_PARITY_ODD) | OPTION(HAL_UART_PARITY_EVEN),
        .flow_control_mask = OPTION(HAL_UART_FLOW_NONE),
        .tx_transfer_mask = modes | OPTION(HAL_UART_TRANSFER_DMA),
        .rx_transfer_mask = modes,
        .features = HAL_UART_CAP_FULL_DUPLEX | HAL_UART_CAP_MANUAL_DMA | HAL_UART_CAP_RX_IDLE |
                    HAL_UART_CAP_RX_HALF | HAL_UART_CAP_TX_CHAIN | HAL_UART_CAP_RX_CHAIN,
        .interrupt_mask = TX_FLAGS | RX_FLAGS,
        .clearable_mask = HAL_UART_FLAG_RX_ERROR | HAL_UART_FLAG_RX_IDLE
    };
    return HAL_STATUS_OK;
}

/** @brief 优先使用单沿采样。在误差不超过 3% 的组合中选最接近值，同误差优先较高过采样率。 */
static bool Baud(uint32_t hz, uint32_t baud, uint32_t *bits, uint32_t *actual)
{
    if ((baud == 0U) || (baud > hz / 4U))
    {
        return false;
    }
    uint32_t best = UINT32_MAX;
    for (uint32_t osr = 32U; osr >= 4U; --osr)
    {
        if ((osr == 7U) && ((uint64_t)best * 100U <= (uint64_t)baud * 3U))
        {
            break;
        }
        const uint32_t lower = (hz / baud) / osr;
        for (uint32_t sbr = lower; sbr <= lower + 1U; ++sbr)
        {
            if ((sbr == 0U) || (sbr > LPUART_BAUD_SBR_MASK))
            {
                continue;
            }
            const uint32_t divisor = osr * sbr;
            const uint32_t rate = (hz + divisor / 2U) / divisor;
            const uint32_t delta = (rate > baud) ? rate - baud : baud - rate;
            if (delta < best)
            {
                best = delta;
                *actual = rate;
                *bits = LPUART_BAUD_OSR(osr - 1U) | LPUART_BAUD_SBR(sbr) |
                        ((osr < 8U) ? LPUART_BAUD_BOTHEDGE_MASK : 0U);
            }
        }
    }
    return (uint64_t)best * 100U <= (uint64_t)baud * 3U;
}

static bool Match(hal_pin_t pin, uint8_t pad)
{
    return (pin.port == (pad / 32U)) && (pin.pin == (pad % 32U));
}

static hal_status_t Validate(uint16_t instance, const hal_uart_config_t *c)
{
    hal_uart_capabilities_t caps;
    const hal_status_t result = hal_uart_get_capabilities(instance, &caps);
    if (result != HAL_STATUS_OK)
    {
        return result;
    }
    const UartRoute *r = &s_routes[instance];
    if ((c->baudrate == 0U) || !S32_ValidPriority(c->irq_priority) ||
        ((uint32_t)c->tx_transfer > HAL_UART_TRANSFER_MANUAL) ||
        ((uint32_t)c->rx_transfer > HAL_UART_TRANSFER_MANUAL) ||
        ((uint32_t)c->parity > HAL_UART_PARITY_ODD) ||
        ((c->tx_transfer == HAL_UART_TRANSFER_DMA) ? (c->tx_dma_channel < 0) :
                                                    (c->tx_dma_channel != HAL_UART_DMA_NONE)) ||
        ((c->rx_transfer != HAL_UART_TRANSFER_DMA) && (c->rx_dma_channel != HAL_UART_DMA_NONE)))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    if (!Match(c->tx_pin, r->txPad) || !Match(c->rx_pin, r->rxPad) ||
        ((c->data_bits != HAL_UART_DATA_BITS_7) && (c->data_bits != HAL_UART_DATA_BITS_8)) ||
        ((c->stop_bits != HAL_UART_STOP_BITS_1) && (c->stop_bits != HAL_UART_STOP_BITS_2)) ||
        (c->flow_control != HAL_UART_FLOW_NONE) ||
        ((caps.rx_transfer_mask & OPTION(c->rx_transfer)) == 0U) ||
        ((c->idle_chars & (c->idle_chars - 1U)) != 0U))
    {
        return HAL_STATUS_NOT_SUPPORTED;
    }
    return HAL_STATUS_OK;
}

/** @brief 硬件帧宽包含校验位。8E2 需要 9 位帧宽，7 位无校验则使用 M7。 */
static void Program(hal_uart_t *u, uint32_t baudBits)
{
    LPUART_Type *reg = u->base;
    const hal_uart_config_t *c = &u->config;
    const bool parity = c->parity != HAL_UART_PARITY_NONE;
    const uint32_t width = (uint32_t)c->data_bits + (parity ? 1U : 0U);
    uint32_t idle = 0U;
    while ((1U << idle) < c->idle_chars)
    {
        ++idle;
    }
    reg->GLOBAL = LPUART_GLOBAL_RST_MASK;
    S32_Barrier();
    reg->GLOBAL = 0U;
    S32_Barrier();
    reg->BAUD = baudBits | ((c->stop_bits == HAL_UART_STOP_BITS_2) ? LPUART_BAUD_SBNS_MASK : 0U);
    reg->CTRL = LPUART_CTRL_ILT_MASK | LPUART_CTRL_IDLECFG(idle) |
                ((width == 7U) ? LPUART_CTRL_M7_MASK : 0U) |
                ((width == 9U) ? LPUART_CTRL_M_MASK : 0U) |
                (parity ? LPUART_CTRL_PE_MASK : 0U) |
                ((c->parity == HAL_UART_PARITY_ODD) ? LPUART_CTRL_PT_MASK : 0U);
    /* 仅 0、1 实现 REIR。IDTIME 置零后按 IDLECFG 的字符时间检测空闲。 */
    if (u->index < 2U)
    {
        reg->REIR &= ~LPUART_REIR_IDTIME_MASK;
    }
    reg->FIFO = LPUART_FIFO_TXFLUSH_MASK | LPUART_FIFO_RXFLUSH_MASK;
    reg->STAT = (c->rx_inverted ? LPUART_STAT_RXINV_MASK : 0U) | UART_RX_ERRORS | LPUART_STAT_IDLE_MASK;
    S32_Barrier();
}

static hal_dma_endpoint_t Endpoint(const hal_uart_t *u, hal_uart_direction_t dir)
{
    const UartRoute *r = &s_routes[u->index];
    return (hal_dma_endpoint_t){
        .address = (uintptr_t)&u->base->DATA,
        .request = ((uint32_t)r->mux << 8U) | ((dir == HAL_UART_RX) ? r->rxRequest : r->txRequest)
    };
}

hal_status_t hal_uart_get_dma_endpoint(const hal_uart_t *u, hal_uart_direction_t dir,
                                       hal_dma_endpoint_t *endpoint)
{
    if (!Uart_Valid(u) || (endpoint == NULL) || ((dir != HAL_UART_TX) && (dir != HAL_UART_RX)))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    if (((dir == HAL_UART_TX) ? u->config.tx_transfer : u->config.rx_transfer) != HAL_UART_TRANSFER_MANUAL)
    {
        return HAL_STATUS_NOT_SUPPORTED;
    }
    *endpoint = Endpoint(u, dir);
    return HAL_STATUS_OK;
}

static hal_status_t AcquireTx(hal_uart_t *u)
{
    if (u->config.tx_transfer != HAL_UART_TRANSFER_DMA)
    {
        return HAL_STATUS_OK;
    }
    u->dmaConfig = (hal_dma_config_t){
        .direction = HAL_DMA_MEMORY_TO_PERIPHERAL,
        .mode = HAL_DMA_MODE_NORMAL,
        .width = HAL_DMA_WIDTH_8,
        .peripheral = Endpoint(u, HAL_UART_TX),
        .irq_priority = u->config.irq_priority
    };
    hal_status_t result = hal_dma_init((uint16_t)u->config.tx_dma_channel, &u->dmaTx);
    if (result == HAL_STATUS_OK)
    {
        result = hal_dma_config_channel(u->dmaTx, &u->dmaConfig);
        if (result == HAL_STATUS_OK)
        {
            result = hal_dma_register_callback(u->dmaTx, Uart_TxDma, u);
        }
        if (result != HAL_STATUS_OK)
        {
            (void)hal_dma_deinit(u->dmaTx);
        }
    }
    return result;
}

hal_status_t hal_uart_init(uint16_t instance, const hal_uart_config_t *config, hal_uart_t **handle)
{
    if ((config == NULL) || (handle == NULL))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    hal_status_t result = Validate(instance, config);
    if (result != HAL_STATUS_OK)
    {
        return result;
    }
    const UartRoute *r = &s_routes[instance];
    uint32_t bits, actual;
    if (!Baud(r->clock, config->baudrate, &bits, &actual))
    {
        return HAL_STATUS_NOT_SUPPORTED;
    }
    hal_uart_t *u = &s_uart[instance];
    const uint32_t key = S32_Lock();
    if (u->base != NULL)
    {
        result = HAL_STATUS_BUSY;
    }
    else if (!S32_UartReady(instance))
    {
        result = HAL_STATUS_NOT_READY;
    }
    else
    {
        *u = (hal_uart_t){ .base = r->base, .index = instance, .config = *config, .actualBaud = actual };
        result = AcquireTx(u);
        if (result == HAL_STATUS_OK)
        {
            u->oldTx = IP_SIUL2->MSCR[r->txPad];
            u->oldRx = IP_SIUL2->MSCR[r->rxPad];
            u->oldInput = IP_SIUL2->IMCR[r->input];
            Program(u, bits);
            IP_SIUL2->MSCR[r->rxPad] = SIUL2_MSCR_IBE_MASK | r->rxSlew;
            IP_SIUL2->IMCR[r->input] = SIUL2_IMCR_SSS(r->rxAlt);
            IP_SIUL2->MSCR[r->txPad] = SIUL2_MSCR_OBE_MASK | r->txSlew | r->txAlt;
            S32_EnableIrq((uint32_t)LPUART0_IRQn + instance, config->irq_priority);
            *handle = u;
        }
        else
        {
            *u = (hal_uart_t){0};
        }
    }
    S32_Unlock(key);
    return result;
}

static bool Busy(const hal_uart_t *u)
{
    return u->inCallback || (u->tx.status.state == HAL_UART_STATE_BUSY) ||
           (u->rx.status.state == HAL_UART_STATE_BUSY) ||
           ((u->base->BAUD & (LPUART_BAUD_TDMAE_MASK | LPUART_BAUD_RDMAE_MASK)) != 0U) ||
           (((u->base->CTRL & LPUART_CTRL_TE_MASK) != 0U) && ((u->base->STAT & LPUART_STAT_TC_MASK) == 0U));
}

hal_status_t hal_uart_deinit(hal_uart_t *u)
{
    if (!Uart_Valid(u))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    const uint32_t key = S32_Lock();
    hal_status_t result = HAL_STATUS_BUSY;
    if (!Busy(u) && (u->manualMask == 0U) &&
        ((u->dmaTx == NULL) || (hal_dma_deinit(u->dmaTx) == HAL_STATUS_OK)))
    {
        const UartRoute *r = &s_routes[u->index];
        S32_DisableIrq((uint32_t)LPUART0_IRQn + u->index);
        u->base->CTRL = 0U;
        IP_SIUL2->MSCR[r->txPad] = u->oldTx;
        IP_SIUL2->MSCR[r->rxPad] = u->oldRx;
        IP_SIUL2->IMCR[r->input] = u->oldInput;
        *u = (hal_uart_t){0};
        result = HAL_STATUS_OK;
    }
    S32_Unlock(key);
    return result;
}

hal_status_t hal_uart_reset(hal_uart_t *u)
{
    if (!Uart_Valid(u))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    const uint32_t key = S32_Lock();
    if (u->inCallback || ((u->base->BAUD & LPUART_BAUD_RDMAE_MASK) != 0U) ||
        ((u->config.tx_transfer == HAL_UART_TRANSFER_MANUAL) &&
         ((u->base->BAUD & LPUART_BAUD_TDMAE_MASK) != 0U)))
    {
        S32_Unlock(key);
        return HAL_STATUS_BUSY;
    }
    if ((u->tx.status.state == HAL_UART_STATE_BUSY) && (hal_uart_abort_tx(u, NULL) != HAL_STATUS_OK))
    {
        S32_Unlock(key);
        return HAL_STATUS_BUSY;
    }
    u->tx = (UartTransfer){0};
    u->rx = (UartTransfer){0};
    u->manualMask = 0U;
    u->dmaOwnsTx = false;
    u->dmaFault = false;
    Program(u, u->base->BAUD & (LPUART_BAUD_SBR_MASK | LPUART_BAUD_OSR_MASK | LPUART_BAUD_BOTHEDGE_MASK));
    S32_Unlock(key);
    return HAL_STATUS_OK;
}

hal_status_t hal_uart_set_baudrate(hal_uart_t *u, uint32_t baudrate)
{
    if (!Uart_Valid(u) || (baudrate == 0U))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    uint32_t bits, rate;
    if (!Baud(s_routes[u->index].clock, baudrate, &bits, &rate))
    {
        return HAL_STATUS_NOT_SUPPORTED;
    }
    const uint32_t key = S32_Lock();
    if (Busy(u) || ((u->base->STAT & LPUART_STAT_RAF_MASK) != 0U))
    {
        S32_Unlock(key);
        return HAL_STATUS_BUSY;
    }
    const uint32_t ctrl = u->base->CTRL;
    u->base->CTRL = ctrl & ~(LPUART_CTRL_TE_MASK | LPUART_CTRL_RE_MASK);
    u->base->BAUD = bits | (u->base->BAUD & LPUART_BAUD_SBNS_MASK);
    u->base->CTRL = ctrl;
    u->config.baudrate = baudrate;
    u->actualBaud = rate;
    S32_Unlock(key);
    return HAL_STATUS_OK;
}

hal_status_t hal_uart_get_baudrate(const hal_uart_t *u, uint32_t *baudrate)
{
    if (!Uart_Valid(u) || (baudrate == NULL))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    *baudrate = u->actualBaud;
    return HAL_STATUS_OK;
}

hal_status_t hal_uart_get_config(const hal_uart_t *u, hal_uart_config_t *config)
{
    if (!Uart_Valid(u) || (config == NULL))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    *config = u->config;
    return HAL_STATUS_OK;
}

hal_status_t hal_uart_register_callback(hal_uart_t *u, hal_uart_callback_t cb, void *data)
{
    if (!Uart_Valid(u) || (cb == NULL))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    const uint32_t key = S32_Lock();
    const bool busy = Busy(u) || (u->callback != NULL);
    if (!busy)
    {
        u->context = data;
        u->callback = cb;
    }
    S32_Unlock(key);
    return busy ? HAL_STATUS_BUSY : HAL_STATUS_OK;
}

hal_status_t hal_uart_unregister_callback(hal_uart_t *u)
{
    if (!Uart_Valid(u))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    const uint32_t key = S32_Lock();
    const bool busy = Busy(u) || (u->manualMask != 0U);
    if (!busy)
    {
        u->callback = NULL;
        u->context = NULL;
    }
    S32_Unlock(key);
    return busy ? HAL_STATUS_BUSY : HAL_STATUS_OK;
}

void S32_Uart0_Irq(void) { Uart_Irq(&s_uart[0]); }
void S32_Uart1_Irq(void) { Uart_Irq(&s_uart[1]); }
void S32_Uart2_Irq(void) { Uart_Irq(&s_uart[2]); }
void S32_Uart3_Irq(void) { Uart_Irq(&s_uart[3]); }

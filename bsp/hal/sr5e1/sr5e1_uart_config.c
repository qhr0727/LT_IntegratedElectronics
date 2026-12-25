#include "sr5e1_uart.h"
#include "sr5e1_internal.h"

#define UART3_AF 7U
#define PIN_UNUSED(port_, pin_) (((port_) == UINT16_MAX) && ((pin_) == UINT16_MAX))
#define DATA_MASK(v_) (1UL << (uint32_t)(v_))

hal_uart_t SR5E1_UART3;

hal_uart_t *SR5E1_UartFind(const hal_uart_t *handle)
{
    return (handle == &SR5E1_UART3 && SR5E1_UART3.initialized) ? &SR5E1_UART3 : NULL;
}

bool SR5E1_UartIsBusy(const hal_uart_t *uart)
{
    return uart->in_callback || uart->tx.active || uart->rx.active ||
           uart->manual_tx_dma || uart->manual_rx_dma ||
           (uart->regs->ISR & UART_ISR_BUSY) != 0U;
}

static bool ValidPin(hal_pin_t pin, uint16_t port, uint16_t number)
{
    return pin.port == port && pin.pin == number;
}

static uint32_t WordLength(const hal_uart_config_t *config)
{
    uint32_t bits = (uint32_t)config->data_bits +
                    ((config->parity == HAL_UART_PARITY_NONE) ? 0U : 1U);
    if (bits == 7U) return UART_CR1_M1;
    if (bits == 8U) return 0U;
    if (bits == 9U) return UART_CR1_M0;
    return UINT32_MAX;
}

static hal_status_t CheckConfig(uint16_t instance, const hal_uart_config_t *config)
{
    if (instance != 3U || config == NULL)
        return HAL_STATUS_INVALID_PARAM;
    if (config->baudrate == 0U ||
        (config->data_bits != HAL_UART_DATA_BITS_5 && config->data_bits != HAL_UART_DATA_BITS_6 &&
         config->data_bits != HAL_UART_DATA_BITS_7 && config->data_bits != HAL_UART_DATA_BITS_8 &&
         config->data_bits != HAL_UART_DATA_BITS_9) ||
        (config->parity != HAL_UART_PARITY_NONE && config->parity != HAL_UART_PARITY_EVEN &&
         config->parity != HAL_UART_PARITY_ODD) ||
        (config->stop_bits != HAL_UART_STOP_BITS_1 && config->stop_bits != HAL_UART_STOP_BITS_2 &&
         config->stop_bits != HAL_UART_STOP_BITS_0P5 && config->stop_bits != HAL_UART_STOP_BITS_1P5) ||
        (config->flow_control != HAL_UART_FLOW_NONE && config->flow_control != HAL_UART_FLOW_RTS &&
         config->flow_control != HAL_UART_FLOW_CTS && config->flow_control != HAL_UART_FLOW_RTS_CTS) ||
        ((uint32_t)config->tx_transfer > (uint32_t)HAL_UART_TRANSFER_MANUAL) ||
        ((uint32_t)config->rx_transfer > (uint32_t)HAL_UART_TRANSFER_MANUAL) ||
        config->tx_dma_channel < HAL_UART_DMA_NONE || config->rx_dma_channel < HAL_UART_DMA_NONE ||
        config->irq_priority >= (1U << __NVIC_PRIO_BITS))
        return HAL_STATUS_INVALID_PARAM;
    if (config->data_bits == HAL_UART_DATA_BITS_5 || config->data_bits == HAL_UART_DATA_BITS_6 ||
        config->flow_control != HAL_UART_FLOW_NONE || config->idle_chars > 1U ||
        WordLength(config) == UINT32_MAX)
        return HAL_STATUS_NOT_SUPPORTED;
    if (!ValidPin(config->tx_pin, 4U, 10U) || !ValidPin(config->rx_pin, 4U, 9U) ||
        !PIN_UNUSED(config->rts_pin.port, config->rts_pin.pin) ||
        !PIN_UNUSED(config->cts_pin.port, config->cts_pin.pin))
        return HAL_STATUS_INVALID_PARAM;
    if ((config->tx_transfer == HAL_UART_TRANSFER_DMA) !=
        (config->tx_dma_channel >= 0) ||
        (config->rx_transfer == HAL_UART_TRANSFER_DMA) !=
        (config->rx_dma_channel >= 0))
        return HAL_STATUS_INVALID_PARAM;
    if (config->tx_dma_channel >= 16 || config->rx_dma_channel >= 16)
        return HAL_STATUS_NOT_SUPPORTED;
    return HAL_STATUS_OK;
}

static hal_status_t PrepareDma(hal_uart_t *uart, hal_uart_direction_t direction,
                               int16_t channel)
{
    hal_dma_t **slot = direction == HAL_UART_TX ? &uart->tx_dma : &uart->rx_dma;
    hal_dma_capabilities_t caps;
    hal_status_t result = hal_dma_get_capabilities((uint16_t)channel, &caps);
    if (result != HAL_STATUS_OK) return result;
    if ((direction == HAL_UART_TX && !caps.memory_to_peripheral) ||
        (direction == HAL_UART_RX && !caps.peripheral_to_memory) || !caps.width_8 ||
        (uart->config.data_bits == HAL_UART_DATA_BITS_9 && !caps.width_16) ||
        caps.max_count == 0U)
        return HAL_STATUS_NOT_SUPPORTED;
    result = hal_dma_init((uint16_t)channel, slot);
    if (result != HAL_STATUS_OK) return result;
    hal_dma_endpoint_t endpoint = {
        .address = (uintptr_t)(direction == HAL_UART_TX ? &uart->regs->TDR : &uart->regs->RDR),
        .request = direction == HAL_UART_TX ? 29U : 28U
    };
    hal_dma_config_t config = {
        .direction = direction == HAL_UART_TX ? HAL_DMA_MEMORY_TO_PERIPHERAL : HAL_DMA_PERIPHERAL_TO_MEMORY,
        .mode = HAL_DMA_MODE_NORMAL,
        .width = uart->config.data_bits == HAL_UART_DATA_BITS_9 ? HAL_DMA_WIDTH_16 : HAL_DMA_WIDTH_8,
        .peripheral = endpoint,
        .irq_priority = uart->config.irq_priority,
        .notify_half = direction == HAL_UART_RX
    };
    result = hal_dma_config_channel(*slot, &config);
    if (result == HAL_STATUS_OK)
        result = hal_dma_register_callback(*slot, SR5E1_UartDmaCallback, uart);
    if (result != HAL_STATUS_OK)
    {
        (void)hal_dma_deinit(*slot);
        *slot = NULL;
    }
    return result;
}

static uint32_t StopEncoding(hal_uart_stop_bits_t stop)
{
    switch (stop)
    {
    case HAL_UART_STOP_BITS_1: return 0U;
    case HAL_UART_STOP_BITS_0P5: return UART_CR2_STOP_0;
    case HAL_UART_STOP_BITS_2: return UART_CR2_STOP_1;
    case HAL_UART_STOP_BITS_1P5: return UART_CR2_STOP;
    default: return UINT32_MAX;
    }
}

hal_status_t SR5E1_UartSetBaud(hal_uart_t *uart, uint32_t baudrate)
{
    if (baudrate == 0U || uart->clock_hz == 0U)
        return HAL_STATUS_NOT_SUPPORTED;
    uint64_t divisor = ((uint64_t)uart->clock_hz + baudrate / 2U) / baudrate;
    if (divisor < 16U || divisor > UINT16_MAX)
        return HAL_STATUS_NOT_SUPPORTED;
    uart->regs->CR1 &= ~UART_CR1_UE;
    uart->regs->PRESC = 0U;
    uart->regs->BRR = (uint32_t)divisor;
    uart->regs->CR1 |= UART_CR1_UE;
    uart->actual_baudrate = (uint32_t)(((uint64_t)uart->clock_hz + divisor / 2U) / divisor);
    uart->config.baudrate = baudrate;
    SR5E1_Barrier();
    return HAL_STATUS_OK;
}

hal_status_t hal_uart_get_capabilities(uint16_t instance, hal_uart_capabilities_t *caps)
{
    if (instance != 3U || caps == NULL)
        return HAL_STATUS_INVALID_PARAM;
    *caps = (hal_uart_capabilities_t){
        .data_bits_mask = DATA_MASK(HAL_UART_DATA_BITS_7) | DATA_MASK(HAL_UART_DATA_BITS_8) |
                          DATA_MASK(HAL_UART_DATA_BITS_9),
        .stop_bits_mask = DATA_MASK(HAL_UART_STOP_BITS_1) | DATA_MASK(HAL_UART_STOP_BITS_2) |
                          DATA_MASK(HAL_UART_STOP_BITS_0P5) | DATA_MASK(HAL_UART_STOP_BITS_1P5),
        .parity_mask = DATA_MASK(HAL_UART_PARITY_NONE) | DATA_MASK(HAL_UART_PARITY_EVEN) |
                       DATA_MASK(HAL_UART_PARITY_ODD),
        .flow_control_mask = DATA_MASK(HAL_UART_FLOW_NONE),
        .tx_transfer_mask = DATA_MASK(HAL_UART_TRANSFER_POLLING) |
                            DATA_MASK(HAL_UART_TRANSFER_INTERRUPT) |
                            DATA_MASK(HAL_UART_TRANSFER_DMA) | DATA_MASK(HAL_UART_TRANSFER_MANUAL),
        .rx_transfer_mask = DATA_MASK(HAL_UART_TRANSFER_POLLING) |
                            DATA_MASK(HAL_UART_TRANSFER_INTERRUPT) |
                            DATA_MASK(HAL_UART_TRANSFER_DMA) | DATA_MASK(HAL_UART_TRANSFER_MANUAL),
        .features = HAL_UART_CAP_FULL_DUPLEX | HAL_UART_CAP_RX_IDLE | HAL_UART_CAP_RX_HALF |
                    HAL_UART_CAP_TX_CHAIN | HAL_UART_CAP_RX_CHAIN | HAL_UART_CAP_MANUAL_DMA,
        .interrupt_mask = HAL_UART_FLAG_TX_READY | HAL_UART_FLAG_TX_COMPLETE |
                          HAL_UART_FLAG_RX_READY | HAL_UART_FLAG_RX_IDLE | HAL_UART_FLAG_RX_ERROR,
        .clearable_mask = HAL_UART_FLAG_TX_COMPLETE | HAL_UART_FLAG_RX_IDLE | HAL_UART_FLAG_RX_ERROR
    };
    return HAL_STATUS_OK;
}

hal_status_t hal_uart_init(uint16_t instance, const hal_uart_config_t *config, hal_uart_t **handle)
{
    if (handle == NULL) return HAL_STATUS_INVALID_PARAM;
    hal_status_t result = CheckConfig(instance, config);
    if (result != HAL_STATUS_OK) return result;
    if (!SR5E1_UartReady(instance)) return HAL_STATUS_NOT_READY;
    if (SR5E1_UART3.initialized) return HAL_STATUS_BUSY;
    uint32_t clock_hz = SR5E1_UartClockHz(instance);
    if (clock_hz == 0U) return HAL_STATUS_NOT_READY;

    uint32_t irq = (uint32_t)UART3_IRQn;
    if (!SR5E1_EnableIrq((int32_t)irq, VectorDC, config->irq_priority))
        return HAL_STATUS_BUSY;

    bool pins_ok = SR5E1_ConfigurePin(4U, 10U, UART3_AF, true, false) &&
                   SR5E1_ConfigurePin(4U, 9U, UART3_AF, false, true);
    if (!pins_ok)
    {
        SR5E1_DisableIrq((int32_t)irq, VectorDC);
        return HAL_STATUS_NOT_READY;
    }

    hal_uart_t *uart = &SR5E1_UART3;
    *uart = (hal_uart_t){
        .initialized = true, .instance = instance, .regs = UART3,
        .config = *config, .clock_hz = clock_hz,
        .tx = { .state = HAL_UART_STATE_IDLE }, .rx = { .state = HAL_UART_STATE_IDLE }
    };
    UART3->CR1 = 0U;
    UART3->CR2 = StopEncoding(config->stop_bits) |
                 (config->rx_inverted ? UART_CR2_RXINV : 0U);
    UART3->CR3 = 0U;
    UART3->ICR = UART_ICR_PECF | UART_ICR_FECF | UART_ICR_NECF | UART_ICR_ORECF |
                 UART_ICR_IDLECF | UART_ICR_TCCF;
    UART3->RTOR = 0U;
    UART3->CR1 = WordLength(config) |
                 ((config->parity == HAL_UART_PARITY_NONE) ? 0U : UART_CR1_PCE) |
                 ((config->parity == HAL_UART_PARITY_ODD) ? UART_CR1_PS : 0U) |
                 UART_CR1_UE;
    result = SR5E1_UartSetBaud(uart, config->baudrate);
    if (result != HAL_STATUS_OK)
    {
        UART3->CR1 = 0U;
        uart->initialized = false;
        SR5E1_DisableIrq((int32_t)irq, VectorDC);
        return result;
    }
    if (config->tx_transfer == HAL_UART_TRANSFER_DMA)
        result = PrepareDma(uart, HAL_UART_TX, config->tx_dma_channel);
    if (result == HAL_STATUS_OK && config->rx_transfer == HAL_UART_TRANSFER_DMA)
        result = PrepareDma(uart, HAL_UART_RX, config->rx_dma_channel);
    if (result != HAL_STATUS_OK)
    {
        if (uart->tx_dma != NULL) (void)hal_dma_deinit(uart->tx_dma);
        if (uart->rx_dma != NULL) (void)hal_dma_deinit(uart->rx_dma);
        UART3->CR1 = 0U;
        uart->initialized = false;
        SR5E1_DisableIrq((int32_t)irq, VectorDC);
        return result;
    }
    *handle = uart;
    return HAL_STATUS_OK;
}

hal_status_t hal_uart_deinit(hal_uart_t *handle)
{
    uint32_t key = SR5E1_Lock();
    hal_uart_t *uart = SR5E1_UartFind(handle);
    if (uart == NULL) { SR5E1_Unlock(key); return HAL_STATUS_INVALID_PARAM; }
    if (SR5E1_UartIsBusy(uart) || uart->manual_interrupts != 0U)
    { SR5E1_Unlock(key); return HAL_STATUS_BUSY; }
    if (uart->tx_dma != NULL && hal_dma_deinit(uart->tx_dma) != HAL_STATUS_OK)
    { SR5E1_Unlock(key); return HAL_STATUS_BUSY; }
    if (uart->rx_dma != NULL && hal_dma_deinit(uart->rx_dma) != HAL_STATUS_OK)
    { SR5E1_Unlock(key); return HAL_STATUS_BUSY; }
    uart->regs->CR1 = 0U;
    uart->regs->CR2 = 0U;
    uart->regs->CR3 = 0U;
    uart->initialized = false;
    uart->callback = NULL;
    SR5E1_Unlock(key);
    SR5E1_DisableIrq((int32_t)UART3_IRQn, VectorDC);
    return HAL_STATUS_OK;
}

hal_status_t hal_uart_reset(hal_uart_t *handle)
{
    uint32_t key = SR5E1_Lock();
    hal_uart_t *uart = SR5E1_UartFind(handle);
    if (uart == NULL) { SR5E1_Unlock(key); return HAL_STATUS_INVALID_PARAM; }
    if (uart->in_callback || uart->manual_tx_dma || uart->manual_rx_dma)
    { SR5E1_Unlock(key); return HAL_STATUS_BUSY; }
    uart->regs->CR1 &= ~(UART_CR1_RXNEIE_RXFNEIE | UART_CR1_TXEIE_TXFNFIE |
                         UART_CR1_TCIE | UART_CR1_IDLEIE | UART_CR1_PEIE);
    uart->regs->CR3 &= ~(UART_CR3_EIE | UART_CR3_DMAR | UART_CR3_DMAT);
    if (uart->tx.active && uart->tx_dma != NULL)
    {
        (void)hal_dma_block_requests(uart->tx_dma);
        if (hal_dma_stop(uart->tx_dma) == HAL_STATUS_BUSY)
        { SR5E1_Unlock(key); return HAL_STATUS_BUSY; }
    }
    if (uart->rx.active && uart->rx_dma != NULL)
    {
        (void)hal_dma_block_requests(uart->rx_dma);
        if (hal_dma_stop(uart->rx_dma) == HAL_STATUS_BUSY)
        { SR5E1_Unlock(key); return HAL_STATUS_BUSY; }
    }
    uart->tx = (sr5e1_uart_transfer_t){ .state = HAL_UART_STATE_ABORTED };
    uart->rx = (sr5e1_uart_transfer_t){ .state = HAL_UART_STATE_ABORTED };
    uart->manual_interrupts = 0U;
    uart->manual_tx_enabled = false;
    uart->manual_rx_enabled = false;
    uart->regs->CR1 &= ~(UART_CR1_TE | UART_CR1_RE);
    uart->regs->ICR = UART_ICR_PECF | UART_ICR_FECF | UART_ICR_NECF | UART_ICR_ORECF |
                      UART_ICR_IDLECF | UART_ICR_TCCF;
    SR5E1_Unlock(key);
    return HAL_STATUS_OK;
}

hal_status_t hal_uart_set_baudrate(hal_uart_t *handle, uint32_t baudrate)
{
    if (baudrate == 0U) return HAL_STATUS_INVALID_PARAM;
    uint32_t key = SR5E1_Lock();
    hal_uart_t *uart = SR5E1_UartFind(handle);
    hal_status_t result = HAL_STATUS_INVALID_PARAM;
    if (uart != NULL)
    {
        if (uart->tx.active || uart->rx.active || (uart->regs->ISR & UART_ISR_BUSY) != 0U)
            result = HAL_STATUS_BUSY;
        else result = SR5E1_UartSetBaud(uart, baudrate);
    }
    SR5E1_Unlock(key);
    return result;
}

hal_status_t hal_uart_get_baudrate(const hal_uart_t *handle, uint32_t *baudrate)
{
    hal_uart_t *uart = SR5E1_UartFind(handle);
    if (uart == NULL || baudrate == NULL) return HAL_STATUS_INVALID_PARAM;
    *baudrate = uart->actual_baudrate;
    return HAL_STATUS_OK;
}

hal_status_t hal_uart_get_config(const hal_uart_t *handle, hal_uart_config_t *config)
{
    hal_uart_t *uart = SR5E1_UartFind(handle);
    if (uart == NULL || config == NULL) return HAL_STATUS_INVALID_PARAM;
    *config = uart->config;
    return HAL_STATUS_OK;
}

hal_status_t hal_uart_register_callback(hal_uart_t *handle, hal_uart_callback_t callback, void *context)
{
    if (callback == NULL) return HAL_STATUS_INVALID_PARAM;
    uint32_t key = SR5E1_Lock();
    hal_uart_t *uart = SR5E1_UartFind(handle);
    hal_status_t result = HAL_STATUS_INVALID_PARAM;
    if (uart != NULL)
    {
        result = HAL_STATUS_BUSY;
        if (uart->callback == NULL && !SR5E1_UartIsBusy(uart))
        { uart->callback = callback; uart->callback_context = context; result = HAL_STATUS_OK; }
    }
    SR5E1_Unlock(key);
    return result;
}

hal_status_t hal_uart_unregister_callback(hal_uart_t *handle)
{
    uint32_t key = SR5E1_Lock();
    hal_uart_t *uart = SR5E1_UartFind(handle);
    hal_status_t result = HAL_STATUS_INVALID_PARAM;
    if (uart != NULL)
    {
        result = HAL_STATUS_BUSY;
        if (!SR5E1_UartIsBusy(uart) && uart->manual_interrupts == 0U)
        { uart->callback = NULL; uart->callback_context = NULL; result = HAL_STATUS_OK; }
    }
    SR5E1_Unlock(key);
    return result;
}

/**
 * @file uart_hw.c
 * @brief 将 Board 的逻辑通道配置逐项转换为 HAL 参数，绑定收发共用的硬件实例。
 */
#include "uart_hw.h"
#include "board_uart_config.h"

static UartBinding s_bindings[BOARD_UART_COUNT];

/** @brief 只支持单字节字符。不可表示的帧格式必须在接管硬件前拒绝。 */
static bool MapFormat(const board_uart_config_t *board, hal_uart_config_t *config)
{
    switch (board->data_bits)
    {
        case BOARD_UART_DATA_BITS_7: config->data_bits = HAL_UART_DATA_BITS_7; break;
        case BOARD_UART_DATA_BITS_8: config->data_bits = HAL_UART_DATA_BITS_8; break;
        default: return false;
    }
    switch (board->stop_bits)
    {
        case BOARD_UART_STOP_BITS_1: config->stop_bits = HAL_UART_STOP_BITS_1; break;
        case BOARD_UART_STOP_BITS_2: config->stop_bits = HAL_UART_STOP_BITS_2; break;
        default: return false;
    }
    switch (board->parity)
    {
        case BOARD_UART_PARITY_NONE: config->parity = HAL_UART_PARITY_NONE; break;
        case BOARD_UART_PARITY_EVEN: config->parity = HAL_UART_PARITY_EVEN; break;
        case BOARD_UART_PARITY_ODD:  config->parity = HAL_UART_PARITY_ODD;  break;
        default: return false;
    }
    switch (board->flow_control)
    {
        case BOARD_UART_FLOW_NONE:    config->flow_control = HAL_UART_FLOW_NONE;    break;
        case BOARD_UART_FLOW_RTS:     config->flow_control = HAL_UART_FLOW_RTS;     break;
        case BOARD_UART_FLOW_CTS:     config->flow_control = HAL_UART_FLOW_CTS;     break;
        case BOARD_UART_FLOW_RTS_CTS: config->flow_control = HAL_UART_FLOW_RTS_CTS; break;
        default: return false;
    }
    return true;
}

/** @brief 分别处理可选引脚的未连接值，不依赖两层哨兵编码恰好相等。 */
static hal_pin_t MapPin(board_pin_t pin)
{
    const board_pin_t unused = BOARD_PIN_UNUSED;
    if ((pin.port == unused.port) && (pin.pin == unused.pin))
    {
        return (hal_pin_t)HAL_PIN_UNUSED;
    }
    return (hal_pin_t){ .port = pin.port, .pin = pin.pin };
}

UartBinding *UartHw_Find(uint16_t channel)
{
    if ((channel >= BOARD_UART_COUNT) || (s_bindings[channel].hardware.uart == NULL))
    {
        return NULL;
    }
    return &s_bindings[channel];
}

size_t UartHw_Count(void)
{
    return BOARD_UART_COUNT;
}

bool Uart_InitHardware(uint16_t channel)
{
    if ((channel >= BOARD_UART_COUNT) || (UartHw_Find(channel) != NULL) ||
        (xTaskGetSchedulerState() != taskSCHEDULER_NOT_STARTED))
    {
        return false;
    }

    const board_uart_config_t *board = &board_uart_configs[channel];
    const int16_t tx = board->tx_dma_channel;
    const int16_t rx = board->rx_dma_channel;
    if ((board->baudrate == 0U) || ((tx < 0) && (tx != BOARD_DMA_NONE)) ||
        ((rx < 0) && (rx != BOARD_DMA_NONE)) || ((tx >= 0) && (tx == rx)) ||
        (board->irq_priority < configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY) ||
        (board->irq_priority > configLIBRARY_LOWEST_INTERRUPT_PRIORITY))
    {
        return false;
    }

    /* 发送使用 HAL 托管模式。接收端自主控制中断和循环 DMA，不能让 HAL 再占一次通道。 */
    hal_uart_config_t config = {
        .tx_pin = MapPin(board->tx_pin),
        .rx_pin = MapPin(board->rx_pin),
        .rts_pin = MapPin(board->rts_pin),
        .cts_pin = MapPin(board->cts_pin),
        .tx_dma_channel = (tx == BOARD_DMA_NONE) ? HAL_UART_DMA_NONE : tx,
        .rx_dma_channel = HAL_UART_DMA_NONE,
        .irq_priority = board->irq_priority,
        .baudrate = board->baudrate,
        .tx_transfer = (tx == BOARD_DMA_NONE) ? HAL_UART_TRANSFER_INTERRUPT : HAL_UART_TRANSFER_DMA,
        .rx_transfer = HAL_UART_TRANSFER_MANUAL,
        .rx_inverted = board->rx_inverted,
        .idle_chars = board->idle_chars
    };
    hal_uart_capabilities_t caps;
    if (!MapFormat(board, &config) ||
        (hal_uart_get_capabilities(board->instance, &caps) != HAL_STATUS_OK))
    {
        return false;
    }

    UartBinding *binding = &s_bindings[channel];
    UartHardware *port = &binding->hardware;
    hal_uart_t *handle;
    port->mutex = xSemaphoreCreateMutexStatic(&port->mutexStorage);
    if ((port->mutex == NULL) || (hal_uart_init(board->instance, &config, &handle) != HAL_STATUS_OK))
    {
        return false;
    }
    if (hal_uart_register_callback(handle, Uart_OnEvent, binding) != HAL_STATUS_OK)
    {
        (void)hal_uart_deinit(handle);
        return false;
    }

    port->rxDma = (rx == BOARD_DMA_NONE) ? HAL_UART_DMA_NONE : rx;
    port->irqPriority = board->irq_priority;
    port->sevenBit = config.data_bits == HAL_UART_DATA_BITS_7;
    port->baudrate = board->baudrate;
    port->rxIrqMask = caps.interrupt_mask;
    port->rxClearMask = caps.clearable_mask;
    port->manualDma = (caps.features & HAL_UART_CAP_MANUAL_DMA) != 0U;
    port->fullDuplex = (caps.features & HAL_UART_CAP_FULL_DUPLEX) != 0U;
    port->uart = handle;
    return true;
}

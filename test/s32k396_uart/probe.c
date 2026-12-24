/**
 * @file probe.c
 * @brief 独立 HAL 测试入口，供模拟器在 ARM 环境调用。仅链接到寄存器测试程序。
 * @note 只构造测试所需的参数，不调用 Drivers 或 OS。真实驱动绑定另见 integration.c。
 */
#include <stdint.h>
#include "board_uart_config.h"
#include "hal_uart.h"
#include "hal_dma.h"

_Static_assert(BOARD_UART_COUNT == 4U, "Expected the Empty UART resource table");

enum { TX_DONE, TX_ERROR, TX_COUNT, TX_FAULT, RX_HALF, RX_FULL, RX_ERROR, RX_FAULT,
       UART_IDLE, UART_ERROR, UART_FAULT, BAD_EVENT, UART_IPSR, DMA_IPSR, RX_PENDING, METRICS };
volatile uint32_t probe_hits[BOARD_UART_COUNT][METRICS];
static hal_uart_t *ports[BOARD_UART_COUNT];
static hal_dma_t *receivers[BOARD_UART_COUNT];

static uint32_t exception_number(void)
{
    uint32_t value;
    __asm__ volatile ("mrs %0, ipsr" : "=r"(value));
    return value;
}

static void on_uart(hal_uart_t *uart, const hal_uart_event_info_t *info, void *context)
{
    const uint32_t n = (uint32_t)(uintptr_t)context;
    volatile uint32_t *m = probe_hits[n];
    m[UART_IPSR] = exception_number();
    if (uart != ports[n]) { ++m[BAD_EVENT]; }
    switch (info->event)
    {
        case HAL_UART_EVENT_TX_COMPLETE:
            ++m[TX_DONE];
            m[TX_COUNT] = (uint32_t)info->count;
            break;
        case HAL_UART_EVENT_TX_ERROR:
            ++m[TX_ERROR];
            m[TX_FAULT] = info->errors;
            break;
        case HAL_UART_EVENT_TX_EMPTY:
            break; /* No chaining. The stop bit must still be sent. */
        case HAL_UART_EVENT_IRQ:
            if (info->flags & HAL_UART_FLAG_RX_IDLE) { ++m[UART_IDLE]; }
            if (info->flags & HAL_UART_FLAG_RX_ERROR)
            {
                ++m[UART_ERROR];
                m[UART_FAULT] = info->errors;
            }
            if (hal_uart_clear_status_flags(uart, info->flags) != HAL_STATUS_OK)
            {
                ++m[BAD_EVENT];
            }
            break;
        default:
            ++m[BAD_EVENT];
            break;
    }
}

static void on_dma(hal_dma_t *dma, hal_dma_event_t event, uint32_t errors, void *context)
{
    const uint32_t n = (uint32_t)(uintptr_t)context;
    volatile uint32_t *m = probe_hits[n];
    m[DMA_IPSR] = exception_number();
    if (dma != receivers[n]) { ++m[BAD_EVENT]; }
    switch (event)
    {
        case HAL_DMA_EVENT_HALF:     ++m[RX_HALF]; break;
        case HAL_DMA_EVENT_COMPLETE: ++m[RX_FULL]; break;
        case HAL_DMA_EVENT_ERROR:    ++m[RX_ERROR]; m[RX_FAULT] = errors; break;
        case HAL_DMA_EVENT_ERROR_PENDING: ++m[RX_PENDING]; m[RX_FAULT] = errors; break;
        default:                     ++m[BAD_EVENT]; break;
    }
}

#define CHECK(op) do { hal_status_t rc_ = (op); \
    if (rc_ != HAL_STATUS_OK) { return ((uint32_t)__LINE__ << 8U) | (uint32_t)rc_; } \
} while (0)

static uint32_t open_port(uint32_t n, bool dma_tx)
{
    const board_uart_config_t *b = &board_uart_configs[n];
    if (b->data_bits != BOARD_UART_DATA_BITS_8 || b->flow_control != BOARD_UART_FLOW_NONE ||
        (b->parity != BOARD_UART_PARITY_NONE && b->parity != BOARD_UART_PARITY_EVEN) ||
        (b->stop_bits != BOARD_UART_STOP_BITS_1 && b->stop_bits != BOARD_UART_STOP_BITS_2))
    {
        return HAL_STATUS_NOT_SUPPORTED;
    }
    const hal_uart_config_t cfg = {
        .tx_pin = { b->tx_pin.port, b->tx_pin.pin },
        .rx_pin = { b->rx_pin.port, b->rx_pin.pin },
        .rts_pin = HAL_PIN_UNUSED,
        .cts_pin = HAL_PIN_UNUSED,
        .tx_dma_channel = dma_tx ? b->tx_dma_channel : HAL_UART_DMA_NONE,
        .rx_dma_channel = HAL_UART_DMA_NONE,
        .irq_priority = b->irq_priority,
        .baudrate = b->baudrate,
        .data_bits = HAL_UART_DATA_BITS_8,
        .stop_bits = b->stop_bits == BOARD_UART_STOP_BITS_2 ? HAL_UART_STOP_BITS_2 : HAL_UART_STOP_BITS_1,
        .parity = b->parity == BOARD_UART_PARITY_EVEN ? HAL_UART_PARITY_EVEN : HAL_UART_PARITY_NONE,
        .flow_control = HAL_UART_FLOW_NONE,
        .tx_transfer = dma_tx ? HAL_UART_TRANSFER_DMA : HAL_UART_TRANSFER_INTERRUPT,
        .rx_transfer = HAL_UART_TRANSFER_MANUAL,
        .rx_inverted = b->rx_inverted,
        .idle_chars = b->idle_chars
    };
    CHECK(hal_uart_init(b->instance, &cfg, &ports[n]));
    CHECK(hal_uart_register_callback(ports[n], on_uart, (void *)(uintptr_t)n));
    return 0U;
}

#define RX_FLAGS (HAL_UART_FLAG_RX_IDLE | HAL_UART_FLAG_RX_ERROR)

static uint32_t start_rx(uint32_t n, uintptr_t buffer)
{
    const board_uart_config_t *b = &board_uart_configs[n];
    hal_dma_config_t cfg = {
        .direction = HAL_DMA_PERIPHERAL_TO_MEMORY,
        .mode = HAL_DMA_MODE_CIRCULAR,
        .width = HAL_DMA_WIDTH_8,
        .irq_priority = b->irq_priority,
        .notify_half = true
    };
    const hal_dma_transfer_t request = { .src = NULL, .dst = (void *)buffer, .count = 64U };
    CHECK(hal_uart_get_dma_endpoint(ports[n], HAL_UART_RX, &cfg.peripheral));
    CHECK(hal_dma_init((uint16_t)b->rx_dma_channel, &receivers[n]));
    CHECK(hal_dma_config_channel(receivers[n], &cfg));
    CHECK(hal_dma_register_callback(receivers[n], on_dma, (void *)(uintptr_t)n));
    CHECK(hal_dma_start(receivers[n], &request));
    CHECK(hal_uart_enable_rx(ports[n]));
    CHECK(hal_uart_enable_interrupt(ports[n], RX_FLAGS));
    CHECK(hal_uart_enable_dma_request(ports[n], HAL_UART_RX));
    return 0U;
}

static uint32_t stop_rx(uint32_t n)
{
    hal_dma_status_t status;
    CHECK(hal_uart_disable_interrupt(ports[n], RX_FLAGS));
    CHECK(hal_uart_disable_dma_request(ports[n], HAL_UART_RX));
    CHECK(hal_dma_get_status(receivers[n], &status));
    if (status.state == HAL_DMA_STATE_RUNNING) { CHECK(hal_dma_stop(receivers[n])); }
    CHECK(hal_dma_deinit(receivers[n]));
    CHECK(hal_uart_disable_rx(ports[n]));
    receivers[n] = NULL;
    return 0U;
}

/**
 * @brief 按操作编号调用实际的移植接口。
 * @param[in] op 测试动作编号，含义见各分支。
 * @param[in] n 测试配置表的逻辑下标。
 * @param[in] arg 测试数据地址或模式。
 * @return 查询值或 HAL 状态，分步失败时高位附带检查位置。
 */
uint32_t probe(uint32_t op, uint32_t n, uint32_t arg);

uint32_t probe(uint32_t op, uint32_t n, uint32_t arg)
{
    if (n >= BOARD_UART_COUNT) { return HAL_STATUS_INVALID_PARAM; }
    hal_uart_t *port = ports[n];
    uint32_t baud;
    size_t left;
    switch (op)
    {
        case 0U: return open_port(n, arg != 0U);
        case 1U: return (uint32_t)hal_uart_send_async(port, (const void *)(uintptr_t)arg, 4U);
        case 2U: return start_rx(n, arg);
        case 3U: return stop_rx(n);
        case 4U:
            CHECK(hal_uart_unregister_callback(port));
            CHECK(hal_uart_deinit(port));
            ports[n] = NULL;
            return 0U;
        case 5U: return (uint32_t)hal_uart_abort_tx(port, NULL);
        case 6U:
            CHECK(hal_uart_get_baudrate(port, &baud));
            return baud;
        case 7U:
            CHECK(hal_dma_get_remaining(receivers[n], &left));
            return (uint32_t)left;
        case 8U: return (uint32_t)hal_uart_deinit(port);
        case 9U: return (uint32_t)hal_uart_enable_interrupt(port, HAL_UART_FLAG_RX_READY);
        case 10U: return (uint32_t)hal_uart_send_async(port, (const void *)(uintptr_t)arg, 1U);
        case 11U: return (uint32_t)hal_uart_reset(port);
        case 12U: return (uint32_t)hal_uart_finish_tx(port);
        case 13U: return (uint32_t)hal_dma_block_requests(receivers[n]);
        case 14U: return (uint32_t)hal_dma_stop(receivers[n]);
        case 15U: return (uint32_t)hal_uart_disable_dma_request(port, HAL_UART_RX);
        case 16U: return (uint32_t)hal_dma_get_stable_remaining(receivers[n], (size_t *)(uintptr_t)arg);
        case 17U: return (uint32_t)hal_dma_deinit(receivers[n]);
        default: return HAL_STATUS_INVALID_PARAM;
    }
}

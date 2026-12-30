#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "sr5e1_internal.h"
#include "sr5e1_uart.h"
#include "board_uart_config.h"

UART_TypeDef test_uart1, test_uart2, test_uart3;
struct hal_dma { uint16_t channel; };
typedef struct
{
    bool allocated;
    hal_dma_config_t config;
    hal_dma_status_t status;
    size_t remaining;
    hal_dma_callback_t callback;
    void *user_data;
} TestDma;

static struct hal_dma s_dma_handles[16];
static TestDma s_dma[16];
static void (*s_irq[3])(void);
static hal_uart_t *s_event_uart;
static hal_uart_event_t s_events[12];
static size_t s_counts[12];
static uint32_t s_flags[12];
static size_t s_event_count;
static uint16_t s_read_value;

/* Indexed by physical instance minus one. BRR is rounded for the 40 MHz model. */
static const struct
{
    UART_TypeDef *regs;
    void (*vector)(void);
    hal_pin_t tx, rx;
    uint32_t baud, brr, rx_request, tx_request;
} s_routes[] = {
    { UART1, VectorD4, {5U, 3U},  {5U, 2U}, 115200U, 347U,  24U, 25U },
    { UART2, VectorD8, {0U, 7U},  {0U, 6U}, 9600U,   4167U, 26U, 27U },
    { UART3, VectorDC, {4U, 10U}, {4U, 9U}, 115200U, 347U,  28U, 29U }
};

uint32_t SR5E1_Lock(void) { return 0U; }
void SR5E1_Unlock(uint32_t key) { (void)key; }
void SR5E1_Barrier(void) { }
bool SR5E1_ValidPriority(uint8_t priority) { return priority < 16U; }
bool SR5E1_TimeReady(void) { return true; }
uint32_t SR5E1_NowUs(void) { static uint32_t now; return ++now; }
uint32_t SR5E1_UartClockHz(uint16_t instance) { return instance >= 1U && instance <= 3U ? 40000000U : 0U; }
uint32_t SR5E1_CanClockHz(uint16_t instance) { (void)instance; return 0U; }
bool SR5E1_UartReady(uint16_t instance) { return SR5E1_UartClockHz(instance) != 0U; }
bool SR5E1_DmaReady(uint16_t channel) { return channel < 16U; }
bool SR5E1_CanReady(uint16_t instance) { (void)instance; return false; }
bool SR5E1_ConfigurePin(uint16_t port, uint16_t pin, uint8_t af, bool output, bool pull_up)
{
    if (af != 7U || output == pull_up) return false;
    for (size_t i = 0U; i < 3U; ++i)
    {
        const hal_pin_t expected = output ? s_routes[i].tx : s_routes[i].rx;
        if (port == expected.port && pin == expected.pin) return true;
    }
    return false;
}
bool SR5E1_EnableIrq(int32_t irq, void (*handler)(void), uint8_t priority)
{
    if (irq < UART1_IRQn || irq > UART3_IRQn || priority != 4U || handler == NULL) return false;
    assert(s_irq[irq - UART1_IRQn] == NULL);
    s_irq[irq - UART1_IRQn] = handler;
    return true;
}
void SR5E1_DisableIrq(int32_t irq, void (*handler)(void))
{
    assert(irq >= UART1_IRQn && irq <= UART3_IRQn);
    assert(s_irq[irq - UART1_IRQn] == handler);
    s_irq[irq - UART1_IRQn] = NULL;
}

hal_status_t hal_dma_get_capabilities(uint16_t channel, hal_dma_capabilities_t *caps)
{
    if (channel >= 16U || caps == NULL) return HAL_STATUS_INVALID_PARAM;
    *caps = (hal_dma_capabilities_t){
        .memory_to_memory = true, .memory_to_peripheral = true,
        .peripheral_to_memory = true, .circular = true, .half_event = true,
        .remaining = true, .width_8 = true, .width_16 = true, .width_32 = true,
        .max_count = 4096U
    };
    return HAL_STATUS_OK;
}
hal_status_t hal_dma_init(uint16_t channel, hal_dma_t **handle)
{
    if (channel >= 16U || handle == NULL) return HAL_STATUS_INVALID_PARAM;
    if (s_dma[channel].allocated) return HAL_STATUS_BUSY;
    s_dma_handles[channel].channel = channel;
    s_dma[channel] = (TestDma){ .allocated = true, .status = {HAL_DMA_STATE_IDLE, 0U} };
    *handle = (hal_dma_t *)&s_dma_handles[channel];
    return HAL_STATUS_OK;
}
hal_status_t hal_dma_deinit(hal_dma_t *handle)
{
    if (handle == NULL) return HAL_STATUS_INVALID_PARAM;
    uint16_t channel = ((struct hal_dma *)handle)->channel;
    if (channel >= 16U || !s_dma[channel].allocated) return HAL_STATUS_INVALID_PARAM;
    if (s_dma[channel].status.state == HAL_DMA_STATE_RUNNING) return HAL_STATUS_BUSY;
    s_dma[channel] = (TestDma){0};
    return HAL_STATUS_OK;
}
hal_status_t hal_dma_config_channel(hal_dma_t *handle, const hal_dma_config_t *config)
{
    if (handle == NULL || config == NULL) return HAL_STATUS_INVALID_PARAM;
    uint16_t channel = ((struct hal_dma *)handle)->channel;
    if (channel >= 16U || !s_dma[channel].allocated) return HAL_STATUS_INVALID_PARAM;
    s_dma[channel].config = *config;
    s_dma[channel].status.state = HAL_DMA_STATE_READY;
    return HAL_STATUS_OK;
}
hal_status_t hal_dma_start(hal_dma_t *handle, const hal_dma_transfer_t *transfer)
{
    if (handle == NULL || transfer == NULL || transfer->count == 0U) return HAL_STATUS_INVALID_PARAM;
    uint16_t channel = ((struct hal_dma *)handle)->channel;
    if (channel >= 16U || !s_dma[channel].allocated) return HAL_STATUS_INVALID_PARAM;
    if (s_dma[channel].status.state != HAL_DMA_STATE_READY &&
        s_dma[channel].status.state != HAL_DMA_STATE_COMPLETE) return HAL_STATUS_BUSY;
    s_dma[channel].remaining = transfer->count;
    s_dma[channel].status = (hal_dma_status_t){HAL_DMA_STATE_RUNNING, 0U};
    return HAL_STATUS_OK;
}
hal_status_t hal_dma_block_requests(hal_dma_t *handle)
{ return handle != NULL ? HAL_STATUS_OK : HAL_STATUS_INVALID_PARAM; }
hal_status_t hal_dma_stop(hal_dma_t *handle)
{
    if (handle == NULL) return HAL_STATUS_INVALID_PARAM;
    uint16_t channel = ((struct hal_dma *)handle)->channel;
    if (channel >= 16U || !s_dma[channel].allocated) return HAL_STATUS_INVALID_PARAM;
    s_dma[channel].status.state = HAL_DMA_STATE_READY;
    return HAL_STATUS_OK;
}
hal_status_t hal_dma_get_status(const hal_dma_t *handle, hal_dma_status_t *status)
{
    if (handle == NULL || status == NULL) return HAL_STATUS_INVALID_PARAM;
    uint16_t channel = ((const struct hal_dma *)handle)->channel;
    if (channel >= 16U || !s_dma[channel].allocated) return HAL_STATUS_INVALID_PARAM;
    *status = s_dma[channel].status;
    return HAL_STATUS_OK;
}
hal_status_t hal_dma_get_remaining(const hal_dma_t *handle, size_t *remaining)
{
    if (handle == NULL || remaining == NULL) return HAL_STATUS_INVALID_PARAM;
    uint16_t channel = ((const struct hal_dma *)handle)->channel;
    if (channel >= 16U || !s_dma[channel].allocated) return HAL_STATUS_INVALID_PARAM;
    *remaining = s_dma[channel].remaining;
    return HAL_STATUS_OK;
}
hal_status_t hal_dma_register_callback(hal_dma_t *handle, hal_dma_callback_t callback, void *user_data)
{
    if (handle == NULL || callback == NULL) return HAL_STATUS_INVALID_PARAM;
    uint16_t channel = ((struct hal_dma *)handle)->channel;
    if (channel >= 16U || !s_dma[channel].allocated) return HAL_STATUS_INVALID_PARAM;
    s_dma[channel].callback = callback;
    s_dma[channel].user_data = user_data;
    return HAL_STATUS_OK;
}

static void CompleteDma(uint16_t channel, hal_dma_event_t event)
{
    assert(channel < 16U && s_dma[channel].callback != NULL);
    s_dma[channel].remaining = event == HAL_DMA_EVENT_COMPLETE ? 0U : s_dma[channel].remaining;
    s_dma[channel].status.state = event == HAL_DMA_EVENT_COMPLETE ? HAL_DMA_STATE_COMPLETE : HAL_DMA_STATE_RUNNING;
    s_dma[channel].callback((hal_dma_t *)&s_dma_handles[channel], event, 0U,
                            s_dma[channel].user_data);
}

static void Callback(hal_uart_t *handle, const hal_uart_event_info_t *info, void *context)
{
    if (context != NULL) assert(context == handle);
    s_event_uart = handle;
    assert(s_event_count < sizeof(s_events) / sizeof(s_events[0]));
    s_events[s_event_count] = info->event;
    s_counts[s_event_count] = info->count;
    s_flags[s_event_count++] = info->flags;
    if (info->event == HAL_UART_EVENT_IRQ && (info->flags & HAL_UART_FLAG_RX_READY) != 0U)
    {
        assert(hal_uart_read_data(handle, &s_read_value) == HAL_STATUS_OK);
        handle->regs->ISR &= ~UART_ISR_RXNE_RXFNE;
    }
}

static hal_uart_config_t Config(void)
{
    return (hal_uart_config_t){
        .tx_pin = { .port = 4U, .pin = 10U },
        .rx_pin = { .port = 4U, .pin = 9U },
        .rts_pin = HAL_PIN_UNUSED,
        .cts_pin = HAL_PIN_UNUSED,
        .tx_dma_channel = HAL_UART_DMA_NONE,
        .rx_dma_channel = HAL_UART_DMA_NONE,
        .irq_priority = 4U,
        .baudrate = HAL_UART_BAUD_460800,
        .data_bits = HAL_UART_DATA_BITS_8,
        .stop_bits = HAL_UART_STOP_BITS_1,
        .parity = HAL_UART_PARITY_NONE,
        .flow_control = HAL_UART_FLOW_NONE,
        .tx_transfer = HAL_UART_TRANSFER_INTERRUPT,
        .rx_transfer = HAL_UART_TRANSFER_MANUAL,
        .rx_inverted = false,
        .idle_chars = 0U
    };
}

static void TestConcurrentUarts(void)
{
    /* UART1/2/3 map to REPORT, JY901S and HOST. SBUS stays unassigned. */
    static const uint16_t channels[] = { 3U, 0U, 1U };
    assert(BOARD_UART_COUNT == 4U);
    assert(board_uart_configs[2].baudrate == 0U);
    assert(!SR5E1_UartOwnsPin(0U, 5U)); /* CAN1 TX */
    const uint8_t bytes[] = { 0x01U, 0x02U, 0x03U };
    hal_uart_t *uart[3] = { NULL };
    hal_uart_t *duplicate = NULL;
    hal_uart_config_t config = Config();
    /* UART3's valid pin pair must not be accepted for UART1. */
    assert(hal_uart_init(1U, &config, &duplicate) == HAL_STATUS_INVALID_PARAM);
    assert(s_irq[0] == NULL);
    s_event_count = 0U;
    for (uint16_t i = 0U; i < 3U; ++i)
    {
        const board_uart_config_t *board = &board_uart_configs[channels[i]];
        assert(board->instance == i + 1U && board->baudrate == s_routes[i].baud);
        assert(board->tx_pin.port == s_routes[i].tx.port && board->tx_pin.pin == s_routes[i].tx.pin);
        assert(board->rx_pin.port == s_routes[i].rx.port && board->rx_pin.pin == s_routes[i].rx.pin);
        assert(SR5E1_UartOwnsPin(board->tx_pin.port, board->tx_pin.pin));
        assert(SR5E1_UartOwnsPin(board->rx_pin.port, board->rx_pin.pin));
        assert(board->rx_dma_channel == 10 + 2 * i && board->tx_dma_channel == 11 + 2 * i);
        assert(board->data_bits == BOARD_UART_DATA_BITS_8 && board->stop_bits == BOARD_UART_STOP_BITS_1);
        assert(board->parity == BOARD_UART_PARITY_NONE && !board->rx_inverted);
        UART_TypeDef *regs = s_routes[i].regs;
        memset(regs, 0, sizeof(*regs));
        config.tx_pin = s_routes[i].tx;
        config.rx_pin = s_routes[i].rx;
        config.baudrate = s_routes[i].baud;
        config.tx_transfer = HAL_UART_TRANSFER_DMA;
        config.tx_dma_channel = board->tx_dma_channel;
        config.idle_chars = board->idle_chars;
        config.irq_priority = board->irq_priority;
        hal_uart_capabilities_t caps;
        assert(hal_uart_get_capabilities(i + 1U, &caps) == HAL_STATUS_OK);
        assert(hal_uart_init(i + 1U, &config, &uart[i]) == HAL_STATUS_OK);
        assert(hal_uart_init(i + 1U, &config, &duplicate) == HAL_STATUS_BUSY);
        assert(s_irq[i] == s_routes[i].vector && regs->BRR == s_routes[i].brr);
        assert((regs->CR1 & (UART_CR1_M0 | UART_CR1_M1 | UART_CR1_PCE)) == 0U);
        assert((regs->CR2 & (UART_CR2_STOP | UART_CR2_RXINV)) == 0U);

        hal_dma_endpoint_t rx;
        assert(hal_uart_get_dma_endpoint(uart[i], HAL_UART_RX, &rx) == HAL_STATUS_OK);
        assert(rx.request == s_routes[i].rx_request && rx.address == (uintptr_t)&regs->RDR);
        const hal_dma_endpoint_t tx = s_dma[board->tx_dma_channel].config.peripheral;
        assert(tx.request == s_routes[i].tx_request && tx.address == (uintptr_t)&regs->TDR);
        assert(hal_uart_register_callback(uart[i], Callback, uart[i]) == HAL_STATUS_OK);
        assert(hal_uart_enable_rx(uart[i]) == HAL_STATUS_OK);
        assert(hal_uart_enable_interrupt(uart[i], HAL_UART_FLAG_RX_READY) == HAL_STATUS_OK);
        assert(hal_uart_send_async(uart[i], &bytes[i], 1U) == HAL_STATUS_OK);
        regs->RDR = 0x40U + i;
        regs->ISR = UART_ISR_RXNE_RXFNE;
    }

    /* Release UART2 while UART1 and UART3 still have pending receive interrupts. */
    const uint16_t order[] = { 1U, 2U, 0U };
    for (size_t step = 0U; step < 3U; ++step)
    {
        const uint16_t i = order[step];
        const uint16_t dma = (uint16_t)board_uart_configs[channels[i]].tx_dma_channel;
        const size_t start = s_event_count;
        assert(s_irq[i] == s_routes[i].vector && s_dma[dma].allocated);
        s_irq[i]();
        assert(s_event_count == start + 1U && s_events[start] == HAL_UART_EVENT_IRQ);
        assert(s_event_uart == uart[i] && s_read_value == 0x40U + i);
        CompleteDma(dma, HAL_DMA_EVENT_COMPLETE);
        assert(s_event_count == start + 2U && s_events[start + 1U] == HAL_UART_EVENT_TX_EMPTY);
        assert(s_event_uart == uart[i] && (s_routes[i].regs->CR1 & UART_CR1_TCIE) != 0U);
        assert(hal_uart_disable_interrupt(uart[i], HAL_UART_FLAG_RX_READY) == HAL_STATUS_OK);
        assert((s_routes[i].regs->CR1 & UART_CR1_TCIE) != 0U);
        s_routes[i].regs->ISR |= UART_ISR_TC;
        s_irq[i]();
        assert(s_event_count == start + 3U && s_events[start + 2U] == HAL_UART_EVENT_TX_COMPLETE);
        assert(s_event_uart == uart[i] && s_counts[start + 2U] == 1U);
        assert(hal_uart_disable_rx(uart[i]) == HAL_STATUS_OK);
        assert(hal_uart_deinit(uart[i]) == HAL_STATUS_OK);
        assert(s_irq[i] == NULL && !s_dma[dma].allocated);
        assert(hal_uart_get_config(uart[i], &config) == HAL_STATUS_INVALID_PARAM);
    }
}

int main(void)
{
    memset(&test_uart3, 0, sizeof(test_uart3));
    hal_uart_capabilities_t caps;
    assert(hal_uart_get_capabilities(3U, &caps) == HAL_STATUS_OK);
    assert((caps.features & HAL_UART_CAP_FULL_DUPLEX) != 0U);
    assert(hal_uart_get_capabilities(UINT16_MAX, &caps) == HAL_STATUS_INVALID_PARAM);

    hal_uart_config_t config = Config();
    hal_uart_t *uart = NULL;
    assert(hal_uart_init(3U, &config, &uart) == HAL_STATUS_OK);
    assert(uart != NULL && s_irq[2] == VectorDC);
    assert(test_uart3.BRR == 87U);
    uint32_t baud = 0U;
    assert(hal_uart_get_baudrate(uart, &baud) == HAL_STATUS_OK);
    assert(baud == 459770U);
    assert(hal_uart_register_callback(uart, Callback, NULL) == HAL_STATUS_OK);

    assert(hal_uart_enable_rx(uart) == HAL_STATUS_OK);
    assert(hal_uart_enable_interrupt(uart, HAL_UART_FLAG_RX_READY) == HAL_STATUS_OK);
    test_uart3.RDR = 0x53U;
    test_uart3.ISR |= UART_ISR_RXNE_RXFNE;
    VectorDC();
    assert(s_read_value == 0x53U);
    assert(s_event_count == 1U && s_events[0] == HAL_UART_EVENT_IRQ);
    assert(s_counts[0] == 0U);
    assert(hal_uart_disable_interrupt(uart, HAL_UART_FLAG_RX_READY) == HAL_STATUS_OK);
    assert(hal_uart_enable_interrupt(uart, HAL_UART_FLAG_RX_IDLE) == HAL_STATUS_OK);
    test_uart3.ISR |= UART_ISR_IDLE;
    VectorDC();
    assert(s_events[1] == HAL_UART_EVENT_IRQ);
    assert((s_flags[1] & HAL_UART_FLAG_RX_IDLE) != 0U);
    assert(hal_uart_clear_status_flags(uart, HAL_UART_FLAG_RX_IDLE) == HAL_STATUS_OK);
    test_uart3.ISR &= ~UART_ISR_IDLE;
    assert(hal_uart_disable_interrupt(uart, HAL_UART_FLAG_RX_IDLE) == HAL_STATUS_OK);
    hal_dma_endpoint_t endpoint;
    assert(hal_uart_get_dma_endpoint(uart, HAL_UART_RX, &endpoint) == HAL_STATUS_OK);
    assert(endpoint.address == (uintptr_t)&test_uart3.RDR && endpoint.request == 28U);
    assert(hal_uart_enable_dma_request(uart, HAL_UART_RX) == HAL_STATUS_OK);
    assert((test_uart3.CR3 & UART_CR3_DMAR) != 0U);
    test_uart3.ISR |= UART_ISR_RXNE_RXFNE;
    uint16_t manual_value = 0U;
    assert(hal_uart_read_data(uart, &manual_value) == HAL_STATUS_WOULD_BLOCK);
    assert(hal_uart_disable_dma_request(uart, HAL_UART_RX) == HAL_STATUS_OK);
    assert((test_uart3.CR3 & UART_CR3_DMAR) == 0U);
    assert(hal_uart_read_data(uart, &manual_value) == HAL_STATUS_OK);
    assert(manual_value == 0x53U);
    test_uart3.ISR &= ~UART_ISR_RXNE_RXFNE;
    assert(hal_uart_disable_rx(uart) == HAL_STATUS_OK);

    const uint8_t tx[] = { 0x11U, 0x22U };
    assert(hal_uart_send_async(uart, tx, sizeof(tx)) == HAL_STATUS_OK);
    test_uart3.ISR |= UART_ISR_TXE_TXFNF;
    VectorDC();
    assert(test_uart3.TDR == 0x11U);
    test_uart3.ISR |= UART_ISR_TXE_TXFNF;
    VectorDC();
    assert(test_uart3.TDR == 0x22U);
    assert(s_event_count == 3U && s_events[2] == HAL_UART_EVENT_TX_EMPTY);
    test_uart3.ISR |= UART_ISR_TC;
    VectorDC();
    assert(s_event_count == 4U && s_events[3] == HAL_UART_EVENT_TX_COMPLETE);
    assert(s_counts[3] == 2U);

    assert(hal_uart_unregister_callback(uart) == HAL_STATUS_OK);
    assert(hal_uart_deinit(uart) == HAL_STATUS_OK);
    assert(s_irq[2] == NULL);

    memset(&test_uart3, 0, sizeof(test_uart3));
    config = Config();
    config.tx_dma_channel = 8;
    config.tx_transfer = HAL_UART_TRANSFER_DMA;
    assert(hal_uart_init(3U, &config, &uart) == HAL_STATUS_OK);
    assert(s_dma[8].config.direction == HAL_DMA_MEMORY_TO_PERIPHERAL);
    assert(s_dma[8].config.peripheral.address == (uintptr_t)&test_uart3.TDR);
    assert(s_dma[8].config.peripheral.request == 29U);
    assert(hal_uart_register_callback(uart, Callback, NULL) == HAL_STATUS_OK);
    const uint8_t dma_tx[] = {0x31U, 0x32U, 0x33U};
    assert(hal_uart_send_async(uart, dma_tx, sizeof(dma_tx)) == HAL_STATUS_OK);
    assert((test_uart3.CR3 & UART_CR3_DMAT) != 0U);
    size_t remaining = 0U;
    assert(hal_uart_get_tx_remaining(uart, &remaining) == HAL_STATUS_OK);
    assert(remaining == sizeof(dma_tx));
    CompleteDma(8U, HAL_DMA_EVENT_COMPLETE);
    assert(s_events[s_event_count - 1U] == HAL_UART_EVENT_TX_EMPTY);
    assert(s_counts[s_event_count - 1U] == sizeof(dma_tx));
    assert((test_uart3.CR1 & UART_CR1_TCIE) != 0U);
    test_uart3.ISR |= UART_ISR_TC;
    VectorDC();
    assert(s_events[s_event_count - 1U] == HAL_UART_EVENT_TX_COMPLETE);
    assert(s_counts[s_event_count - 1U] == sizeof(dma_tx));
    assert(hal_uart_deinit(uart) == HAL_STATUS_OK);

    memset(&test_uart3, 0, sizeof(test_uart3));
    config = Config();
    config.rx_dma_channel = 9;
    config.rx_transfer = HAL_UART_TRANSFER_DMA;
    assert(hal_uart_init(3U, &config, &uart) == HAL_STATUS_OK);
    assert(s_dma[9].config.direction == HAL_DMA_PERIPHERAL_TO_MEMORY);
    assert(s_dma[9].config.peripheral.address == (uintptr_t)&test_uart3.RDR);
    assert(s_dma[9].config.peripheral.request == 28U);
    assert(hal_uart_register_callback(uart, Callback, NULL) == HAL_STATUS_OK);
    uint8_t dma_rx[4] = {0U};
    assert(hal_uart_receive_async(uart, dma_rx, sizeof(dma_rx), HAL_UART_RX_EXACT) == HAL_STATUS_OK);
    CompleteDma(9U, HAL_DMA_EVENT_HALF);
    assert(s_events[s_event_count - 1U] == HAL_UART_EVENT_RX_HALF);
    assert(s_counts[s_event_count - 1U] == 2U);
    CompleteDma(9U, HAL_DMA_EVENT_COMPLETE);
    assert(s_events[s_event_count - 2U] == HAL_UART_EVENT_RX_FULL);
    assert(s_events[s_event_count - 1U] == HAL_UART_EVENT_RX_COMPLETE);
    assert(s_counts[s_event_count - 1U] == sizeof(dma_rx));
    assert(hal_uart_deinit(uart) == HAL_STATUS_OK);
    TestConcurrentUarts();
    puts("SR5E1 UART register-model checks passed");
    return 0;
}

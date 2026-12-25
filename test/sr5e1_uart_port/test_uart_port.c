#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "sr5e1_internal.h"
#include "sr5e1_uart.h"

UART_TypeDef test_uart3;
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
static bool s_irq_enabled;
static hal_uart_event_t s_events[12];
static size_t s_counts[12];
static uint32_t s_flags[12];
static size_t s_event_count;
static uint16_t s_read_value;

uint32_t SR5E1_Lock(void) { return 0U; }
void SR5E1_Unlock(uint32_t key) { (void)key; }
void SR5E1_Barrier(void) { }
bool SR5E1_ValidPriority(uint8_t priority) { return priority < 16U; }
bool SR5E1_TimeReady(void) { return true; }
uint32_t SR5E1_NowUs(void) { static uint32_t now; return ++now; }
uint32_t SR5E1_UartClockHz(uint16_t instance) { return instance == 3U ? 40000000U : 0U; }
uint32_t SR5E1_CanClockHz(uint16_t instance) { (void)instance; return 0U; }
bool SR5E1_UartReady(uint16_t instance) { return instance == 3U; }
bool SR5E1_DmaReady(uint16_t channel) { return channel < 16U; }
bool SR5E1_CanReady(uint16_t instance) { (void)instance; return false; }
bool SR5E1_ConfigurePin(uint16_t port, uint16_t pin, uint8_t af, bool output, bool pull_up)
{ return port == 4U && ((pin == 10U && output && !pull_up) || (pin == 9U && !output && pull_up)) && af == 7U; }
bool SR5E1_EnableIrq(int32_t irq, void (*handler)(void), uint8_t priority)
{ (void)handler; s_irq_enabled = irq == UART3_IRQn && priority == 4U; return s_irq_enabled; }
void SR5E1_DisableIrq(int32_t irq, void (*handler)(void))
{ (void)handler; if (irq == UART3_IRQn) s_irq_enabled = false; }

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
    (void)context;
    assert(s_event_count < sizeof(s_events) / sizeof(s_events[0]));
    s_events[s_event_count] = info->event;
    s_counts[s_event_count] = info->count;
    s_flags[s_event_count++] = info->flags;
    if (info->event == HAL_UART_EVENT_IRQ && (info->flags & HAL_UART_FLAG_RX_READY) != 0U)
    {
        assert(hal_uart_read_data(handle, &s_read_value) == HAL_STATUS_OK);
        test_uart3.ISR &= ~UART_ISR_RXNE_RXFNE;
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

int main(void)
{
    memset(&test_uart3, 0, sizeof(test_uart3));
    hal_uart_capabilities_t caps;
    assert(hal_uart_get_capabilities(3U, &caps) == HAL_STATUS_OK);
    assert((caps.features & HAL_UART_CAP_FULL_DUPLEX) != 0U);
    assert(hal_uart_get_capabilities(2U, &caps) == HAL_STATUS_INVALID_PARAM);

    hal_uart_config_t config = Config();
    hal_uart_t *uart = NULL;
    assert(hal_uart_init(3U, &config, &uart) == HAL_STATUS_OK);
    assert(uart != NULL && s_irq_enabled);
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
    assert(!s_irq_enabled);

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
    puts("SR5E1 UART register-model checks passed");
    return 0;
}

#ifndef BSP_HAL_SR5E1_UART_H
#define BSP_HAL_SR5E1_UART_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "hal_uart.h"
#include "sr5e1xx.h"

typedef struct
{
    bool active;
    bool wait_tc;
    bool chain_window;
    bool chained;
    bool half_sent;
    bool error_pending;
    void *buffer;
    size_t size;
    size_t count;
    hal_uart_state_t state;
    uint32_t errors;
    hal_uart_rx_mode_t rx_mode;
} sr5e1_uart_transfer_t;

struct hal_uart
{
    bool initialized;
    uint16_t instance;
    volatile UART_TypeDef *regs;
    hal_uart_config_t config;
    uint32_t clock_hz;
    uint32_t actual_baudrate;
    hal_uart_callback_t callback;
    void *callback_context;
    uint32_t manual_interrupts;
    bool manual_tx_enabled;
    bool manual_rx_enabled;
    bool manual_tx_dma;
    bool manual_rx_dma;
    bool in_callback;
    hal_dma_t *tx_dma;
    hal_dma_t *rx_dma;
    sr5e1_uart_transfer_t tx;
    sr5e1_uart_transfer_t rx;
};

void VectorD4(void);
void VectorD8(void);
void VectorDC(void);

hal_uart_t *SR5E1_UartFind(const hal_uart_t *handle);
hal_dma_endpoint_t SR5E1_UartEndpoint(const hal_uart_t *uart, hal_uart_direction_t direction);
void SR5E1_UartDmaCallback(hal_dma_t *dma, hal_dma_event_t event,
                           uint32_t errors, void *user_data);
void SR5E1_UartRaise(hal_uart_t *uart, hal_uart_event_t event,
                     size_t count, uint32_t errors, uint32_t flags);
uint32_t SR5E1_UartDecodeErrors(uint32_t isr);
uint32_t SR5E1_UartFlags(volatile UART_TypeDef *regs);
void SR5E1_UartApplyInterrupts(hal_uart_t *uart);
void SR5E1_UartLoadTx(hal_uart_t *uart);
void SR5E1_UartIrq(hal_uart_t *uart);
hal_status_t SR5E1_UartSetBaud(hal_uart_t *uart, uint32_t baudrate);
bool SR5E1_UartIsBusy(const hal_uart_t *uart);

#endif

#ifndef BSP_BOARD_ZFEVB_SR5E1E3_UART_CONFIG_H
#define BSP_BOARD_ZFEVB_SR5E1E3_UART_CONFIG_H

#include "board_uart.h"

/* Logical channel 1 is the HOST port. Other slots remain reserved. */
static const board_uart_config_t board_uart_configs[4] = {
    [1] = {
        .instance       = 3U,
        .tx_pin         = { .port = 4U, .pin = 10U },
        .rx_pin         = { .port = 4U, .pin = 9U },
        .rts_pin        = BOARD_PIN_UNUSED,
        .cts_pin        = BOARD_PIN_UNUSED,
        .tx_dma_channel = BOARD_DMA_NONE,
        .rx_dma_channel = BOARD_DMA_NONE,
        .irq_priority   = 4U,
        .baudrate       = BOARD_UART_BAUD_460800,
        .data_bits      = BOARD_UART_DATA_BITS_8,
        .stop_bits      = BOARD_UART_STOP_BITS_1,
        .parity         = BOARD_UART_PARITY_NONE,
        .flow_control   = BOARD_UART_FLOW_NONE,
        .rx_inverted    = false,
        .idle_chars     = 0U
    }
};

#define BOARD_UART_COUNT (sizeof(board_uart_configs) / sizeof(board_uart_configs[0]))

#endif /* BSP_BOARD_ZFEVB_SR5E1E3_UART_CONFIG_H */

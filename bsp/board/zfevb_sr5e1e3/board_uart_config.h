#ifndef BSP_BOARD_ZFEVB_SR5E1E3_UART_CONFIG_H
#define BSP_BOARD_ZFEVB_SR5E1E3_UART_CONFIG_H

#include "board_uart.h"

/* DMA1 留给 SDK。DMA2 的 8、9 留给 SPI，10～15 按 UART 实例成对分配。 */
static const board_uart_config_t board_uart_configs[] = {
    /* 0：JY901S，UART2，TX PA7、RX PA6，使用核心板 P7。 */
    [0] = {
        .instance       = 2U,
        .tx_pin         = { .port = 0U, .pin = 7U },
        .rx_pin         = { .port = 0U, .pin = 6U },
        .rts_pin        = BOARD_PIN_UNUSED,
        .cts_pin        = BOARD_PIN_UNUSED,
        .tx_dma_channel = 13,
        .rx_dma_channel = 12,
        .irq_priority   = 4U,
        .baudrate       = BOARD_UART_BAUD_9600,
        .data_bits      = BOARD_UART_DATA_BITS_8,
        .stop_bits      = BOARD_UART_STOP_BITS_1,
        .parity         = BOARD_UART_PARITY_NONE,
        .flow_control   = BOARD_UART_FLOW_NONE,
        .rx_inverted    = false,
        .idle_chars     = 1U
    },
    /* 1：HOST，UART3，TX PE10、RX PE9，板载 USB 串口。 */
    [1] = {
        .instance       = 3U,
        .tx_pin         = { .port = 4U, .pin = 10U },
        .rx_pin         = { .port = 4U, .pin = 9U },
        .rts_pin        = BOARD_PIN_UNUSED,
        .cts_pin        = BOARD_PIN_UNUSED,
        .tx_dma_channel = 15,
        .rx_dma_channel = 14,
        .irq_priority   = 4U,
        .baudrate       = BOARD_UART_BAUD_115200,
        .data_bits      = BOARD_UART_DATA_BITS_8,
        .stop_bits      = BOARD_UART_STOP_BITS_1,
        .parity         = BOARD_UART_PARITY_NONE,
        .flow_control   = BOARD_UART_FLOW_NONE,
        .rx_inverted    = false,
        .idle_chars     = 1U
    },
    /* 通道 2 留给 SBUS。本板不配置，波特率为 0，驱动会拒绝初始化。 */
    /* 3：REPORT，UART1，TX PF3、RX PF2，与编码器 SPI2 互斥。 */
    [3] = {
        .instance       = 1U,
        .tx_pin         = { .port = 5U, .pin = 3U },
        .rx_pin         = { .port = 5U, .pin = 2U },
        .rts_pin        = BOARD_PIN_UNUSED,
        .cts_pin        = BOARD_PIN_UNUSED,
        .tx_dma_channel = 11,
        .rx_dma_channel = 10,
        .irq_priority   = 4U,
        .baudrate       = BOARD_UART_BAUD_115200,
        .data_bits      = BOARD_UART_DATA_BITS_8,
        .stop_bits      = BOARD_UART_STOP_BITS_1,
        .parity         = BOARD_UART_PARITY_NONE,
        .flow_control   = BOARD_UART_FLOW_NONE,
        .rx_inverted    = false,
        .idle_chars     = 1U
    }
};

#define BOARD_UART_COUNT (sizeof(board_uart_configs) / sizeof(board_uart_configs[0]))

#endif /* BSP_BOARD_ZFEVB_SR5E1E3_UART_CONFIG_H */

/**
 * @file board_uart_config.h
 * @brief S32K396 Empty，176 LQFP，M7_0。端口 A、B、C、D 分别编号 0、1、2、3。
 * @note 表下标为逻辑通道。保留通道 2 供 SBUS 使用，LPUART2 追加到通道 3。
 *       每项的 DMA 编号沿用 Empty 的逻辑通道，实际 eDMA 和 DMAMUX 由移植层映射。
 */
#ifndef BOARD_S32K396_EMPTY_UART_CONFIG_H
#define BOARD_S32K396_EMPTY_UART_CONFIG_H

#include "board_uart.h"

/** @brief 仅在 UART 驱动的硬件绑定源文件中包含此表。 */
static const board_uart_config_t board_uart_configs[] =
{
    /* 逻辑通道 0，LPUART0，TX 为 PTB1，RX 为 PTB0。 */
    {
        .instance       = 0U,
        .tx_pin         = { .port = 1U, .pin = 1U },
        .rx_pin         = { .port = 1U, .pin = 0U },
        .rts_pin        = BOARD_PIN_UNUSED,
        .cts_pin        = BOARD_PIN_UNUSED,
        .tx_dma_channel = 1,
        .rx_dma_channel = 0,
        .irq_priority   = 6U,
        .baudrate       = BOARD_UART_BAUD_9600,
        .data_bits      = BOARD_UART_DATA_BITS_8,
        .stop_bits      = BOARD_UART_STOP_BITS_1,
        .parity         = BOARD_UART_PARITY_NONE,
        .flow_control   = BOARD_UART_FLOW_NONE,
        .rx_inverted    = false,
        .idle_chars     = 1U
    },
    /* 逻辑通道 1，LPUART1，TX 为 PTD1，RX 为 PTD0。 */
    {
        .instance       = 1U,
        .tx_pin         = { .port = 3U, .pin = 1U },
        .rx_pin         = { .port = 3U, .pin = 0U },
        .rts_pin        = BOARD_PIN_UNUSED,
        .cts_pin        = BOARD_PIN_UNUSED,
        .tx_dma_channel = 3,
        .rx_dma_channel = 2,
        .irq_priority   = 6U,
        .baudrate       = BOARD_UART_BAUD_115200,
        .data_bits      = BOARD_UART_DATA_BITS_8,
        .stop_bits      = BOARD_UART_STOP_BITS_1,
        .parity         = BOARD_UART_PARITY_NONE,
        .flow_control   = BOARD_UART_FLOW_NONE,
        .rx_inverted    = false,
        .idle_chars     = 8U
    },
    /* 逻辑通道 2，LPUART3，TX 为 PTC19，RX 为 PTC20。 */
    {
        .instance       = 3U,
        .tx_pin         = { .port = 2U, .pin = 19U },
        .rx_pin         = { .port = 2U, .pin = 20U },
        .rts_pin        = BOARD_PIN_UNUSED,
        .cts_pin        = BOARD_PIN_UNUSED,
        .tx_dma_channel = 7,
        .rx_dma_channel = 6,
        .irq_priority   = 6U,
        .baudrate       = 100000U,
        .data_bits      = BOARD_UART_DATA_BITS_8,
        .stop_bits      = BOARD_UART_STOP_BITS_2,
        .parity         = BOARD_UART_PARITY_EVEN,
        .flow_control   = BOARD_UART_FLOW_NONE,
        .rx_inverted    = true,
        .idle_chars     = 8U
    },
    /* 逻辑通道 3，LPUART2，TX 为 PTD7，RX 为 PTD8。 */
    {
        .instance       = 2U,
        .tx_pin         = { .port = 3U, .pin = 7U },
        .rx_pin         = { .port = 3U, .pin = 8U },
        .rts_pin        = BOARD_PIN_UNUSED,
        .cts_pin        = BOARD_PIN_UNUSED,
        .tx_dma_channel = 5,
        .rx_dma_channel = 4,
        .irq_priority   = 6U,
        .baudrate       = BOARD_UART_BAUD_115200,
        .data_bits      = BOARD_UART_DATA_BITS_8,
        .stop_bits      = BOARD_UART_STOP_BITS_1,
        .parity         = BOARD_UART_PARITY_NONE,
        .flow_control   = BOARD_UART_FLOW_NONE,
        .rx_inverted    = false,
        .idle_chars     = 8U
    }
};

/** @brief 可交给 UART 驱动的逻辑通道数。 */
#define BOARD_UART_COUNT (sizeof(board_uart_configs) / sizeof(board_uart_configs[0]))

#endif /* BOARD_S32K396_EMPTY_UART_CONFIG_H */

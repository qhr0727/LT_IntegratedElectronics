/**
 * @file board_uart_config.h
 * @brief 仅用于主机测试的 Board A 变体。通道 1 使用七位数据和偶校验。
 * @note 引脚和通信参数仅用于演示，使用前需按实际板卡核对。
 */
#ifndef TEST_SEVEN_UART_CONFIG_H
#define TEST_SEVEN_UART_CONFIG_H

#include "board_uart.h"

/**
 * @brief 按逻辑通道号排列的 UART 配置表，下标从 0 开始。
 * @note 调整表项顺序会改变逻辑通道与物理实例的对应关系。
 *       仅在读取此表的驱动源文件中包含本头文件，避免生成多份静态副本。
 */
static const board_uart_config_t board_uart_configs[] =
{
    /* 逻辑通道 0 */
    {
        .instance        = 0U,
        .tx_pin          = { .port = 0U, .pin = 2U },
        .rx_pin          = { .port = 0U, .pin = 3U },
        .rts_pin         = BOARD_PIN_UNUSED,
        .cts_pin         = BOARD_PIN_UNUSED,
        .tx_dma_channel  = 0,
        .rx_dma_channel  = 1,
        .irq_priority    = 6U,

        .baudrate        = BOARD_UART_BAUD_115200,
        .data_bits       = BOARD_UART_DATA_BITS_8,
        .stop_bits       = BOARD_UART_STOP_BITS_1,
        .parity          = BOARD_UART_PARITY_NONE,
        .flow_control    = BOARD_UART_FLOW_NONE,
    },

    /* 逻辑通道 1 */
    {
        .instance        = 2U,
        .tx_pin          = { .port = 1U, .pin = 4U },
        .rx_pin          = { .port = 1U, .pin = 5U },
        .rts_pin         = BOARD_PIN_UNUSED,
        .cts_pin         = BOARD_PIN_UNUSED,
        .tx_dma_channel  = BOARD_DMA_NONE,
        .rx_dma_channel  = BOARD_DMA_NONE,
        .irq_priority    = 6U,

        .baudrate        = BOARD_UART_BAUD_9600,
        .data_bits       = BOARD_UART_DATA_BITS_7,
        .stop_bits       = BOARD_UART_STOP_BITS_1,
        .parity          = BOARD_UART_PARITY_EVEN,
        .flow_control    = BOARD_UART_FLOW_NONE,
    }
};

/** @brief 本板已配置的 UART 逻辑通道数，用于检查表下标是否越界。 */
#define BOARD_UART_COUNT (sizeof(board_uart_configs) / sizeof(board_uart_configs[0]))

#endif /* TEST_SEVEN_UART_CONFIG_H */

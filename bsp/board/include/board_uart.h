/**
 * @file board_uart.h
 * @brief UART 板级资源、默认通信参数和常用波特率。
 */
#ifndef BSP_BOARD_UART_H
#define BSP_BOARD_UART_H

#include <stdbool.h>
#include "board.h"

/**
 * @name 常用 UART 波特率
 * @brief 单位为 Bd。baudrate 也可直接填写目标硬件支持的其他正整数值。
 * @{
 */
#define BOARD_UART_BAUD_1200     1200U
#define BOARD_UART_BAUD_2400     2400U
#define BOARD_UART_BAUD_4800     4800U
#define BOARD_UART_BAUD_9600     9600U
#define BOARD_UART_BAUD_19200    19200U
#define BOARD_UART_BAUD_38400    38400U
#define BOARD_UART_BAUD_57600    57600U
#define BOARD_UART_BAUD_115200   115200U
#define BOARD_UART_BAUD_230400   230400U
#define BOARD_UART_BAUD_460800   460800U
#define BOARD_UART_BAUD_921600   921600U
#define BOARD_UART_BAUD_1000000  1000000U
/** @} */

/** @brief 每个字符的有效数据位数，不含起始位、校验位和停止位。 */
typedef enum
{
    BOARD_UART_DATA_BITS_5 = 5U,   /**< 5 个数据位。 */
    BOARD_UART_DATA_BITS_6 = 6U,   /**< 6 个数据位。 */
    BOARD_UART_DATA_BITS_7 = 7U,   /**< 7 个数据位。 */
    BOARD_UART_DATA_BITS_8 = 8U,   /**< 8 个数据位。 */
    BOARD_UART_DATA_BITS_9 = 9U,   /**< 9 个数据位。 */
} board_uart_data_bits_t;

/** @brief 每个字符的停止位数。 */
typedef enum
{
    BOARD_UART_STOP_BITS_1 = 1U,    /**< 1 个停止位。 */
    BOARD_UART_STOP_BITS_2 = 2U,    /**< 2 个停止位。 */
    BOARD_UART_STOP_BITS_0P5,       /**< 0.5 个停止位。 */
    BOARD_UART_STOP_BITS_1P5,       /**< 1.5 个停止位。 */
} board_uart_stop_bits_t;

/** @brief UART 硬件流控方式，信号方向以本端为准。 */
typedef enum
{
    BOARD_UART_FLOW_NONE = 0,   /**< 不使用硬件流控。 */
    BOARD_UART_FLOW_RTS,        /**< 本端输出 RTS，控制对端发送。 */
    BOARD_UART_FLOW_CTS,        /**< 本端读取 CTS，决定能否发送。 */
    BOARD_UART_FLOW_RTS_CTS,    /**< 同时使用 RTS 和 CTS。 */
} board_uart_flow_control_t;

/** @brief UART 校验方式。 */
typedef enum
{
    BOARD_UART_PARITY_NONE = 0, /**< 无校验位。 */
    BOARD_UART_PARITY_EVEN,     /**< 偶校验。 */
    BOARD_UART_PARITY_ODD,      /**< 奇校验。 */
} board_uart_parity_t;

/**
 * @brief 一个 UART 逻辑通道的硬件资源和默认通信参数。
 * @note 未接线的流控引脚填写 BOARD_PIN_UNUSED。所选流控方式必须有对应的引脚。
 *       发送和接收可单独分配 DMA 通道。
 */
typedef struct
{
    uint16_t instance;                        /**< UART 物理实例号，可与配置表下标不同。 */
    board_pin_t tx_pin;                       /**< 发送引脚。 */
    board_pin_t rx_pin;                       /**< 接收引脚。 */
    board_pin_t rts_pin;                      /**< RTS 输出引脚。 */
    board_pin_t cts_pin;                      /**< CTS 输入引脚。 */
    int16_t tx_dma_channel;                   /**< 发送 DMA 通道号，取非负值或 BOARD_DMA_NONE。 */
    int16_t rx_dma_channel;                   /**< 接收 DMA 通道号，取非负值或 BOARD_DMA_NONE。 */
    uint8_t irq_priority;                     /**< UART 中断优先级，取值范围由目标芯片决定。 */
    uint32_t baudrate;                        /**< 默认波特率，单位 Bd，必须大于 0。 */
    board_uart_data_bits_t data_bits;         /**< 有效数据位数。 */
    board_uart_stop_bits_t stop_bits;         /**< 停止位数。 */
    board_uart_parity_t parity;               /**< 校验方式。 */
    board_uart_flow_control_t flow_control;   /**< 硬件流控方式。 */
    bool rx_inverted;                         /**< 接收电平是否反相，默认使用正常极性。 */
    uint8_t idle_chars;                       /**< 空闲检测阈值，单位为字符时间，0 采用外设默认值。 */
} board_uart_config_t;

#endif /* BSP_BOARD_UART_H */

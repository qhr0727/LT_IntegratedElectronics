/**
 * @file uart_channels.h
 * @brief 应用使用逻辑通道号，物理串口及引脚由 Drivers 按所选板表绑定。
 */
#ifndef APP_UART_CHANNELS_H
#define APP_UART_CHANNELS_H

#include "uart.h"

enum
{
    APP_UART_JY901S = 0U, /**< 姿态传感器。 */
    APP_UART_HOST   = 1U, /**< 主机接口，供电机 CLI 或台架测试使用。 */
    APP_UART_SBUS   = 2U, /**< SBUS 接收机。 */
    APP_UART_REPORT = 3U  /**< 传感器状态上报。 */
};

#endif /* APP_UART_CHANNELS_H */

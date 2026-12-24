/**
 * @file uart_channels.h
 * @brief 应用角色绑定到 s32k396_empty 的逻辑通道。物理资源由 Drivers 从 Board 获取。
 */
#ifndef APP_UART_CHANNELS_H
#define APP_UART_CHANNELS_H

/* 只有任务声明的 DMA 缓冲区和发送池进入这段非缓存 SRAM。 */
#define UART_DMA_STORAGE __attribute__((section(".mcal_bss_no_cacheable")))
#include "uart.h"

enum
{
    APP_UART_JY901S = 0U, /**< 姿态传感器。 */
    APP_UART_HOST   = 1U, /**< LPUART1，板载 USB 串口，默认用于电机 CLI。 */
    APP_UART_SBUS   = 2U, /**< LPUART3，反相接收机。 */
    APP_UART_REPORT = 3U  /**< LPUART2，向电脑上报 JY901S 和 SBUS 状态。 */
};

#endif /* APP_UART_CHANNELS_H */

/**
 * @file uart_rx_internal.h
 * @brief 将 UART 和 DMA 中断统一为本路接收事件。
 */
#ifndef DRIVERS_UART_RX_INTERNAL_H
#define DRIVERS_UART_RX_INTERNAL_H

#include "uart.h"

/** @brief 采集原因。半区和整轮通知均以当前 DMA 位置为准。 */
typedef enum
{
    UART_RX_EVENT_PROGRESS, /**< 循环 DMA 半区或整轮通知。 */
    UART_RX_EVENT_IDLE,     /**< 线路空闲，末次搬运可能尚未完成。 */
    UART_RX_EVENT_READY,    /**< 逐字符接收寄存器可读。 */
    UART_RX_EVENT_ERROR     /**< UART 或 DMA 故障。 */
} UartRx_Event;

/**
 * @brief 在同一次中断内完成采集并向后端发布停收要求。
 * @param[in,out] rx 已注册的接收对象。
 * @param[in] event 已归一化的接收事件。
 * @param[in,out] woken 累计唤醒结果，由最外层回调请求调度。
 */
void UartRx_HandleInterrupt(UartRx_Object *rx, UartRx_Event event, BaseType_t *woken);

#endif /* DRIVERS_UART_RX_INTERNAL_H */

/**
 * @file uart_tx_internal.h
 * @brief 从 UART 中断转交托管发送的终止事件。
 */
#ifndef DRIVERS_UART_TX_INTERNAL_H
#define DRIVERS_UART_TX_INTERNAL_H

#include "uart.h"

/**
 * @brief 只接收当前报文的第一次终止通知。中断不回收报文块。
 * @param[in,out] tx 已注册的发送对象。
 * @param[in] success 最后一个停止位发出时为 true，终止错误时为 false。
 * @param[in,out] woken 本次中断是否唤醒更高优先级任务。
 */
void UartTx_HandleInterrupt(UartTx_Object *tx, bool success, BaseType_t *woken);

#endif /* DRIVERS_UART_TX_INTERNAL_H */

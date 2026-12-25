/**
 * @file uart_tx_internal.h
 * @brief UART TX 模块的 DMA 中断入口。
 */
#ifndef UART_TX_INTERNAL_H
#define UART_TX_INTERNAL_H

#include <stdint.h>

/**
 * @brief 处理发送 DMA 完成或错误中断，唤醒对应的发送任务。
 * @param[in] uartInstance 事件所属的 UART 硬件实例号。
 * @pre 仅在允许调用 FreeRTOS FromISR 接口的 DMA 中断中调用。
 * @note 同一笔传输最多通知一次，发送任务负责检查串口状态和回收发送块。
 */
void UartTx_HandleDmaInterrupt(uint8_t uartInstance);

#endif /* UART_TX_INTERNAL_H */

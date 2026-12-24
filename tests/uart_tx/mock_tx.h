/** @file mock_tx.h
 *  @brief TX 主机测试的 FreeRTOS 和 RTD 边界。
 */
#ifndef UART_TX_MOCK_H
#define UART_TX_MOCK_H

#include "mock_frontend_current.h"

#define pdMS_TO_TICKS(ms) (ms)
#define DMA_IP_CH_ERROR_STATE 4U
#define LPUART_UART_IP_TX_COMPLETE 6U

QueueHandle_t xQueueCreateStatic(UBaseType_t count, UBaseType_t size, uint8_t *data, StaticQueue_t *q);
BaseType_t xQueueReset(QueueHandle_t queue);
BaseType_t xQueueSend(QueueHandle_t queue, const void *item, TickType_t wait);
BaseType_t xQueueSendToFront(QueueHandle_t queue, const void *item, TickType_t wait);
BaseType_t xQueueReceive(QueueHandle_t queue, void *item, TickType_t wait);

void Uart1_TxDma_DmaCallback(void);
void Uart1_TxDma_DmaErrorCallback(void);
void Uart0_TxDma_DmaCallback(void);
void Uart0_TxDma_DmaErrorCallback(void);
void Lpuart_Uart_Ip_SetTxDmaCmd(LPUART_Type *base, boolean enable);
boolean Lpuart_Uart_Ip_GetStatusFlag(const LPUART_Type *base, uint32 flag);
Lpuart_Uart_Ip_StatusType Lpuart_Uart_Ip_AsyncSend(uint8 port, const uint8 *data, uint32 size);
Lpuart_Uart_Ip_StatusType Lpuart_Uart_Ip_GetTransmitStatus(uint8 port, uint32 *remaining);
Lpuart_Uart_Ip_StatusType Lpuart_Uart_Ip_AbortSendingData(uint8 port);

#endif /* UART_TX_MOCK_H */

/**
 * @file uart_rx_frontend.h
 * @brief RX 采集端。中断负责采集和阻断请求，任务负责启动、尾部补查与停稳确认。
 */
#ifndef DRIVERS_UART_RX_FRONTEND_H
#define DRIVERS_UART_RX_FRONTEND_H

#include "uart_hw.h"
#include "uart_rx_internal.h"

/**
 * @brief 绑定接收硬件、字节环和唤醒信号量，必要时独占 DMA 通道。
 * @param[out] front 前端静态对象。
 * @param[in] hardware 已初始化的通道硬件。
 * @param[in,out] ring 已初始化的字节环。
 * @param[out] buffer 独立的循环 DMA 写入区。
 * @param[in] wake 与接收任务共享的二值信号量。
 * @param[in] context 原样传给 DMA 回调的上下文。
 * @return 前端就绪且尚未启动时返回 true。
 */
bool UartRxFrontend_Init(UartRx_Frontend *front, const UartHardware *hardware,
                         struct ring_buf *ring, uint8_t *buffer, SemaphoreHandle_t wake, void *context);

/**
 * @brief 任务创建失败时撤销尚未运行的接收绑定。
 * @param[in,out] front 已完成初始化的前端。
 */
void UartRxFrontend_Release(UartRx_Frontend *front);

/**
 * @brief 由接收任务取得通道互斥量并启动前端。
 * @param[in,out] front 待启动的前端。
 * @return 成功返回 true。失败时已阻断新请求，仍须执行 Stop 确认停稳。
 */
bool UartRxFrontend_Start(UartRx_Frontend *front);

/**
 * @brief 立即撤销发布许可并阻断新的硬件请求，保留在途 DMA 的缓冲区。
 * @param[in,out] front 本路前端。
 * @pre 在同抢占优先级的接收中断或任务临界区内调用，不等待硬件。
 */
void UartRxFrontend_BlockRequests(UartRx_Frontend *front);

/**
 * @brief 接收任务确认硬件停稳，必要时恢复故障通道。
 * @param[in,out] front 已阻断请求的前端。
 * @return 确认硬件不再访问缓冲区并可再次启动时返回 true。
 */
bool UartRxFrontend_Stop(UartRx_Frontend *front);

/**
 * @brief 采集有效的新数据并按需唤醒接收任务，忽略停收后的迟到事件。
 * @param[in,out] front 本路前端。
 * @param[in] event 采集原因。
 * @param[in,out] woken 累计唤醒结果。
 * @return false 表示已阻断接收，分派方须在中断返回前请求后端停收。
 */
bool UartRxFrontend_HandleInterrupt(UartRx_Frontend *front, UartRx_Event event, BaseType_t *woken);

/**
 * @brief 在任务临界区内复查 DMA 尾部进度，硬件仍忙时保留补查请求。
 * @param[in,out] front 本路前端。
 * @return false 表示硬件故障且已阻断接收，后端须转入停收。
 */
bool UartRxFrontend_CheckTail(UartRx_Frontend *front);

#endif /* DRIVERS_UART_RX_FRONTEND_H */

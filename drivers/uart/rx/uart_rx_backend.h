/**
 * @file uart_rx_backend.h
 * @brief 接收任务内部接口。
 */
#ifndef DRIVERS_UART_RX_BACKEND_H
#define DRIVERS_UART_RX_BACKEND_H

#include "uart.h"

/**
 * @brief 绑定接收读端，初始状态为 STOPPED。
 * @param[out] back 后端静态对象。
 * @param[in,out] ring 与前端共享的字节环。
 * @param[in] wake 二值信号量，只用于提示重新检查。
 */
void UartRxBackend_Init(UartRx_Backend *back, struct ring_buf *ring, SemaphoreHandle_t wake);

/**
 * @brief 受理启动请求并唤醒接收任务。
 * @param[in,out] back 本路后端。
 * @return 仅从 STOPPED 转入 STARTING 时返回 true。
 */
bool UartRxBackend_RequestStart(UartRx_Backend *back);

/**
 * @brief 在受理停收的临界区内阻断新请求，无须等待当前解析返回。
 * @param[in,out] back 本路后端。
 * @param[in,out] front 同一通道的采集端。
 * @return 仅从 RUNNING 转入 STOPPING 时返回 true。
 */
bool UartRxBackend_RequestStop(UartRx_Backend *back, UartRx_Frontend *front);

/**
 * @brief 前端已阻断接收，在退出中断前发布故障并唤醒任务。
 * @param[in,out] back 本路后端。
 * @param[in,out] woken 累计是否需要切换到更高优先级任务。
 */
void UartRxBackend_RequestStopFromISR(UartRx_Backend *back, BaseType_t *woken);

/**
 * @brief 在任务上下文中获取启停状态。
 * @param[in] back 本路后端。
 * @return 临界区内取得的状态快照。
 */
UartRx_State UartRxBackend_GetState(const UartRx_Backend *back);

/**
 * @brief 在唯一接收任务中处理一次启停或解析一段数据。
 * @param[in,out] back 本路后端。
 * @param[in,out] front 仅用于控制硬件和复查 IDLE 尾部。
 * @param[in] parse 处理连续字节段的函数。
 * @param[in,out] context 用户解析器上下文。
 */
void UartRxBackend_Process(UartRx_Backend *back, UartRx_Frontend *front,
                           UartRx_ParseFn parse, void *context);

#endif /* DRIVERS_UART_RX_BACKEND_H */

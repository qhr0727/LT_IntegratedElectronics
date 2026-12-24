/**
 * @file uart_registry.h
 * @brief UART 收发注册共用的资源检查。仅在启动调度器之前串行调用。
 */
#ifndef DRIVERS_UART_REGISTRY_H
#define DRIVERS_UART_REGISTRY_H

#include "uart.h"

/**
 * @brief 检查接收对象、任务、信号量、字节环及 DMA 区的有效性和独占性。
 * @param[in] resources 尚未发布的接收资源。
 * @return 所有区间均有效且互不重叠、未被其他方向注册时返回 true。
 */
bool UartRegistry_CheckRx(const UartRx_Resources *resources);

/**
 * @brief 在初始化队列之前检查发送对象、报文池和两条指针队列等静态资源。
 * @param[in] resources 尚未发布的发送资源。
 * @return 所有区间均有效且互不重叠、未被其他方向注册时返回 true。
 */
bool UartRegistry_CheckTx(const UartTx_Resources *resources);

#endif /* DRIVERS_UART_REGISTRY_H */

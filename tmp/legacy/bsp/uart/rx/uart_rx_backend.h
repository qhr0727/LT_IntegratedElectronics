/**
 * @file uart_rx_backend.h
 * @brief 接收后端的异步启停、状态查询和任务处理接口。
 * @details 后端管理环形缓冲区的读端。启停时使用调用方传入的前端对象，
 *          不保存前端指针。任务、信号量和解析器由上层管理。
 */
#ifndef UART_RX_BACKEND_H
#define UART_RX_BACKEND_H

#include "uart.h"

#ifdef __cplusplus
extern "C"
{
#endif

/**
 * @brief 将已检查的配置绑定到后端，初始状态为 STOPPED。
 * @param[out] self 调用者提供的后端存储。
 * @param[in] ring 前端写入的环形缓冲区。
 * @param[in] wake 前后端共享的二值信号量。
 * @pre 调度器启动前每路调用一次，参数和资源已由 UartRx_Init 检查。
 * @note 仅保存环形缓冲区指针和信号量句柄，与前端共享这两项资源。
 */
void UartRxBackend_Init(UartRxBackend *self, struct ring_buf *ring, SemaphoreHandle_t wake);

/**
 * @brief 将接收状态从 STOPPED 改为 STARTING，并唤醒接收任务。
 * @param[in,out] self 已初始化的后端。
 * @return 受理启动请求时返回 true，当前状态不允许启动时返回 false。
 * @note 可在调度器启动前或任务上下文调用。接收任务完成硬件启动后，状态才变为 RUNNING。
 */
bool UartRxBackend_RequestStart(UartRxBackend *self);

/**
 * @brief 将接收状态从 RUNNING 改为 STOPPING，阻断新请求并唤醒接收任务。
 * @param[in,out] self 已初始化的后端。
 * @param[in,out] frontend 同一路串口的前端。
 * @return 受理停止请求时返回 true，当前状态不允许停止时返回 false。
 * @note 可在任务或解析回调中调用。此处不等待 DMA 或解析结束。
 *       接收任务处理完已选定的数据段后，确认硬件停止并丢弃剩余字节，保留解析器状态。
 */
bool UartRxBackend_RequestStop(UartRxBackend *self, UartRxFrontend *frontend);

/**
 * @brief 将启动中或运行中的接收对象转入 STOPPING。
 * @param[in,out] self 本路接收后端。
 * @pre 前端已阻断接收并通知接收任务，由中断分派入口在同一次中断中调用。
 * @note 这里只更新状态。后续停收操作由接收任务完成。
 */
void UartRxBackend_RequestStopFromISR(UartRxBackend *self);

/**
 * @brief 读取异步启停状态的快照。
 * @param[in] self 已初始化的后端。
 * @return 当前接收状态。
 * @note 任务上下文使用，读取与请求状态转换通过短临界区互斥。
 */
UartRx_State UartRxBackend_GetState(const UartRxBackend *self);

/**
 * @brief 处理一次启停请求，或向解析器提供一个连续数据段。
 * @param[in,out] self 本路接收后端。
 * @param[in,out] frontend 本路接收前端，用于执行启停操作。
 * @param[in] parse 同步处理整段数据的解析函数，必须有效。
 * @param[in,out] parserContext 上层解析器上下文，允许为 NULL。
 * @pre 每路只有一个任务调用，不得并发或递归调用。
 * @details 仅在没有待处理的请求和数据时等待信号量。唤醒后重新检查状态和可读字节数。
 *          解析回调在临界区外执行，返回后才释放本段空间。若此时已收到停止请求，
 *          则继续完成停收。
 * @note 连续数据段的边界由环形缓冲区决定。若数据跨越缓冲区末尾，
 *       任务须再次调用本接口处理下一段。
 */
void UartRxBackend_Process(UartRxBackend *self, UartRxFrontend *frontend,
                           UartRx_ParseFn parse, void *parserContext);

#ifdef __cplusplus
}
#endif

#endif /* UART_RX_BACKEND_H */

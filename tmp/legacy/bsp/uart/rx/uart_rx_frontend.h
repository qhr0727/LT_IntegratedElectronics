/**
 * @file uart_rx_frontend.h
 * @brief 接收前端的硬件控制和中断处理接口。
 * @details 前端维护本路 UART 和 DMA 状态，向环形缓冲区写入数据并通知接收任务。
 *          前端不持有后端对象，也不调用协议解析器。
 */
#ifndef UART_RX_FRONTEND_H
#define UART_RX_FRONTEND_H

#include "uart.h"

#ifdef __cplusplus
extern "C"
{
#endif

/** @brief 接收前端处理的中断事件。DMA 半程和整轮中断共用同一进度事件。 */
typedef enum
{
    UART_RX_FRONTEND_DMA_PROGRESS = 0, /**< DMA 到达半程或完成一轮传输。 */
    UART_RX_FRONTEND_IDLE,             /**< RTD 检测到接收空闲并结束本次接收。 */
    UART_RX_FRONTEND_RX_ERROR          /**< UART 或接收 DMA 报告错误。 */
} UartRxFrontend_Event;

/** @brief 中断处理结果。仅在接收无法继续时请求后端收尾。 */
typedef enum
{
    UART_RX_FRONTEND_HANDLED,
    UART_RX_FRONTEND_STOP_REQUIRED
} UartRxFrontend_Result;

/**
 * @brief 绑定本路硬件、接收环形缓冲区和唤醒信号量。
 * @param[out] self 本路接收前端。
 * @param[in] uartInstance 本路 UART 硬件实例号。
 * @param[in] ring 本路独占的接收环形缓冲区。
 * @param[in] wake 由 UartRx_Init 创建并与后端共享的二值信号量。
 * @pre 在 RTD 初始化后、调度器启动前调用。环形缓冲区须已初始化。
 * @return 实例已接入硬件表且配置为 DMA 模式时返回 true，否则返回 false。
 */
bool UartRxFrontend_Init(UartRxFrontend *self, uint8_t uartInstance,
                         struct ring_buf *ring, SemaphoreHandle_t wake);

/**
 * @brief 完成循环 DMA 接收准备并启动接收。
 * @param[in,out] self 已初始化且停稳的前端。
 * @pre 由接收任务调用，调用时不持有外层临界区。
 * @return 启动成功时返回 true。失败时返回 false，调用方须转入停收流程。
 * @note 等待 DMA 停止后再进入临界区，配置循环传输并重新允许硬件请求。
 */
bool UartRxFrontend_Start(UartRxFrontend *self);

/**
 * @brief 立即关闭接收许可并阻断新请求，阻止 IDLE 再次启动接收。
 * @param[in,out] self 已初始化的前端。
 * @pre 任务调用时须持有临界区。接收 ISR 调用时由同级中断保证互斥。
 * @note 本接口不等待正在进行的 DMA 传输，接收任务随后调用 UartRxFrontend_Stop 完成停收。
 */
void UartRxFrontend_BlockRequests(UartRxFrontend *self);

/**
 * @brief 终止 RTD 接收并重置 DMA 采集位置。
 * @param[in,out] self 已阻断新请求的接收前端。
 * @pre 由接收任务调用，调用时不持有外层临界区。
 * @return 确认接收器和 DMA 均已停止时返回 true，否则返回 false，后续由接收任务重试。
 * @note 未采集的 DMA 数据直接丢弃。后端仅在本接口返回 true 后清空环形缓冲区。
 */
bool UartRxFrontend_Stop(UartRxFrontend *self);

/**
 * @brief 在中断中处理接收进度、空闲或错误事件，按需唤醒接收任务。
 * @param[in,out] self 事件所属前端，由内部事件入口选定。
 * @param[in] event DMA 进度、IDLE 或接收错误。
 * @param[in,out] taskWoken 本次 ISR 的唤醒标志，入口初始化为 pdFALSE。
 * @retval UART_RX_FRONTEND_HANDLED 无需后端停收。
 * @retval UART_RX_FRONTEND_STOP_REQUIRED 已阻断接收，分派入口须在中断退出前更新后端状态。
 * @pre 单核 ISR 上下文。各路 UART 和 RX DMA 中断须使用相同的抢占优先级，
 *      且允许调用 FreeRTOS FromISR API。更高优先级中断不得操作接收对象或其硬件。
 * @details DMA 进度中断与 IDLE 中断共用采集位置。IDLE 路径先确认 DMA 已停止，
 *          再复制剩余字节、通知任务并重新启动接收。已撤销接收许可时忽略该事件。
 * @note IDLE 重启在中断内完成，不能调用仅限任务上下文的启动接口。
 */
UartRxFrontend_Result UartRxFrontend_HandleInterrupt(UartRxFrontend *self,
    UartRxFrontend_Event event, BaseType_t *taskWoken);

/**
 * @brief 按硬件实例号分派 UART 和 DMA 回调上报的接收事件。
 * @param[in] uartInstance 事件所属的 UART 硬件实例号。
 * @param[in] event DMA 进度、IDLE 或接收错误。
 * @pre 仅在中断上下文调用。
 * @note 未注册实例的事件直接忽略。前端要求停收时，先更新后端状态，再请求任务调度。
 */
void UartRx_HandleInterrupt(uint8_t uartInstance, UartRxFrontend_Event event);

#ifdef __cplusplus
}
#endif

#endif /* UART_RX_FRONTEND_H */

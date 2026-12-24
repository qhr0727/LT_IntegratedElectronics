/** @file can_callbacks.h
 *  @brief 与 CT 生成声明一致的 RTD 回调，仅供硬件适配和中断实现使用。
 */
#ifndef BSP_CAN_CALLBACKS_H
#define BSP_CAN_CALLBACKS_H

#include "FlexCAN_Ip.h"

/**
 * @brief CT 的收发与 FIFO 事件回调，由 FlexCAN0_1_IRQn 对应的 RTD 处理函数调用。
 * @param[in] instance 硬件通道号。
 * @param[in] eventType 发送完成、增强 FIFO 接收完成或 FIFO 状态事件。
 * @param[in] buffIdx TX 事件为邮箱编号，增强 FIFO 事件为专用标识。
 * @param[in] state 本次回调所属的 RTD 状态对象。
 */
void Can_EventCallback(uint8 instance, Flexcan_Ip_EventType eventType,
                       uint32 buffIdx, const Flexcan_Ip_StateType *state);
/**
 * @brief CT 的控制器错误回调，记录异常并跟踪 Bus Off。
 * @param[in] instance 硬件通道号。
 * @param[in] eventType 控制器上报的错误类型。
 * @param[in] errorStatus RTD 传入的原始错误状态，不能按 MB 编号解释。
 * @param[in] state 本次回调所属的 RTD 状态对象。
 */
void Can_ErrorCallback(uint8 instance, Flexcan_Ip_EventType eventType,
                       uint32 errorStatus, const Flexcan_Ip_StateType *state);

#endif /* BSP_CAN_CALLBACKS_H */

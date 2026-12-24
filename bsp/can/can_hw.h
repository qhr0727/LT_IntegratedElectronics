/** @file can_hw.h
 *  @brief CAN0 和 RTD 之间的适配接口。
 */
#ifndef BSP_CAN_HW_H
#define BSP_CAN_HW_H

#include "can.h"

/**
 * @brief 按 CT 配置初始化 CAN0，并在 Freeze 模式装载协议层的扩展 ID 过滤表。
 * @param[in] config 由 Can_Init 提供的总线配置。
 * @return 成功返回 CAN_OK，规则无效返回 CAN_INVALID_PARAM，底层或 CT 配置异常返回 CAN_ERROR。
 */
Can_Status CanHw_Init(const Can_Config *config);
/**
 * @brief 由公共分发任务在全部 APP 注册完成后启动收发。
 * @return 首帧接收请求已挂接且控制器成功启动时返回 true。
 */
bool CanHw_Start(void);
/**
 * @brief 屏蔽 CAN0 中断并请求 RTD 关闭控制器。
 * @return 成功关闭返回 true，失败时上层须保留资源以便重试。
 */
bool CanHw_Deinit(void);
/**
 * @brief 首次启动或每帧完成后，向 RTD 提交静态接收缓冲。
 * @return 该缓冲已经处于中断接收状态时返回 true。
 */
bool CanHw_ArmRx(void);
/**
 * @brief 在重挂前复制当前帧，隔离 RTD 的可复用缓冲。
 * @param[out] frame 经典 CAN 数据帧副本。
 * @return 帧格式和长度有效时返回 true。
 */
bool CanHw_Decode(Can_Frame *frame);
/**
 * @brief 实时查询控制器的故障状态。
 * @return 硬件仍处于 Bus Off 时返回 true。
 */
bool CanHw_IsBusOff(void);
/**
 * @brief 确认 RTD 是否已经释放一个发送邮箱。
 * @param[in] mb 本实例的物理发送邮箱编号。
 * @return RTD 报告 IDLE 时返回 true。
 */
bool CanHw_TxIdle(uint8_t mb);
/**
 * @brief 同步写入硬件邮箱，异步等待发送完成事件。
 * @param[in] mb 发送方独占的邮箱编号。
 * @param[in] frame 已校验的经典 CAN 帧。
 * @param[out] owned 为 true 时必须保留邮箱的在途标记，即使发送调用报错也不能直接归还。
 * @return CAN_OK、CAN_BUSY 或 CAN_ERROR，表示本次提交的结果。
 */
Can_Status CanHw_Send(uint8_t mb, const Can_Frame *frame, bool *owned);

#endif /* BSP_CAN_HW_H */

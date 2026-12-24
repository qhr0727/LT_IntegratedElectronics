/** @file can_lab.h
 *  @brief CAN0 接收实验。三个 APP 独立注册，只观测报文，不控制实际设备。
 */
#ifndef CAN_LAB_H
#define CAN_LAB_H

#include "project_config.h"
#include "FreeRTOS.h"

#if (CONFIG_CAN_LAB_ENABLE == 1)
/**
 * @brief 调度前订阅电机命令 0x10 和公共状态 0x11，创建独立读取任务。
 * @return 订阅和任务创建均成功时返回 pdPASS，否则返回 pdFAIL。
 */
BaseType_t MotorCan_Init(void);
/**
 * @brief 调度前订阅电池命令 0x20 和公共状态 0x11，创建独立读取任务。
 * @return 订阅和任务创建均成功时返回 pdPASS，否则返回 pdFAIL。
 */
BaseType_t BmsCan_Init(void);
/**
 * @brief 调度前订阅全部通过硬件过滤的报文，创建独立读取任务。
 * @return 订阅和任务创建均成功时返回 pdPASS，否则返回 pdFAIL。
 */
BaseType_t DebugCan_Init(void);
/**
 * @brief 请求三个示例任务从读取循环退出。此调用立即返回。
 * @note 应由系统任务随后尝试 Can_Deinit，仍有活动读写时需等待其结束。
 */
void CanLab_RequestStop(void);
#endif

#endif /* CAN_LAB_H */

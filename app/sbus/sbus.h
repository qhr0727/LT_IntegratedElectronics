/** @file sbus.h
 *  @brief PTC20 / LPUART3 的 SBUS 通道接收。
 */
#ifndef APP_SBUS_H
#define APP_SBUS_H

#include "sbus_types.h"
#include "FreeRTOS.h"

typedef enum
{
    SBUS_WAITING,     /**< 启动或重启后还没有完整帧。 */
    SBUS_READY,
    SBUS_FRAME_LOST,
    SBUS_FAILSAFE,
    SBUS_TIMEOUT
} SbusStatus;

/** @brief 调度器启动前注册 UART3 接收并创建控制任务，每次上电调用一次。 */
BaseType_t Sbus_Init(void);

/** @brief 复制最近通道并按 50 ms 帧龄和标志判断状态。仅 READY 可作为控制输入。 */
SbusStatus Sbus_GetSnapshot(SbusFrame *out);

/**
 * @brief 复制最近通道帧，maxAge 为允许的最大帧龄，单位 tick。
 * @return 未收到、过期、丢帧或失控时返回 false。此时副本仅供诊断。
 */
bool Sbus_Read(SbusFrame *out, TickType_t maxAge);

#endif /* APP_SBUS_H */

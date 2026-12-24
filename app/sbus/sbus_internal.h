/**
 * @file sbus_internal.h
 * @brief SBUS 接收任务和控制任务共享的内部接口。
 */
#ifndef APP_SBUS_INTERNAL_H
#define APP_SBUS_INTERNAL_H

#include "sbus.h"
#include "sbus_protocol.h"
#include "task.h"
#include <stddef.h>

/** @brief RX 独占解码器，完整帧与接收时刻在同一临界区内发布。 */
typedef struct
{
    SbusDecoder decoder;
    SbusFrame latest;
    TaskHandle_t control;
    TickType_t receivedAt;
    SbusStatus status; /**< 完整帧更新链路标志，控制任务在超时后将状态锁定至下一帧。 */
} SbusRxContext;

/** @brief 消费当前连续字节段，context 指向本路 SbusRxContext。 */
void Sbus_Parse(void *context, const uint8_t *data, size_t size);

/** @brief 停收后丢弃半帧，并使旧通道失效。 */
void Sbus_ResetParser(SbusRxContext *rx);

#endif /* APP_SBUS_INTERNAL_H */

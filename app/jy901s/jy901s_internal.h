/**
 * @file jy901s_internal.h
 * @brief JY901S 接收任务和控制任务共享的内部接口。
 */
#ifndef APP_JY901S_INTERNAL_H
#define APP_JY901S_INTERNAL_H

#include "jy901s.h"
#include "jy901s_protocol.h"
#include "task.h"
#include <stddef.h>

/** @brief RX 独占解码器。帧数据及对应时刻在同一临界区内发布。 */
typedef struct
{
    Jy901sDecoder decoder;
    Jy901sData latest;
    TaskHandle_t control;
    TickType_t angleAt;
    bool angleExpired; /**< 超时后保持失效，直到新的角度帧到达。 */
    TickType_t gyroAt;
    bool gyroExpired;
    TickType_t replyAt;
} Jy901sRxContext;

/** @brief 消费当前连续字节段，context 指向本路 Jy901sRxContext。 */
void Jy901s_Parse(void *context, const uint8_t *data, size_t size);

/** @brief 停收后撤销旧数据有效位并丢弃半帧，保留累计帧数。 */
void Jy901s_ResetParser(Jy901sRxContext *rx);

#endif /* APP_JY901S_INTERNAL_H */

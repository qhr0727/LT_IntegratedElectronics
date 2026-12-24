/**
 * @file sbus_types.h
 * @brief SBUS 通道数据与接收机状态标志。
 */
#ifndef SBUS_TYPES_H
#define SBUS_TYPES_H

#include <stdbool.h>
#include <stdint.h>

#define SBUS_CHANNEL_COUNT (16U)

typedef struct
{
    uint16_t channels[SBUS_CHANNEL_COUNT]; /**< CH1~16 的原始 11 位值，范围 0~2047。 */
    bool ch17;
    bool ch18;
    bool frameLost; /**< 接收机报告无线链路丢帧。 */
    bool failsafe;  /**< 接收机已进入失控保护。 */
} SbusFrame;

#endif /* SBUS_TYPES_H */

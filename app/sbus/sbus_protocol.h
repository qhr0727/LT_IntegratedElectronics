/**
 * @file sbus_protocol.h
 * @brief SBUS 通道帧的逐字节解码，输入是 UART 已完成反相和奇偶校验后的数据。
 */
#ifndef SBUS_PROTOCOL_H
#define SBUS_PROTOCOL_H

#include "sbus_types.h"

#define SBUS_FRAME_SIZE (25U)

typedef struct
{
    uint8_t bytes[SBUS_FRAME_SIZE];
    uint8_t used;        /**< 跨回调保存的候选帧长度，停收再启动时可清零重新同步。 */
    uint32_t rejected;   /**< 格式不符的候选帧数，不等于无线链路丢帧数。 */
} SbusDecoder;

/**
 * @brief 向零初始化的解析器逐字节送入数据，完整帧才更新 frame 并返回 true。
 * @note SBUS 无帧校验和。格式正确的帧也可能带失控标志，使用前还需检查标志和时效。
 */
bool Sbus_Decode(SbusDecoder *decoder, uint8_t value, SbusFrame *frame);

#endif /* SBUS_PROTOCOL_H */

/**
 * @file jy901s_protocol.h
 * @brief JY901S 的 WIT 标准串口协议。收发状态和调度由调用方管理。
 */
#ifndef JY901S_PROTOCOL_H
#define JY901S_PROTOCOL_H

#include <stdbool.h>

#include "jy901s_types.h"

#define JY901S_FRAME_SIZE     (11U)
#define JY901S_COMMAND_SIZE   (5U)

typedef struct
{
    uint8_t bytes[JY901S_FRAME_SIZE];
    uint32_t used;
    uint32_t rejected;    /**< 帧类型或校验不合法的候选帧数。 */
} Jy901sDecoder;

/**
 * @brief 逐字节解码。decoder 和 data 首次使用前清零，跨接收回调保留。
 * @return 仅在校验通过且成功更新 data 时返回 true。
 */
bool Jy901s_Decode(Jy901sDecoder *decoder, uint8_t value, Jy901sData *data);

/**
 * @brief 组装一条五字节指令，不隐式解锁、保存或发送。
 * @note 读寄存器时 reg 为 JY901S_REG_READ，value 为起始地址。
 *       写设置前须先发解锁指令，需持久化时再发保存指令。
 */
void Jy901s_Encode(uint8_t command[JY901S_COMMAND_SIZE], uint8_t reg, uint16_t value);

#endif /* JY901S_PROTOCOL_H */

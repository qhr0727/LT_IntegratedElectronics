/**
 * @file sbus_protocol.c
 * @brief 解析 SBUS 和 S.BUS2 通道帧，不处理遥测时隙。
 */
#include "sbus_protocol.h"

#include <string.h>

#define SBUS_HEADER (0x0FU)

static void Unpack(const uint8_t *bytes, SbusFrame *frame)
{
    const uint8_t flags = bytes[23];
    uint32_t pending = 0U;
    uint32_t count = 0U;
    uint32_t pos = 1U;
    uint32_t i;

    /* 22 个数据字节从最低位开始连续排列，取完 11 位后余位归下一通道。 */
    for (i = 0U; i < SBUS_CHANNEL_COUNT; ++i)
    {
        while (count < 11U)
        {
            pending |= (uint32_t)bytes[pos++] << count;
            count += 8U;
        }
        frame->channels[i] = (uint16_t)(pending & 0x7FFU);
        pending >>= 11U;
        count -= 11U;
    }
    frame->ch17 = (flags & 0x01U) != 0U;
    frame->ch18 = (flags & 0x02U) != 0U;
    frame->frameLost = (flags & 0x04U) != 0U;
    frame->failsafe = (flags & 0x08U) != 0U;
}

bool Sbus_Decode(SbusDecoder *decoder, uint8_t value, SbusFrame *frame)
{
    uint8_t *bytes = decoder->bytes;
    uint8_t i;

    if ((decoder->used == 0U) && (value != SBUS_HEADER))
    {
        return false;
    }
    bytes[decoder->used++] = value;
    if (decoder->used < SBUS_FRAME_SIZE)
    {
        return false;
    }

    /* 标志高四位保留。普通尾字节为 00，S.BUS2 用位 4~5 选择 04/14/24/34。 */
    if (((bytes[23] & 0xF0U) == 0U) &&
        ((value == 0U) || ((value & 0xCFU) == 0x04U)))
    {
        Unpack(bytes, frame);
        decoder->used = 0U;
        return true;
    }

    /* 数据区也可能出现 0F，只有候选帧无效时才从下一个 0F 继续。 */
    ++decoder->rejected;
    for (i = 1U; i < SBUS_FRAME_SIZE; ++i)
    {
        if (bytes[i] == SBUS_HEADER)
        {
            decoder->used = (uint8_t)(SBUS_FRAME_SIZE - i);
            (void)memmove(bytes, bytes + i, decoder->used);
            return false;
        }
    }
    decoder->used = 0U;
    return false;
}

/**
 * @file uart_lab_protocol.c
 * @brief UART1 实验协议，与 RTD、任务调度和 UART 驱动无关。
 */
#include "uart_lab_protocol.h"

#include "project_config.h"

#if (APP_TEST_ENABLE == 1)
#include <string.h>

typedef char LabCommandSizeCheck[(sizeof(LabCommand) == 32U) ? 1 : -1];
typedef char LabReplySizeCheck[(sizeof(LabReply) == 80U) ? 1 : -1];

uint8_t Lab_Byte(uint32_t seed, uint32_t pattern, uint32_t index)
{
    uint32_t value = seed + index;

    switch (pattern)
    {
        case LAB_PATTERN_ZERO: return 0U;
        case LAB_PATTERN_FF: return 0xFFU;
        case LAB_PATTERN_55_AA: return (index & 1U) ? 0xAAU : 0x55U;
        case LAB_PATTERN_INCREMENT: return (uint8_t)index;
        case LAB_PATTERN_WALKING_ONE: return (uint8_t)(1U << (index & 7U));
        case LAB_PATTERN_WALKING_ZERO: return (uint8_t)~(1U << (index & 7U));
        default:
            /* 直接由序号计算，丢一个字节后无需推进额外的随机数状态。 */
            value ^= value >> 16U;
            value *= 0x7FEB352DU;
            value ^= value >> 15U;
            value *= 0x846CA68BU;
            return (uint8_t)(value ^ (value >> 16U));
    }
}

uint32_t Lab_Crc(uint32_t previous, const uint8_t *data, uint32_t size)
{
    uint32_t crc = ~previous;
    uint32_t bit;

    while (size-- != 0U)
    {
        crc ^= *data++;
        for (bit = 0U; bit < 8U; ++bit)
        {
            crc = (crc >> 1U) ^ ((crc & 1U) ? 0xEDB88320U : 0U);
        }
    }
    return ~crc;
}

static bool Lab_Valid(const LabCommand *cmd)
{
#if defined(CONFIG_CAN_LAB_ENABLE) && (CONFIG_CAN_LAB_ENABLE == 1)
    if (cmd->mode == LAB_CAN)
    {
        /* 限制单次执行长度。拒绝不完整的双生产者任务和无法填满队列的慢读用例。 */
        if ((cmd->pattern >= LAB_PATTERN_COUNT) || (cmd->param >= LAB_CAN_LIMIT) ||
            (cmd->size > LAB_CAN_MAX_FRAMES))
        {
            return false;
        }
        switch (cmd->param)
        {
            case LAB_CAN_STATUS: return cmd->size == 0U;
            case LAB_CAN_DIAG:
                return (cmd->size == 0U) && (cmd->seed == 0U) && (cmd->pattern == 0U);
            case LAB_CAN_SINGLE: return cmd->size == 1U;
            case LAB_CAN_ROUTE: return (cmd->size >= 6U) && ((cmd->size % 6U) == 0U);
            case LAB_CAN_DLC: return (cmd->size >= 10U) && ((cmd->size % 10U) == 0U);
            case LAB_CAN_DUAL: return (cmd->size >= 2U) && ((cmd->size & 1U) == 0U);
            case LAB_CAN_SLOW: return cmd->size > 32U;
            case LAB_CAN_WIRE:
            case LAB_CAN_FIFO:
                /* 外部回包只接受带种子的明确请求，旧多邮箱命令 11 不得落入内部回环。 */
                return (cmd->size != 0U) && (cmd->seed != 0U) && (cmd->pattern == 0U);
            case LAB_CAN_BURST:
            case LAB_CAN_PAUSE:
            case LAB_CAN_OVERLAP:
                return cmd->size != 0U;
            default: return false;
        }
    }
#endif
    if ((cmd->mode > LAB_TX_WAIT) || (cmd->size > 1048576U) ||
        (cmd->pattern >= LAB_PATTERN_COUNT))
    {
        return false;
    }
    if (cmd->mode == LAB_MULTI)
    {
        return (cmd->param > 0U) && (cmd->param <= 4096U);
    }
    if ((cmd->mode == LAB_RESTART) && ((cmd->size == 0U) || (cmd->size > 1000U)))
    {
        return false;
    }
    return cmd->param <= 256U;
}

bool Lab_Decode(LabDecoder *decoder, uint8_t value, LabCommand *command)
{
    const uint32_t magic = LAB_COMMAND_MAGIC;
    uint8_t *bytes = decoder->bytes;

    decoder->bytes[decoder->used++] = value;
    while (decoder->used != 0U)
    {
        uint32_t prefix = (decoder->used < sizeof(magic)) ? decoder->used : sizeof(magic);

        if (memcmp(bytes, &magic, prefix) == 0)
        {
            if (decoder->used < sizeof(*command))
            {
                return false;
            }
            (void)memcpy(command, bytes, sizeof(*command));
            if ((command->crc == Lab_Crc(0U, bytes, sizeof(*command) - 4U)) &&
                Lab_Valid(command))
            {
                decoder->used = 0U;
                return true;
            }
            ++decoder->rejected;
        }
        --decoder->used;
        (void)memmove(bytes, &bytes[1], decoder->used);
    }
    return false;
}

void Lab_Check(LabStream *stream, const uint8_t *data, uint32_t size)
{
    uint32_t i;

    ++stream->calls;
    if (size > stream->maxChunk)
    {
        stream->maxChunk = size;
    }
    stream->crc = Lab_Crc(stream->crc, data, size);
    for (i = 0U; i < size; ++i)
    {
        if (data[i] != Lab_Byte(stream->seed, stream->pattern, stream->count))
        {
            if (stream->mismatches == 0U)
            {
                stream->first = stream->count;
            }
            ++stream->mismatches;
        }
        ++stream->count;
    }
}
#endif /* APP_TEST_ENABLE == 1 */

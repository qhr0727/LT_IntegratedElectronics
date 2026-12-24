/**
 * @file jy901s_protocol.c
 * @brief WIT 标准串口协议，参见 https://wit-motion.yuque.com/wumwnr/ltst03/vl3tpy
 */
#include "jy901s_protocol.h"

#include <string.h>

#define JY901S_HEADER (0x55U)

/** @brief 小端合成，不依赖 CPU 字节序或非对齐访问。 */
static uint16_t ReadWord(const uint8_t *bytes)
{
    return (uint16_t)(bytes[0] | ((uint16_t)bytes[1] << 8U));
}

static int16_t ReadSigned(const uint8_t *bytes)
{
    int32_t word = ReadWord(bytes);

    return (int16_t)((word >= 32768) ? (word - 65536) : word);
}

static void ReadVector(float *result, const uint8_t *payload, uint32_t count, float scale)
{
    uint32_t i;

    for (i = 0U; i < count; ++i)
    {
        result[i] = (float)ReadSigned(&payload[2U * i]) * scale;
    }
}

static bool UpdateData(uint8_t type, const uint8_t *payload, Jy901sData *data)
{
    uint32_t i;

    switch (type)
    {
        case JY901S_TYPE_ACCEL:
            ReadVector(data->accelG, payload, 3U, 16.0F / 32768.0F);
            data->temperatureC = (float)ReadSigned(&payload[6]) / 100.0F;
            break;
        case JY901S_TYPE_GYRO:
            ReadVector(data->gyroDps, payload, 3U, 2000.0F / 32768.0F);
            break;
        case JY901S_TYPE_ANGLE:
            ReadVector(data->angleDeg, payload, 3U, 180.0F / 32768.0F);
            data->version = ReadWord(&payload[6]);
            break;
        case JY901S_TYPE_MAGNETIC:
            for (i = 0U; i < 3U; ++i)
            {
                data->magnetic[i] = ReadSigned(&payload[2U * i]);
            }
            data->temperatureC = (float)ReadSigned(&payload[6]) / 100.0F;
            break;
        case JY901S_TYPE_QUATERNION:
            ReadVector(data->quaternion, payload, 4U, 1.0F / 32768.0F);
            break;
        case JY901S_TYPE_REGISTERS:
            for (i = 0U; i < 4U; ++i)
            {
                data->registers[i] = ReadWord(&payload[2U * i]);
            }
            ++data->registerFrames;
            break;
        default:
            /* 片上时间等帧也可以由模块定时输出，校验通过后整帧跳过。 */
            return false;
    }
    data->lastType = type;
    data->validMask |= JY901S_MASK(type);
    ++data->frames;
    return true;
}

bool Jy901s_Decode(Jy901sDecoder *decoder, uint8_t value, Jy901sData *data)
{
    uint8_t *bytes = decoder->bytes;
    uint32_t i;
    uint32_t sum = 0U;

    if ((decoder->used == 0U) && (value != JY901S_HEADER))
    {
        return false;
    }
    bytes[decoder->used++] = value;
    if (decoder->used < JY901S_FRAME_SIZE)
    {
        return false;
    }

    for (i = 0U; i < JY901S_FRAME_SIZE - 1U; ++i)
    {
        sum += bytes[i];
    }
    if (((bytes[1] & 0xF0U) == 0x50U) && ((uint8_t)sum == bytes[JY901S_FRAME_SIZE - 1U]))
    {
        decoder->used = 0U;
        return UpdateData(bytes[1], &bytes[2], data);
    }

    /* 载荷也可能包含 0x55。仅在校验失败后回退，保留下一个候选帧头及其后缀。 */
    ++decoder->rejected;
    for (i = 1U; i < JY901S_FRAME_SIZE; ++i)
    {
        if (bytes[i] == JY901S_HEADER)
        {
            break;
        }
    }
    decoder->used = JY901S_FRAME_SIZE - i;
    if (decoder->used != 0U)
    {
        (void)memmove(bytes, &bytes[i], decoder->used);
    }
    return false;
}

void Jy901s_Encode(uint8_t command[JY901S_COMMAND_SIZE], uint8_t reg, uint16_t value)
{
    command[0] = 0xFFU;
    command[1] = 0xAAU;
    command[2] = reg;
    command[3] = (uint8_t)value;
    command[4] = (uint8_t)(value >> 8U);
}

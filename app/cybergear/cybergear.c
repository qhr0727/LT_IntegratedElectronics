/**
 * @file cybergear.c
 * @brief CyberGear 扩展帧编解码及非阻塞收发接口。无全局电机状态和串口依赖。
 */
#include "cybergear.h"

#include <float.h>
#include <math.h>
#include <string.h>

/* 类型 1 和类型 2 的 16 位角度采用厂家示例的量程，已用本机反馈与 mechPos 比对。
 * 类型 17/18 的 mechPos、loc_ref 是多圈浮点值，不经过这个换算。 */
#define CG_ANGLE_LIMIT_RAD (12.5F)
#define CG_UID_DST 0xFEU

BUILD_ASSERT(sizeof(float) == 4U && FLT_RADIX == 2 && FLT_MANT_DIG == 24 && FLT_MAX_EXP == 128,
             "CyberGear needs IEEE 754 binary32");

/* 类型 17/18 使用 0x70xx 索引。环路增益上限取自手册设备参数表 0x2012～0x2016。 */
static const CyberGear_Parameter s_parameters[] = {
    {CG_RUN_MODE,      "run_mode",      CG_U8,  true,    0.0F, 3.0F},
    {CG_IQ_REF,        "iq_ref",        CG_F32, true,  -23.0F, 23.0F},
    {CG_SPD_REF,       "spd_ref",       CG_F32, true,  -30.0F, 30.0F},
    {CG_LIMIT_TORQUE,  "limit_torque",  CG_F32, true,    0.0F, 12.0F},
    {CG_CUR_KP,        "cur_kp",        CG_F32, true,    0.0F, 200.0F},
    {CG_CUR_KI,        "cur_ki",        CG_F32, true,    0.0F, 200.0F},
    {CG_CUR_FILT_GAIN, "cur_filt_gain", CG_F32, true,    0.0F, 1.0F},
    {CG_LOC_REF,       "loc_ref",       CG_F32, true, -FLT_MAX, FLT_MAX},
    {CG_LIMIT_SPD,     "limit_spd",     CG_F32, true,    0.0F, 30.0F},
    {CG_LIMIT_CUR,     "limit_cur",     CG_F32, true,    0.0F, 23.0F},
    {CG_MECH_POS,      "mechPos",       CG_F32, false, -FLT_MAX, FLT_MAX},
    {CG_IQF,           "iqf",           CG_F32, false, -23.0F, 23.0F},
    {CG_MECH_VEL,      "mechVel",       CG_F32, false, -30.0F, 30.0F},
    {CG_VBUS,          "VBUS",          CG_F32, false,   0.0F, FLT_MAX},
    {CG_ROTATION,      "rotation",      CG_I16, true, -32768.0F, 32767.0F},
    {CG_LOC_KP,        "loc_kp",        CG_F32, true,    0.0F, 200.0F},
    {CG_SPD_KP,        "spd_kp",        CG_F32, true,    0.0F, 200.0F},
    {CG_SPD_KI,        "spd_ki",        CG_F32, true,    0.0F, 200.0F}
};

const CyberGear_Parameter *CyberGear_At(size_t ordinal)
{
    return (ordinal < ARRAY_SIZE(s_parameters)) ? &s_parameters[ordinal] : NULL;
}

const CyberGear_Parameter *CyberGear_Describe(uint16_t index)
{
    for (size_t i = 0U; i < ARRAY_SIZE(s_parameters); ++i)
    {
        if (s_parameters[i].index == index)
        {
            return &s_parameters[i];
        }
    }
    return NULL;
}

/** @brief 两个地址均限于设备参数表给出的范围，排除主机自身。 */
static bool ValidDevice(const CyberGear_Device *dev)
{
    return (dev != NULL) && (dev->hostId <= CYBERGEAR_MAX_ID) &&
           (dev->motorId <= CYBERGEAR_MAX_ID) && (dev->motorId != dev->hostId);
}

/** @brief 拼装 5 位类型、16 位数据域和 8 位目标。类型 1 的中间域完全由转矩占用。 */
static Can_Status Send(const CyberGear_Device *dev, uint32_t type, uint16_t middle,
                       Can_Frame *frame)
{
    if (!ValidDevice(dev))
    {
        return CAN_INVALID_PARAM;
    }
    frame->can_id = CAN_EFF_FLAG | (type << 24U) | ((uint32_t)middle << 8U) | dev->motorId;
    frame->len = 8U;
    return Can_Write(dev->bus, frame, 0U);
}

/** @brief 管理命令默认清零所有保留字节。只有改 ID 时中间域高字节非零。 */
static Can_Status Command(const CyberGear_Device *dev, uint32_t type, uint8_t extra, uint8_t byte0)
{
    Can_Frame frame = {0};
    frame.data[0] = byte0;
    return (dev == NULL) ? CAN_INVALID_PARAM :
           Send(dev, type, (uint16_t)(((uint16_t)extra << 8U) | dev->hostId), &frame);
}

Can_Status CyberGear_Identify(const CyberGear_Device *dev)
{
    return Command(dev, 0U, 0U, 0U);
}

Can_Status CyberGear_Enable(const CyberGear_Device *dev)
{
    return Command(dev, 3U, 0U, 0U);
}

Can_Status CyberGear_Stop(const CyberGear_Device *dev, bool clearFault)
{
    return Command(dev, 4U, 0U, clearFault ? 1U : 0U);
}

Can_Status CyberGear_SetZero(const CyberGear_Device *dev)
{
    return Command(dev, 6U, 0U, 1U);
}

Can_Status CyberGear_SetId(const CyberGear_Device *dev, uint8_t newId)
{
    if (!ValidDevice(dev) || (newId > CYBERGEAR_MAX_ID) ||
        (newId == dev->hostId) || (newId == dev->motorId))
    {
        return CAN_INVALID_PARAM;
    }
    return Command(dev, 7U, newId, 0U);
}

Can_Status CyberGear_SetBitrate(const CyberGear_Device *dev, uint16_t kbps)
{
    uint8_t code;
    switch (kbps)
    {
        case 1000U: code = 1U; break;
        case 500U:  code = 2U; break;
        case 250U:  code = 3U; break;
        case 125U:  code = 4U; break;
        default: return CAN_INVALID_PARAM;
    }
    return Command(dev, 22U, 0U, code);
}

/** @brief 单参数协议的索引和数值都是小端，未用字节保持零。 */
static Can_Frame ParameterFrame(uint16_t index)
{
    Can_Frame frame = {0};
    frame.data[0] = (uint8_t)index;
    frame.data[1] = (uint8_t)(index >> 8U);
    return frame;
}

Can_Status CyberGear_Read(const CyberGear_Device *dev, uint16_t index)
{
    if ((dev == NULL) || (CyberGear_Describe(index) == NULL))
    {
        return CAN_INVALID_PARAM;
    }
    Can_Frame frame = ParameterFrame(index);
    return Send(dev, 17U, dev->hostId, &frame);
}

Can_Status CyberGear_Write(const CyberGear_Device *dev, uint16_t index, float value)
{
    const CyberGear_Parameter *p = CyberGear_Describe(index);
    if (p == NULL)
    {
        return CAN_INVALID_PARAM;
    }
    if (!p->writable || !isfinite(value) || (value < p->min) || (value > p->max) || (dev == NULL))
    {
        return CAN_INVALID_PARAM;
    }

    Can_Frame frame = ParameterFrame(index);
    uint32_t bits;
    if (p->format == CG_F32)
    {
        (void)memcpy(&bits, &value, sizeof(bits));
    }
    else
    {
        /* 通过字典限幅检查后才能转换，防止越界及小数被静默截断。 */
        if ((float)(int32_t)value != value)
        {
            return CAN_INVALID_PARAM;
        }
        bits = (uint16_t)(int32_t)value;
    }
    for (uint32_t i = 0U; i < 4U; ++i)
    {
        frame.data[4U + i] = (uint8_t)(bits >> (8U * i));
    }
    return Send(dev, 18U, dev->hostId, &frame);
}

/** @brief 把已校验的物理量线性映射到 16 位无符号数，沿用厂家示例的截断规则。 */
static uint16_t Encode(float value, float lo, float hi)
{
    return (uint16_t)(((value - lo) / (hi - lo)) * 65535.0F);
}

/** @brief 运控与状态帧中的四组 16 位量使用高字节在前的线序。 */
static void PutBig(uint8_t *data, uint16_t word)
{
    data[0] = (uint8_t)(word >> 8U);
    data[1] = (uint8_t)word;
}

Can_Status CyberGear_Control(const CyberGear_Device *dev, const CyberGear_Motion *m)
{
    /* 正向比较同时拒绝 NaN。不要将错误物理量饱和到最大力矩继续执行。 */
    if ((m == NULL) || !((m->position >= -CG_ANGLE_LIMIT_RAD) && (m->position <= CG_ANGLE_LIMIT_RAD) &&
        (m->velocity >= -30.0F) && (m->velocity <= 30.0F) &&
        (m->kp >= 0.0F) && (m->kp <= 500.0F) && (m->kd >= 0.0F) && (m->kd <= 5.0F) &&
        (m->torque >= -12.0F) && (m->torque <= 12.0F)))
    {
        return CAN_INVALID_PARAM;
    }
    Can_Frame frame = {0};
    PutBig(&frame.data[0], Encode(m->position, -CG_ANGLE_LIMIT_RAD, CG_ANGLE_LIMIT_RAD));
    PutBig(&frame.data[2], Encode(m->velocity, -30.0F, 30.0F));
    PutBig(&frame.data[4], Encode(m->kp, 0.0F, 500.0F));
    PutBig(&frame.data[6], Encode(m->kd, 0.0F, 5.0F));
    return Send(dev, 1U, Encode(m->torque, -12.0F, 12.0F), &frame);
}

/** @brief 读取非对齐的线序数据，避免将字节数组强转为整数或浮点指针。 */
static uint32_t Little32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8U) |
           ((uint32_t)p[2] << 16U) | ((uint32_t)p[3] << 24U);
}

static uint16_t Big16(const uint8_t *p)
{
    return (uint16_t)(((uint16_t)p[0] << 8U) | p[1]);
}

/** @brief 类型 2 的角度、速度和转矩均为以 32767.5 为零点的对称编码。 */
static float Physical(const uint8_t *p, float span)
{
    return (((float)Big16(p) * (2.0F / 65535.0F)) - 1.0F) * span;
}

/** @brief 解析类型 17。模式为单字节，圈数按有符号小端解码，其余为浮点数。 */
static bool ReadParameter(const uint8_t *data, CyberGear_Reply *out)
{
    const uint16_t index = (uint16_t)Little32(data);
    const CyberGear_Parameter *p = CyberGear_Describe(index);
    const uint32_t bits = Little32(&data[4]);
    float value;

    if ((p == NULL) || (data[2] != 0U) || (data[3] != 0U))
    {
        return false;
    }
    if (p->format == CG_U8)
    {
        if (data[4] > CG_CURRENT)
        {
            return false;
        }
        value = (float)data[4];
    }
    else if (p->format == CG_I16)
    {
        value = (float)((int32_t)(bits & 0xFFFFU) - (((bits & 0x8000U) != 0U) ? 65536 : 0));
    }
    else
    {
        (void)memcpy(&value, &bits, sizeof(value));
        if (!isfinite(value))
        {
            return false;
        }
    }
    out->data.parameter.index = index;
    out->data.parameter.value = value;
    return true;
}

bool CyberGear_Decode(const CyberGear_Device *dev, const Can_Frame *frame, CyberGear_Reply *reply)
{
    if (!ValidDevice(dev) || (frame == NULL) || (reply == NULL) || (frame->len != 8U) ||
        ((frame->can_id & ~CAN_EFF_MASK) != CAN_EFF_FLAG))
    {
        return false;
    }
    const uint32_t id = frame->can_id & CAN_EFF_MASK;
    const uint8_t src = (uint8_t)(id >> 8U);
    const uint8_t dst = (uint8_t)id;
    const bool toHost = (src == dev->motorId) && (dst == dev->hostId);
    const uint8_t *d = frame->data;
    CyberGear_Reply out = {0};
    out.type = (CyberGear_ReplyType)(id >> 24U);
    switch (out.type)
    {
        case CG_ID:
            if ((dst != CG_UID_DST) || ((uint16_t)(id >> 8U) != dev->motorId))
            {
                return false;
            }
            (void)memcpy(out.data.uid, d, 8U);
            break;
        case CG_FEEDBACK:
            if (!toHost)
            {
                return false;
            }
            out.data.feedback.state = (uint8_t)((id >> 22U) & 3U);
            out.data.feedback.faults = (uint8_t)((id >> 16U) & 63U);
            out.data.feedback.position = Physical(&d[0], CG_ANGLE_LIMIT_RAD);
            out.data.feedback.velocity = Physical(&d[2], 30.0F);
            out.data.feedback.torque = Physical(&d[4], 12.0F);
            out.data.feedback.temperatureDeciC = Big16(&d[6]);
            break;
        case CG_PARAMETER:
            if (!toHost || ((id & 0x00FF0000U) != 0U) || !ReadParameter(d, &out))
            {
                return false;
            }
            break;
        case CG_FAULT:
            /* 手册类型 21 写的是主机在高字节，同时兼容与类型 2 相同的回传方向。 */
            if (!toHost && !((src == dev->hostId) && (dst == dev->motorId)))
            {
                return false;
            }
            out.data.diagnostic.fault = Little32(d);
            out.data.diagnostic.warning = Little32(&d[4]);
            break;
        default:
            return false;
    }
    *reply = out;
    return true;
}

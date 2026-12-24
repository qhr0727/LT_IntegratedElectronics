/**
 * @file cybergear.h
 * @brief 小米 CyberGear 1.2.1.5 公开 CAN 协议。每台电机由调用方保存一份地址。
 * @details 发送函数只向 Can_Write 提交一帧，零等待，返回 CAN_OK 表示副本已入队。
 *          调用方持有订阅队列，用 CyberGear_Decode 检查回复，负责模式顺序和超时。
 */
#ifndef CYBERGEAR_H
#define CYBERGEAR_H

#include "can.h"

#define CYBERGEAR_MAX_ID 127U          /**< 手册设备参数表 CAN_ID 和 CAN_MASTER 的上限。 */

typedef struct
{
    Can_Instance bus;
    uint8_t hostId;                   /**< 控制器地址，区别于 PC 上位机。 */
    uint8_t motorId;                  /**< 本台电机的单播地址。 */
} CyberGear_Device;

typedef enum
{
    CG_MOTION = 0, CG_POSITION = 1, CG_SPEED = 2, CG_CURRENT = 3
} CyberGear_Mode;

/** @brief 类型 17/18 使用的索引。与调试器整表上传的功能码分开。 */
typedef enum
{
    CG_RUN_MODE = 0x7005, CG_IQ_REF = 0x7006, CG_SPD_REF = 0x700A, CG_LIMIT_TORQUE = 0x700B,
    CG_CUR_KP = 0x7010, CG_CUR_KI = 0x7011, CG_CUR_FILT_GAIN = 0x7014, CG_LOC_REF = 0x7016,
    CG_LIMIT_SPD = 0x7017, CG_LIMIT_CUR = 0x7018, CG_MECH_POS = 0x7019, CG_IQF = 0x701A,
    CG_MECH_VEL = 0x701B, CG_VBUS = 0x701C, CG_ROTATION = 0x701D, CG_LOC_KP = 0x701E,
    CG_SPD_KP = 0x701F, CG_SPD_KI = 0x7020
} CyberGear_Index;

typedef enum { CG_U8, CG_I16, CG_F32 } CyberGear_Format;

/** @brief 参数字典同时供协议层和命令行使用，避免分别维护读写权限与范围。 */
typedef struct
{
    uint16_t index;
    const char *name;
    CyberGear_Format format;
    bool writable;
    float min;
    float max;
} CyberGear_Parameter;

typedef struct
{
    float position;                   /**< 类型 1 目标角度，±12.5 rad，超出范围拒绝发送。 */
    float velocity;                   /**< 目标速度，rad/s，±30。 */
    float kp;                         /**< 位置增益，0..500。 */
    float kd;                         /**< 速度增益，0..5。 */
    float torque;                     /**< 前馈转矩，N·m，±12。 */
} CyberGear_Motion;

typedef struct
{
    uint8_t state;                    /**< 0 复位，1 标定，2 运行。与 run_mode 含义不同。 */
    uint8_t faults;                   /**< 从低到高为欠压、过流、过温、磁编码、Hall、未标定。 */
    float position;                   /**< 类型 2 反馈角度，±12.5 rad，多圈位置另读 mechPos。 */
    float velocity;                   /**< rad/s */
    float torque;                     /**< N·m */
    uint16_t temperatureDeciC;        /**< 0.1 °C */
} CyberGear_Feedback;

typedef enum { CG_ID = 0, CG_FEEDBACK = 2, CG_PARAMETER = 17, CG_FAULT = 21 } CyberGear_ReplyType;

typedef struct
{
    CyberGear_ReplyType type;
    union
    {
        uint8_t uid[8];               /**< MCU 唯一标识符，保留线序。 */
        CyberGear_Feedback feedback;
        struct { uint16_t index; float value; } parameter;
        struct { uint32_t fault; uint32_t warning; } diagnostic;
    } data;
} CyberGear_Reply;

/** @brief 按索引查字典，未知返回 NULL。返回的只读对象在整个运行期有效。 */
const CyberGear_Parameter *CyberGear_Describe(uint16_t index);
/** @brief 按序号枚举字典，从 0 开始，返回 NULL 表示结束。 */
const CyberGear_Parameter *CyberGear_At(size_t ordinal);
/** @brief 查询指定电机 ID 与 UID，期待类型 0 应答。 */
Can_Status CyberGear_Identify(const CyberGear_Device *device);
/** @brief 使能当前运行模式，调用前必须确认模式和初始目标。 */
Can_Status CyberGear_Enable(const CyberGear_Device *device);
/** @brief 停机。仅在已排除故障且确认要清除时将 clearFault 置为 true。 */
Can_Status CyberGear_Stop(const CyberGear_Device *device, bool clearFault);
/** @brief 把当前位置设置为机械零位，掉电丢失。 */
Can_Status CyberGear_SetZero(const CyberGear_Device *device);
/** @brief 修改电机地址。用新地址解析类型 0 回复，确认后由调用方更新 device。 */
Can_Status CyberGear_SetId(const CyberGear_Device *device, uint8_t newId);
/** @brief 设置电机下次上电的速率，单位 kbit/s，不改变本机 CAN 时钟。 */
Can_Status CyberGear_SetBitrate(const CyberGear_Device *device, uint16_t kbps);
/** @brief 请求单个参数，解析后按回复索引匹配。 */
Can_Status CyberGear_Read(const CyberGear_Device *device, uint16_t index);
/** @brief 写参数。整数参数只收精确整数。成功反馈为类型 2，确认实际值需再读。 */
Can_Status CyberGear_Write(const CyberGear_Device *device, uint16_t index, float value);
/** @brief 发送单帧五参数运控，超范围、无穷或 NaN 均拒绝发送。 */
Can_Status CyberGear_Control(const CyberGear_Device *device, const CyberGear_Motion *motion);
/**
 * @brief 解析当前主机、当前电机的经典 CAN 扩展数据帧。
 * @param[in] device 目标地址及主机地址。
 * @param[in] frame Can_Read 取出的帧。
 * @param[out] reply 成功时写入与 type 对应的联合体成员，失败时不改动。
 * @return false 表示地址、帧格式、类型、参数索引或数据无效。
 */
bool CyberGear_Decode(const CyberGear_Device *device, const Can_Frame *frame, CyberGear_Reply *reply);

#endif /* CYBERGEAR_H */

/**
 * @file jy901s_types.h
 * @brief JY901S 测量数据、有效位和寄存器指令常量。
 */
#ifndef JY901S_TYPES_H
#define JY901S_TYPES_H

#include <stdint.h>

#define JY901S_REG_SAVE       (0x00U)
#define JY901S_REG_READ       (0x27U)
#define JY901S_REG_ROLL       (0x3DU)
#define JY901S_REG_UNLOCK     (0x69U)
#define JY901S_UNLOCK_KEY     (0xB588U)

/** @brief 当前解析的回传类型。低四位对应 validMask 中的位号。 */
typedef enum
{
    JY901S_TYPE_ACCEL      = 0x51,
    JY901S_TYPE_GYRO       = 0x52,
    JY901S_TYPE_ANGLE      = 0x53,
    JY901S_TYPE_MAGNETIC   = 0x54,
    JY901S_TYPE_QUATERNION = 0x59,
    JY901S_TYPE_REGISTERS  = 0x5F
} Jy901sType;

#define JY901S_MASK(type) (1U << ((type) & 0x0FU))

/** @brief 每类数据各自保留最后一帧的值，不能假设各项同一时刻更新。 */
typedef struct
{
    uint32_t validMask;   /**< 例如 validMask & JY901S_MASK(JY901S_TYPE_ANGLE)。 */
    uint32_t frames;      /**< 已解析的有效帧总数。 */
    uint32_t registerFrames;
    float accelG[3];      /**< X、Y、Z 加速度，单位 g。 */
    float gyroDps[3];     /**< X、Y、Z 角速度，单位 °/s。 */
    float angleDeg[3];    /**< 横滚、俯仰、航向，单位 °。 */
    float quaternion[4];  /**< 按模块输出的 q0、q1、q2、q3 排列。 */
    float temperatureC;   /**< 最近一帧加速度或磁场携带的温度，单位 °C。 */
    int16_t magnetic[3];  /**< X、Y、Z 磁场原始计数。 */
    uint16_t version;     /**< 角度帧携带的版本字。 */
    uint16_t registers[4]; /**< 0x5F 回传的连续四个寄存器值，不含起始地址。 */
    uint8_t lastType;     /**< 最近解析的一帧对应的 Jy901sType。 */
} Jy901sData;

#endif /* JY901S_TYPES_H */

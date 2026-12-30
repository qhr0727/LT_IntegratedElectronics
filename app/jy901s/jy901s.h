/** @file jy901s.h
 *  @brief PTB0/PTB1 / LPUART0 的 JY901S 接收和指令发送。
 */
#ifndef APP_JY901S_H
#define APP_JY901S_H

#include <stdbool.h>

#include "jy901s_types.h"
#include "FreeRTOS.h"

typedef enum
{
    JY901S_READ_IDLE,
    JY901S_READ_SUBMITTING,
    JY901S_READ_WAITING,
    JY901S_READ_RECEIVED,
    JY901S_READ_TIMEOUT,
    JY901S_READ_REJECTED
} Jy901sReadState;

/** @brief 同一次读取的传感器数据、姿态时效和最近一次寄存器请求状态。 */
typedef struct
{
    Jy901sData data;
    Jy901sReadState readState;
    bool angleValid; /**< 角度帧通过校验且帧龄未超过 300 ms。 */
    bool gyroValid;  /**< 角速度帧独立计时，可在没有角度帧时使用。 */
} Jy901sSnapshot;

/** @brief 调度器启动前注册 UART0 收发并创建控制任务，每次上电调用一次。 */
BaseType_t Jy901s_Init(void);

/** @brief 在任务中取得一致快照，未收帧时 data.validMask 为 0。 */
void Jy901s_GetSnapshot(Jy901sSnapshot *out);

/** @brief 复制已发布数据。返回 true 表示至少收到一种数据，具体类型见 validMask。 */
bool Jy901s_Read(Jy901sData *out);

/**
 * @brief 任务上下文提交一条 FF AA reg valueL valueH，timeout 为等待空闲块的 tick 数。
 * @return true 仅表示 BSP 已复制入队，不能据此判定传感器已执行。
 * @note 不隐式写配置或保存。多条配置指令由同一个上层任务按手册时序提交。
 */
bool Jy901s_SendCommand(uint8_t reg, uint16_t value, TickType_t timeout);

/** @brief 请求读取连续 4 个寄存器，0x5F 响应更新 registers 和 registerFrames。
 *  @note RX 未运行或已有请求待处理时拒绝提交。回包没有起始地址，超时后仍应留意迟到回包。
 */
bool Jy901s_ReadRegisters(uint8_t firstReg, TickType_t timeout);

#endif /* APP_JY901S_H */

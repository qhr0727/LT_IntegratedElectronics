/** @file motor_can.c
 *  @brief 独立订阅电机命令及公共状态。
 */
#include "can_lab.h"
#include "can_monitor.h"
#include "board_can.h"

#if (CONFIG_CAN_LAB_ENABLE == 1)
/* 该 APP 独占 16 帧存储。队列满时只丢本 APP 的新帧，其他订阅者仍可收到。 */
CAN_SUBSCRIBER_DEFINE(s_motorCan, 16U);
static CanMonitor s_motorMonitor;

/**
 * @brief 订阅电机命令 0x10 和公共状态 0x11，并绑定本 APP 的监视任务。
 * @pre 在 BoardCan_Init 成功之后、调度器启动之前调用一次。
 * @return 订阅与任务创建均成功时返回 pdPASS。若创建任务失败，已注册的订阅仍保留。
 */
BaseType_t MotorCan_Init(void)
{
    /* 仅比较扩展数据帧的命令字节。公共状态 0x11 同时发给 BMS，两个队列各保存一份。 */
    static const Can_Filter filters[] = {
        {CAN_EFF_FLAG | BOARD_CMD_ID(0x10U), BOARD_FRAME_MASK | BOARD_CMD_MASK},
        {CAN_EFF_FLAG | BOARD_CMD_ID(0x11U), BOARD_FRAME_MASK | BOARD_CMD_MASK}
    };
    /* Can_Subscribe 只保留 filters 的地址，因此规则表必须静态存放，配置结构可放在栈上。 */
    const Can_SubscribeConfig config = {
        .canInstance = CAN_INSTANCE_0,
        .filters = filters,
        .filterCount = ARRAY_SIZE(filters)
    };

    if (CAN_OK != Can_Subscribe(&s_motorCan, &config))
    {
        return pdFAIL;
    }
    s_motorMonitor.id = CAN_MON_MOTOR;
    s_motorMonitor.subscription = &s_motorCan;
    return CanMonitor_Start(&s_motorMonitor, "MotorCan", 4U);
}
#endif

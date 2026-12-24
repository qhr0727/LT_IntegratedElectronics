/** @file bms_can.c
 *  @brief 独立订阅电池命令及公共状态。
 */
#include "can_lab.h"
#include "can_monitor.h"
#include "board_can.h"

#if (CONFIG_CAN_LAB_ENABLE == 1)
/* 该 APP 独占 16 帧存储。队列满时只丢本 APP 的新帧，其他订阅者仍可收到。 */
CAN_SUBSCRIBER_DEFINE(s_bmsCan, 16U);
static CanMonitor s_bmsMonitor;

/**
 * @brief 订阅电池命令 0x20 和公共状态 0x11，并绑定本 APP 的监视任务。
 * @pre 在 BoardCan_Init 成功之后、调度器启动之前调用一次。
 * @return 订阅与任务创建均成功时返回 pdPASS。若创建任务失败，已注册的订阅仍保留。
 */
BaseType_t BmsCan_Init(void)
{
    /* 0x20 由本 APP 处理。即使 Motor 先读走自己的 0x11，本队列中仍保留另一份。 */
    static const Can_Filter filters[] = {
        {CAN_EFF_FLAG | BOARD_CMD_ID(0x20U), BOARD_FRAME_MASK | BOARD_CMD_MASK},
        {CAN_EFF_FLAG | BOARD_CMD_ID(0x11U), BOARD_FRAME_MASK | BOARD_CMD_MASK}
    };
    /* Can_Subscribe 只保留 filters 的地址，因此规则表必须静态存放，配置结构可放在栈上。 */
    const Can_SubscribeConfig config = {
        .canInstance = CAN_INSTANCE_0,
        .filters = filters,
        .filterCount = ARRAY_SIZE(filters)
    };

    if (CAN_OK != Can_Subscribe(&s_bmsCan, &config))
    {
        return pdFAIL;
    }
    s_bmsMonitor.id = CAN_MON_BMS;
    s_bmsMonitor.subscription = &s_bmsCan;
    return CanMonitor_Start(&s_bmsMonitor, "BmsCan", 3U);
}
#endif

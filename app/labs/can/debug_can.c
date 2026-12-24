/** @file debug_can.c
 *  @brief 独立订阅所有通过硬件过滤的帧。
 */
#include "can_lab.h"
#include "can_monitor.h"

#if (CONFIG_CAN_LAB_ENABLE == 1)
/* 该 APP 独占 32 帧存储。队列满时只丢本 APP 的新帧，其他订阅者仍可收到。 */
CAN_SUBSCRIBER_DEFINE(s_debugCan, 32U);
static CanMonitor s_debugMonitor;

/**
 * @brief 订阅通过硬件筛选的全部数据帧，并绑定本 APP 的监视任务。
 * @pre 在 BoardCan_Init 成功之后、调度器启动之前调用一次。
 * @return 订阅与任务创建均成功时返回 pdPASS。若创建任务失败，已注册的订阅仍保留。
 */
BaseType_t DebugCan_Init(void)
{
    /* 掩码为 0 时所有位都忽略。目的地址已被硬件拒收的帧，调试订阅也看不到。 */
    static const Can_Filter filters[] = {
        {0U, 0U}
    };
    /* Can_Subscribe 只保留 filters 的地址，因此规则表必须静态存放，配置结构可放在栈上。 */
    const Can_SubscribeConfig config = {
        .canInstance = CAN_INSTANCE_0,
        .filters = filters,
        .filterCount = ARRAY_SIZE(filters)
    };

    if (CAN_OK != Can_Subscribe(&s_debugCan, &config))
    {
        return pdFAIL;
    }
    s_debugMonitor.id = CAN_MON_DEBUG;
    s_debugMonitor.subscription = &s_debugCan;
    return CanMonitor_Start(&s_debugMonitor, "DebugCan", 2U);
}
#endif

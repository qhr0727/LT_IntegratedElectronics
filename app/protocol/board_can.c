/** @file board_can.c
 *  @brief 只指定总线级地址规则，各 APP 在自己的初始化函数中订阅命令。
 */
#include "board_can.h"
#include "project_config.h"
#if (CONFIG_CYBERGEAR_ENABLE == 1)
#include "cybergear/cybergear_scope.h"
#endif

/**
 * @brief 按当前应用选择增强 FIFO 硬件过滤规则，共用同一个 CAN0 分发任务。
 * @return Can_Init 的初始化结果。失败时启动代码不得继续注册 APP。
 */
Can_Status BoardCan_Init(void)
{
#if (CONFIG_CYBERGEAR_ENABLE == 1)
    /* 第一条只忽略主机和 0xFE 之间不同的位，默认收 0x7E 主机及 0xFE 设备广播。
     * 类型 21 的地址顺序在手册中与一般回包相反，第二条单独接收，交给电机库核对地址。 */
    static const Can_Filter filters[] = {
        {CAN_EFF_FLAG | CYBERGEAR_HOST_ID,
         BOARD_FRAME_MASK | (BOARD_DST_MASK & ~(CYBERGEAR_HOST_ID ^ 0xFEU))},
        {CAN_EFF_FLAG | (21UL << 24U), BOARD_FRAME_MASK | (31UL << 24U)},
        CG_SCOPE_FILTER,
        CG_PC_FILTER,
        CG_MOTION_FILTER
    };
#else
    /* 两条规则按“或”匹配。以 0x01021105 为例，低字节 0x05 命中本机，
     * 中间的 0x11 留给各 APP 匹配，源地址和类型不参与硬件比较。 */
    static const Can_Filter filters[] = {
        {CAN_EFF_FLAG | BOARD_ADDR_SELF,      BOARD_FRAME_MASK | BOARD_DST_MASK},
        {CAN_EFF_FLAG | BOARD_ADDR_BROADCAST, BOARD_FRAME_MASK | BOARD_DST_MASK}
    };
#endif
    /* 公共接收分发优先于各订阅任务。 */
    const Can_Config config = {
        .hwFilters = filters,
        .hwFilterCount = ARRAY_SIZE(filters),
        .rxTaskPriority = 5U
    };

    return Can_Init(CAN_INSTANCE_0, &config);
}

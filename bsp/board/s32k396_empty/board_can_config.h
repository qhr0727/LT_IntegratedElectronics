/**
 * @file board_can_config.h
 * @brief S32K396 Empty，176 LQFP，M7_0。端口 A 的编号为 0。
 * @note 引脚和中断优先级沿用 Empty 的 CAN0 配置。收发器电源和使能由板级环境提供。
 */
#ifndef BOARD_S32K396_EMPTY_CAN_CONFIG_H
#define BOARD_S32K396_EMPTY_CAN_CONFIG_H

#include "board_can.h"

/** @brief 按逻辑总线号排列，仅由 CAN 驱动的硬件绑定源文件包含。 */
static const board_can_config_t board_can_configs[] =
{
    /* 逻辑总线 0，CAN0，TX 为 PTA7，RX 为 PTA6。 */
    {
        .instance        = 0U,
        .tx_pin          = { .port = 0U, .pin = 7U },
        .rx_pin          = { .port = 0U, .pin = 6U },
        .irq_priority    = 6U,
        .rx_fifo_depth   = 20U,

        .protocol        = BOARD_CAN_CLASSIC,
        .nominal_bitrate = BOARD_CAN_BITRATE_1M,
        .data_bitrate    = BOARD_CAN_BITRATE_UNUSED,
    }
};

/** @brief 本板已配置的逻辑总线数。 */
#define BOARD_CAN_COUNT (sizeof(board_can_configs) / sizeof(board_can_configs[0]))

#endif /* BOARD_S32K396_EMPTY_CAN_CONFIG_H */

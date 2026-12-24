/**
 * @file
 * @brief Board B 的 CAN 资源表示例。
 * @note 引脚和通信参数仅用于演示，使用前需按实际板卡核对。
 */
#ifndef BSP_BOARD_B_CAN_CONFIG_H
#define BSP_BOARD_B_CAN_CONFIG_H

#include "board_can.h"

/**
 * @brief 按逻辑总线号排列的 CAN 配置表，下标从 0 开始。
 * @note 调整表项顺序会改变逻辑总线与物理实例的对应关系。
 *       仅在读取此表的驱动源文件中包含本头文件，避免生成多份静态副本。
 */
static const board_can_config_t board_can_configs[] =
{
    /* 逻辑总线 0 */
    {
        .instance        = 1U,
        .tx_pin          = { .port = 0U, .pin = 8U },
        .rx_pin          = { .port = 0U, .pin = 9U },
        .irq_priority    = 6U,
        .rx_fifo_depth   = 20U,

        .protocol        = BOARD_CAN_FD_BRS,
        .nominal_bitrate = BOARD_CAN_BITRATE_500K,
        .data_bitrate    = BOARD_CAN_BITRATE_2M,
    },

    /* 逻辑总线 1 */
    {
        .instance        = 3U,
        .tx_pin          = { .port = 2U, .pin = 2U },
        .rx_pin          = { .port = 2U, .pin = 3U },
        .irq_priority    = 6U,
        .rx_fifo_depth   = 0U,

        .protocol        = BOARD_CAN_CLASSIC,
        .nominal_bitrate = BOARD_CAN_BITRATE_250K,
        .data_bitrate    = BOARD_CAN_BITRATE_UNUSED,
    }
};

/** @brief 本板已配置的 CAN 逻辑总线数，用于检查表下标是否越界。 */
#define BOARD_CAN_COUNT (sizeof(board_can_configs) / sizeof(board_can_configs[0]))

#endif /* BSP_BOARD_B_CAN_CONFIG_H */

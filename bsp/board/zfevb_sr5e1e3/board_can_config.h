#ifndef BSP_BOARD_ZFEVB_SR5E1E3_CAN_CONFIG_H
#define BSP_BOARD_ZFEVB_SR5E1E3_CAN_CONFIG_H

#include "board_can.h"

static const board_can_config_t board_can_configs[1] = {
    [0] = {
        .instance        = 1U,
        .tx_pin          = { .port = 0U, .pin = 5U },
        .rx_pin          = { .port = 0U, .pin = 4U },
        .irq_priority    = 4U,
        .rx_fifo_depth   = 20U,
        .protocol        = BOARD_CAN_CLASSIC,
        .nominal_bitrate = BOARD_CAN_BITRATE_1M,
        .data_bitrate    = BOARD_CAN_BITRATE_UNUSED
    }
};

#define BOARD_CAN_COUNT (sizeof(board_can_configs) / sizeof(board_can_configs[0]))

#endif /* BSP_BOARD_ZFEVB_SR5E1E3_CAN_CONFIG_H */

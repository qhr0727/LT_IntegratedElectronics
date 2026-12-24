/**
 * @file board.h
 * @brief 板级配置共用的引脚描述和 DMA 通道约定。
 *
 * 构建时选择一块板卡的配置目录。各外设的配置表只描述资源，不执行初始化。
 */
#ifndef BSP_BOARD_H
#define BSP_BOARD_H

#include <stdint.h>

/** @brief 引脚在端口内的物理位置。 */
typedef struct
{
    uint16_t port;              /**< 端口编号，从 0 开始。 */
    uint16_t pin;               /**< 端口内的引脚编号，从 0 开始。 */
} board_pin_t;

/**
 * @brief 未连接的可选引脚，仅用于 board_pin_t 的初始化。
 * @note 端口号和引脚号均为 UINT16_MAX 时表示未连接，端口 0 的引脚 0 仍有效。
 */
#define BOARD_PIN_UNUSED { .port = UINT16_MAX, .pin = UINT16_MAX }

/** @brief 该传输方向未分配 DMA 通道。通道 0 是有效编号。 */
#define BOARD_DMA_NONE (-1)

#endif /* BSP_BOARD_H */

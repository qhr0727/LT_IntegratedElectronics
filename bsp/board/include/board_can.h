/**
 * @file board_can.h
 * @brief CAN 控制器的板级资源、默认协议和常用位速率。
 */
#ifndef BSP_BOARD_CAN_H
#define BSP_BOARD_CAN_H

#include "board.h"

/**
 * @name 常用 CAN 位速率
 * @brief 单位为 bit/s。可直接填写其他受支持的位速率，具体范围由控制器和时钟决定。
 * @{
 */
#define BOARD_CAN_BITRATE_UNUSED   0U       /**< 未启用速率切换，仅用于 data_bitrate。 */
#define BOARD_CAN_BITRATE_100K     100000U
#define BOARD_CAN_BITRATE_125K     125000U
#define BOARD_CAN_BITRATE_250K     250000U
#define BOARD_CAN_BITRATE_500K     500000U
#define BOARD_CAN_BITRATE_800K     800000U
#define BOARD_CAN_BITRATE_1M       1000000U
#define BOARD_CAN_BITRATE_2M       2000000U
#define BOARD_CAN_BITRATE_4M       4000000U
#define BOARD_CAN_BITRATE_5M       5000000U
#define BOARD_CAN_BITRATE_8M       8000000U
/** @} */

/**
 * @brief 逻辑总线的默认协议配置。
 * @note 经典 CAN 和不切换速率的 CAN FD 均使用仲裁段位速率。
 */
typedef enum
{
    BOARD_CAN_CLASSIC = 0,   /**< 仅允许经典 CAN 帧。 */
    BOARD_CAN_FD,            /**< 允许经典帧和不切换速率的 FD 帧。 */
    BOARD_CAN_FD_BRS,        /**< 在 FD 模式基础上，允许带速率切换（BRS）的 FD 帧。 */
} board_can_protocol_t;

/**
 * @brief 一条 CAN 逻辑总线的硬件资源和默认通信参数。
 * @note 仅 BOARD_CAN_FD_BRS 要求 data_bitrate 大于 0，其他协议须填 BOARD_CAN_BITRATE_UNUSED。
 */
typedef struct
{
    uint16_t instance;                 /**< CAN 控制器物理实例号，可与配置表下标不同。 */
    board_pin_t tx_pin;                /**< 控制器向收发器输出数据的引脚。 */
    board_pin_t rx_pin;                /**< 控制器从收发器接收数据的引脚。 */
    uint8_t irq_priority;              /**< CAN 中断优先级，取值范围由目标芯片决定。 */
    uint16_t rx_fifo_depth;            /**< 接收 FIFO 的物理深度，单位为帧。0 表示使用独立接收邮箱。 */
    board_can_protocol_t protocol;     /**< 默认协议及速率切换能力。 */
    uint32_t nominal_bitrate;          /**< 仲裁段位速率，单位 bit/s，必须大于 0。 */
    uint32_t data_bitrate;             /**< 启用 BRS 时的数据段位速率，单位 bit/s。 */
} board_can_config_t;

#endif /* BSP_BOARD_CAN_H */

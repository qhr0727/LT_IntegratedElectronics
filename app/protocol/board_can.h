/** @file board_can.h
 *  @brief 板间实验协议。29 位 ID 依次为类型 5、源地址 8、命令 8、目的地址 8 位。
 */
#ifndef BOARD_CAN_H
#define BOARD_CAN_H

#include "can.h"

/* 线上的扩展 ID 从高到低依次为 TYPE[28:24]、SRC[23:16]、CMD[15:8]、DST[7:0]。 */
#define BOARD_ADDR_SELF       (0x05U)          /**< 台架本机地址，接入实际设备时按协议调整。 */
#define BOARD_ADDR_BROADCAST  (0xFFU)          /**< 总线上所有节点共用的广播目的地址。 */
#define BOARD_DST_MASK        (0x000000FFU)    /**< 硬件只比较低 8 位目的地址。 */
#define BOARD_CMD_MASK        (0x0000FF00U)    /**< APP 软件订阅时比较命令字节。 */
/* 将命令移入 ID 的 bit15～8。帧类型掩码同时要求 EFF 和 RTR 两位参与比较。 */
#define BOARD_CMD_ID(cmd)     (((uint32_t)(cmd) & 0xFFU) << 8U)
#define BOARD_FRAME_MASK      (CAN_EFF_FLAG | CAN_RTR_FLAG)

/**
 * @brief 调度前按电机台架或板间实验选择两条扩展数据帧过滤规则。
 * @pre Hardware_Init 已完成，应用尚未注册。
 * @return 转发 Can_Init 的状态。CAN_OK 表示可以开始注册 APP。
 */
Can_Status BoardCan_Init(void);

#endif /* BOARD_CAN_H */

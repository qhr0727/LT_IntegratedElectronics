/**
 * @file s32k396_can_frame.h
 * @brief FlexCAN 邮箱和增强接收 FIFO 共用的帧格式转换。
 */
#ifndef S32K396_CAN_FRAME_H
#define S32K396_CAN_FRAME_H

#include "hal_can.h"

/** @brief CS 位域按 S32K39 FlexCAN 消息 RAM 格式定义，设备头未描述该区域。 */
#define S32_CAN_IDE       (1UL << 21)
#define S32_CAN_CODE(n)   ((uint32_t)(n) << 24)
#define S32_CAN_CODE_MASK S32_CAN_CODE(15U)
#define S32_CAN_RX_FULL   S32_CAN_CODE(2U)
#define S32_CAN_RX_EMPTY  S32_CAN_CODE(4U)
#define S32_CAN_RX_LOST   S32_CAN_CODE(6U)
#define S32_CAN_TX_IDLE   S32_CAN_CODE(8U)
#define S32_CAN_TX_ABORT  S32_CAN_CODE(9U)

/** @brief 读取已锁定的完整硬件帧。失败不改写调用方的输出，长度以字节为单位。 */
hal_status_t S32_CanDecode(uint32_t cs, uint32_t id, volatile const uint32_t *data,
                           uint8_t capacity, bool timestamp, hal_can_frame_t *frame);

/** @brief 校验帧、协议及容量，生成发送控制字。成功时才写入 cs。 */
hal_status_t S32_CanEncode(const hal_can_frame_t *frame, hal_can_protocol_t protocol,
                           uint8_t capacity, uint32_t *cs);

/** @brief 由持锁的发送路径调用，最后一次写 CS 才提交给控制器。 */
void S32_CanLoadTx(volatile uint32_t *mb, const hal_can_frame_t *frame, uint32_t cs);

#endif /* S32K396_CAN_FRAME_H */

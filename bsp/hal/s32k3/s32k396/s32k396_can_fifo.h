/**
 * @file s32k396_can_fifo.h
 * @brief S32K396 FlexCAN 增强接收 FIFO 的寄存器操作，仅供 CAN 移植层使用。
 * @note 调用方负责实例校验和互斥。配置与清空操作只允许在冻结态执行。
 */
#ifndef BSP_S32K396_CAN_FIFO_H
#define BSP_S32K396_CAN_FIFO_H

#include "hal_can.h"
#include "S32K39_FLEXCAN.h"

#define S32_CAN_FIFO_DEPTH        20U  /**< 硬件固定帧数，与单帧长度无关。 */
#define S32_CAN_FIFO_FILTER_WORDS 36U  /**< 16 条显式规则和 2 条未命中规则的最大编码长度。 */

/** @brief 启动前按规则优先级构造的增强 FIFO 表，扩展规则从头写，标准规则从尾写。 */
typedef struct
{
    uint32_t words[S32_CAN_FIFO_FILTER_WORDS];
    uint8_t extendedCount; /**< 扩展规则数，每条占两个字。 */
    uint8_t standardCount; /**< 标准规则数，每条占一个字。 */
    uint8_t capacity;      /**< 允许交付的最大数据字节数。 */
    uint16_t watermark;    /**< 达到此帧数时通知，0 禁用。 */
} S32CanFifo;

/** @brief 检查增强接收 FIFO 是否支持请求的实例、深度、容量和传输方式。 */
hal_status_t S32_CanFifoValidate(uint16_t instance, const hal_can_fifo_config_t *config);

/** @brief 按已校验的配置开始新表。watermark 为 0 或不大于硬件深度的帧数。 */
void S32_CanFifoBegin(S32CanFifo *fifo, const hal_can_fifo_config_t *config, uint16_t watermark);

/** @brief 追加一条路由到此 FIFO 的 ID 规则，不因编码空间不足而放宽过滤。 */
hal_status_t S32_CanFifoAdd(S32CanFifo *fifo, const hal_can_filter_t *filter);

/** @brief 冻结态写入过滤表和水位，空表关闭 FIFO，通知由调用方另行设置。 */
void S32_CanFifoApply(FLEXCAN_Type *base, const S32CanFifo *fifo);

/** @brief 冻结态屏蔽中断、清空增强接收 FIFO 并关闭该引擎。 */
void S32_CanFifoClear(FLEXCAN_Type *base);

/** @brief 非 DMA 模式下取走一帧。超长或非法帧也会弹出，失败不修改输出。 */
hal_status_t S32_CanFifoRead(FLEXCAN_Type *base, const S32CanFifo *fifo,
                            hal_can_frame_t *frame, bool enableTimestamp);

/** @brief 获取 FIFO 当前帧数，不读取输出窗口。 */
uint16_t S32_CanFifoLevel(const FLEXCAN_Type *base);

/** @brief 按 HAL 事件掩码整体更新 FIFO 通知。水位为零时，调用方须移除水位事件。 */
void S32_CanFifoIrq(FLEXCAN_Type *base, uint32_t events);

/** @brief 读取可读、水位和硬件溢出状态，独立于通知使能。 */
uint32_t S32_CanFifoFlags(const FLEXCAN_Type *base, const S32CanFifo *fifo);

/** @brief 应答水位和溢出中断，绝不应答会弹出报文的数据可读标志。 */
void S32_CanFifoAck(FLEXCAN_Type *base, uint32_t events);

#endif /* BSP_S32K396_CAN_FIFO_H */

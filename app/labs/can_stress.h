/**
 * @file can_stress.h
 * @brief UART1 驱动的 CAN0 回环与外部应答实验，仅在旧台架配置下启用。
 */
#ifndef CAN_STRESS_H
#define CAN_STRESS_H

#include <stdint.h>
#include "project_config.h"

#if (APP_TEST_ENABLE == 1) && (CONFIG_CAN_LAB_ENABLE == 1)
#include "FreeRTOS.h"
#include "semphr.h"
#include "uart_lab_protocol.h"

#define CAN_REPORT_MAGIC (0x33524143UL)  /**< 小端 CAR3，独立于 UART 字节流测试的 END2。 */
#define CAN_ARMED_MAGIC  (0x334D5241UL)  /**< 小端 ARM3，提示主机三个消费任务都已开始校验。 */
#define CAN_DIAG_MAGIC   (0x31474443UL)  /**< 小端 CDG1，不改变已有 CAR3 的字段与长度。 */
#define CAN_FIFO_MAGIC   (0x31465443UL)  /**< 小端 CTF1，仅 FIFO 测时命令在 CAR3 后追加。 */

/** @brief CAN0 的分段延迟统计，所有耗时使用同一 STM0 计数器。各段峰值可能属于不同序号。 */
typedef struct
{
    uint32_t magic, id, capacity, timerHz;  /**< 协议、批号、含 MB0 的总容量、计时频率。 */
    uint32_t received, queued, started, completed; /**< RX 回调、入队、装入 MB0、TX 回调次数。 */
    uint32_t peakUsed, queueHigh;          /**< 未完成发送数峰值、Motor 在写返回时的队列深度峰值。 */
    uint32_t full, failures;               /**< 零等待队满次数、其他写失败次数。 */
    uint32_t maxWrite, writeSeq;           /**< Can_Write 调用耗时峰值及其序号。 */
    uint32_t maxRx, rxSeq;                 /**< RX 取帧到 TX 入队，含分发、任务调度及 APP 处理。 */
    uint32_t maxWait, waitSeq;             /**< TX 入队到 RTD 成功装载 MB0。 */
    uint32_t maxMb, mbSeq;                 /**< 装载 MB0 到发送完成中断。 */
    uint32_t maxTotal, totalSeq;           /**< 同一序号从 RX 取帧到 TX 完成的完整板端耗时。 */
    uint32_t over1, over5, over10, over139; /**< 完整耗时达到 1、5、10、139.3 ms 的帧数。 */
    uint32_t orderErrors, faults;          /**< 完成次序不符、时间戳缺失或冲突。 */
    uint32_t dropsDuringWrite, checksum;   /**< Motor 写调用期间丢弃数、前面所有字节的 CRC32。 */
} CanStressFifoReport;

/** @brief CDG1 只读快照。启动寄存器可能包含历史锁存位，不能仅凭某一位置位认定根因。 */
typedef struct
{
    uint32_t magic, id, uptimeMs;           /**< 协议、查询编号、调度器启动后的毫秒数。 */
    uint32_t des, fes, frec, lvsc;          /**< LabTest_Init 入口读取的复位、升级计数及低压状态。 */
    uint32_t ecr, errors, lastError;        /**< 查询时的 ECR、累计驱动错误及最近的错误回调快照。 */
    uint32_t batch, seed, observedMs;       /**< 最近异常批次、种子、首次观察时间。 */
    uint32_t sequence, tx, rx, pending;     /**< 最近尝试应答序号、批内收发进度和在途邮箱位图。 */
    uint32_t observedEcr, observedError;    /**< 观察时的 ECR 和驱动保存的 ESR1，可能晚于中断。 */
    uint32_t checksum;                      /**< 除本字段外的 CRC32。 */
} CanStressDiag;

/** @brief 在创建实验任务前只读一次 MC_RGM 和 PMC，不清除任何复位或低压标志。 */
void CanStress_CaptureBoot(void);

/**
 * @brief 在 LabCtrl 中复制诊断信息。只读 ECR，不重读可能清除错误位的 ESR1。
 * @param[in] id UART1 查询编号。
 * @param[out] diag 待计算校验和的诊断帧。observedMs 为批内时间，sequence 无效时为 UINT32_MAX。
 */
void CanStress_GetDiag(uint32_t id, CanStressDiag *diag);

/** @brief UART1 返回的定长小端报告。查询为累计值，回环测试为本批增量。 */
typedef struct
{
    uint32_t magic, id, test, flags;       /**< 协议、命令序号、场景、失败位。 */
    uint32_t requested, submitted, tx, rx;  /**< 要求发送、成功提交、完成中断、FIFO 接收。 */
    uint32_t read[3], drops[3];            /**< 按 Motor、BMS、Debug 顺序的消费数和队满丢帧数。 */
    uint32_t bad, duplicate, firstBad;      /**< 校验失败数、重复数和第一个异常的带标志 ID。 */
    uint32_t lost, overflow, water, errors; /**< 公共丢帧、FIFO 溢出、水位事件和驱动错误。 */
    uint32_t retry, peer, elapsedMs;        /**< 零等待未取得发送槽位次数、第二任务提交数、收发耗时。 */
    uint32_t pending, freeMb, state, mode;  /**< 结束时在途位图、空闲数、驱动状态、硬件模式位。 */
    uint32_t lastError, esr, erfsr;         /**< 原始诊断快照，ESR1 和增强 FIFO 状态。 */
    uint32_t minStack, txStatus, peerStatus; /**< 任务最小余量（字）、两个生产者末次返回值。 */
    uint32_t digest[3];                    /**< 各 APP 帧摘要的异或，用于核对内容，不反映完成顺序。 */
    uint32_t checksum;                     /**< 除本字段外全部字节的 CRC32。 */
} CanStressReport;

/**
 * @brief 在 LabCtrl 任务中执行已通过协议校验的命令，独占一次回环会话。
 * @param[in] cmd ULB2 命令，param 为 LabCanCase，size 为本批帧数。
 * @param[in] begin 唤醒 LabPeer 的信号量，仅并发场景使用。
 * @param[in] finished LabPeer 已结束所有发送和统计更新的信号量。
 * @param[out] report 填充 CAN 专用报告，由调用方填写串口校验和。
 */
void CanStress_Run(const LabCommand *cmd, SemaphoreHandle_t begin,
                   SemaphoreHandle_t finished, CanStressReport *report);

/** @brief 仅由 LabPeer 在接到并发实验请求后调用，负责奇数序号的发送。 */
void CanStress_Peer(void);

/**
 * @brief 在真实 CAN0 总线上校验接收帧，并由 Motor 任务对每个有效序号回复一帧。
 * @param[in] cmd 通过校验的 WIRE 或 FIFO 命令。主机只在收到 ARM3 之后启动外部发送器。
 * @param[in] armed 用 UART1 通知主机准备完成，参数为本批命令编号。
 * @param[out] report 本批实际收发、投递和错误计数，结束后自动停止应答。
 * @param[out] timing 仅 FIFO 命令填充，普通 WIRE 不追加数据。
 */
void CanStress_Wire(const LabCommand *cmd, bool (*armed)(uint32_t), CanStressReport *report,
                    CanStressFifoReport *timing);

#endif
#endif /* CAN_STRESS_H */

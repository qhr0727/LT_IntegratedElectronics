/**
 * @file uart_lab_protocol.h
 * @brief UART1 综合实验的命令格式、测试序列和字节流校验。
 */
#ifndef UART_LAB_PROTOCOL_H
#define UART_LAB_PROTOCOL_H

#include <stdbool.h>
#include <stdint.h>

/** 线上整数均为小端，最后一个字段为前面全部字节的 CRC32。 */
#define LAB_COMMAND_MAGIC (0x32424C55UL) /* ULB2 */
#define LAB_READY_MAGIC   (0x32594452UL) /* RDY2 */
#define LAB_DONE_MAGIC    (0x32444E45UL) /* END2 */
#define LAB_TX_SEED_XOR   (0xA5C39D71UL)

typedef enum
{
    LAB_PING = 0, LAB_RX, LAB_TX, LAB_DUPLEX, LAB_MULTI, LAB_RESTART,
    LAB_CAPACITY, LAB_HOLD, LAB_BREAK, LAB_PARSER_STOP, LAB_TX_WAIT,
    LAB_CAN = 0x43414E31U   /**< 复用 ULB2 帧和 CRC，CAN 压测使用独立的结果格式。 */
} LabMode;

/** @brief UART1 控制 CAN0 实验。WIRE 和 FIFO 在正常模式应答，其余发帧实验只允许内部回环。 */
typedef enum
{
    LAB_CAN_STATUS = 0,     /**< 只读状态，不改变模式或发送报文。 */
    LAB_CAN_SINGLE,         /**< 单帧后静默，验证首帧不依赖 Watermark。 */
    LAB_CAN_ROUTE,          /**< 六种设备地址、命令和广播组合。 */
    LAB_CAN_DLC,            /**< 0～8 字节和标准帧拒收。 */
    LAB_CAN_BURST,          /**< 单生产者连续填充发送 FIFO。 */
    LAB_CAN_DUAL,           /**< 两个任务同时发帧，偶数和奇数序号分开。 */
    LAB_CAN_PAUSE,          /**< 暂停 Debug 投递，其他两个订阅继续工作。 */
    LAB_CAN_OVERLAP,        /**< Debug 的两条规则同时命中，只投递一次。 */
    LAB_CAN_SLOW,           /**< 暂停 Debug 消费，验证满队列影响范围。 */
    LAB_CAN_WIRE,           /**< 限时开启外部请求应答。每个有效序号只由 Motor 任务回复一次。 */
    LAB_CAN_DIAG,           /**< 只读启动快照与最近一次 WIRE 异常，返回 CDG1，不发 CAN 帧。 */
    LAB_CAN_FIFO = 12,      /**< 11 为旧多邮箱实验，已停用。新实验只接受 pattern=0，返回 CTF1。 */
    LAB_CAN_LIMIT
} LabCanCase;

#define LAB_CAN_MAX_FRAMES (4096U)  /**< 每批序号唯一，允许跨批连续压测。 */

/** @brief 实验命令的字节流模式，编号与上位机协议一致。 */
typedef enum
{
    LAB_PATTERN_PSEUDORANDOM = 0,
    LAB_PATTERN_ZERO         = 1,
    LAB_PATTERN_FF           = 2,
    LAB_PATTERN_55_AA        = 3,
    LAB_PATTERN_INCREMENT    = 4,
    LAB_PATTERN_WALKING_ONE  = 5,
    LAB_PATTERN_WALKING_ZERO = 6,
    LAB_PATTERN_COUNT
} LabPattern;

typedef struct
{
    uint32_t magic;
    uint32_t id;
    uint32_t mode;
    uint32_t size;       /**< 单向字节数，双向等长；重启实验中为循环次数。 */
    uint32_t param;      /**< TX 块长，0 表示混合长度；并发实验中为每个任务的报文数。 */
    uint32_t seed;
    uint32_t pattern;    /**< LabPattern 的协议编号。 */
    uint32_t crc;
} LabCommand;

typedef struct
{
    uint32_t magic, id, mode, flags;
    uint32_t received, crc, mismatches, firstMismatch;
    uint32_t calls, maxChunk, submitted, retries;
    uint32_t freeBlocks, queued, elapsedMs, overlap;
    uint32_t minStackWords, detail, rejected, checksum;
} LabReply;

typedef struct
{
    uint8_t bytes[sizeof(LabCommand)];
    uint32_t used;
    uint32_t rejected;
} LabDecoder;

typedef struct
{
    uint32_t seed, pattern;
    uint32_t count, crc, mismatches, first, calls, maxChunk;
} LabStream;

/** @brief 取确定性数据流的第 index 个字节。 */
uint8_t Lab_Byte(uint32_t seed, uint32_t pattern, uint32_t index);
/** @brief 计算或续算标准 CRC-32，首段的 previous 为 0。 */
uint32_t Lab_Crc(uint32_t previous, const uint8_t *data, uint32_t size);
/** @brief 逐字节同步命令，遇到坏帧保留可能属于下一帧的后缀。 */
bool Lab_Decode(LabDecoder *decoder, uint8_t value, LabCommand *command);
/** @brief 按累计偏移逐字节校验，索引跨 DMA 和 ring 边界连续。 */
void Lab_Check(LabStream *stream, const uint8_t *data, uint32_t size);

#endif /* UART_LAB_PROTOCOL_H */

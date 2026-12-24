/**
 * @file uart_storage.h
 * @brief UART 静态存储布局。通过 uart.h 中的资源宏在文件作用域分配。
 * @note DMA 区须可被相应控制器访问，且不经过数据缓存或与 CPU 保持硬件一致。
 *       可在构建时定义 UART_DMA_STORAGE，给缓冲区指定目标平台的链接段。
 */
#ifndef DRIVERS_UART_STORAGE_H
#define DRIVERS_UART_STORAGE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "semphr.h"
#include "ring_buffer.h"

#ifndef UART_DMA_STORAGE
#define UART_DMA_STORAGE
#endif

#define UART_RX_DMA_BUFFER_SIZE 256U /**< 每路 DMA 接收区的字节数，按半区通知。 */
#define UART_TX_BLOCK_CAPACITY  256U /**< 单次发送的最大字节数。 */

#ifdef __cplusplus
#define UART_ALIGN_DMA alignas(32)
#define UART_STATIC_ASSERT static_assert
#else
#define UART_ALIGN_DMA _Alignas(32)
#define UART_STATIC_ASSERT _Static_assert
#endif

struct UartHardware;
struct hal_dma;

/** @brief RX 启停状态。启动或运行出错时经 STOPPING 返回 STOPPED。 */
typedef enum
{
    UART_RX_UNINITIALIZED, /**< 未注册。 */
    UART_RX_STOPPED,       /**< 前端已停止，可请求启动。 */
    UART_RX_STARTING,      /**< 等待接收任务启动硬件。 */
    UART_RX_RUNNING,       /**< 前端采集、后端解析。 */
    UART_RX_STOPPING       /**< 停止交付新数据，等待硬件停稳。 */
} UartRx_State;

/** @brief 采集端仅持有硬件、写端及唤醒信息，不读写后端状态机。 */
typedef struct
{
    const struct UartHardware *hardware; /**< 通道硬件绑定。 */
    struct hal_dma *dma;                /**< 未分配 DMA 时使用逐字符中断。 */
    uint8_t *dmaBuffer;                 /**< 仅 DMA 模式使用的循环区。 */
    struct ring_buf *ring;              /**< 唯一写端，任务补查与中断串行。 */
    SemaphoreHandle_t wake;             /**< 通知后端检查字节环或尾部。 */
    size_t position;                    /**< 上次已经采集到的 DMA 写入位置。 */
    uint32_t interrupts;                /**< 本路实际使用的接收中断。 */
    uint32_t dropped;                   /**< 字节环空间不足时丢弃的新字节总数。 */
    volatile bool receiveAllowed;       /**< 撤销后忽略所有迟到的接收通知。 */
    volatile bool probeTail;            /**< IDLE 或快照不稳定，需在任务中补查。 */
    bool rxEnabled;                     /**< 接收器仍需关闭。 */
    bool dmaStarted;                    /**< DMA 尚未确认停稳。 */
    bool requestEnabled;                /**< 外设 DMA 请求仍需关闭。 */
    bool irqEnabled;                    /**< UART 接收中断仍需关闭。 */
} UartRx_Frontend;

/** @brief 后端独占启停状态和字节环读端。信号量仅提示重新检查。 */
typedef struct
{
    struct ring_buf *ring;              /**< 由接收任务读取并释放连续段。 */
    SemaphoreHandle_t wake;             /**< 数据到达、启停和故障共用的二值信号量。 */
    volatile UartRx_State state;        /**< 接收生命周期，仅由后端切换。 */
    uint32_t errors;                    /**< 因启动或采集故障而停收的次数。 */
} UartRx_Backend;

/** @brief 一路接收的运行对象。注册后这些字段由驱动独占。 */
typedef struct
{
    UartRx_Frontend frontend;           /**< 字节采集和硬件控制。 */
    UartRx_Backend backend;             /**< 状态管理和解析交付。 */
    struct ring_buf ring;               /**< 两端共享的环形缓冲区控制块。 */
    TaskHandle_t task;                  /**< 唯一允许执行 UartRx_Process 的任务。 */
} UartRx_Object;

/** @brief RX 的静态存储描述。注册成功后由驱动独占，直至系统重启。 */
typedef struct
{
    StaticTask_t *task;             /**< 接收任务控制块。 */
    StackType_t *stack;             /**< 接收任务栈。 */
    configSTACK_DEPTH_TYPE words;   /**< 栈深度，以 StackType_t 为单位。 */
    StaticSemaphore_t *wake;        /**< 启停和数据到达共用的二值信号量。 */
    uint8_t *ring;                  /**< CPU 使用的字节环存储区，与 DMA 区分开。 */
    size_t capacity;                /**< 字节环的可用容量。 */
    uint8_t *dma;                   /**< 独立循环 DMA 区，中断接收时不使用。 */
    UartRx_Object *object;          /**< 本路接收运行对象。 */
} UartRx_Resources;

/** @brief 一块只保存一条报文。长度与 DMA 读区分开，数组各元素独立对齐。 */
typedef struct
{
    UART_ALIGN_DMA uint8_t data[UART_TX_BLOCK_CAPACITY]; /**< 提交时复制的内容。 */
    size_t length;                                       /**< 有效字节数。 */
} UartTx_Block;

/** @brief 发送任务持有活动块。中断仅在等待终止事件时写入结果并通知一次。 */
typedef struct
{
    const struct UartHardware *hardware; /**< 通道硬件绑定，注册后不再改变。 */
    QueueHandle_t freeQueue;             /**< 可由提交者申请的报文块。 */
    QueueHandle_t readyQueue;            /**< 等待发送的块，队列元素为指针。 */
    SemaphoreHandle_t complete;          /**< 线路完成或发送失败的通知。 */
    TaskHandle_t task;                   /**< 唯一的发送任务。 */
    UartTx_Block *activeBlock;           /**< 从出队到确认归还前由本任务独占。 */
    TickType_t timeout;                  /**< 受理后的终止等待节拍数，0 表示自动估算。 */
    volatile bool awaiting;              /**< 本笔是否仍接受终止通知。 */
    volatile bool success;               /**< 首次终止事件确定的结果。 */
    uint32_t sent;                       /**< 已确认线路发送完成的报文数。 */
    uint32_t failed;                     /**< 发送失败或成功中止的报文数。 */
} UartTx_Object;

/** @brief TX 静态存储描述。两个队列的元素均为 UartTx_Block 指针。 */
typedef struct
{
    StaticTask_t *task;             /**< 发送任务控制块。 */
    StackType_t *stack;             /**< 发送任务栈。 */
    configSTACK_DEPTH_TYPE words;   /**< 发送栈深度。 */
    StaticSemaphore_t *complete;    /**< 终止事件通知。 */
    UartTx_Block *pool;             /**< 报文块池。 */
    UBaseType_t count;              /**< 块数，也是每条队列的长度。 */
    StaticQueue_t *freeQueue;       /**< 空闲块队列控制块。 */
    StaticQueue_t *readyQueue;      /**< 待发块队列控制块。 */
    uint8_t *freeData;              /**< 空闲指针存储区。 */
    uint8_t *readyData;             /**< 待发指针存储区。 */
    UartTx_Object *object;          /**< 本路发送运行对象。 */
} UartTx_Resources;

/** @brief 预留一路 RX 的任务、二值信号量、字节环和 DMA 缓冲区。 */
#define UART_RX_STORAGE_DEFINE(name, bytes, depth)                                    \
    UART_STATIC_ASSERT((bytes) > 0 && (depth) > 0, "Empty UART RX storage");          \
    UART_STATIC_ASSERT((bytes) <= RING_BUFFER_MAX_SIZE, "UART RX ring too large");    \
    static UartRx_Object name##_object;                                              \
    static StaticTask_t name##_task;                                                 \
    static StackType_t name##_stack[(depth)];                                        \
    static StaticSemaphore_t name##_wake;                                            \
    static uint8_t name##_ring[(bytes)];                                             \
    UART_ALIGN_DMA static UART_DMA_STORAGE uint8_t name##_dma[UART_RX_DMA_BUFFER_SIZE]; \
    static const UartRx_Resources name = {                                           \
        .task = &name##_task, .stack = name##_stack, .words = (depth),                \
        .wake = &name##_wake, .ring = name##_ring, .capacity = (bytes),               \
        .dma = name##_dma, .object = &name##_object                                   \
    }

/** @brief 预留一路 TX 的任务、完成信号量、报文池及两条等长指针队列。 */
#define UART_TX_STORAGE_DEFINE(name, blocks, depth)                                   \
    UART_STATIC_ASSERT((blocks) > 0 && (depth) > 0, "Empty UART TX storage");         \
    static StaticTask_t name##_task;                                                 \
    static StackType_t name##_stack[(depth)];                                        \
    static UartTx_Object name##_object;                                              \
    static StaticSemaphore_t name##_complete;                                        \
    static UART_DMA_STORAGE UartTx_Block name##_pool[(blocks)];                        \
    static StaticQueue_t name##_free, name##_ready;                                   \
    static uint8_t name##_free_data[(blocks) * sizeof(UartTx_Block *)];               \
    static uint8_t name##_ready_data[(blocks) * sizeof(UartTx_Block *)];              \
    static const UartTx_Resources name = {                                           \
        .task = &name##_task, .stack = name##_stack, .words = (depth),                \
        .complete = &name##_complete, .pool = name##_pool, .count = (blocks),         \
        .freeQueue = &name##_free, .readyQueue = &name##_ready,                       \
        .freeData = name##_free_data, .readyData = name##_ready_data,                 \
        .object = &name##_object                                                     \
    }

#endif /* DRIVERS_UART_STORAGE_H */

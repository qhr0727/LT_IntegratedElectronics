/**
 * @file uart_storage.h
 * @brief UART 收发对象的存储布局与静态资源定义宏。
 * @details 应用通过 uart.h 使用 UART_RX_DEFINE 和 UART_TX_DEFINE。
 *          宏只预留存储，注册后由 BSP 维护对象成员。
 */
#ifndef UART_STORAGE_H
#define UART_STORAGE_H

#include <stdbool.h>
#include <stdint.h>

#include "FreeRTOS.h"
#include "queue.h"
#include "semphr.h"
#include "task.h"

#include "project_compiler.h"
#include "ring_buffer.h"
#include "util.h"

struct UartHardware;

/** @brief 每路循环 DMA 缓冲区的字节数，须与 CT 中的传输长度和回卷量一致。 */
#define UART_RX_DMA_BUFFER_SIZE (256U)

/** @brief 接收状态，用于确认异步启停是否完成。 */
typedef enum
{
    UART_RX_UNINITIALIZED = 0, /**< 尚未成功注册，不能启停或处理数据。 */
    UART_RX_STOPPED,           /**< 接收已停止，可以提交启动请求。 */
    UART_RX_STARTING,          /**< 启动请求已受理，等待接收任务确认启动结果。 */
    UART_RX_RUNNING,           /**< 中断采集数据，接收任务调用解析器。 */
    UART_RX_STOPPING           /**< 已阻断新请求，等待接收任务完成停收。 */
} UartRx_State;

/**
 * @brief 前端实例存储，字段仅由前端操作接口维护。
 * @note 内含 DMA 缓冲区，不持有后端对象或任务句柄。
 */
typedef struct
{
    const struct UartHardware *hardware; /**< 本路在 BSP 只读硬件表中的条目。 */
    uint32_t dmaLogicChannel;            /**< CT 配置的接收 DMA 逻辑通道号。 */
    struct ring_buf *ring;               /**< 前端写入、后端读取的环形缓冲区。 */
    SemaphoreHandle_t wake;              /**< 与后端共享的接收任务唤醒信号量。 */
    uint32_t lastDmaPosition;            /**< 下次采集在 DMA 缓冲区内的起始偏移，单位为字节。 */
    bool receiveAllowed;                 /**< 清零后，中断不再提交数据或重启接收。 */
    uint8_t dmaBuffer[UART_RX_DMA_BUFFER_SIZE] ALIGNED(32); /**< DMA 的循环写入区。 */
} UartRxFrontend;

/** @brief 后端实例存储，运行字段仅由后端接口维护。 */
typedef struct
{
    struct ring_buf *ring;      /**< 后端在解析回调返回后释放已读区域。 */
    SemaphoreHandle_t wake;     /**< 新数据到达或收到启停请求时唤醒接收任务。 */
    UartRx_State state;         /**< 由后端维护，任务在临界区内访问。 */
} UartRxBackend;

/** @brief 本路运行状态。接收对象内含 DMA 缓冲区，由资源宏放入非缓存区。 */
typedef struct
{
    UartRxFrontend frontend;
    UartRxBackend backend;
    TaskHandle_t task;
} UartRx_Object;

/** @brief 静态存储描述，仅由 UART_RX_DEFINE 生成。注册后不得复制或修改所指存储。 */
typedef struct
{
    UartRx_Object *object;       /**< 内含 DMA 写入区，位于非缓存 RAM。 */
    struct ring_buf *ring;       /**< CPU 读写的 ring 控制块。 */
    uint8_t *ringData;
    uint32_t ringSize;
    StaticSemaphore_t *wake;
    StaticTask_t *taskStorage;
    StackType_t *stack;
    uint32_t stackWords;
} UartRx_Resources;

/**
 * @brief 在一个 .c 文件的文件作用域为一路 RX 定义静态存储，不执行初始化。
 * @param name 传给 UartRx_Init 的资源名。
 * @param bytes 环形缓冲区字节数，范围 1 至 RING_BUFFER_MAX_SIZE。
 * @param words 接收任务栈深度，以 StackType_t 为单位。
 */
#define UART_RX_STORAGE_DEFINE(name, bytes, words)                                        \
    BUILD_ASSERT(((bytes) > 0) && ((bytes) <= RING_BUFFER_MAX_SIZE), "Invalid RX ring");  \
    BUILD_ASSERT((words) > 0, "Empty RX stack");                                          \
    static UartRx_Object name##_object SECTION(".mcal_bss_no_cacheable");                 \
    static struct ring_buf name##_ring;                                                   \
    static uint8_t name##_data[(bytes)];                                                  \
    static StaticSemaphore_t name##_wake;                                                 \
    static StaticTask_t name##_task;                                                      \
    static StackType_t name##_stack[(words)];                                             \
    static const UartRx_Resources name =                                                  \
    {                                                                                     \
        &name##_object, &name##_ring, name##_data, (bytes), &name##_wake,                 \
        &name##_task, name##_stack, (words)                                               \
    }




    
///////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////




/** @brief 单个发送块可容纳的最大报文字节数。每条报文占用一个块。 */
#define UART_TX_BLOCK_CAPACITY (256U)

/** @brief 由上层静态分配，注册后仅由 TX 模块管理。 */
typedef struct
{
    uint16_t length;                     /**< 本次发送的有效字节数。 */
    uint8_t data[UART_TX_BLOCK_CAPACITY]; /**< 提交时复制的报文，供 DMA 读取。 */
} UartTx_Block;

/** @brief 单路发送对象，由上层静态分配，运行状态由 BSP 维护。 */
typedef struct
{
    const struct UartHardware *hardware; /**< 本路在 BSP 只读硬件表中的条目。 */
    QueueHandle_t freeQueue;             /**< 保存可供提交任务申请的块指针。 */
    QueueHandle_t readyQueue;            /**< 保存已入队、等待发送的块指针。 */
    SemaphoreHandle_t complete;          /**< 发送任务等待 DMA 完成或出错的信号量。 */
    UartTx_Block *activeBlock;           /**< 发送任务当前持有的块，确认可回收前不得复用。 */
    volatile bool awaitingDma;           /**< 本次 DMA 是否仍需中断通知，首次通知后清零。 */
    TaskHandle_t task;                   /**< 本路唯一的发送任务。 */
} UartTx_Object;

/** @brief 静态存储描述，仅由 UART_TX_DEFINE 生成。两个队列均仅传递块指针。 */
typedef struct
{
    UartTx_Object *object;
    UartTx_Block *pool;          /**< DMA 读取的静态报文池，位于非缓存 RAM。 */
    uint32_t blockCount;         /**< 发送块数及两个指针队列各自的深度。 */
    StaticQueue_t *freeQueue;
    StaticQueue_t *readyQueue;
    uint8_t *freeData;
    uint8_t *readyData;
    StaticSemaphore_t *complete;
    StaticTask_t *taskStorage;
    StackType_t *stack;
    uint32_t stackWords;
} UartTx_Resources;

/**
 * @brief 在一个 .c 文件的文件作用域为一路 TX 定义静态存储，不执行初始化。
 * @param name 传给 UartTx_Init 的资源名。
 * @param count 发送块数，同时决定空闲队列和待发队列的深度。
 * @param words 发送任务栈深度，以 StackType_t 为单位。
 */
#define UART_TX_STORAGE_DEFINE(name, count, words)                                        \
    BUILD_ASSERT((count) > 0, "Empty TX pool");                                           \
    BUILD_ASSERT((words) > 0, "Empty TX stack");                                          \
    static UartTx_Object name##_object;                                                   \
    static UartTx_Block name##_pool[(count)]                                              \
        SECTION(".mcal_bss_no_cacheable") ALIGNED(32);                                    \
    static StaticQueue_t name##_free;                                                     \
    static StaticQueue_t name##_ready;                                                    \
    static uint8_t name##_freeData[(count) * sizeof(UartTx_Block *)];                     \
    static uint8_t name##_readyData[(count) * sizeof(UartTx_Block *)];                    \
    static StaticSemaphore_t name##_complete;                                             \
    static StaticTask_t name##_task;                                                      \
    static StackType_t name##_stack[(words)];                                             \
    static const UartTx_Resources name =                                                  \
    {                                                                                     \
        &name##_object, name##_pool, (count), &name##_free, &name##_ready,                \
        name##_freeData, name##_readyData, &name##_complete, &name##_task,                \
        name##_stack, (words)                                                             \
    }

#endif /* UART_STORAGE_H */

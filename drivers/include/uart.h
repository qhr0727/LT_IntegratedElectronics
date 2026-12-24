/**
 * @file uart.h
 * @brief 基于 FreeRTOS 的 UART 字节流接收和整条报文异步发送。
 * @note channel 为所选 Board 配置表的逻辑下标。每路先初始化硬件，再独立注册 RX、TX。
 *       所有公开接口均禁止在中断中调用。静态资源在注册后一直保留。
 */
#ifndef DRIVERS_UART_H
#define DRIVERS_UART_H

#include <stdbool.h>
#include "uart_storage.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief 在文件作用域为一路接收分配静态存储。
 * @param name  资源描述符名，注册时传入其地址。
 * @param bytes 接收字节环的容量。
 * @param words 接收任务栈深度，单位为 StackType_t。
 */
#define UART_RX_DEFINE(name, bytes, words) UART_RX_STORAGE_DEFINE(name, bytes, words)

/**
 * @brief 在文件作用域为一路发送分配静态存储。
 * @param name  资源描述符名，注册时传入其地址。
 * @param count 最大在途报文数，含正在发送的一条。
 * @param words 发送任务栈深度，单位为 StackType_t。
 */
#define UART_TX_DEFINE(name, count, words) UART_TX_STORAGE_DEFINE(name, count, words)

/** @brief 由调用方提供接收任务入口。任务循环调用 UartRx_Process。 */
typedef struct
{
    uint16_t channel;          /**< 逻辑通道号。 */
    const char *taskName;      /**< 任务名称，创建时由内核复制。 */
    UBaseType_t priority;      /**< FreeRTOS 任务优先级。 */
    TaskFunction_t taskEntry;  /**< 本路唯一的接收任务入口。 */
    void *taskArgument;        /**< 传给入口的长效上下文，可为空。 */
} UartRx_Config;

/** @brief 每路发送任务共用驱动内部入口，独立调度。 */
typedef struct
{
    uint16_t channel;           /**< 逻辑通道号。 */
    const char *taskName;       /**< 发送任务名。 */
    UBaseType_t priority;       /**< FreeRTOS 任务优先级。 */
    TickType_t transferTimeout; /**< 单笔传输等待节拍。0 自动估算，禁止 portMAX_DELAY。 */
} UartTx_Config;

/** @brief 自硬件初始化起的累计计数，达到 uint32_t 上限后回绕。 */
typedef struct
{
    uint32_t rxDropped; /**< 字节环满时丢弃的新字节数，不含硬件层丢失。 */
    uint32_t rxErrors;  /**< 启动失败、采集错误或硬件错误导致的停收次数。 */
    uint32_t txSent;    /**< 已确认线路发送完成的报文数。 */
    uint32_t txFailed;  /**< 被拒绝、发送出错或超时中止的已入队报文数。 */
} Uart_Stats;

/**
 * @brief 在接收任务中同步处理一段连续字节，回调返回后该段立即失效。
 * @param[in,out] context 持久解析器上下文，可为空。
 * @param[in] data 只读数据，可能是半帧、多帧或跨帧片段。
 * @param[in] size 数据长度，单位字节，大于 0。
 * @note 解析器自行保留跨段状态。可请求停收，不得递归处理或等待停收完成。
 */
typedef void (*UartRx_ParseFn)(void *context, const uint8_t *data, size_t size);

/**
 * @brief 从 Board 读取一路资源和通信参数，初始化共用的 UART 句柄及回调。
 * @param[in] channel 逻辑通道号。
 * @pre 时钟和中断环境就绪，调度前逐路串行调用。当前字节接口支持 7/8 位、1/2 停止位。
 * @return 成功返回 true。重复初始化、通道非法或硬件配置不支持时返回 false。
 */
bool Uart_InitHardware(uint16_t channel);

/**
 * @brief 在调度前注册接收并创建任务，初始状态为 UART_RX_STOPPED。
 * @param[in] resources 由 UART_RX_DEFINE 生成的独占静态资源。
 * @param[in] config 本次调用期间有效的任务配置。
 * @return 成功返回 true，未初始化硬件、重复注册或资源不可用时返回 false。
 */
bool UartRx_Init(const UartRx_Resources *resources, const UartRx_Config *config);

/**
 * @brief 请求启动接收，实际启动由接收任务执行。调度前或任务中可调用。
 * @param[in] channel 已注册的逻辑通道号。
 * @return 仅从 STOPPED 受理后返回 true，实际结果通过 UartRx_GetState 查询。
 */
bool UartRx_Start(uint16_t channel);

/**
 * @brief 请求停收，立即阻断接收请求并禁止交付新段，允许当前解析回调完成。
 * @param[in] channel 运行中的逻辑通道号。
 * @return 请求受理返回 true。在途搬运由接收任务确认停稳，随后丢弃剩余字节，保留绑定和统计。
 */
bool UartRx_Stop(uint16_t channel);

/**
 * @brief 查询接收状态。
 * @param[in] channel 逻辑通道号。
 * @return 通道越界或未注册时返回 UART_RX_UNINITIALIZED。
 */
UartRx_State UartRx_GetState(uint16_t channel);

/**
 * @brief 先处理启停，否则等待并交付至多一个连续数据段。
 * @param[in] channel 本接收任务绑定的逻辑通道号。
 * @param[in] parse 非空解析回调，运行于临界区外。
 * @param[in,out] context 传给解析器的上下文，可为空。
 * @note 只能由注册的接收任务循环调用。二值信号量只用于唤醒，实际可读量取自字节环。
 */
void UartRx_Process(uint16_t channel, UartRx_ParseFn parse, void *context);

/**
 * @brief 在调度前注册发送，建立静态报文池、双指针队列和发送任务。
 * @param[in] resources 由 UART_TX_DEFINE 生成的独占静态资源。
 * @param[in] config 本次调用期间有效的任务配置。
 * @return 成功返回 true，未初始化硬件、重复注册或资源不可用时返回 false。
 */
bool UartTx_Init(const UartTx_Resources *resources, const UartTx_Config *config);

/**
 * @brief 任务中复制并提交一条报文，允许多个任务并发提交。
 * @param[in] channel 已注册发送的逻辑通道号。
 * @param[in] data 调用期间保持有效，返回后即可复用。7 位格式下各字节最高位必须为 0。
 * @param[in] length 有效字节数，范围为 1 至 UART_TX_BLOCK_CAPACITY。
 * @param[in] timeout 仅等待空闲块的节拍数，0 表示立即尝试。
 * @return true 表示已复制入队，线路发送结果记入统计。参数无效或未能入队时返回 false。
 * @note 硬件暂忙或尚未就绪时，保留队首报文，每节拍重试。已经受理的报文绝不重发。
 *       持续无法启动会阻塞本路后续报文，提交者可通过 timeout 限制等待空闲块的时间。
 */
bool UartTx_Submit(uint16_t channel, const uint8_t *data, size_t length, TickType_t timeout);

/**
 * @brief 获取当前通道的收发统计快照。
 * @param[in] channel 已初始化的逻辑通道号。
 * @param[out] stats 成功时写入累计统计。
 * @return 参数有效且已初始化时返回 true。
 */
bool Uart_GetStats(uint16_t channel, Uart_Stats *stats);

#ifdef __cplusplus
}
#endif

#endif /* DRIVERS_UART_H */

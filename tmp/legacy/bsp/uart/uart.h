/**
 * @file uart.h
 * @brief UART 硬件初始化、循环 DMA 接收及异步报文发送。
 * @details RX 与 TX 分别注册，调用方用宏定义静态存储，BSP 创建任务及同步对象。每路独占
 *          DMA 通道和缓冲区。上层负责协议解析、组帧和业务调度。
 */
#ifndef UART_H
#define UART_H

#include "uart_storage.h"

#ifdef __cplusplus
extern "C"
{
#endif

//资源初始化接口
#define UART_RX_DEFINE(name, bytes, words) \
    UART_RX_STORAGE_DEFINE(name, bytes, words)

#define UART_TX_DEFINE(name, count, words) \
    UART_TX_STORAGE_DEFINE(name, count, words)


/** @brief 通用 LPUART 的硬件实例号。可用的串口和收发方向由板级硬件表决定。 */
enum
{
    UART_INSTANCE_0 = 0,
    UART_INSTANCE_1 = 1,
    UART_INSTANCE_2 = 2,
    UART_INSTANCE_3 = 3
};

/**
 * @brief 按板级配置初始化各路 UART 驱动及空闲检测阈值。
 * @pre 系统启动时，在时钟、引脚、中断、DMA 和 DMAMUX 就绪后调用一次。
 * @note 本函数只初始化硬件。上层随后按需注册各串口的接收和发送对象。
 */
void Uart_InitHardware(void);



///////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////



/** @brief 接收任务配置。任务入口由应用提供，在任务内调用 UartRx_Process。 */
typedef struct
{
    uint8_t uartInstance;      /**< 板级硬件表中的 UART 实例号。 */
    const char *taskName;      /**< 创建任务时由 FreeRTOS 复制。 */
    UBaseType_t priority;      /**< 接收任务优先级。 */
    TaskFunction_t taskEntry;  /**< 本路唯一的接收任务入口。 */
    void *taskArgument;        /**< 传给任务的参数，所指对象须在整个任务期间有效。 */
} UartRx_Config;

/**
 * @brief 在接收任务中同步解析一段连续数据。
 * @param[in,out] context 上层提供的解析器上下文，无状态解析器可传 NULL。
 * @param[in] data 环形缓冲区中的只读数据，仅在本次回调期间有效。
 * @param[in] size 本段字节数，大于 0。
 * @note 一次回调可能收到部分帧、一帧或多帧。解析器须自行保存未完成的帧，
 *       不得等待后续数据。回调返回后，BSP 释放本段占用的全部空间。
 */
typedef void (*UartRx_ParseFn)(void *context, const uint8_t *data, uint32_t size);

/**
 * @brief 初始化本路 ring 和唤醒信号量，创建接收任务并注册 RX。
 * @param[in] resources 由 UART_RX_DEFINE 定义的静态资源描述。
 * @param[in] config 接收任务配置，可为局部变量，BSP 不保留其地址。
 * @pre 硬件初始化后、调度器启动前逐路串行调用。每路 RX 仅注册一次。
 * @return 成功时返回 true，初始状态为 UART_RX_STOPPED。失败时不发布新绑定。
 * @note 应用完成协议和控制任务初始化后，另行调用 UartRx_Start。
 */
bool UartRx_Init(const UartRx_Resources *resources, const UartRx_Config *config);

/**
 * @brief 异步请求开始接收。
 * @param[in] uartInstance 已注册接收且处于 UART_RX_STOPPED 状态的硬件实例号。
 * @return true 表示已受理启动请求，false 表示实例未注册或当前状态不允许启动。
 * @note 可在系统启动阶段或任务上下文调用。接收任务在 UartRx_Process 中启动硬件，
 *       调用方可通过 UartRx_GetState 确认是否已进入 UART_RX_RUNNING 状态。
 */
bool UartRx_Start(uint8_t uartInstance);

/**
 * @brief 异步请求停止接收。
 * @param[in] uartInstance 处于 UART_RX_RUNNING 状态的硬件实例号。
 * @return true 表示已受理停止请求，false 表示实例未注册或当前状态不允许停止。
 * @details 受理后立即阻断新的接收请求。已选定的数据段仍可完成解析，
 *          接收任务确认硬件停止后丢弃剩余数据，再将状态更新为 UART_RX_STOPPED。
 * @note 可在任务或解析回调中调用。回调内不得等待停收完成。BSP 保留注册关系，
 *       解析器的复位由上层负责。
 */
bool UartRx_Stop(uint8_t uartInstance);

/**
 * @brief 查询异步启停进度。
 * @param[in] uartInstance UART 硬件实例号。
 * @return 当前接收状态。实例未注册或编号越界时返回 UART_RX_UNINITIALIZED。
 * @note 仅在任务上下文查询。接收出错或 IDLE 重启失败时，接收任务完成停收后
 *       保持 UART_RX_STOPPED 状态，由上层决定是否重新启动。
 */
UartRx_State UartRx_GetState(uint8_t uartInstance);

/**
 * @brief 在接收任务中处理启停请求或解析一个连续数据段。
 * @param[in] uartInstance 本任务独占的已注册接收实例号。
 * @param[in] parse 上层解包函数，必须有效。
 * @param[in,out] parserContext 解析器对象，无状态解析器可为 NULL。
 * @pre 每个串口只允许有一个任务调用本接口，不得并发或递归调用。
 * @details 优先处理启停请求。没有待处理的请求或数据时，任务阻塞等待信号量，
 *          唤醒后重新检查状态和环形缓冲区。信号量只用于唤醒，不记录字节数。
 * @note 每次调用最多将一个连续数据段交给 parse。回调在临界区外执行，
 *       返回后才释放该段空间。仅处理启停请求时不会调用 parse。
 */
void UartRx_Process(uint8_t uartInstance, UartRx_ParseFn parse,
                    void *parserContext);

/** @brief 每路发送任务共用 BSP 入口，各自持有独立的栈和发送资源。 */




///////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////




typedef struct
{
    uint8_t uartInstance;  /**< 板级硬件表中的 UART 实例号。 */
    const char *taskName;  /**< 创建任务时由 FreeRTOS 复制。 */
    UBaseType_t priority;  /**< 发送任务优先级。 */
} UartTx_Config;

/**
 * @brief 建立两条指针队列和完成信号量，填充空闲队列并创建本路发送任务。
 * @param[in] resources 由 UART_TX_DEFINE 定义的静态资源描述。
 * @param[in] config 发送任务配置，可为局部变量，BSP 不保留其地址。
 * @pre 硬件初始化后、调度器启动前逐路串行调用。每路 TX 仅注册一次。
 * @return 成功时返回 true。失败时不发布新绑定，其他已注册方向保持不变。
 */
bool UartTx_Init(const UartTx_Resources *resources, const UartTx_Config *config);

/**
 * @brief 在任务中提交一条完整报文，可等待空闲发送块，允许多个任务并发提交。
 * @param[in] uartInstance 已注册的发送实例号。
 * @param[in] data 待复制的数据，调用返回前须保持有效且内容不变。
 * @param[in] length 有效字节数，取值 1 至 UART_TX_BLOCK_CAPACITY。
 * @param[in] timeout 等待空闲块的最长节拍数。0 表示立即尝试，portMAX_DELAY 表示无限等待。
 * @return true 表示已复制并入队。实例或参数无效、未取得空闲块或入队失败返回 false。
 * @note 超时仅限制等待空闲块的时间。入队成功后即可复用源缓冲区，
 *       此时 DMA 可能尚未启动。阻塞提交时，本路发送任务须能得到调度。
 */
bool UartTx_Submit(uint8_t uartInstance, const uint8_t *data, uint32_t length,
                   TickType_t timeout);

#ifdef __cplusplus
}
#endif

#endif /* UART_H */

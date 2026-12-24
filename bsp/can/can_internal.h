/** @file can_internal.h
 *  @brief CAN0 单核运行对象。CT 的收发和错误 IRQ 均为优先级 6，受任务临界区保护。
 */
#ifndef BSP_CAN_INTERNAL_H
#define BSP_CAN_INTERNAL_H

#include "can.h"
#include "semphr.h"
#include "task.h"

#if (configNUMBER_OF_CORES != 1)
#error "CAN driver requires single-core FreeRTOS"
#endif

#define CAN_MAX_SUBSCRIBERS (8U)     /**< CAN0 可登记的静态描述符上限。 */
#define CAN_RX_QUEUE_DEPTH  (32U)    /**< 接收 ISR 与 Can0Rx 之间的公共队列深度，单位为帧。 */
#define CAN_RX_STACK_WORDS  (512U)   /**< 仅计分发任务栈，单位为 StackType_t。 */
#define CAN_TX_MB_COUNT     (1U)     /**< 只用 MB0，上一帧完成后才允许下一帧进入硬件。 */
#define CAN_TX_DEPTH        (32U)    /**< 未完成帧总上限，包含已经交给 MB0 的队首。 */

/** @brief 可选内部测时点。观察函数在 CAN ISR 或任务临界区执行，只能快速读取帧副本。 */
typedef enum
{
    CAN_TRACE_RX,       /**< 增强 FIFO 取出一帧，尚未投递到公共队列。 */
    CAN_TRACE_QUEUED,   /**< 任务将帧复制到发送 FIFO。 */
    CAN_TRACE_STARTED,  /**< RTD 已接管 MB0。 */
    CAN_TRACE_DONE      /**< 已核对 MB0 的完成中断，队首即将移除。 */
} Can_TraceEvent;

/** @brief Can_Init 准备资源，Can_RxTask 启动硬件，Can_Deinit 负责关闭和释放。 */
typedef enum
{
    CAN_OFF = 0,       /**< 尚未创建资源，或已完成反初始化。 */
    CAN_PREPARED,      /**< 准备完成，调度前允许 APP 注册。 */
    CAN_STARTING,      /**< 正在挂接 FIFO 和开放 IRQ，可接收首个回调。 */
    CAN_RUNNING,       /**< 允许任务读写和换表。 */
    CAN_STOPPING,      /**< 停止接纳新调用和回调，正在拆除资源。 */
    CAN_FAULT          /**< 启动或停机失败，允许系统任务尝试关闭。 */
} Can_State;

/**
 * @brief 单个 CAN0 控制器的共享状态，静态存储由 can.c 持有。
 * @details 订阅表在调度启动后固定。任务与中断共享的复合修改由短临界区保护。
 *          volatile 仅约束编译器访问，不能代替同步。统计值用于调试观察。
 */
typedef struct
{
    volatile Can_State state;          /**< 控制器的生命周期状态。 */
    const Can_SubResources *subscribers[CAN_MAX_SUBSCRIBERS]; /**< 按 APP 注册顺序保存。 */
    size_t subscriberCount;            /**< 有效描述符个数。 */
    uint32_t activeCalls;              /**< 尚未返回的读、写和换表调用，包含队列等待时间。 */
    TaskHandle_t rxTask;               /**< 公共分发任务，关闭时由其他任务删除。 */
    QueueHandle_t rxQueue;             /**< 中断投递的帧副本，只有 Can0Rx 消费。 */
    SemaphoreHandle_t txSlots;         /**< 发送剩余容量，多任务只在临界区外等待。 */
    Can_Frame txFifo[CAN_TX_DEPTH];    /**< 队首保留到 MB0 完成，其他槽位按实际入队顺序续发。 */
    uint32_t txHead;                   /**< 队首下标，空队列保留下一次写入位置。 */
    volatile uint32_t txUsed;          /**< 已入队尚未完成的帧数，不含仅取得许可的任务。 */
    volatile uint32_t txPending;       /**< 位 0 表示 RTD 仍占用 MB0，不能重复提交。 */
    volatile bool txForeign;           /**< RTD 意外报告忙时隔离旧完成事件，不能消费新队首。 */
    void (* volatile trace)(Can_TraceEvent event, const Can_Frame *frame); /**< 默认 NULL，只供台架测时。 */
    volatile bool rearmPending;        /**< 中断未能恢复接收，分发任务需要重试。 */
    volatile bool busOff;              /**< 最近一次错误事件或硬件查询得到的状态。 */
    volatile uint32_t rxCount;         /**< FIFO 接收完成次数，包含后续拒收或丢弃的帧。 */
    volatile uint32_t rxDropCount;     /**< 解码失败或公共队列满的次数，不含订阅队列丢帧。 */
    volatile uint32_t rxWatermarks;    /**< 硬件 FIFO 水位事件次数。 */
    volatile uint32_t rxOverflows;     /**< 硬件 FIFO 溢出事件次数，不能据此推算准确丢帧数。 */
    volatile uint32_t rxUnderflows;    /**< 硬件报告空 FIFO 被读取的次数。 */
    volatile uint32_t txCount;         /**< 已通过邮箱归属检查的发送完成次数。 */
    volatile uint32_t errorCount;      /**< 累计控制器、FIFO、重挂和发送管理等异常。 */
    volatile uint32_t lastError;       /**< 最近一次 RTD 错误回调提供的原始状态。 */
} Can_Device;

extern Can_Device g_can0;

/**
 * @brief 登记一次任务调用，防止控制器在阻塞等待期间被拆除。
 * @return 只有 CAN_OK 增加活跃计数，调用方随后必须配对调用 Can_EndIo。
 */
Can_Status Can_BeginIo(void);
/**
 * @brief 结束一次成功登记的任务调用，包括其超时或出错返回路径。
 * @pre 调用方已经结束对该次操作所用队列和订阅对象的访问。
 */
void Can_EndIo(void);
/**
 * @brief 调度后启动 CAN0，分发完整帧并在重挂失败时重试。
 * @param[in] argument 任务创建时传入 NULL，当前仅使用 CAN0 的静态对象。
 */
void Can_RxTask(void *argument);
/**
 * @brief 在发送完成中断中核对 MB0，释放队首并续发下一帧。
 * @param[in] mb RTD 完成事件报告的邮箱编号。
 * @param[in,out] woken 记录释放容量或请求恢复是否唤醒更高优先级的任务。
 */
void CanTx_CompleteFromISR(uint32_t mb, BaseType_t *woken);

/** @brief 已受理的队首尚未交给硬件，交由 Can0Rx 在任务上下文重试。 */
static inline bool CanTx_NeedsRetry(void)
{
    return (g_can0.txUsed != 0U) && (g_can0.txPending == 0U);
}

/** @brief 仅由 Can0Rx 在临界区调用，保留未成功启动的队首，避免重复发送在途帧。 */
void CanTx_Retry(void);

#endif /* BSP_CAN_INTERNAL_H */

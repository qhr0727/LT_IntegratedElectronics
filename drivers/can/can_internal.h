/**
 * @file can_internal.h
 * @brief CAN 单核运行对象。每条逻辑总线独占队列、任务和在途帧。
 */
#ifndef DRIVERS_CAN_INTERNAL_H
#define DRIVERS_CAN_INTERNAL_H

#include "can.h"
#include "hal_can.h"
#include "semphr.h"
#include "task.h"

#if configNUMBER_OF_CORES != 1
#error "CAN requires single-core FreeRTOS"
#endif

#define CAN_MAX_SUBSCRIBERS 8U  /**< 每条总线的订阅者上限。 */
#define CAN_RX_QUEUE_DEPTH  32U /**< 接收中断和分发任务之间的帧数。 */
#define CAN_RX_STACK_WORDS  512U
#define CAN_TX_DEPTH        32U /**< 包括正在发送的队首。 */
#define CAN_RX_ENDPOINTS    3U  /**< 单路使用一个 FIFO 或最多三个接收邮箱。 */
#define CAN_HW_TIMEOUT_US   10000U /**< 每次启动或复位的独立等待预算。 */

/** @brief 只有准备态接受注册。启动态可接收中断，运行态开放任务访问。 */
typedef enum
{
    CAN_OFF = 0,
    CAN_PREPARED,
    CAN_STARTING,
    CAN_RUNNING,
    CAN_STOPPING,
    CAN_FAULT
} Can_State;

/** @brief 一笔异步接收独占一块静态存储，tag 为 0 时才允许再次提交。 */
typedef struct
{
    hal_can_frame_t frame;
    uint32_t tag;
} Can_RxSlot;

/**
 * @brief 单路控制器及其全部静态资源，按本板逻辑总线数分配。
 * @note 任务用短临界区与本路同优先级中断互斥。硬件等待、阻塞和分发均在区外。
 */
typedef struct
{
    volatile Can_State state;
    hal_can_t *hal;
    hal_can_protocol_t protocol;
    uint32_t activeCalls;        /**< 包含正在等待帧或发送容量的任务。 */
    bool servicing;              /**< 分发任务正在执行临界区外的恢复操作。 */
    Can_Stats stats;             /**< 调用方经 Can_GetStats 在临界区内取得一致快照。 */
    const Can_SubResources *subscribers[CAN_MAX_SUBSCRIBERS];
    size_t subscriberCount;
    TaskHandle_t rxTask;
    QueueHandle_t rxQueue;
    SemaphoreHandle_t txSlots;
    StaticTask_t taskControl;
    StackType_t stack[CAN_RX_STACK_WORDS];
    StaticQueue_t queueControl;
    Can_Frame rxStorage[CAN_RX_QUEUE_DEPTH];
    StaticSemaphore_t slotControl;
    Can_Frame txFifo[CAN_TX_DEPTH];
    uint32_t txHead;             /**< 在途帧仍占用此槽，只有终止事件才推进。 */
    hal_can_frame_t txFrame;     /**< HAL 持有到终止的唯一发送副本。 */
    uint32_t txTag;              /**< 非零时 HAL 独占 txFrame，禁止重写或重复装载。 */
    Can_RxSlot rx[CAN_RX_ENDPOINTS];
    hal_can_endpoint_type_t rxType;
    uint16_t rxEndpointCount;    /**< 已配置的接收端点数。 */
    uint32_t nextTag;            /**< 收发共用序列，在回绕时跳过零和仍在使用的值。 */
} Can_Device;

/** @brief 查询板表下标对应的静态对象，越界返回 NULL。 */
Can_Device *CanHw_Find(Can_Instance instance);
/** @brief 返回当前板表中的逻辑总线数。 */
size_t CanHw_Count(void);
/** @brief 映射板表，配置停止态控制器、端点、过滤器和回调。失败由 Can_Init 统一回滚。 */
Can_Status CanHw_Init(Can_Device *dev, Can_Instance instance, const Can_Config *config);
/** @brief 在同一总线的中断或任务临界区中分配唯一的非零请求号。 */
uint32_t Can_NextTag(Can_Device *dev);
/** @brief 任务申请本路访问权，成功后须配对调用 Can_EndIo。 */
Can_Status Can_BeginIo(Can_Device *dev);
/** @brief 归还访问权，返回后不得继续使用本次取得的队列或订阅对象。 */
void Can_EndIo(Can_Device *dev);
/** @brief 单路接收任务，参数是静态 Can_Device 指针。 */
void Can_RxTask(void *argument);
/** @brief 提交一个空闲接收端点，调用方保证已与本路中断互斥。 */
bool CanRx_Arm(Can_Device *dev, uint16_t index);
/**
 * @brief 总线恢复或续发失败后，在任务临界区重试尚未提交的队首。
 * @return 若硬件永久拒绝该帧，返回 true 通知任务在临界区外归还一个槽位。
 */
bool CanTx_Retry(Can_Device *dev);
/** @brief 在终止中断中释放唯一在途帧。Bus-Off 终止时禁止续发。 */
void CanTx_FinishFromISR(Can_Device *dev, bool success, BaseType_t *woken);
/** @brief HAL 中断回调，通过静态上下文和请求号核对事件归属。 */
void Can_Callback(hal_can_t *handle, const hal_can_event_info_t *info, void *context);

/** @brief 带 EFF 的 29 位或不带 EFF 的 11 位数据帧 ID。 */
static inline bool Can_DataId(uint32_t id)
{
    return ((id & (CAN_RTR_FLAG | CAN_ERR_FLAG)) == 0U) &&
           (((id & CAN_EFF_FLAG) != 0U) || (id <= CAN_SFF_MASK));
}

/** @brief 检查数据帧字节数是否能用一个合法 DLC 精确表示。 */
static inline bool Can_Length(uint8_t len, bool fd)
{
    return (len <= CAN_MAX_DLEN) ||
           (fd && ((len == 12U) || (len == 16U) || (len == 20U) || (len == 24U) ||
                   (len == 32U) || (len == 48U) || (len == 64U)));
}

#endif /* DRIVERS_CAN_INTERNAL_H */

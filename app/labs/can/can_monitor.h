/** @file can_monitor.h
 *  @brief 各实验 APP 共用读取逻辑，单独持有任务、计数和最近一帧。
 */
#ifndef CAN_MONITOR_H
#define CAN_MONITOR_H

#include "can_lab.h"

#if (CONFIG_CAN_LAB_ENABLE == 1)
#include "can.h"
#include "task.h"

/** @brief 区分实验消费者，避免按 BSP 内部订阅顺序猜测 APP 身份。 */
typedef enum
{
    CAN_MON_MOTOR = 0,
    CAN_MON_BMS,
    CAN_MON_DEBUG,
    CAN_MON_COUNT
} CanMonitorId;

/** @brief 在消费者任务中校验实际读出的副本。帧指针仅在调用期间有效。 */
typedef void (*CanMonitorCheck)(CanMonitorId id, const Can_Frame *frame);

/** @brief 一个 APP 的独立监视对象。运行时可在调试器中观察最近一帧及实际消费计数。 */
typedef struct
{
    CanMonitorId id;                      /**< 实验身份，和任务优先级、订阅次序无关。 */
    TaskHandle_t handle;                  /**< 仅用于读取任务栈余量。 */
    CanMonitorCheck volatile check;       /**< 默认空闲，内部回环期间按帧校验。 */
    volatile bool hold;                   /**< 模拟慢消费者，暂停取帧但保持订阅。 */
    volatile bool held;                   /**< 任务已经离开 Can_Read 并确认暂停。 */
    const Can_SubResources *subscription;  /**< 已注册的 APP 队列描述符。 */
    StaticTask_t task;                     /**< 本 APP 消费任务的静态控制块。 */
    StackType_t stack[512];                /**< 任务栈，深度按 StackType_t 元素计。 */
    volatile Can_Frame last;               /**< 最后一次成功读取的帧，建议暂停调试后查看。 */
    volatile uint32_t count;               /**< 实际读出次数，与驱动投递数之差反映未读积压。 */
    volatile Can_Status status;            /**< 最近一次非超时的读取结果。 */
} CanMonitor;

/** @brief 实验任务观测入口。只记录已创建的任务，不参与 BSP 订阅和分发。 */
extern CanMonitor *g_canMonitors[CAN_MON_COUNT];

/**
 * @brief 为已注册的 APP 创建一个独立消费任务。
 * @param[in,out] monitor 静态任务资源和调试记录，subscription 已绑定。
 * @param[in] name FreeRTOS 任务名。
 * @param[in] priority 任务优先级。
 * @return 创建成功返回 pdPASS，失败返回 pdFAIL。
 */
BaseType_t CanMonitor_Start(CanMonitor *monitor, const char *name, UBaseType_t priority);
#endif

#endif /* CAN_MONITOR_H */

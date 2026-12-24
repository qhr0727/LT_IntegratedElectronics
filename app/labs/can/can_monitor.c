/** @file can_monitor.c
 *  @brief 通过调试器观察每个订阅者的消费结果，无自动发送或串口打印。
 */
#include "can_monitor.h"

#if (CONFIG_CAN_LAB_ENABLE == 1)
static volatile bool s_stopRequested;
CanMonitor *g_canMonitors[CAN_MON_COUNT];

/**
 * @brief 请求三个示例任务在本轮读取返回后退出，供系统停机时调用。
 * @note 本函数不等待退出，也不关闭 CAN0。仍有读写时 Can_Deinit 会返回 CAN_BUSY。
 */
void CanLab_RequestStop(void)
{
    s_stopRequested = true;
}

/**
 * @brief 消费当前 APP 的独立队列，在任务上下文保存最近帧和计数。
 * @param[in,out] argument 创建任务时传入的 CanMonitor 指针，包含本 APP 的订阅描述符。
 * @note 100 ms 仅限制空队列等待。静默时定期检查退出请求，有数据时立即处理。
 */
static void MonitorTask(void *argument)
{
    CanMonitor *monitor = argument;
    Can_Frame frame;

    /* 有限等待保证安静总线上也能响应停机。报文一到，队列立即唤醒任务。 */
    while (!s_stopRequested)
    {
        /* 等到当前读操作返回后才确认暂停。压测端收到确认后才开始发送。 */
        if (monitor->hold)
        {
            monitor->held = true;
            vTaskDelay(1U);
            continue;
        }
        monitor->held = false;
        const Can_Status status = Can_Read(monitor->subscription, &frame, pdMS_TO_TICKS(100U));
        if (CAN_TIMEOUT == status)
        {
            continue;
        }
        monitor->status = status;
        if (CAN_OK == status)
        {
            /* 先校验，再提交消费计数。控制任务据此判断本批校验是否已全部结束。 */
            CanMonitorCheck check = monitor->check;
            if (NULL != check)
            {
                check(monitor->id, &frame);
            }
            monitor->last = frame;
            ++monitor->count;
        }
        else if (CAN_NOT_READY == status)
        {
            /* 给尚未启动完毕的 Can0Rx 运行机会，避免高优先级消费者反复空转。 */
            vTaskDelay(1U);
        }
        else
        {
            break;
        }
    }
    /* 先让 Can_Read 正常返回并释放活跃计数，再由当前任务自行退出。 */
    monitor->handle = NULL;
    vTaskDelete(NULL);
}

/**
 * @brief 用 APP 自己持有的栈和控制块创建消费任务，各实例只共用任务入口。
 * @param[in,out] monitor 已指定订阅资源的静态监视对象，直接作为任务参数传递。
 * @param[in] name 用于在调试器中区分消费者的任务名。
 * @param[in] priority 消费任务优先级，独立于硬件 IRQ 优先级。
 * @return 创建任务成功返回 pdPASS，失败返回 pdFAIL。
 */
BaseType_t CanMonitor_Start(CanMonitor *monitor, const char *name, UBaseType_t priority)
{
    if ((monitor->id >= CAN_MON_COUNT) || (NULL != g_canMonitors[monitor->id]))
    {
        return pdFAIL;
    }
    monitor->handle = xTaskCreateStatic(MonitorTask, name, ARRAY_SIZE(monitor->stack),
                                         monitor, priority, monitor->stack, &monitor->task);
    if (NULL == monitor->handle)
    {
        return pdFAIL;
    }
    g_canMonitors[monitor->id] = monitor;
    return pdPASS;
}
#endif

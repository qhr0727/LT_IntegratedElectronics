/**
 * @file    app_freertos.c
 * @brief   FreeRTOS 内核钩子。
 * @details 实现空闲、系统节拍、内存分配失败和任务栈溢出钩子。
 */

#include "FreeRTOS.h"
#include "task.h"

/*==================================================================================================
*                                       GLOBAL FUNCTIONS
==================================================================================================*/

/**
 * @brief FreeRTOS 空闲任务钩子。
 * @details 由空闲任务在任务上下文中调用，默认不执行额外处理。
 * @pre configUSE_IDLE_HOOK 配置为 1。
 * @note 不得调用可能阻塞或挂起空闲任务的接口，且应及时返回。
 */
void vApplicationIdleHook(void)
{

}

/**
 * @brief FreeRTOS 系统节拍钩子。
 * @details 由内核在 tick 中断上下文中调用，默认不执行额外处理。
 * @pre configUSE_TICK_HOOK 配置为 1。
 * @note 处理应保持简短且不得阻塞；如需调用 FreeRTOS API，应使用允许在中断上下文中调用的接口。
 */
void vApplicationTickHook(void)
{

}

/**
 * @brief 处理 FreeRTOS 堆内存分配失败。
 * @details pvPortMalloc() 分配失败时调用；按内核中断优先级阈值屏蔽中断并进入无限循环，不返回调用方。
 * @pre configUSE_MALLOC_FAILED_HOOK 配置为 1。
 * @note 当前 Cortex-M7 移植使用 BASEPRI 屏蔽中断；优先级高于 configMAX_SYSCALL_INTERRUPT_PRIORITY（数值更小）的中断仍可执行。
 * @note 需检查申请大小、堆使用情况及分配释放路径，再判断是否调整堆容量。
 */
void vApplicationMallocFailedHook(void)
{
    /* 按 FreeRTOS 中断优先级阈值屏蔽中断。 */
    taskDISABLE_INTERRUPTS();

    /* 分配失败后停留在无限循环中，供调试定位。 */
    for (;;)
    {
        /* 检查申请大小、堆容量和分配释放路径，确认失败原因。 */
    }
}

/**
 * @brief 处理 FreeRTOS 检测到的任务栈异常。
 * @param[in] pxTask 触发栈溢出检测的任务句柄。
 * @param[in] pcTaskName 触发栈溢出检测的任务名称。
 * @details 内核检测到任务栈异常时调用；按内核中断优先级阈值屏蔽中断并进入无限循环，不返回调用方。
 * @pre configCHECK_FOR_STACK_OVERFLOW 配置为非零检测模式（1 或 2）。
 * @note 当前 Cortex-M7 移植使用 BASEPRI 屏蔽中断；优先级高于 configMAX_SYSCALL_INTERRUPT_PRIORITY（数值更小）的中断仍可执行。
 * @note 栈或任务控制块损坏时，任务句柄和名称可能不可靠，仅作故障定位参考。
 * @note 需检查栈使用量及越界写，再判断是否调整任务栈大小。
 */
void vApplicationStackOverflowHook(TaskHandle_t pxTask, char *pcTaskName)
{
    (void)pxTask;
    (void)pcTaskName;

    /* 按 FreeRTOS 中断优先级阈值屏蔽中断。 */
    taskDISABLE_INTERRUPTS();

    /* 检测到栈异常后停留在无限循环中，供调试定位。 */
    for (;;)
    {
        /* 检查栈使用量及越界写，确认故障原因。 */
    }
}

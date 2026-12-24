/*==================================================================================================
* Project : RTD AUTOSAR 4.9
* Platform : CORTEXM
* Peripheral : S32K3XX
* Dependencies : none
*
* Autosar Version : 4.9.0
* Autosar Revision : ASR_REL_4_9_REV_0000
* Autosar Conf.Variant :
* SW Version : 7.0.1
* Build Version : S32K3_RTD_7_0_1_D2602_ASR_REL_4_9_REV_0000_20260206
*
* Copyright 2020 - 2026 NXP
*
* NXP Confidential and Proprietary. This software is owned or controlled by NXP and may only be
*   used strictly in accordance with the applicable license terms. By expressly
*   accepting such terms or by downloading, installing, activating and/or otherwise
*   using the software, you are agreeing that you have read, and that you agree to
*   comply with and are bound by, such license terms. If you do not agree to be
*   bound by the applicable license terms, then you may not retain, install,
*   activate or otherwise use the software.
==================================================================================================*/

/**
*   @file main.c
*
*   @addtogroup main_module main module documentation
*   @{
*/

/*==================================================================================================
*                                         INCLUDE FILES
* 1) project interfaces
* 2) RTD platform interfaces (alphabetical order)
* 3) FreeRTOS interfaces (FreeRTOS.h before task.h)
==================================================================================================*/
#include "project_config.h"
#include "uart_channels.h"
#include "jy901s.h"
#include "sbus.h"
#if (CONFIG_CYBERGEAR_ENABLE == 1)
#include "cybergear/cybergear_app.h"
#include "protocol/board_can.h"
#include "sensor_report.h"
#else
#include "lab_test.h"
#include "can_bench.h"
#endif
#include "stm.h"

#include "Clock_Ip.h"
#include "IntCtrl_Ip.h"
#include "Mcal.h"
#include "OsIf.h"
#include "S32K39_DCM_GPR.h"
#include "S32K39_DMA.h"

/** @brief 在调试器中定位启动失败步骤。进入调度器前写入最后一个状态。 */
typedef enum
{
    BOOT_CLOCK = 1,
    BOOT_TIMER,
    BOOT_DMA,
    BOOT_UART_HOST,
    BOOT_UART_JY901S,
    BOOT_UART_SBUS,
    BOOT_UART_REPORT,
    BOOT_CAN,
    BOOT_APPLICATIONS,
    BOOT_SCHEDULER,
    BOOT_SCHEDULER_RETURNED
} BootStage;

static volatile BootStage s_bootStage __attribute__((section(".mcal_bss_no_cacheable")));

/**
 * @brief 初始化 Empty 的时钟、系统计时器和单核 DMA 公共环境。
 * @return 初始化成功返回 true。失败后保留当前步骤供调试器检查。
 * @note 仅安装 STM0 中断。UART、CAN 和 DMA 的引脚、通道及中断由框架 HAL 独占。
 */
static bool Platform_Init(void)
{
    static const IntCtrl_Ip_IrqConfigType timerIrq[] = {
        {STM0_IRQn, (boolean)TRUE, 5U, &STM_0_ISR}
    };
    static const IntCtrl_Ip_CtrlConfigType irqConfig = {1U, timerIrq};

    s_bootStage = BOOT_CLOCK;
    if (Clock_Ip_Init(&Clock_Ip_aClockConfig[0U]) != CLOCK_IP_SUCCESS)
    {
        return false;
    }

    s_bootStage = BOOT_TIMER;
    STM_Init();
    OsIf_Init(NULL_PTR);
    if (IntCtrl_Ip_Init(&irqConfig) != INTCTRL_IP_STATUS_SUCCESS)
    {
        return false;
    }

    s_bootStage = BOOT_DMA;
    /* 未运行的 M7_2 不能冻结 eDMA0。调试暂停跟随 M7_0，单路错误不暂停整个控制器。 */
    IP_DCM_GPR->DCMRWD12 |= DCM_GPR_DCMRWD12_EDMA_DBG_DIS_CM7_2_MASK;
    IP_EDMA_0->CSR = (IP_EDMA_0->CSR | DMA_CSR_EDBG_MASK) &
                     ~(DMA_CSR_HALT_MASK | DMA_CSR_HAE_MASK);
    return (IP_EDMA_0->CSR & (DMA_CSR_HALT_MASK | DMA_CSR_HAE_MASK)) == 0U;
}

/** @brief 调度器启动前逐路完成硬件绑定，再由各应用注册收发任务。 */
static bool Applications_Init(void)
{
    s_bootStage = BOOT_UART_HOST;
    if (!Uart_InitHardware(APP_UART_HOST))
    {
        return false;
    }
    s_bootStage = BOOT_UART_JY901S;
    if (!Uart_InitHardware(APP_UART_JY901S))
    {
        return false;
    }
    s_bootStage = BOOT_UART_SBUS;
    if (!Uart_InitHardware(APP_UART_SBUS))
    {
        return false;
    }
#if (CONFIG_CYBERGEAR_ENABLE == 1)
    s_bootStage = BOOT_UART_REPORT;
    if (!Uart_InitHardware(APP_UART_REPORT))
    {
        return false;
    }
    s_bootStage = BOOT_CAN;
    if (CAN_OK != BoardCan_Init())
    {
        return false;
    }
    s_bootStage = BOOT_APPLICATIONS;
    return (pdPASS == CyberGearApp_Init()) && (pdPASS == Jy901s_Init()) &&
           (pdPASS == Sbus_Init()) && (pdPASS == SensorReport_Init());
#else
    s_bootStage = BOOT_APPLICATIONS;
    CanBench_Init();
    return (LabTest_Init() == pdPASS) && (Jy901s_Init() == pdPASS) && (Sbus_Init() == pdPASS);
#endif
}

/** @brief 启动选定的应用组合，初始化失败时保留 s_bootStage。 */
int main(void)
{
    if (Platform_Init() && Applications_Init())
    {
        s_bootStage = BOOT_SCHEDULER;
        vTaskStartScheduler();
        s_bootStage = BOOT_SCHEDULER_RETURNED;
    }
    taskDISABLE_INTERRUPTS();
    for (;;)
    {
        /* 在调试器中查看 s_bootStage。 */
    }
}

/** @} */

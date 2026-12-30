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

/** @file main.c
 *  @brief 初始化平台，绑定 HOST 串口和 CAN 总线，再启动所选应用。
 */
#include <stdbool.h>
#include "FreeRTOS.h"
#include "task.h"
#include "project_config.h"
#include "hal_platform.h"
#include "uart_channels.h"

#include "lan8651/lan8651_app.h"

#if defined(CONFIG_SENSOR_REPORT_ENABLE) && (CONFIG_SENSOR_REPORT_ENABLE == 1)
#include "button/button.h"
#include "jy901s/jy901s.h"
#include "labs/sensor_report.h"
#include "sbus/sbus.h"
#endif

#if (CONFIG_CYBERGEAR_ENABLE == 1)
#include "cybergear/cybergear_app.h"
#include "protocol/board_can.h"
#else
#include "can_bench.h"
#include "lab_test.h"
#endif

/** @brief 启动失败时，在调试器中查看最后进入的步骤。 */
typedef enum
{
    BOOT_PLATFORM = 1,
    BOOT_UART_HOST,
    BOOT_CAN,
    BOOT_APPLICATIONS,
    BOOT_SCHEDULER,
    BOOT_SCHEDULER_RETURNED,
    BOOT_SENSOR_UARTS,
    BOOT_SENSOR_APPS
} BootStage;

static volatile BootStage s_bootStage;

static bool Applications_Init(void)
{
    s_bootStage = BOOT_UART_HOST;
    if (!Uart_InitHardware(APP_UART_HOST))
    {
        return false;
    }

#if defined(CONFIG_SENSOR_REPORT_ENABLE) && (CONFIG_SENSOR_REPORT_ENABLE == 1)
    s_bootStage = BOOT_SENSOR_UARTS;
    if (!Uart_InitHardware(APP_UART_JY901S)) { return false; }
#if !defined(BOARD_SR5E1E3)
    if (!Uart_InitHardware(APP_UART_SBUS)) { return false; }
#endif
    if (!Uart_InitHardware(APP_UART_REPORT)) { return false; }
#endif

    s_bootStage = BOOT_CAN;
#if (CONFIG_CYBERGEAR_ENABLE == 1)
    if (BoardCan_Init() != CAN_OK)
    {
        return false;
    }
#else
    /* 台架应用自行初始化同一条 CAN 总线并安装测试过滤器。 */
    CanBench_Init();
#endif

    s_bootStage = BOOT_APPLICATIONS;
#if (CONFIG_CYBERGEAR_ENABLE == 1)
    if (CyberGearApp_Init() != pdPASS)
    {
        return false;
    }
#else
    if (LabTest_Init() != pdPASS)
    {
        return false;
    }
#endif

#if defined(CONFIG_SENSOR_REPORT_ENABLE) && (CONFIG_SENSOR_REPORT_ENABLE == 1)
    s_bootStage = BOOT_SENSOR_APPS;
    if (Jy901s_Init() != pdPASS) { return false; }
#if !defined(BOARD_SR5E1E3)
    if ((Sbus_Init() != pdPASS) || (Button_Init() != pdPASS)) { return false; }
#endif
#if (CONFIG_CYBERGEAR_ENABLE == 1)
    if (SensorReport_Init() != pdPASS) { return false; }
#endif
    s_bootStage = BOOT_APPLICATIONS;
#endif

    if (Lan8651App_Init() != pdPASS)
    {
        return false;
    }

    return true;
}

int main(void)
{
    s_bootStage = BOOT_PLATFORM;
    if ((hal_platform_init() == HAL_STATUS_OK) && Applications_Init())
    {
        s_bootStage = BOOT_SCHEDULER;
        vTaskStartScheduler();
        s_bootStage = BOOT_SCHEDULER_RETURNED;
    }

    taskDISABLE_INTERRUPTS();
    for (;;)
    {
        /* 保留 s_bootStage 供调试器检查。 */
    }
}

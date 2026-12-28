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

#if defined(BOARD_SR5E1E3)
#include "devices.h"
#include "lan8651_spi_test.h"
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
    BOOT_SCHEDULER_RETURNED
} BootStage;

static volatile BootStage s_bootStage;

#if defined(BOARD_SR5E1E3)
/* Optional board services must not block the existing UART/CAN applications. */
static volatile int s_storageInit;
static volatile BaseType_t s_spiTestInit;
#endif

static bool Applications_Init(void)
{
    s_bootStage = BOOT_UART_HOST;
    if (!Uart_InitHardware(APP_UART_HOST))
    {
        return false;
    }

    s_bootStage = BOOT_CAN;
#if (CONFIG_CYBERGEAR_ENABLE == 1)
    if (BoardCan_Init() != CAN_OK)
    {
        return false;
    }
    s_bootStage = BOOT_APPLICATIONS;
    return CyberGearApp_Init() == pdPASS;
#else
    /* 台架应用自行初始化同一条 CAN 总线并安装测试过滤器。 */
    CanBench_Init();
    s_bootStage = BOOT_APPLICATIONS;
    return LabTest_Init() == pdPASS;
#endif
}

int main(void)
{
    s_bootStage = BOOT_PLATFORM;
    if ((hal_platform_init() == HAL_STATUS_OK) && Applications_Init())
    {
#if defined(BOARD_SR5E1E3)
        s_storageInit = devices_storage_init();
        s_spiTestInit = Lan8651SpiTest_Init();
#endif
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

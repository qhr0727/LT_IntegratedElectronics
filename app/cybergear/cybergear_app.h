/**
 * @file cybergear_app.h
 * @brief 单台电机调试应用。上层自行使用电机库时只需包含 cybergear.h。
 */
#ifndef CYBERGEAR_APP_H
#define CYBERGEAR_APP_H

#include "project_config.h"
#include "FreeRTOS.h"

#if (CONFIG_CYBERGEAR_ENABLE == 1)
/**
 * @brief 注册 CAN0 订阅、UART1 文本收发和唯一的电机控制任务。
 * @pre BoardCan_Init 和 Uart_InitHardware 已完成，调度器尚未启动。
 * @return pdPASS 表示资源均注册成功，失败时停止启动，禁止重复注册。
 */
BaseType_t CyberGearApp_Init(void);
#endif

#endif /* CYBERGEAR_APP_H */

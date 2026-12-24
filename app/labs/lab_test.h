/**
 * @file lab_test.h
 * @brief 板载 UART1 综合收发实验的初始化入口。
 */
#ifndef LAB_TEST_H
#define LAB_TEST_H

#include "FreeRTOS.h"
#include "project_config.h"

#if (APP_TEST_ENABLE == 1)
/** @brief 调度器启动前注册 UART1 收发，创建实验任务并请求启动接收。 */
BaseType_t LabTest_Init(void);

#endif /* APP_TEST_ENABLE == 1 */
#endif /* LAB_TEST_H */

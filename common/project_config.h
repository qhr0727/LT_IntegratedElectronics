/**
 * @file    project_config.h
 * @brief   工程全局配置宏。
 * @details 供各层按需引用，仅定义工程配置，不保存模块运行状态。
 */

#ifndef PROJECT_CONFIG_H
#define PROJECT_CONFIG_H


// 定义此工程使用SMP架构与否 0表示单核工程,1表示SMP多核工程
#define CONFIG_SMP 0

#ifndef CONFIG_SMP
#define CONFIG_SMP 0
#endif
#if (CONFIG_SMP != 0) && (CONFIG_SMP != 1)
#error "CONFIG_SMP must be 0 or 1"
#endif


/* 电机 CLI 和原台架测试都独占 UART1 与 CAN0，编译时只选择一组。 */
#ifndef CONFIG_CYBERGEAR_ENABLE
#define CONFIG_CYBERGEAR_ENABLE 1
#endif
#if (CONFIG_CYBERGEAR_ENABLE == 1)
#define APP_TEST_ENABLE      0
#define CYBERGEAR_HOST_ID    0x7EU
#define CYBERGEAR_MOTOR_ID   0x01U
#elif (CONFIG_CYBERGEAR_ENABLE == 0)
#define APP_TEST_ENABLE      1
#else
#error "CONFIG_CYBERGEAR_ENABLE must be 0 or 1"
#endif

/* 保留框架 CanBench，不启用原 Empty 的 RTD 压测。 */
#define CONFIG_CAN_LAB_ENABLE 0

#endif /* PROJECT_CONFIG_H */

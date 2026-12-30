/**
 * @file sensor_report.h
 * @brief JY901S 和 SBUS 的串口状态报告。
 */
#ifndef APP_SENSOR_REPORT_H
#define APP_SENSOR_REPORT_H

#include <stddef.h>
#include "FreeRTOS.h"
#include "project_config.h"

/**
 * @brief 按 SBUS、JY901S 的顺序生成两行 CRLF 文本。
 * @param[out] text 存放完整报告的缓冲区。
 * @param[in] size 缓冲区容量，包含字符串结束符。
 * @return 成功时返回不含结束符的字节数，参数无效或空间不足时返回 0。
 * @note 航向补偿保留首次有效上报的时间，只能由当前模式的一个上报任务调用。
 */
size_t SensorReport_Format(char *text, size_t size);

#if (CONFIG_CYBERGEAR_ENABLE == 1)
/**
 * @brief 注册逻辑 UART3（396 的 LPUART2）发送资源，周期上报传感器和 SW1 计数。
 * @pre 调度器尚未启动，上报串口、JY901S、SBUS 和启用的按键应用已初始化。
 * @return 成功返回 pdPASS，注册任一任务失败返回 pdFAIL。
 */
BaseType_t SensorReport_Init(void);
#endif

#endif /* APP_SENSOR_REPORT_H */

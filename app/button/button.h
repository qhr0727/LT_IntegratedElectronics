/** @file button.h  板载 SW1 的消抖和累计按下次数。 */
#ifndef APP_BUTTON_H
#define APP_BUTTON_H

#include <stdint.h>
#include "FreeRTOS.h"

/** 调度器启动前调用一次。 */
BaseType_t Button_Init(void);

/** 任务上下文读取本次启动以来的按下次数。 */
uint32_t Button_GetPressCount(void);

#endif /* APP_BUTTON_H */

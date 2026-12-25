#ifndef BSP_HAL_PLATFORM_H
#define BSP_HAL_PLATFORM_H

#include "hal_def.h"

/**
 * 初始化平台时钟、中断和 HAL 时基。由当前单板提供实现。
 * 在外设驱动绑定和调度器启动前调用一次。
 */
hal_status_t hal_platform_init(void);

#endif /* BSP_HAL_PLATFORM_H */

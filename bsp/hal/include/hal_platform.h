#ifndef BSP_HAL_PLATFORM_H
#define BSP_HAL_PLATFORM_H

#include "hal_def.h"

/** 复位事件的原始标志位，位定义由平台提供。 */
typedef struct
{
    uint32_t functional;
    uint32_t destructive;
} hal_platform_reset_flags_t;

/**
 * 初始化平台时钟、中断和 HAL 时基。由当前单板提供实现。
 * 在外设驱动绑定和调度器启动前调用一次。
 */
hal_status_t hal_platform_init(void);

/** 读取复位事件，保留硬件中的标志位。不支持时返回 HAL_STATUS_NOT_SUPPORTED。 */
hal_status_t hal_platform_get_reset_flags(hal_platform_reset_flags_t *flags);

/** 请求系统复位。若调用返回，HAL_STATUS_OK 仅表示已发出请求。 */
hal_status_t hal_platform_reset(void);

#endif /* BSP_HAL_PLATFORM_H */

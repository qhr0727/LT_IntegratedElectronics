/**
 * @file loopback.c
 * @brief 仅供 --can-loopback 镜像链接。保持框架的 Board、HAL 和 Drivers 原样。
 */
#include "hal_can.h"

static bool s_active;

hal_status_t __real_hal_can_init(uint16_t instance, const hal_can_config_t *config, hal_can_t **handle);

/** @brief 仅给 CAN0 的初始化副本选择内部回环，保留所有其他硬件参数。 */
hal_status_t __wrap_hal_can_init(uint16_t instance, const hal_can_config_t *config, hal_can_t **handle)
{
    if ((instance != 0U) || (config == NULL)) { return HAL_STATUS_INVALID_PARAM; }
    hal_can_config_t local = *config;
    local.mode = HAL_CAN_MODE_LOOPBACK;
    const hal_status_t result = __real_hal_can_init(instance, &local, handle);
    s_active = (result == HAL_STATUS_OK);
    return result;
}

/** @brief 仅当链接器确实拦截过初始化且回环配置已被接受时才允许主动发送。 */
bool CanLoopback_Active(void)
{
    return s_active;
}

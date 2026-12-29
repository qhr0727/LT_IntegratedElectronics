/**
 * @file    freertos_user_config.h
 * @brief   CT 生成配置之外的 FreeRTOS 用户扩展配置。
 */

#ifndef FREERTOS_USER_CONFIG_H
#define FREERTOS_USER_CONFIG_H

/* 仅网络固件目标覆盖 CT 默认的 8 KiB，保留其他单板的配置。 */
#ifdef S32K396_LAN_HEAP_BYTES
#undef configTOTAL_HEAP_SIZE
#define configTOTAL_HEAP_SIZE ((size_t)S32K396_LAN_HEAP_BYTES)
#endif

#endif /* FREERTOS_USER_CONFIG_H */

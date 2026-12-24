/**
 * @file s32k396_can_platform.h
 * @brief S32K396 FlexCAN 的 176 LQFP 引脚、M7_0 中断和增强位时序。仅限本移植层使用。
 */
#ifndef BSP_S32K396_CAN_PLATFORM_H
#define BSP_S32K396_CAN_PLATFORM_H

#include "hal_can.h"

/** @brief 校验引脚复用、优先级、时钟门、向量表及中断路由，不改变硬件。 */
hal_status_t S32_CanReady(uint16_t instance, const hal_can_config_t *config);

/**
 * @brief 保存并接管两路引脚和本实例的总线、MB 0～31 两条中断线。
 * @pre S32_CanReady 已成功，实例由调用者独占，调用期间持有移植层锁。
 */
void S32_CanAttach(uint16_t instance, const hal_can_config_t *config, void (*handler)(void));

/** @brief 恢复接管前的向量、优先级及引脚配置。调用前须屏蔽外设事件并持有移植层锁。 */
void S32_CanDetach(uint16_t instance);

/**
 * @brief 校验位速率组合，可选地写入增强位时序和收发器延迟补偿寄存器。
 * @param[in] instance 物理控制器编号。
 * @param[in] protocol 总线协议，只有 FD+BRS 使用独立的数据段位速率。
 * @param[in] nominal 仲裁段位速率，单位 bit/s。
 * @param[in] data 数据段位速率，未启用 BRS 时必须为 0。
 * @param[in] apply 为 false 时不访问外设。为 true 时由调用方保证控制器处于冻结态、CTRL2.BTE 为 1。
 * @return 仅在可精确生成两段速率时返回 HAL_STATUS_OK。失败时不修改寄存器。
 */
hal_status_t S32_CanTiming(uint16_t instance, hal_can_protocol_t protocol,
                            uint32_t nominal, uint32_t data, bool apply);

/** @brief 检查总线和消息缓冲区中断是否可接管。PTB0、PTB1 与 LPUART0 互斥。 */
bool S32_CanIrqsReady(uint16_t instance, bool usesUart0Pads);

/** @brief 安装两条同优先级中断向量并登记与 LPUART0 共用的引脚。 */
void S32_CanEnableIrqs(uint16_t instance, uint8_t priority, void (*handler)(void), bool usesUart0Pads);

/** @brief 归还本实例的中断向量并释放共用引脚的占用标记。 */
void S32_CanDisableIrqs(uint16_t instance);

#endif /* BSP_S32K396_CAN_PLATFORM_H */

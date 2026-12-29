/**
 * @file s32k396_internal.h
 * @brief S32K396 M7_0 移植层内部接口，仅依赖 NXP 设备头和标准 C 类型。
 */
#ifndef BSP_S32K396_INTERNAL_H
#define BSP_S32K396_INTERNAL_H

#include <stdbool.h>
#include <stdint.h>
#include "hal_dma.h"

/** @brief 保存 PRIMASK 并屏蔽可屏蔽中断。调用方须成对还原，锁内禁止等待外设或回调。 */
uint32_t S32_Lock(void);
void S32_Unlock(uint32_t key);
void S32_Barrier(void);

/** @brief 检查硬件优先级范围。允许调用内核的优先级由 Drivers 进一步约束。 */
bool S32_ValidPriority(uint8_t priority);

/** @brief 检查时钟门、核路由和向量表，避免访问尚未上电的外设。 */
bool S32_UartReady(uint16_t instance);
bool S32_DmaReady(uint8_t physical);

/** 调用者持锁。仅接管尚未占用的 LPSPI0/1 与 SIUL2 分组向量。 */
bool S32_TryEnableIrq(uint32_t irq, uint8_t priority, void (*entry)(void));
/** 由固定总线路由占用的引脚不能作为独立 GPIO。软件片选由 GPIO 管理。 */
bool S32_IsBusPin(uint16_t port, uint16_t pin);

/** @brief 安装或还原当前向量表中的中断入口，在受保护的初始化或释放路径使用。 */
void S32_EnableIrq(uint32_t irq, uint8_t priority);
void S32_DisableIrq(uint32_t irq);

/** @brief 读取启动环境提供的 1 MHz STM0，不占用比较通道或重置计数器。 */
bool S32_TimeReady(void);
uint32_t S32_NowUs(void);

/**
 * @brief 同步复核 UART 独占的普通发送 DMA，调用方须持有移植层锁。
 * @param[in] dma 当前托管 TX 的 DMA 通道。
 * @param[out] remaining 仅在返回 ERROR 终态时写入停稳后的剩余元素数。
 * @return RUNNING 仍占用源缓冲区，errors 非零时表示故障尚未停稳。
 */
hal_dma_status_t S32_DmaTxResult(hal_dma_t *dma, size_t *remaining);

/** @brief 中断入口由移植层安装，同一向量不得再交给其他驱动。 */
void S32_Uart0_Irq(void);
void S32_Uart1_Irq(void);
void S32_Uart2_Irq(void);
void S32_Uart3_Irq(void);
void S32_Dma0_Ch0_Ch1_Irq(void);
void S32_Dma0_Ch2_Ch3_Irq(void);
void S32_Dma0_Ch16_Ch17_Irq(void);
void S32_Dma0_Ch18_Ch19_Irq(void);

#endif /* BSP_S32K396_INTERNAL_H */

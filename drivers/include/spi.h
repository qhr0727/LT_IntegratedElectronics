/**
 * @file spi.h
 * @brief 基于 FreeRTOS 的同步全双工 SPI 事务。通道号是所选 Board 配置表的逻辑下标。
 */
#ifndef DRIVERS_SPI_H
#define DRIVERS_SPI_H

#include <stddef.h>
#include <stdint.h>
#include "FreeRTOS.h"

#ifdef __cplusplus
extern "C" {
#endif

#define SPI_TRANSFER_CAPACITY 544U /**< 每个片选周期的最大字节数，还受所选控制器能力限制。 */

typedef enum
{
    SPI_OK = 0,
    SPI_ERROR,            /**< 硬件出错、恢复失败或未能创建静态内核对象。 */
    SPI_BUSY,             /**< 重复初始化或所需硬件资源已占用。 */
    SPI_TIMEOUT,          /**< 未在等待预算内取得互斥量或完成事务。 */
    SPI_INVALID_PARAM,    /**< 通道、板表参数、缓冲区或长度无效。 */
    SPI_NOT_INITIALIZED,  /**< 尚未成功绑定该逻辑通道。 */
    SPI_NOT_READY,        /**< 调用时机不符或硬件未就绪。 */
    SPI_NOT_SUPPORTED     /**< 所选硬件无法满足配置或传输要求。 */
} Spi_Status;

/** @brief 调度前串行初始化一次。按板表分别选择发送与接收的中断或 DMA 方式。 */
Spi_Status Spi_InitHardware(uint16_t channel);

/**
 * @brief 在任务中独占控制器，完成一次片选周期。禁止在 ISR 中调用。
 * @param[in] channel 已初始化的逻辑通道。
 * @param[in] tx 发送区，可为空，空时输出板表的填充值。
 * @param[out] rx 接收区，可为空，空时丢弃收到的数据。允许与发送区重叠。
 * @param[in] length 非零字节数，不超过 SPI_TRANSFER_CAPACITY。
 * @param[in] timeout 获取互斥量和等待完成共享的节拍预算。0 仅立即尝试，portMAX_DELAY 无限等待。
 * @param[out] transferred 可为空。实际交付的完整字节数，失败时可能小于请求长度。
 * @return SPI_OK 表示已完成全部字节并撤销片选。失败时不自动重发。
 * @note 驱动持有独立的收发副本。返回后调用方即可复用缓冲区，包括硬件未能停稳时。
 */
Spi_Status Spi_Transfer(uint16_t channel, const uint8_t *tx, uint8_t *rx, size_t length,
                        TickType_t timeout, size_t *transferred);

#ifdef __cplusplus
}
#endif
#endif /* DRIVERS_SPI_H */

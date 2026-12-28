/**
 * @file spi_internal.h
 * @brief 一条 SPI 逻辑通道的静态资源。任务持有互斥量直至事务和故障处理结束。
 */
#ifndef DRIVERS_SPI_INTERNAL_H
#define DRIVERS_SPI_INTERNAL_H

#include "spi.h"
#include "hal_spi.h"
#include "task.h"
#include "semphr.h"

#if configNUMBER_OF_CORES != 1
#error "SPI requires single-core FreeRTOS"
#endif

typedef struct
{
    hal_spi_t *hal;
    size_t maxBytes;
    StaticSemaphore_t mutexStorage;
    StaticSemaphore_t doneStorage;
    SemaphoreHandle_t mutex;
    SemaphoreHandle_t done;
    volatile bool waiting;           /**< 启动前置位，中断或超时任务只能结束一次。 */
    hal_spi_status_t result;         /**< 中断在通知任务前保存本次事件快照。 */
    bool needsReset;                 /**< 停止失败，复位成功前禁止访问收发区。 */
    uint8_t tx[SPI_TRANSFER_CAPACITY];
    uint8_t rx[SPI_TRANSFER_CAPACITY];
} SpiBinding;

/** @brief 按板表下标查询静态对象。越界返回 NULL。 */
SpiBinding *SpiHw_Find(uint16_t channel);
/** @brief 将 HAL 返回值转换为 Drivers 状态。 */
Spi_Status Spi_MapStatus(hal_status_t status);
/** @brief 仅在中断中记录结果并唤醒任务。 */
void Spi_OnEvent(hal_spi_t *handle, const hal_spi_event_info_t *info, void *userData);

#endif /* DRIVERS_SPI_INTERNAL_H */

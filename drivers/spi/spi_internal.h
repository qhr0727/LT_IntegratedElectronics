/** @file spi_internal.h  总线独占硬件、信号量和数据副本，逻辑设备只保存参数和统计。 */
#ifndef DRIVERS_SPI_INTERNAL_H
#define DRIVERS_SPI_INTERNAL_H

#include "spi.h"
#include "hal_spi.h"
#include "task.h"
#include "semphr.h"

#if configNUMBER_OF_CORES != 1
#error "SPI requires single-core FreeRTOS"
#endif

typedef struct SpiBus SpiBus;
typedef struct
{
    SpiBus *bus;
    hal_spi_device_config_t profile;
    uint32_t limitHz;
    Spi_Stats stats;
} SpiDevice;

struct SpiBus
{
    uint16_t instance;
    hal_spi_t *hal;
    size_t maxBytes;
    StaticSemaphore_t mutexStorage;
    StaticSemaphore_t doneStorage;
    SemaphoreHandle_t mutex;
    SemaphoreHandle_t done;
    size_t users;                  /**< 包括正在等锁的任务，非零时禁止改变绑定。 */
    bool managing;                 /**< 绑定或释放中，阻止新调用。 */
    bool releasing;                /**< 最后一条绑定释放失败，只允许重试释放。 */
    volatile bool needsReset;      /**< 硬件未停稳，复位前禁止复用收发区。 */
    volatile bool waiting;         /**< 仅接受当前请求的第一次通知。 */
    hal_spi_status_t result;

    SpiDevice *asyncDevice;        /**< 异步独占总线，直到同一任务收尾。 */
    TaskHandle_t owner;           /**< 领取异步结果时清空，asyncDevice 在交付完毕时清空。 */
    uint8_t *asyncRx;
    size_t asyncLength;

    uint8_t tx[SPI_TRANSFER_CAPACITY];
    uint8_t rx[SPI_TRANSFER_CAPACITY];
};

SpiDevice *SpiHw_Find(uint16_t channel);
Spi_Status Spi_MapStatus(hal_status_t status);
bool SpiHw_Reset(SpiBus *bus);
Spi_Status SpiHw_Select(SpiBus *bus, const hal_spi_device_config_t *profile);
void Spi_OnEvent(hal_spi_t *handle, const hal_spi_event_info_t *info, void *userData);

#endif /* DRIVERS_SPI_INTERNAL_H */

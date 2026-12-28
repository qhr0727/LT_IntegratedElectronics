/**
 * @file spi.h
 * @brief FreeRTOS SPI。一个逻辑通道代表一个有独立片选的设备，同控制器共享互斥量和收发区。
 * @note 所有接口禁止从 ISR 调用。除硬件绑定与释放外，在调度器运行期间由任务调用。
 */
#ifndef DRIVERS_SPI_H
#define DRIVERS_SPI_H

#include <stddef.h>
#include <stdint.h>
#include "FreeRTOS.h"

#ifdef __cplusplus
extern "C" {
#endif

#ifndef SPI_TRANSFER_CAPACITY
#define SPI_TRANSFER_CAPACITY 544U /**< 所有驱动编译单元须使用相同值，还受控制器上限限制。 */
#endif

typedef enum
{
    SPI_OK = 0,
    SPI_ERROR,            /**< 操作失败，故障未清除时须复位或重试。 */
    SPI_BUSY,             /**< 硬件资源被占用、总线正在管理或有异步请求待收尾。 */
    SPI_TIMEOUT,          /**< 等待互斥量或传输完成超时。 */
    SPI_INVALID_PARAM,    /**< 逻辑通道、参数、板表或长度无效。 */
    SPI_NOT_INITIALIZED,  /**< 尚未成功绑定该逻辑通道。 */
    SPI_NOT_READY,        /**< 调用时机、异步所有权或硬件状态不符。 */
    SPI_NOT_SUPPORTED     /**< 超出设备速率上限、硬件能力或静态总线容量。 */
} Spi_Status;

typedef enum { SPI_MODE_0 = 0, SPI_MODE_1, SPI_MODE_2, SPI_MODE_3 } Spi_Mode;
typedef enum { SPI_MSB_FIRST = 0, SPI_LSB_FIRST } Spi_BitOrder;

typedef struct
{
    uint8_t dataBits;
    Spi_BitOrder bitOrder;
} Spi_Frame;

/** 可修改的设备参数。资源、片选极性和中断/DMA 方式由板表固定。 */
typedef struct
{
    uint32_t maxHz;      /**< 请求的 SCK 上限，不能超过板表 max_hz。 */
    Spi_Mode mode;       /**< CPOL、CPHA 分别为模式编号的高位、低位。 */
    Spi_Frame frame;
    uint16_t dummyData;  /**< 仅接收时送出的填充值。 */
} Spi_Config;

typedef enum
{
    SPI_STATE_IDLE = 0,
    SPI_STATE_BUSY,          /**< 共享控制器正被本设备或其他设备使用。 */
    SPI_STATE_RESULT_READY,  /**< 本路异步通知已到，仍须 Wait 或 Abort。 */
    SPI_STATE_FAULT          /**< 控制器需恢复或重试释放。 */
} Spi_State;

/** 每个设备独立计数，重新绑定后清零。bytes 为已确认的字节数，含失败时的有效前缀。 */
typedef struct
{
    uint32_t completed; /**< 正常完成的事务数。 */
    uint32_t failed;    /**< 传输错误次数，不含超时和主动放弃。 */
    uint32_t timeouts;  /**< 同步等待总线或传输超时的次数。 */
    uint32_t aborted;   /**< 主动放弃的异步结果数。 */
    uint32_t bytes;
} Spi_Stats;

/** 一组连续的字节。tx 为空使用填充值，rx 为空丢弃该段输入。 */
typedef struct
{
    const uint8_t *tx;
    uint8_t *rx;
    size_t length;
} Spi_Segment;

/** 调度前或在任务中按板表绑定设备。相同控制器必须使用相同总线引脚、IRQ 和 DMA 资源。 */
Spi_Status Spi_InitHardware(uint16_t channel);
/** 调度前或在任务中释放设备。仍有调用或异步事务时返回 BUSY。最后一个设备释放物理控制器。 */
Spi_Status Spi_DeinitHardware(uint16_t channel);
/** 复位空闲的共享控制器，保留各个设备的参数和统计。 */
Spi_Status Spi_Reset(uint16_t channel);

/** 一次校验并应用整组配置，成功时才更新本设备副本。配置操作不会等待繁忙的总线。 */
Spi_Status Spi_Configure(uint16_t channel, const Spi_Config *config);
Spi_Status Spi_GetConfig(uint16_t channel, Spi_Config *config);
Spi_Status Spi_SetBaudrate(uint16_t channel, uint32_t maxHz);
/** 读取本设备分频后的实际 SCK，不拉起片选。 */
Spi_Status Spi_GetBaudrate(uint16_t channel, uint32_t *actualHz);
Spi_Status Spi_SetMode(uint16_t channel, Spi_Mode mode);
Spi_Status Spi_SetFrame(uint16_t channel, const Spi_Frame *frame);
/** 非阻塞快照。无需获取总线互斥量，即使其他设备正在传输也可查询。 */
Spi_Status Spi_GetState(uint16_t channel, Spi_State *state);
Spi_Status Spi_GetStats(uint16_t channel, Spi_Stats *stats);

/**
 * @brief 同步传输，独占控制器完成一个片选周期。tx、rx 可重叠或为空，length 为非零字节数。
 * @param timeout 取锁和等待完成共享的 tick 预算，0 仅立即尝试，portMAX_DELAY 无限等待。
 * @param transferred 可为空。实际确认的字节数，失败时可能小于请求长度。
 * @return SPI_OK 表示完成并撤销片选。存在尚未收尾的异步操作时返回 SPI_BUSY。
 * @note 失败不自动重发。使用独立收发副本，返回后调用方即可复用缓冲区。
 */
Spi_Status Spi_Transfer(uint16_t channel, const uint8_t *tx, uint8_t *rx, size_t length,
                        TickType_t timeout, size_t *transferred);

/** 多段合为一笔事务，仅一个片选周期。总长受单笔上限约束，描述符不得与接收区重叠。
 *  混合发送与填充段目前支持 8 位帧。timeout 和 transferred 的语义同 Spi_Transfer。 */
Spi_Status Spi_TransferSegments(uint16_t channel, const Spi_Segment *segments, size_t segmentCount,
                                TickType_t timeout, size_t *transferred);

/** 非阻塞启动一笔异步事务。成功仅表示受理，tx 已复制，rx 须保持有效至收尾。
 *  同一任务必须调用 Wait 或 Abort，收尾前整个控制器保留给本次请求。 */
Spi_Status Spi_TransferAsync(uint16_t channel, const uint8_t *tx, uint8_t *rx, size_t length);
/** 等待并交付异步结果。timeout 从本次等待起算，超时将中止并释放事务。仅查询请用 GetState。 */
Spi_Status Spi_Wait(uint16_t channel, TickType_t timeout, size_t *transferred);
/** 放弃本任务尚未收尾的异步结果，尝试停止传输，不写入用户 rx。已发出的字节无法撤回。 */
Spi_Status Spi_Abort(uint16_t channel);

#ifdef __cplusplus
}
#endif
#endif /* DRIVERS_SPI_H */

/**
 * @file board_spi.h
 * @brief SPI 逻辑通道的板级资源与默认通信参数。
 */
#ifndef BSP_BOARD_SPI_H
#define BSP_BOARD_SPI_H

#include <stdbool.h>
#include "board.h"

typedef enum
{
    BOARD_SPI_ROLE_MASTER = 0,
    BOARD_SPI_ROLE_SLAVE
} board_spi_role_t;

/** @brief 时钟极性和相位，按 CPOL、CPHA 两位编码。 */
typedef enum
{
    BOARD_SPI_MODE_0 = 0,
    BOARD_SPI_MODE_1,
    BOARD_SPI_MODE_2,
    BOARD_SPI_MODE_3
} board_spi_mode_t;

typedef enum
{
    BOARD_SPI_MSB_FIRST = 0,
    BOARD_SPI_LSB_FIRST
} board_spi_bit_order_t;

typedef struct
{
    uint8_t data_bits;               /**< 每帧的有效位数。 */
    board_spi_bit_order_t bit_order; /**< 帧内位序。 */
} board_spi_frame_config_t;

/**
 * @brief 每个表项描述一个设备。共享 instance 的主机设备使用不同的 cs_pin。
 * @note 同实例的三根总线引脚、角色、IRQ 优先级和两路 DMA 分配必须一致。
 *       BOARD_DMA_NONE 选择中断，0 是有效 DMA 通道。max_hz 同时作为初值和调速上限。
 *       板表可定义 BOARD_SPI_BUS_COUNT，按物理控制器数量预留静态收发资源。
 */
typedef struct
{
    uint16_t instance;              /**< SPI 物理实例号。 */
    board_pin_t sck_pin;
    board_pin_t miso_pin;
    board_pin_t mosi_pin;
    board_pin_t cs_pin;
    int16_t tx_dma_channel;
    int16_t rx_dma_channel;
    uint8_t irq_priority;           /**< SPI 及所用 DMA 通道的中断优先级。 */
    uint32_t max_hz;                /**< SCK 频率上限，单位 Hz。 */
    board_spi_role_t role;
    board_spi_mode_t mode;
    board_spi_frame_config_t frame;
    bool cs_active_high;            /**< true 为高电平选中。 */
    uint16_t dummy_data;            /**< 无发送缓冲区时的填充值。 */
} board_spi_config_t;

#endif /* BSP_BOARD_SPI_H */

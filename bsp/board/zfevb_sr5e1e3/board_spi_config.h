#ifndef BSP_BOARD_ZFEVB_SR5E1E3_SPI_CONFIG_H
#define BSP_BOARD_ZFEVB_SR5E1E3_SPI_CONFIG_H

#include "board_spi.h"

static const board_spi_config_t board_spi_configs[] = {
    /* SPI4: PG5/PG6/PG7, active-low GPIO CS on PG8. */
    [0] = {
        .instance       = 4U,
        .sck_pin        = { .port = 6U, .pin = 5U },
        .miso_pin       = { .port = 6U, .pin = 6U },
        .mosi_pin       = { .port = 6U, .pin = 7U },
        .cs_pin         = { .port = 6U, .pin = 8U },
        .tx_dma_channel = BOARD_DMA_NONE,
        .rx_dma_channel = BOARD_DMA_NONE,
        .irq_priority   = 4U,
        .max_hz         = 20000000U,
        .role           = BOARD_SPI_ROLE_MASTER,
        .mode           = BOARD_SPI_MODE_0,
        .frame          = { .data_bits = 8U, .bit_order = BOARD_SPI_MSB_FIRST },
        .dummy_data     = 0U,
        .cs_active_high = false
    }
};

#define BOARD_SPI_COUNT (sizeof(board_spi_configs) / sizeof(board_spi_configs[0]))
#define BOARD_SPI_BUS_COUNT 1U  /* 新增 SPI4 从设备只增加表项，共享锁、信号量和缓冲区。 */

#endif /* BSP_BOARD_ZFEVB_SR5E1E3_SPI_CONFIG_H */

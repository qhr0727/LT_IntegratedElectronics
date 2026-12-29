/** @file board_spi_config.h  S32K396 176LQFP，通道 0 对应 LAN8651。 */
#ifndef BOARD_S32K396_EMPTY_SPI_CONFIG_H
#define BOARD_S32K396_EMPTY_SPI_CONFIG_H

#include "board_spi.h"

static const board_spi_config_t board_spi_configs[] =
{
    /* LPSPI0，PTD11/10/12，PTA21 为软件片选，整个 TC6 事务持续选中。 */
    [0] = {
        .instance       = 0U,
        .sck_pin        = { .port = 3U, .pin = 11U },
        .miso_pin       = { .port = 3U, .pin = 10U },
        .mosi_pin       = { .port = 3U, .pin = 12U },
        .cs_pin         = { .port = 0U, .pin = 21U },
        .tx_dma_channel = BOARD_DMA_NONE,
        .rx_dma_channel = BOARD_DMA_NONE,
        .irq_priority   = 6U,
        .max_hz         = 20000000U,
        .role           = BOARD_SPI_ROLE_MASTER,
        .mode           = BOARD_SPI_MODE_0,
        .frame          = { .data_bits = 8U, .bit_order = BOARD_SPI_MSB_FIRST },
        .dummy_data     = 0U,
        .cs_active_high = false
    }
};

#define BOARD_SPI_COUNT (sizeof(board_spi_configs) / sizeof(board_spi_configs[0]))
#define BOARD_SPI_BUS_COUNT 1U

#endif /* BOARD_S32K396_EMPTY_SPI_CONFIG_H */

#ifndef TEST_BOARD_SPI_CONFIG_H
#define TEST_BOARD_SPI_CONFIG_H

#include "board_spi.h"

/* Virtual board. The first two channels share SPI4. The third has its own bus. */
#define BUS(port, instance_id, priority)                   \
    .instance = (instance_id), .irq_priority = (priority), \
    .sck_pin = { (port), 5 }, .miso_pin = { (port), 6 },  \
    .mosi_pin = { (port), 7 }, .role = BOARD_SPI_ROLE_MASTER, \
    .tx_dma_channel = BOARD_DMA_NONE, .rx_dma_channel = BOARD_DMA_NONE

static const board_spi_config_t board_spi_configs[] = {
    { BUS(6, 4, 4), .cs_pin = { 6, 8 }, .max_hz = 15000000,
      .mode = BOARD_SPI_MODE_0, .frame = { 8, BOARD_SPI_MSB_FIRST } },
    { BUS(6, 4, 4), .cs_pin = { 7, 8 }, .cs_active_high = true, .max_hz = 5000000, .dummy_data = 0xff,
      .mode = BOARD_SPI_MODE_3, .frame = { 8, BOARD_SPI_LSB_FIRST } },
    { BUS(1, 2, 6), .cs_pin = { 1, 8 }, .max_hz = 10000000,
      .mode = BOARD_SPI_MODE_2, .frame = { 8, BOARD_SPI_MSB_FIRST } },
    /* Duplicate CS, inconsistent common settings, illegal IRQ priority. */
    { BUS(6, 4, 4), .cs_pin = { 6, 8 }, .max_hz = 1000000, .frame = { 8, BOARD_SPI_MSB_FIRST } },
    { BUS(6, 4, 6), .cs_pin = { 7, 9 }, .max_hz = 1000000, .frame = { 8, BOARD_SPI_MSB_FIRST } },
    { BUS(6, 4, 2), .cs_pin = { 7, 2 }, .max_hz = 1000000, .frame = { 8, BOARD_SPI_MSB_FIRST } },
    /* A third physical instance exceeds the static bus pool. */
    { BUS(2, 3, 5), .cs_pin = { 2, 8 }, .max_hz = 1000000, .frame = { 8, BOARD_SPI_MSB_FIRST } }
};
#undef BUS
#define BOARD_SPI_COUNT (sizeof(board_spi_configs) / sizeof(board_spi_configs[0]))
#define BOARD_SPI_BUS_COUNT 2U

#endif

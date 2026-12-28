/** @file sr5e1_spi_internal.h  Private SPI controller and transaction state. */
#ifndef BSP_HAL_SR5E1_SPI_INTERNAL_H
#define BSP_HAL_SR5E1_SPI_INTERNAL_H

#include "hal_spi.h"
#include "hal_dma.h"
#include "hal_gpio.h"
#include "sr5e1_internal.h"
#include "sr5e1xx.h"

#define SR5E1_SPI_INSTANCE 4U
#ifndef SR5E1_SPI_CAPACITY
#define SR5E1_SPI_CAPACITY 544U
#endif
_Static_assert(SR5E1_SPI_CAPACITY > 0U && SR5E1_SPI_CAPACITY <= UINT16_MAX,
               "SPI4 buffer size must fit a DMA transfer");
#ifndef SR5E1_SPI_MAX_DEVICES
#define SR5E1_SPI_MAX_DEVICES 8U
#endif
_Static_assert(SR5E1_SPI_MAX_DEVICES >= 1U, "SPI4 requires at least one chip select");
/* Leave headroom in the receive FIFO when the CPU must drain 8-bit frames. */
#define SR5E1_SPI_RX_WINDOW 3U
#define SR5E1_SPI_IRQ_DMA_MASK (SPI_CR2_TXEIE | SPI_CR2_RXNEIE | SPI_CR2_ERRIE | \
                                 SPI_CR2_TXDMAEN | SPI_CR2_RXDMAEN)
#define SR5E1_SPI_ERRORS (SPI_SR_OVR | SPI_SR_MODF | SPI_SR_FRE)

typedef struct
{
    hal_pin_t pin;
    hal_gpio_t *gpio;    /* PG8 is permanently reserved and driven by the port. */
    bool active_high;
    bool bound;
} sr5e1_spi_cs_t;

struct hal_spi
{
    bool initialized;
    bool in_callback;
    bool releasing;
    hal_spi_config_t config;
    uint32_t actual_hz;
    sr5e1_spi_cs_t devices[SR5E1_SPI_MAX_DEVICES];
    sr5e1_spi_cs_t *selected;
    hal_dma_t *tx_dma;
    hal_dma_t *rx_dma;
    hal_spi_callback_t callback;
    void *context;

    hal_spi_status_t status;
    const uint8_t *tx;
    uint8_t *rx;
    size_t length;
    size_t sent;
    size_t tx_dma_end;
    bool rx_done;
    uint32_t drain_start;
    unsigned drain_attempts;
};

extern hal_spi_t SR5E1_SPI4;
void Vector110(void);

static inline bool SR5E1_SpiValid(const hal_spi_t *spi)
{
    return (spi == &SR5E1_SPI4) && spi->initialized;
}

static inline bool SR5E1_SpiBusy(const hal_spi_t *spi)
{
    return spi->in_callback || (spi->status.state == HAL_SPI_STATE_BUSY) ||
           (spi->status.state == HAL_SPI_STATE_ERROR_PENDING) ||
           ((SPI4->SR & (SPI_SR_BSY | SPI_SR_FTLVL | SPI_SR_FRLVL | SPI_SR_RXNE)) != 0U);
}

hal_status_t SR5E1_SpiRestore(hal_spi_t *spi);
bool SR5E1_SpiDriveCs(const hal_spi_t *spi, bool asserted);
void SR5E1_SpiDmaCallback(hal_dma_t *dma, hal_dma_event_t event,
                          uint32_t errors, void *context);
void SR5E1_SpiCompleteRx(hal_spi_t *spi);
hal_status_t SR5E1_SpiArmTxDma(hal_spi_t *spi, size_t offset, size_t length);
bool SR5E1_SpiStop(hal_spi_t *spi);

#endif /* BSP_HAL_SR5E1_SPI_INTERNAL_H */

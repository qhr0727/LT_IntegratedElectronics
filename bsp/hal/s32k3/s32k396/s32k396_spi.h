/**
 * @file s32k396_spi.h
 * @brief LPSPI0/1 中断收发与配置共用的私有状态。
 */
#ifndef BSP_S32K396_SPI_H
#define BSP_S32K396_SPI_H

#include "hal_spi.h"
#include "hal_gpio.h"
#include "s32k396_internal.h"
#include "S32K39_LPSPI.h"

enum { SPI_BUS_COUNT = 2, SPI_DEVICE_COUNT = 4, SPI_MAX_BYTES = UINT16_MAX };

typedef struct
{
    hal_gpio_t *gpio;
    hal_pin_t pin;
    bool activeHigh;
} SpiSelect;

typedef struct
{
    uint32_t ccr;
    uint32_t ccr1;
    uint32_t tcr;
    uint32_t actualHz;
} SpiTiming;

typedef struct
{
    LPSPI_Type *base;
    uint32_t clockHz, maxHz, gate, irq;
    void (*isr)(void);
    uint16_t sck, sin, sout;
    uint16_t sinInput, sinSelect, outputAlt;
    uint16_t sckInput, sckSelect;
    uint8_t csSetupUs;  /* 软件片选至首个时钟的最小建立时间，0 表示不额外等待。 */
} SpiRoute;

struct hal_spi
{
    const SpiRoute *route;
    hal_spi_config_t config;
    SpiTiming timing;
    SpiSelect devices[SPI_DEVICE_COUNT];
    SpiSelect *selected;
    uint32_t oldSck, oldSin, oldSout, oldInput, oldClockInput;
    hal_spi_callback_t callback;
    void *context;
    hal_spi_status_t status;
    const uint8_t *tx;
    uint8_t *rx;
    size_t queued;
    size_t length;
    bool notifying;
    bool releasing;
};

extern hal_spi_t S32_Spi[SPI_BUS_COUNT];

static inline bool Spi_Valid(const hal_spi_t *spi)
{
    return ((spi == &S32_Spi[0]) || (spi == &S32_Spi[1])) && (spi->selected != NULL);
}

static inline bool Spi_Busy(const hal_spi_t *spi)
{
    return spi->notifying || (spi->status.state == HAL_SPI_STATE_BUSY) ||
           (spi->status.state == HAL_SPI_STATE_ERROR_PENDING);
}

bool S32_SpiClockReady(const SpiRoute *route);
bool S32_SpiProgram(const SpiRoute *route, const SpiTiming *timing);
void S32_SpiInterrupt(hal_spi_t *spi);

#endif /* BSP_S32K396_SPI_H */

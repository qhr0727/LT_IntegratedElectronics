#ifndef TEST_SR5E1_SPI_REGISTERS_H
#define TEST_SR5E1_SPI_REGISTERS_H

#include <stdint.h>

#define __NVIC_PRIO_BITS 4U
#define __DCACHE_PRESENT 1U
#define SPI4_IRQn 52

typedef struct
{
    volatile uint32_t CR1, CR2, SR, DR;
} SPI_TypeDef;

extern SPI_TypeDef test_spi4;
#define SPI4 (&test_spi4)

#define SPI_CR1_CPHA       (1UL << 0U)
#define SPI_CR1_CPOL       (1UL << 1U)
#define SPI_CR1_MSTR       (1UL << 2U)
#define SPI_CR1_BR_Pos     3U
#define SPI_CR1_BR         (7UL << SPI_CR1_BR_Pos)
#define SPI_CR1_SPE        (1UL << 6U)
#define SPI_CR1_LSBFIRST   (1UL << 7U)
#define SPI_CR1_SSI        (1UL << 8U)
#define SPI_CR1_SSM        (1UL << 9U)

#define SPI_CR2_RXDMAEN    (1UL << 0U)
#define SPI_CR2_TXDMAEN    (1UL << 1U)
#define SPI_CR2_ERRIE      (1UL << 5U)
#define SPI_CR2_RXNEIE     (1UL << 6U)
#define SPI_CR2_TXEIE      (1UL << 7U)
#define SPI_CR2_DS_Pos     8U
#define SPI_CR2_DS         (15UL << SPI_CR2_DS_Pos)
#define SPI_CR2_FRXTH      (1UL << 12U)

#define SPI_SR_RXNE        (1UL << 0U)
#define SPI_SR_TXE         (1UL << 1U)
#define SPI_SR_MODF        (1UL << 5U)
#define SPI_SR_OVR         (1UL << 6U)
#define SPI_SR_BSY         (1UL << 7U)
#define SPI_SR_FRE         (1UL << 8U)
#define SPI_SR_FRLVL       (3UL << 9U)
#define SPI_SR_FTLVL       (3UL << 11U)

uint8_t SR5E1_SpiModelRead(void);
void SR5E1_SpiModelWrite(uint8_t data);
void SCB_CleanDCache_by_Addr(void *address, int32_t size);
void SCB_CleanInvalidateDCache_by_Addr(void *address, int32_t size);
void SCB_InvalidateDCache_by_Addr(void *address, int32_t size);

#endif

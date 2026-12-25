#ifndef TEST_SR5E1XX_H
#define TEST_SR5E1XX_H

#include <stdint.h>

typedef enum
{
    DMA1_STREAM0_IRQn = 11,
    DMA1_STREAM1_IRQn,
    DMA1_STREAM2_IRQn,
    DMA1_STREAM3_IRQn,
    DMA1_STREAM4_IRQn,
    DMA1_STREAM5_IRQn,
    DMA1_STREAM6_IRQn,
    DMA1_STREAM7_IRQn,
    DMA2_STREAM0_IRQn = 56,
    DMA2_STREAM1_IRQn,
    DMA2_STREAM2_IRQn,
    DMA2_STREAM3_IRQn,
    DMA2_STREAM4_IRQn,
    DMA2_STREAM5_IRQn,
    DMA2_STREAM6_IRQn,
    DMA2_STREAM7_IRQn,
} IRQn_Type;

typedef struct
{
    volatile uint32_t LISR;
    volatile uint32_t HISR;
    volatile uint32_t LIFCR;
    volatile uint32_t HIFCR;
} DMA_TypeDef;

typedef struct
{
    volatile uint32_t SxCR;
    volatile uint32_t SxNDTR;
    volatile uint32_t SxPAR;
    volatile uint32_t SxM0AR;
    volatile uint32_t SxM1AR;
    volatile uint32_t SxFCR;
} DMA_Stream_TypeDef;

typedef struct
{
    volatile uint32_t CCR;
} DMAMUX_Channel_TypeDef;

typedef struct
{
    volatile uint32_t ISR;
    volatile uint32_t RDR;
    volatile uint32_t TDR;
} UART_TypeDef;

extern DMA_TypeDef test_dma1;
extern DMA_TypeDef test_dma2;
extern DMA_Stream_TypeDef test_streams[16];
extern DMAMUX_Channel_TypeDef test_muxes[16];
extern UART_TypeDef test_uart3;

#define DMA1 (&test_dma1)
#define DMA2 (&test_dma2)
#define DMA1_Stream0 (&test_streams[0])
#define DMA1_Stream1 (&test_streams[1])
#define DMA1_Stream2 (&test_streams[2])
#define DMA1_Stream3 (&test_streams[3])
#define DMA1_Stream4 (&test_streams[4])
#define DMA1_Stream5 (&test_streams[5])
#define DMA1_Stream6 (&test_streams[6])
#define DMA1_Stream7 (&test_streams[7])
#define DMA2_Stream0 (&test_streams[8])
#define DMA2_Stream1 (&test_streams[9])
#define DMA2_Stream2 (&test_streams[10])
#define DMA2_Stream3 (&test_streams[11])
#define DMA2_Stream4 (&test_streams[12])
#define DMA2_Stream5 (&test_streams[13])
#define DMA2_Stream6 (&test_streams[14])
#define DMA2_Stream7 (&test_streams[15])
#define DMAMUX1_Channel0 (&test_muxes[0])
#define DMAMUX1_Channel1 (&test_muxes[1])
#define DMAMUX1_Channel2 (&test_muxes[2])
#define DMAMUX1_Channel3 (&test_muxes[3])
#define DMAMUX1_Channel4 (&test_muxes[4])
#define DMAMUX1_Channel5 (&test_muxes[5])
#define DMAMUX1_Channel6 (&test_muxes[6])
#define DMAMUX1_Channel7 (&test_muxes[7])
#define DMAMUX1_Channel8 (&test_muxes[8])
#define DMAMUX1_Channel9 (&test_muxes[9])
#define DMAMUX1_Channel10 (&test_muxes[10])
#define DMAMUX1_Channel11 (&test_muxes[11])
#define DMAMUX1_Channel12 (&test_muxes[12])
#define DMAMUX1_Channel13 (&test_muxes[13])
#define DMAMUX1_Channel14 (&test_muxes[14])
#define DMAMUX1_Channel15 (&test_muxes[15])
#define UART3 (&test_uart3)
#define UART_ISR_RXNE_RXFNE (1UL << 5U)

#define DMA_SxCR_EN       (1UL << 0U)
#define DMA_SxCR_DMEIE    (1UL << 1U)
#define DMA_SxCR_TEIE     (1UL << 2U)
#define DMA_SxCR_HTIE     (1UL << 3U)
#define DMA_SxCR_TCIE     (1UL << 4U)
#define DMA_SxCR_DIR_0    (1UL << 6U)
#define DMA_SxCR_DIR_1    (2UL << 6U)
#define DMA_SxCR_CIRC     (1UL << 8U)
#define DMA_SxCR_PINC     (1UL << 9U)
#define DMA_SxCR_MINC     (1UL << 10U)
#define DMA_SxCR_PSIZE_0  (1UL << 11U)
#define DMA_SxCR_PSIZE_1  (2UL << 11U)
#define DMA_SxCR_PSIZE_Pos 11U
#define DMA_SxCR_MSIZE_Pos 13U
#define DMA_SxCR_PL_0     (1UL << 16U)

static inline uint32_t NVIC_GetEnableIRQ(IRQn_Type irq)
{
    (void)irq;
    return 0U;
}

#endif

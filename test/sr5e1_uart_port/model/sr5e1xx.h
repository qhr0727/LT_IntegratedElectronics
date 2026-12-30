#ifndef TEST_SR5E1XX_H
#define TEST_SR5E1XX_H

#include <stdint.h>

#define __NVIC_PRIO_BITS 4U
#define UART1_IRQn 37
#define UART2_IRQn 38
#define UART3_IRQn 39

typedef struct
{
    volatile uint32_t CR1, CR2, CR3, BRR, GTPR, RTOR, RQR;
    volatile uint32_t ISR, ICR, RDR, TDR, PRESC;
} UART_TypeDef;

extern UART_TypeDef test_uart1, test_uart2, test_uart3;
#define UART1 (&test_uart1)
#define UART2 (&test_uart2)
#define UART3 (&test_uart3)

#define UART_CR1_UE                 (1UL << 0U)
#define UART_CR1_RE                 (1UL << 2U)
#define UART_CR1_TE                 (1UL << 3U)
#define UART_CR1_IDLEIE             (1UL << 4U)
#define UART_CR1_RXNEIE_RXFNEIE     (1UL << 5U)
#define UART_CR1_TCIE               (1UL << 6U)
#define UART_CR1_TXEIE_TXFNFIE      (1UL << 7U)
#define UART_CR1_PEIE               (1UL << 8U)
#define UART_CR1_PS                 (1UL << 9U)
#define UART_CR1_PCE                (1UL << 10U)
#define UART_CR1_M0                 (1UL << 12U)
#define UART_CR1_M1                 (1UL << 28U)

#define UART_CR2_STOP_0             (1UL << 12U)
#define UART_CR2_STOP_1             (2UL << 12U)
#define UART_CR2_STOP               (3UL << 12U)
#define UART_CR2_RXINV              (1UL << 16U)

#define UART_CR3_EIE                (1UL << 0U)
#define UART_CR3_DMAR               (1UL << 6U)
#define UART_CR3_DMAT               (1UL << 7U)

#define UART_ISR_PE                 (1UL << 0U)
#define UART_ISR_FE                 (1UL << 1U)
#define UART_ISR_NE                 (1UL << 2U)
#define UART_ISR_ORE                (1UL << 3U)
#define UART_ISR_IDLE               (1UL << 4U)
#define UART_ISR_RXNE_RXFNE         (1UL << 5U)
#define UART_ISR_TC                 (1UL << 6U)
#define UART_ISR_TXE_TXFNF          (1UL << 7U)
#define UART_ISR_BUSY               (1UL << 16U)

#define UART_ICR_PECF               (1UL << 0U)
#define UART_ICR_FECF               (1UL << 1U)
#define UART_ICR_NECF               (1UL << 2U)
#define UART_ICR_ORECF              (1UL << 3U)
#define UART_ICR_IDLECF             (1UL << 4U)
#define UART_ICR_TCCF               (1UL << 6U)

#endif

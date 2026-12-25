#ifndef TEST_SR5E1XX_H
#define TEST_SR5E1XX_H

#include <stdint.h>

#define __NVIC_PRIO_BITS 4U
typedef enum { M_CAN_1_INT0_IRQn = 84 } IRQn_Type;
static inline void NVIC_SetPendingIRQ(IRQn_Type irq) { (void)irq; }
static inline void NVIC_ClearPendingIRQ(IRQn_Type irq) { (void)irq; }

typedef struct
{
    volatile uint32_t CCCR;
    volatile uint32_t NBTP;
    volatile uint32_t TEST;
    volatile uint32_t ECR;
    volatile uint32_t PSR;
    volatile uint32_t IR;
    volatile uint32_t IE;
    volatile uint32_t ILS;
    volatile uint32_t ILE;
    volatile uint32_t GFC;
    volatile uint32_t SIDFC;
    volatile uint32_t XIDFC;
    volatile uint32_t RXF0C;
    volatile uint32_t RXF0S;
    volatile uint32_t RXF0A;
    volatile uint32_t RXESC;
    volatile uint32_t TXBC;
    volatile uint32_t TXFQS;
    volatile uint32_t TXESC;
    volatile uint32_t TXBRP;
    volatile uint32_t TXBAR;
    volatile uint32_t TXBCR;
    volatile uint32_t TXBTO;
    volatile uint32_t TXBCF;
    volatile uint32_t TXBTIE;
} FDCAN_TypeDef;

extern FDCAN_TypeDef g_test_fdcan;
extern uint32_t g_test_can_ram[4096U / sizeof(uint32_t)];
#define FDCAN1 (&g_test_fdcan)
#define SRAMCAN_BASE ((uintptr_t)g_test_can_ram)

#define FDCAN_CCCR_INIT             (1UL << 0U)
#define FDCAN_CCCR_CCE              (1UL << 1U)
#define FDCAN_CCCR_MON              (1UL << 5U)
#define FDCAN_CCCR_TEST_EN          (1UL << 7U)
#define FDCAN_CCCR_FDOE             (1UL << 8U)
#define FDCAN_CCCR_BRSE             (1UL << 9U)
#define FDCAN_TEST_LBCK             (1UL << 4U)
#define FDCAN_NBTP_NBRP_Pos         16U
#define FDCAN_NBTP_NTSEG1_Pos       8U
#define FDCAN_NBTP_NTSEG2_Pos       0U
#define FDCAN_NBTP_NSJW_Pos         25U
#define FDCAN_GFC_RRFE_Pos          0U
#define FDCAN_GFC_RRFS_Pos          1U
#define FDCAN_GFC_ANFE_Pos          2U
#define FDCAN_GFC_ANFS_Pos          4U
#define FDCAN_SIDFC_FLSSA_Pos       2U
#define FDCAN_SIDFC_LSS_Pos         16U
#define FDCAN_XIDFC_FLESA_Pos       2U
#define FDCAN_XIDFC_LSE_Pos         16U
#define FDCAN_RXF0C_F0S_Pos         16U
#define FDCAN_RXF0C_F0WM_Pos        24U
#define FDCAN_TXBC_TBSA_Pos         2U
#define FDCAN_TXBC_NDTB_Pos         16U
#define FDCAN_RXF0S_F0FL_Msk        0x7FUL
#define FDCAN_RXF0S_F0GI_Pos        8U
#define FDCAN_RXF0S_F0GI_Msk        (0x3FUL << 8U)
#define FDCAN_IE_TCE                (1UL << 9U)
#define FDCAN_IE_BOE                (1UL << 25U)
#define FDCAN_IE_RF0NE              (1UL << 0U)
#define FDCAN_IE_RF0WE              (1UL << 1U)
#define FDCAN_IE_RF0LE              (1UL << 3U)
#define FDCAN_IE_BECE               (1UL << 20U)
#define FDCAN_IE_BEUE               (1UL << 21U)
#define FDCAN_IE_ELOE               (1UL << 22U)
#define FDCAN_IE_EPE                (1UL << 23U)
#define FDCAN_IE_EWE                (1UL << 24U)
#define FDCAN_IR_RF0N               (1UL << 0U)
#define FDCAN_IR_RF0W               (1UL << 1U)
#define FDCAN_IR_RF0L               (1UL << 3U)
#define FDCAN_IR_TC                 (1UL << 9U)
#define FDCAN_IR_BEC                (1UL << 20U)
#define FDCAN_IR_BEU                (1UL << 21U)
#define FDCAN_IR_ELO                (1UL << 22U)
#define FDCAN_IR_EP                 (1UL << 23U)
#define FDCAN_IR_EW                 (1UL << 24U)
#define FDCAN_IR_BO                 (1UL << 25U)
#define FDCAN_IR_ARA                (1UL << 29U)
#define FDCAN_PSR_LEC_Pos           0U
#define FDCAN_PSR_LEC_Msk           (7UL << 0U)
#define FDCAN_PSR_EP                (1UL << 5U)
#define FDCAN_PSR_BO                (1UL << 7U)
#define FDCAN_ECR_TEC_Msk           0xFFUL
#define FDCAN_ECR_REC_Pos           8U
#define FDCAN_ECR_REC_Msk           (0x7FUL << 8U)

#endif

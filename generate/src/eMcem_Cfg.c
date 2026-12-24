/**
*   @file    eMcem_Cfg.c
*   @version 1.0.6
*
*   @brief   S32_SPD eMcem - Configuration Source.
*   @details This file implements eMcem configuration.
*
*   @addtogroup EMCEM_COMPONENT
*   @{
*/
/*==================================================================================================
*   Project              : S32_SPD
*   Platform             : CORTEXM
*
*   SW Version           : 1.0.6
*   Build Version        : S32_SAF_1_0_6_20260331
*
*   Copyright 2019-2024 NXP
*   NXP Confidential and Proprietary. This software is owned or controlled by NXP and may only be
*   used strictly in accordance with the applicable license terms. By expressly accepting
*   such terms or by downloading, installing, activating and/or otherwise using
*   the software, you are agreeing that you have read, and that you agree to
*   comply with and are bound by, such license terms. If you do not agree to
*   be bound by the applicable license terms, then you may not retain,
*   install, activate or otherwise use the software.
==================================================================================================*/

#ifdef __cplusplus
extern "C"{
#endif

/*==================================================================================================
*                                        INCLUDE FILES
* 1) system and project includes
* 2) needed interfaces from external units
* 3) internal and external interfaces from this unit
==================================================================================================*/
#include "S32_SAF_Version.h"
#include "eMcem_Cfg.h"

/*==================================================================================================
*                              SOURCE FILE VERSION INFORMATION
==================================================================================================*/
#define EMCEM_CFG_SW_MAJOR_VERSION_C               1
#define EMCEM_CFG_SW_MINOR_VERSION_C               0
#define EMCEM_CFG_SW_PATCH_VERSION_C               6

/*==================================================================================================
*                                     FILE VERSION CHECKS
==================================================================================================*/
/* Check if current file and S32_SAF version header file are of the same Software version */
#if ((EMCEM_CFG_SW_MAJOR_VERSION_C != S32_SAF_SW_MAJOR_VERSION) || \
     (EMCEM_CFG_SW_MINOR_VERSION_C != S32_SAF_SW_MINOR_VERSION) || \
     (EMCEM_CFG_SW_PATCH_VERSION_C != S32_SAF_SW_PATCH_VERSION))
#error "Software Version Numbers of eMcem_Cfg.c and S32_SPD version are different"
#endif

/*==================================================================================================
*                          LOCAL TYPEDEFS (STRUCTURES, UNIONS, ENUMS)
==================================================================================================*/


/*==================================================================================================
*                                       LOCAL MACROS
==================================================================================================*/
/* Enable/Disable Configuration bit values */
#define EMCEM_ENABLED               (1UL)
#define EMCEM_DISABLED              (0UL)

/* Configuration Bit/Tuple manipulation macros */
#define EMCEM_ERM_CONFIG_ESCIE_1BIT( shl, val )      (((uint32)((val)&1UL)) << (31U - (4U * ((shl)%8U)) - 0U))
#define EMCEM_ERM_CONFIG_ENCIE_1BIT( shl, val )      (((uint32)((val)&1UL)) << (31U - (4U * ((shl)%8U)) - 1U))

/* Configuration Bit/Tuple manipulation macros */
#define EMCEM_CONFIG_VAL_1BIT( shl, val )            (((uint32)((val)&1UL)) << ((shl)%32U))
#define EMCEM_CONFIG_VAL_2BITS( shl, val )           (((uint32)((val)&3UL)) << ((2U*(shl))%32U))


/*==================================================================================================
*                                      LOCAL CONSTANTS
==================================================================================================*/


/*==================================================================================================
*                                      LOCAL VARIABLES
==================================================================================================*/


/*==================================================================================================
*                                   LOCAL FUNCTION PROTOTYPES
==================================================================================================*/


/*==================================================================================================
*                                      GLOBAL CONSTANTS
==================================================================================================*/
#define EMCEM_START_SEC_CONFIG_DATA_UNSPECIFIED
#include "eMcem_MemMap.h"

static const eMcem_Fccu_ConfigType Fccu_Config_0 =
{
    /* Configuration Register */
    (uint32)(
        EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_CFG_EOUT_AFTER_RESET, EMCEM_DISABLED ) |
        EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_CFG_INDICATION_MODE, EMCEM_DISABLED ) |
        EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_CFG_POLARITY, EMCEM_FCCU_CFG_POLARITY_E1HE0L ) |
        EMCEM_FCCU_CFG_EOUT_BISTABLE
    ),    /* Configuration Register = 0x00000080UL */

    /* NCF Recovery Timeout Register = 65535 [48MHz IRC ticks] (1365 [us]) */
    (uint32)0x0000FFFFUL,

    /* Configuration Timeout Register = 5 (5461 [us]) */
    (uint32)0x00000005UL,

    /* EOUT DeltaT Signal Duration Register = 0 [us] */
    (uint32)0UL,

    /* Configuration State Timeout IRQ Enable Register = Enabled */
    (uint32)EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_CFG_IRQ_EN, EMCEM_ENABLED ),

    /* eMcem Tmin Counter Method */
    (uint32)EMCEM_FCCU_EOUT_TMIN_USE_OSIF_COUNTER_DUMMY,

    /* Tmin Dummy Counter Method Count Value = 50 */
    (uint32)0x00000032UL,

    /* NCF Enable Registers */
    {
        (uint32)(
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_0_M7_HSE_LOCKUP, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_1_GASKET_ERROR_XBAR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_2_RAM_ERROR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_3_FLASH_ERROR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_4_VOLTAGE_ERROR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_5_DBG_TEST_MONITORING, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_6_INTM_ERROR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_7_SW_FAULT, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_8_DSPSS, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_9_SAR_ADC, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_10_OMU_FAULTS, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_11_M7_PERMANENT_LS, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_12_EDMA_LS, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_13_LFAST_LVDS, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_14_ETPU_GLOBAL_EXP, EMCEM_ENABLED )
        )     /* NCF Enable Register 0 = 0x00007FFFUL */
    },

    /* NCF Cfg Registers */
    {
        (uint32)(
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_0_M7_HSE_LOCKUP, EMCEM_FCCU_RECOVERY_SW ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_1_GASKET_ERROR_XBAR, EMCEM_FCCU_RECOVERY_SW ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_2_RAM_ERROR, EMCEM_FCCU_RECOVERY_SW ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_3_FLASH_ERROR, EMCEM_FCCU_RECOVERY_SW ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_4_VOLTAGE_ERROR, EMCEM_FCCU_RECOVERY_SW ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_5_DBG_TEST_MONITORING, EMCEM_FCCU_RECOVERY_SW ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_6_INTM_ERROR, EMCEM_FCCU_RECOVERY_SW ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_7_SW_FAULT, EMCEM_FCCU_RECOVERY_SW ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_8_DSPSS, EMCEM_FCCU_RECOVERY_SW ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_9_SAR_ADC, EMCEM_FCCU_RECOVERY_SW ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_10_OMU_FAULTS, EMCEM_FCCU_RECOVERY_SW ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_11_M7_PERMANENT_LS, EMCEM_FCCU_RECOVERY_SW ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_12_EDMA_LS, EMCEM_FCCU_RECOVERY_SW ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_13_LFAST_LVDS, EMCEM_FCCU_RECOVERY_SW ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_14_ETPU_GLOBAL_EXP, EMCEM_FCCU_RECOVERY_SW )
        )     /* NCF Cfg Register 0 = 0x00007FFFUL */
    },

    /* NCF Alarm Interrupt Enable Registers */
    {
        (uint32)(
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_0_M7_HSE_LOCKUP, EMCEM_DISABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_1_GASKET_ERROR_XBAR, EMCEM_DISABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_2_RAM_ERROR, EMCEM_DISABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_3_FLASH_ERROR, EMCEM_DISABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_4_VOLTAGE_ERROR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_5_DBG_TEST_MONITORING, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_6_INTM_ERROR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_7_SW_FAULT, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_8_DSPSS, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_9_SAR_ADC, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_10_OMU_FAULTS, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_11_M7_PERMANENT_LS, EMCEM_DISABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_12_EDMA_LS, EMCEM_DISABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_13_LFAST_LVDS, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_14_ETPU_GLOBAL_EXP, EMCEM_DISABLED )
        )     /* NCF Alarm Interrupt Enable Register 0 = 0x000027F0UL */
    },

    /* NCF NMI Enable Registers */
    {
        (uint32)(
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_0_M7_HSE_LOCKUP, EMCEM_DISABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_1_GASKET_ERROR_XBAR, EMCEM_DISABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_2_RAM_ERROR, EMCEM_DISABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_3_FLASH_ERROR, EMCEM_DISABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_4_VOLTAGE_ERROR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_5_DBG_TEST_MONITORING, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_6_INTM_ERROR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_7_SW_FAULT, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_8_DSPSS, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_9_SAR_ADC, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_10_OMU_FAULTS, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_11_M7_PERMANENT_LS, EMCEM_DISABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_12_EDMA_LS, EMCEM_DISABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_13_LFAST_LVDS, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_14_ETPU_GLOBAL_EXP, EMCEM_DISABLED )
        )     /* NCF NMI Enable Register 0 = 0x000027F0UL */
    },

    /* NCF Recovery Timeout Enable Registers */
    {
        (uint32)(
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_0_M7_HSE_LOCKUP, EMCEM_DISABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_1_GASKET_ERROR_XBAR, EMCEM_DISABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_2_RAM_ERROR, EMCEM_DISABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_3_FLASH_ERROR, EMCEM_DISABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_4_VOLTAGE_ERROR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_5_DBG_TEST_MONITORING, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_6_INTM_ERROR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_7_SW_FAULT, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_8_DSPSS, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_9_SAR_ADC, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_10_OMU_FAULTS, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_11_M7_PERMANENT_LS, EMCEM_DISABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_12_EDMA_LS, EMCEM_DISABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_13_LFAST_LVDS, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_14_ETPU_GLOBAL_EXP, EMCEM_DISABLED )
        )     /* NCF Recovery Timeout Enable Register 0 = 0x000027F0UL */
    },

    /* NCF EOUT Signaling Enable Registers */
    {
        (uint32)(
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_0_M7_HSE_LOCKUP, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_1_GASKET_ERROR_XBAR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_2_RAM_ERROR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_3_FLASH_ERROR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_4_VOLTAGE_ERROR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_5_DBG_TEST_MONITORING, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_6_INTM_ERROR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_7_SW_FAULT, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_8_DSPSS, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_9_SAR_ADC, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_10_OMU_FAULTS, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_11_M7_PERMANENT_LS, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_12_EDMA_LS, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_13_LFAST_LVDS, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_FCCU_NCF_14_ETPU_GLOBAL_EXP, EMCEM_ENABLED )
        )     /* NCF EOUT Signaling Enable Register 0 = 0x00007FFFUL */
    },

    /* NCF Reaction Type Registers */
    {
        (uint32)(
            EMCEM_CONFIG_VAL_2BITS( EMCEM_FCCU_NCF_0_M7_HSE_LOCKUP, EMCEM_FCCU_REACTION_SHORTRESETREACTION ) |
            EMCEM_CONFIG_VAL_2BITS( EMCEM_FCCU_NCF_1_GASKET_ERROR_XBAR, EMCEM_FCCU_REACTION_SHORTRESETREACTION ) |
            EMCEM_CONFIG_VAL_2BITS( EMCEM_FCCU_NCF_2_RAM_ERROR, EMCEM_FCCU_REACTION_SHORTRESETREACTION ) |
            EMCEM_CONFIG_VAL_2BITS( EMCEM_FCCU_NCF_3_FLASH_ERROR, EMCEM_FCCU_REACTION_SHORTRESETREACTION ) |
            EMCEM_CONFIG_VAL_2BITS( EMCEM_FCCU_NCF_4_VOLTAGE_ERROR, EMCEM_FCCU_REACTION_NORESETREACTION ) |
            EMCEM_CONFIG_VAL_2BITS( EMCEM_FCCU_NCF_5_DBG_TEST_MONITORING, EMCEM_FCCU_REACTION_NORESETREACTION ) |
            EMCEM_CONFIG_VAL_2BITS( EMCEM_FCCU_NCF_6_INTM_ERROR, EMCEM_FCCU_REACTION_NORESETREACTION ) |
            EMCEM_CONFIG_VAL_2BITS( EMCEM_FCCU_NCF_7_SW_FAULT, EMCEM_FCCU_REACTION_NORESETREACTION ) |
            EMCEM_CONFIG_VAL_2BITS( EMCEM_FCCU_NCF_8_DSPSS, EMCEM_FCCU_REACTION_NORESETREACTION ) |
            EMCEM_CONFIG_VAL_2BITS( EMCEM_FCCU_NCF_9_SAR_ADC, EMCEM_FCCU_REACTION_NORESETREACTION ) |
            EMCEM_CONFIG_VAL_2BITS( EMCEM_FCCU_NCF_10_OMU_FAULTS, EMCEM_FCCU_REACTION_NORESETREACTION ) |
            EMCEM_CONFIG_VAL_2BITS( EMCEM_FCCU_NCF_11_M7_PERMANENT_LS, EMCEM_FCCU_REACTION_SHORTRESETREACTION ) |
            EMCEM_CONFIG_VAL_2BITS( EMCEM_FCCU_NCF_12_EDMA_LS, EMCEM_FCCU_REACTION_SHORTRESETREACTION ) |
            EMCEM_CONFIG_VAL_2BITS( EMCEM_FCCU_NCF_13_LFAST_LVDS, EMCEM_FCCU_REACTION_NORESETREACTION ) |
            EMCEM_CONFIG_VAL_2BITS( EMCEM_FCCU_NCF_14_ETPU_GLOBAL_EXP, EMCEM_FCCU_REACTION_SHORTRESETREACTION )
        )     /* NCF Reaction Type Register 0 = 0x11400055UL */
    },

    /* FCCU Alarm Handler Functions */
    {
        NULL_PTR,
        NULL_PTR,
        NULL_PTR,
        NULL_PTR,
        NULL_PTR,
        NULL_PTR,
        NULL_PTR,
        NULL_PTR,
        NULL_PTR,
        NULL_PTR,
        NULL_PTR,
        NULL_PTR,
        NULL_PTR,
        NULL_PTR,
        NULL_PTR
    },

    /* NMI notification function */
    NULL_PTR
};

static const eMcem_Dcm_ConfigType Dcm_Config_0 =
{
    /* DCM Enable Registers */
    {
        (uint32)(
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_0_PLTFRM_CM7_0_LUP, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_0_PLTFRM_CM7_1_LUP, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_0_HSE_CORE_LOCK, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_0_PLTFRM_CM7_RCCU1, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_0_PLTFRM_CM7_RCCU2, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_1_TCM_GSKT_ALARM, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_1_DMA_SYS_GSKT_ALARM, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_1_DMA_PERIPH_GSKT_ALARM, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_1_AXBS_FCCU_ALARM, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_1_AXBS_FCCU_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_1_HSE_GSKT_MON_ALARM, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_1_QSPI_GSKT_MON_ALARM, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_1_AD_EDC_ERR_OUT, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_1_WR_EDC_ERR_OUT, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_1_AXBS_FCCU_ERROR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_1_EMAC_FCCU_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_1_PERIPH_AXBS_ALARM, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_3_PF3_CODE_ECC_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_3_PF3_DATA_ECC_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_3_LC_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_2_PRAM1_MULTI_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_2_PRAM0_MULTI_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_2_CM7_0_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_2_CM7_1_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_2_CM7_0_TAG_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_2_CM7_1_TAG_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_2_CM7_0_IC_MULTI_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_2_CM7_1_IC_MULTI_ERR, EMCEM_ENABLED )
        ),    /* DCM Enable Register 0 = 0xFF7F9BFFUL */

        (uint32)(
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_2_CM7_0_TAG_MULTI_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_2_CM7_1_TAG_MULTI_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_2_ITCM_MULTI_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_2_D0TCM_MULTI_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_2_D1TCM_MULTI_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_2_ITCM_MULTI_ERR_CM7_1, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_2_D0TCM_MULTI_ERR_CM7_1, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_2_D1TCM_MULTI_ERR_CM7_1, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_2_PRAM0_AHB_ALARM, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_2_PRAM1_AHB_ALARM, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_2_UNCORR_ECC, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_3_PFO_CODE_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_3_PFO_DATA_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_3_PF1_CODE_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_3_PF1_DATA_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_3_PF2_CODE_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_3_PF2_DATA_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_3_FLASH0_ERR_LATE, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_3_FLASH0_ENC_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_3_FLASH0_CURR_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_3_FLASH0_RST_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_3_FLASH_FAULT, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_3_EDC_FCCU_ALARM, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_4_INV_OUT0, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_4_INV_OUT1, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_5_FAULT_MONITOR0, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_5_FAULT_MONITOR1, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_0_CM7_2_LOCKUP, EMCEM_ENABLED )
        ),    /* DCM Enable Register 1 = 0xEE7FFEFFUL */

        (uint32)(
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_6_INTC_MON_ERR0, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_6_INTC_MON_ERR1, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_6_INTC_MON_ERR2, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_6_INTC_MON_ERR3, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_7_SW_NCF_0, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_7_SW_NCF_1, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_7_SW_NCF_2, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_7_SW_NCF_3, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_5_STCU_NCF, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_5_MBIST_BACKDOOR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_5_LMBIST_USER_CF, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_5_SYS_XFR_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_5_DBG_ACTIVATION, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_1_RD_TCM_EDC_ERR_OUT, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_1_RD_ENET_EDC_ERR_OUT, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_1_RD_EDMA_ERR_OUT, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_1_CM7_1_AHBP_ERR_OUT, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_1_CM7_1_AHBM_ERR_OUT, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_1_CM7_0_AHBP_ERR_OUT, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_1_CM7_0_AHBM_ERR_OUT, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_1_RD_HSE_ERR_OUT, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_1_CM7_2_AHBP_RDATA_EDC_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_1_CM7_2_AHBM_RDATA_EDC_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_2_CM7_2_DCDATA_ECC_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_2_CM7_2_DCTAG_ECC_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_2_CM7_2_ICDATA_ECC_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_2_CM7_2_ICTAG_ECC_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_2_CM7_2_ITCM_ECC_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_2_CM7_2_DTCM0_ECC_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_2_CM7_2_DTCM1_ECC_ERR, EMCEM_ENABLED )
        ),    /* DCM Enable Register 2 = 0xFFFEFFFEUL */

        (uint32)(
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_1_DMA1_RDATA_EDC_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_1_ZIPWIRE_RDATA_EDC_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_2_QSPI_FLASHA_ECC_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_9_SAR_ADC0_NCF_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_9_SAR_ADC1_NCF_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_9_SAR_ADC2_NCF_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_9_SAR_ADC3_NCF_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_9_SAR_ADC4_NCF_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_9_SAR_ADC5_NCF_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_9_SAR_ADC6_NCF_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_9_SAR_ADC0_CF_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_9_SAR_ADC1_CF_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_9_SAR_ADC2_CF_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_9_SAR_ADC3_CF_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_9_SAR_ADC4_CF_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_9_SAR_ADC5_CF_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_9_SAR_ADC6_CF_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_14_ETPU_GLEX_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_10_OMU_0_ALARM, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_10_OMU_1_ALARM, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_10_OMU_2_ALARM, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_11_CM7_2_RCCU1_ALARM, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_11_CM7_2_RCCU2_ALARM, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_12_EDMA1_RCCU1_ALARM, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_12_EDMA1_RCCU2_ALARM, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_1_DMA1_SYSGSKT_ALARM, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_1_DMA1_PERGSKT_ALARM, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_1_ZIPWIRE_GSKT_ALARM, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_1_DMA1_AXBS_ALARM, EMCEM_ENABLED )
        ),    /* DCM Enable Register 3 = 0xBBFFFFFBUL */

        (uint32)(
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_1_CM7_0_AHBM_ALARM, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_1_CM7_1_AHBM_ALARM, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_1_CM7_2_AHBM_ALARM, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_1_CM7_0_AHBP_ALARM, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_1_CM7_1_AHBP_ALARM, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_1_CM7_2_AHBP_ALARM, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_1_ZIPWIRE_AXBS_ALARM, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_13_LVDS_3P3V_RX_FAULT, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_4_VDDA_SDADC0_GNG_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_4_VDDA_SDADC1_GNG_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_4_VDDA_SWG_GNG_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_4_VDD1P1_GNG2_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_4_VDD2P5_GNG2_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_8_XMEM_EVEN_ECC_CORE_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_8_PMEM_ECC_CORE_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_8_XMEM_ODD_ECC0_DSP_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_8_XMEM_ODD_ECC1_DSP_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_8_XMEM_ODD_ECC2_DSP_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_8_XMEM_ODD_ECC3_DSP_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_8_XMEM_EVEN_ECC0_DSP_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_8_XMEM_EVEN_ECC1_DSP_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_8_XMEM_EVEN_ECC2_DSP_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_8_XMEM_EVEN_ECC3_DSP_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_8_PMEM_ECC0_DSP_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_8_PMEM_ECC1_DSP_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_8_PMEM_ECC2_DSP_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_8_PMEM_ECC3_DSP_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_8_XMEM_ODD_ECC_CORE_ERR, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_1_CM7_0_AHBS_ALARM, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_1_CM7_1_AHBS_ALARM, EMCEM_ENABLED ) |
            EMCEM_CONFIG_VAL_1BIT( EMCEM_DCM_NCF_1_CM7_2_AHBS_ALARM, EMCEM_ENABLED )
        )     /* DCM Enable Register 4 = 0x7FFFFFFFUL */
    },

    /* DCM Alarm Handler Functions */
    {
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler,
        &eMcemDefaultAlarmHandler
    }
};


static const eMcem_ErmIrqListType arrErmIrqList_0[EMCEM_ERM_IRQ_LIST_SIZE] = 
{
    { (uint32)(STD_ON), (eMcem_ChannelType)EMCEM_ERM_DMA_TCD },
    { (uint32)(STD_ON), (eMcem_ChannelType)EMCEM_ERM_DMA_1_TCD }
};

static const eMcem_Erm_ConfigType Erm_Config_0 =
{
    {
        (uint32)0UL,    /* ERM 1 Configuration Register 0 = 0UL*/
        (uint32)0UL,    /* ERM 1 Configuration Register 1 = 0UL*/
        (uint32)(
            EMCEM_ERM_CONFIG_ESCIE_1BIT( EMCEM_ERM_DMA_TCD, EMCEM_DISABLED ) |
            EMCEM_ERM_CONFIG_ENCIE_1BIT( EMCEM_ERM_DMA_TCD, EMCEM_ENABLED )  
        ),              /* ERM 1 Configuration Register 2 = 0x80000000UL*/
        (uint32)0UL,    /* ERM 2 Configuration Register 0 = 0UL*/
        (uint32)0UL,    /* ERM 2 Configuration Register 1 = 0UL*/
        (uint32)(
            EMCEM_ERM_CONFIG_ESCIE_1BIT( EMCEM_ERM_DMA_1_TCD, EMCEM_DISABLED ) |
            EMCEM_ERM_CONFIG_ENCIE_1BIT( EMCEM_ERM_DMA_1_TCD, EMCEM_ENABLED )  
        )               /* ERM 2 Configuration Register 2 = 0x80000000UL*/
    },

    /* ERM ISR notification function */
    NULL_PTR,

    /* ERM Interrupt List */
    arrErmIrqList_0
};

const eMcem_ConfigType eMcem_Config_0 =
{
    NULL_PTR,          /* Configuration Timeout Notification function */
    EMCEM_NO_LOCK,     /* FCCU Configuration Lock Type */
    &Fccu_Config_0,    /* FCCU Configuration */
    &Dcm_Config_0,     /* DCM Configuration */
    &Erm_Config_0      /* ERM Configuration */
};

#define EMCEM_STOP_SEC_CONFIG_DATA_UNSPECIFIED
#include "eMcem_MemMap.h"

/*==================================================================================================
*                                   GLOBAL FUNCTION PROTOTYPES
==================================================================================================*/


/*==================================================================================================
*                                       GLOBAL VARIABLES
==================================================================================================*/
#define EMCEM_START_SEC_CONST_32
#include "eMcem_MemMap.h"

const uint32 eMcem_au32StaticFaultMasks[8U] = { 0xFF7F9BFFU, 0xEF7FFFFFU, 0xFFFEFFFEU, 0xBBFFFFFFU, 0x7FFFFFFFU, 0x0007FFFFU, 0x00031C1FU, 0xFFE7FFFBU };

#define EMCEM_STOP_SEC_CONST_32
#include "eMcem_MemMap.h"

/*==================================================================================================
*                                       LOCAL FUNCTIONS
==================================================================================================*/


/*==================================================================================================
*                                       GLOBAL FUNCTIONS
==================================================================================================*/

#ifdef __cplusplus
}
#endif

/** @} */


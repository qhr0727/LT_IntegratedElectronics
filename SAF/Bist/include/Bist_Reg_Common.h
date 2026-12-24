/**
*   @file    Bist_Reg_Common.h
*   @version 1.0.6
*
*   @brief   S32_SPD Bist - Registers definition header.
*   @details Contains declaration of the Bist registers definitions.
*
*   @addtogroup BIST_COMPONENT
*   @{
*/
/*==================================================================================================
*   Project              : S32_SPD
*   Platform             : CORTEXM
*
*   SW Version           : 1.0.6
*   Build Version        : S32_SAF_1_0_6_20260331
*
*   Copyright 2017-2025 NXP
*   NXP Confidential and Proprietary. This software is owned or controlled by NXP and may only be used strictly
*   in accordance with the applicable license terms. By expressly accepting
*   such terms or by downloading, installing, activating and/or otherwise using
*   the software, you are agreeing that you have read, and that you agree to
*   comply with and are bound by, such license terms. If you do not agree to
*   be bound by the applicable license terms, then you may not retain,
*   install, activate or otherwise use the software.
==================================================================================================*/

#ifndef BIST_REG_H
#define BIST_REG_H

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
#include "Bist_Cfg.h"

/*==================================================================================================
*                              SOURCE FILE VERSION INFORMATION
==================================================================================================*/
#define BIST_SW_MAJOR_VERSION             1
#define BIST_SW_MINOR_VERSION             0
#define BIST_SW_PATCH_VERSION             6

/*==================================================================================================
*                                     FILE VERSION CHECKS
==================================================================================================*/
/* Check if current file and S32_SPD version header file are of the same software version */
#if ((BIST_SW_MAJOR_VERSION != S32_SAF_SW_MAJOR_VERSION) || \
     (BIST_SW_MINOR_VERSION != S32_SAF_SW_MINOR_VERSION) || \
     (BIST_SW_PATCH_VERSION != S32_SAF_SW_PATCH_VERSION))
    #error "Software Version Numbers of Bist_Reg_Common.h and S32_SPD version are different"
#endif

/*==================================================================================================
*                                          CONSTANTS
==================================================================================================*/


/*==================================================================================================
*                                      DEFINES AND MACROS
==================================================================================================*/
/**
* @brief          Base addresses definition
*
*/
#define BIST_STCU_BASE_ADD       ((uint32)0x403A0000UL)
#define BIST_ST_GPR_BASE_ADD     ((uint32)0x403B0000UL)
#define BIST_MC_RGM_BASE_ADD     ((uint32)0x4028C000UL)

/**
* @brief          STCU unlock keys
*
*/
#define BIST_STCU_SEC_KEY1       ((uint32)0x753F924EUL)
#define BIST_STCU_SEC_KEY2       ((uint32)0x8AC06DB1UL)

/**
* @brief          STCU MACROs
*
*/
#define BIST_STCU_RUNSW_REG      (BIST_STCU_BASE_ADD + 0x4U)
#define BIST_STCU_SKC_REG        (BIST_STCU_BASE_ADD + 0x8U)
#define BIST_STCU_CFG_REG        (BIST_STCU_BASE_ADD + 0xCU)
#define BIST_STCU_WDG_REG        (BIST_STCU_BASE_ADD + 0x14U)
#define BIST_STCU_ERR_STAT       (BIST_STCU_BASE_ADD + 0x24U)
#define BIST_STCU_BSTART         (BIST_STCU_BASE_ADD + 0x2210U)
#define BIST_STCU_ALGOSEL        (BIST_STCU_BASE_ADD + 0x2200U)

#if !((1 == SAFETY_BASE_S32K310) || (1 == SAFETY_BASE_S32K311) || (1 == SAFETY_BASE_S32K312))
    #define BIST_STCU_LBUFM0_ADD     ((uint32)0x403A007C)
#endif /* #if !((1 == SAFETY_BASE_S32K310) || (1 == SAFETY_BASE_S32K311) || (1 == SAFETY_BASE_S32K312)) */
#define BIST_STCU_MBUFM0_ADD     ((uint32)0x403A018C)

#if !((1 == SAFETY_BASE_S32K310) || (1 == SAFETY_BASE_S32K311) || (1 == SAFETY_BASE_S32K312))
#define BIST_STCU_LB_CTRL_REG(index)        ((BIST_STCU_BASE_ADD + 0x200UL) + ((index) * 0x40UL))
#define BIST_STCU_LB_PCS_REG(index)         ((BIST_STCU_BASE_ADD + 0x204UL) + ((index) * 0x40UL))
#define BIST_STCU_LB_MICREL_REG(index)      ((BIST_STCU_BASE_ADD + 0x220UL) + ((index) * 0x40UL))
#define BIST_STCU_LB_MICREH_REG(index)      ((BIST_STCU_BASE_ADD + 0x224UL) + ((index) * 0x40UL))
#endif /* #if !((1 == SAFETY_BASE_S32K310) || (1 == SAFETY_BASE_S32K311) || (1 == SAFETY_BASE_S32K312)) */
#define BIST_STCU_MB_CTRL_REG(index)        ((BIST_STCU_BASE_ADD + 0x2214UL) + ((index) * 0x4UL))
#if !((1 == SAFETY_BASE_S32K310) || (1 == SAFETY_BASE_S32K311) || (1 == SAFETY_BASE_S32K312))
#define BIST_STCU_LB_STAT_REG(index)        ((BIST_STCU_BASE_ADD + 0x4CUL) + ((index) * 0x4UL))
#define BIST_STCU_LB_END_REG(index)         ((BIST_STCU_BASE_ADD + 0x5CUL) + ((index) * 0x4UL))
#endif /* #if !((1 == SAFETY_BASE_S32K310) || (1 == SAFETY_BASE_S32K311) || (1 == SAFETY_BASE_S32K312)) */
#define BIST_STCU_MB_STAT_REG(index)        ((BIST_STCU_BASE_ADD + 0x10CUL) + ((index) * 0x4UL))
#define BIST_STCU_MB_END_REG(index)         ((BIST_STCU_BASE_ADD + 0x14CUL) + ((index) * 0x4UL))

#define BIST_STCU_RUNSW_RUN_BIT         (0x1UL)
#define BIST_STCU_CFG_WRP_BIT           (0x100U)
#define BIST_STCU_INT_ERR_MASK          (0x001B0000UL)
#define BIST_STCU_BIST_FAIL_MASK        (0x300UL)
#if !((1 == SAFETY_BASE_S32K310) || (1 == SAFETY_BASE_S32K311) || (1 == SAFETY_BASE_S32K312))
#define BIST_STCU_LB_DELAY_OFFSET       (13UL)
#define BIST_STCU_LB_DELAY_VAL          (0xFUL << BIST_STCU_LB_DELAY_OFFSET)
#endif /* if !((1 == SAFETY_BASE_S32K310) || (1 == SAFETY_BASE_S32K311) || (1 == SAFETY_BASE_S32K312)) */
#define BIST_MBIST_PTR_OFFSET    (0x80UL)
#define BIST_PTR_OFFSET          (0x15UL)
#define BIST_NIL                 (0x3FFL)
#define BIST_BSTART_VAL          (0x80000005UL)
#define BIST_ALGOSEL_VAL         (0x00002008UL)
#define BIST_EXECUTION_RUNNING   (0xFFFFFFFFUL)

#define BIST_MBIST_PTR_VAL(index)        ((BIST_MBIST_PTR_OFFSET + (index - (BIST_MAX_NUM_LBIST))) << BIST_PTR_OFFSET)
#define BIST_LBIST_PTR_VAL(index)        ((uint32)((uint32)(index) << BIST_PTR_OFFSET))

/**
* @brief          Self-Test GPR MACROs
*
*/
#define BIST_ST_GPR_REG0                ((uint32) (BIST_ST_GPR_BASE_ADD))
#define BIST_PCS_DISABLE_MACRO          ((Bist_ControlType)0xAC55UL)

/**
* @brief          MC_CGM & MC_RGM MACROs
*
*/
#define BIST_MC_RGM_ERCTRL_REG      ((uint32)(BIST_MC_RGM_BASE_ADD + 0x20UL))

#define BIST_MC_RGM_EASSERT_MASK    (0x1U)

/**
* @brief          EOUT control MACROs
*
*/
#define BIST_DCMRWD2_EOUT_REG             ((uint32) 0x402AC504UL)
#define BIST_EOUT_CTRL_MASK               ((uint32) 0x80UL)
/**
* @brief          BIST MACROs
*
*/
#define BIST_RD_FAILED                  (1U)
#define BIST_LBIST_NONE                 (0U)
/*==================================================================================================
*                                             ENUMS
==================================================================================================*/


/*==================================================================================================
*                                STRUCTURES AND OTHER TYPEDEFS
==================================================================================================*/


/*==================================================================================================
*                                GLOBAL VARIABLE DECLARATIONS
==================================================================================================*/


/*==================================================================================================
*                                    FUNCTION PROTOTYPES
==================================================================================================*/

#ifdef __cplusplus
}
#endif

#endif /*BIST_REG_H*/

/** @} */

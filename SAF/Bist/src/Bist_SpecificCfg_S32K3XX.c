/**
 *   @file    Bist_SpecificCfg_S32K3XX.c
*   @version 1.0.6
*
*   @brief   S32_SPD Bist - platform specific self-test configuration source
*   @details This file contains self-test configuration for the S32K3XX platform.
*
*   @addtogroup [MODULE_SECTION]
*   @{
*/
/*==================================================================================================
*   Project              : S32_SPD
*   Platform             : CORTEXM
*
*   SW Version           : 1.0.6
*   Build Version        : S32_SAF_1_0_6_20260331
*
*   Copyright 2020-2025 NXP
*   NXP Confidential and Proprietary. This software is owned or controlled by NXP and may only be used strictly
*   in accordance with the applicable license terms. By expressly accepting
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
#include "Bist_SpecificCfg_S32K3XX.h"
#include "Bist_Reg_Common.h"
#include "Bist_Cfg.h"
#include "SafetyBase_Cfg.h"

/*==================================================================================================
 *                              SOURCE FILE VERSION INFORMATION
 ==================================================================================================*/
#define BIST_SW_MAJOR_VERSION_C               1
#define BIST_SW_MINOR_VERSION_C               0
#define BIST_SW_PATCH_VERSION_C               6

/*==================================================================================================
 *                                     FILE VERSION CHECKS
 ==================================================================================================*/
/* Check if current file and S32_SAF version header file are of the same software version */
#if ((BIST_SW_MAJOR_VERSION_C != S32_SAF_SW_MAJOR_VERSION) || \
     (BIST_SW_MINOR_VERSION_C != S32_SAF_SW_MINOR_VERSION) || \
     (BIST_SW_PATCH_VERSION_C != S32_SAF_SW_PATCH_VERSION))
#error "Software Version Numbers of Bist_SpecificCfg_S32K3XX.c and S32_SAF version are different"
#endif

/*==================================================================================================
 *                          LOCAL TYPEDEFS (STRUCTURES, UNIONS, ENUMS)
 ==================================================================================================*/

/*==================================================================================================
 *                                       LOCAL MACROS
 ==================================================================================================*/

/*==================================================================================================
 *                                      LOCAL CONSTANTS
 ==================================================================================================*/
#define BIST_START_SEC_CONST_UNSPECIFIED
#include "Bist_MemMap.h"

/* List of Bist channels configurations */

static const Bist_ChannelConfigType BistConfig[BIST_SAFETYBOOTCFG_NB] =
{
#if (SAFETY_BASE_S32K3XX == 1)
#if (SAFETY_BASE_S32K314 == 1) || (SAFETY_BASE_S32K324 == 1) || (SAFETY_BASE_S32K344 == 1)
    {
        (Bist_ChannelType)BIST_MBIST_0,
        (Bist_ControlType)((0x80100000UL) | BIST_MBIST_PTR_VAL(BIST_MBIST_1))
    },
#endif /* #if (SAFETY_BASE_S32K314 == 1) || (SAFETY_BASE_S32K324 == 1) || (SAFETY_BASE_S32K344 == 1) */
    {
        (Bist_ChannelType)BIST_MBIST_1,
        (Bist_ControlType)((0x80100000UL) | BIST_MBIST_PTR_VAL(BIST_MBIST_2))
    },
    {
        (Bist_ChannelType)BIST_MBIST_2,
        (Bist_ControlType)((0x80100000UL) | BIST_MBIST_PTR_VAL(BIST_MBIST_3))
    },
    {
        (Bist_ChannelType)BIST_MBIST_3,
        (Bist_ControlType)((0x80100000UL) | BIST_MBIST_PTR_VAL(BIST_MBIST_4))
    },
    {
        (Bist_ChannelType)BIST_MBIST_4,
#if (SAFETY_BASE_S32K314 == 1) || (SAFETY_BASE_S32K322 == 1) || (SAFETY_BASE_S32K324 == 1) || (SAFETY_BASE_S32K328 == 1) \
|| (SAFETY_BASE_S32K338 == 1) || (SAFETY_BASE_S32K341 == 1) || (SAFETY_BASE_S32K342 == 1) || (SAFETY_BASE_S32K344 == 1) \
|| (SAFETY_BASE_S32K348 == 1) || (SAFETY_BASE_S32K356 == 1) || (SAFETY_BASE_S32K358 == 1) || (SAFETY_BASE_S32K388 == 1) \
|| (SAFETY_BASE_S32K389 == 1)
        (Bist_ControlType)((0x80100000UL) | BIST_MBIST_PTR_VAL(BIST_MBIST_5))
    },
    {
        (Bist_ChannelType)BIST_MBIST_5,
        (Bist_ControlType)((0x80100000UL) | BIST_MBIST_PTR_VAL(BIST_MBIST_6))
    },
    {
        (Bist_ChannelType)BIST_MBIST_6,
        (Bist_ControlType)((0x80100000UL) | BIST_MBIST_PTR_VAL(BIST_MBIST_7))
    },
    {
        (Bist_ChannelType)BIST_MBIST_7,
        (Bist_ControlType)((0x80100000UL) | BIST_MBIST_PTR_VAL(BIST_MBIST_8))
    },
    {
        (Bist_ChannelType)BIST_MBIST_8,
#if (SAFETY_BASE_S32K322 != 1) && (SAFETY_BASE_S32K341 != 1) && (SAFETY_BASE_S32K342 != 1)
        (Bist_ControlType)((0x80100000UL) | BIST_MBIST_PTR_VAL(BIST_MBIST_9))
    },
    {
        (Bist_ChannelType)BIST_MBIST_9,
        (Bist_ControlType)((0x80100000UL) | BIST_MBIST_PTR_VAL(BIST_MBIST_10))
    },
    {
        (Bist_ChannelType)BIST_MBIST_10,
#if (SAFETY_BASE_S32K328 == 1) || (SAFETY_BASE_S32K338 == 1) || (SAFETY_BASE_S32K348 == 1) || (SAFETY_BASE_S32K356 == 1) \
|| (SAFETY_BASE_S32K358 == 1) || (SAFETY_BASE_S32K388 == 1) || (SAFETY_BASE_S32K389 == 1)
        (Bist_ControlType)((0x80100000UL) | BIST_MBIST_PTR_VAL(BIST_MBIST_11))
    },
    {
        (Bist_ChannelType)BIST_MBIST_11,
        (Bist_ControlType)((0x80100000UL) | BIST_MBIST_PTR_VAL(BIST_MBIST_12))
    },
    {
        (Bist_ChannelType)BIST_MBIST_12,
#endif /* #if (SAFETY_BASE_S32K328 == 1) || (SAFETY_BASE_S32K338 == 1) || (SAFETY_BASE_S32K348 == 1) || (SAFETY_BASE_S32K356 == 1) \
|| (SAFETY_BASE_S32K358 == 1) || (SAFETY_BASE_S32K388 == 1) || (SAFETY_BASE_S32K389 == 1) */
#endif /* #if (SAFETY_BASE_S32K322 != 1) && (SAFETY_BASE_S32K341 != 1) && (SAFETY_BASE_S32K342 != 1) */
#if (SAFETY_BASE_S32K388 == 1) || (SAFETY_BASE_S32K389 == 1)
        (Bist_ControlType)((0x80100000UL) | BIST_MBIST_PTR_VAL(BIST_MBIST_13))
    },
    {
        (Bist_ChannelType)BIST_MBIST_13,
        (Bist_ControlType)((0x80100000UL) | BIST_MBIST_PTR_VAL(BIST_MBIST_14))
    },
    {
        (Bist_ChannelType)BIST_MBIST_14,
        (Bist_ControlType)((0x80100000UL) | BIST_MBIST_PTR_VAL(BIST_MBIST_15))
    },
    {
        (Bist_ChannelType)BIST_MBIST_15,
        (Bist_ControlType)((0x80100000UL) | BIST_MBIST_PTR_VAL(BIST_MBIST_16))
    },
    {
        (Bist_ChannelType)BIST_MBIST_16,
        (Bist_ControlType)((0x80100000UL) | BIST_MBIST_PTR_VAL(BIST_MBIST_17))
    },
    {
        (Bist_ChannelType)BIST_MBIST_17,
#endif /* #if (SAFETY_BASE_S32K388 == 1) || (SAFETY_BASE_S32K389 == 1) */
#if (SAFETY_BASE_S32K389 == 1)
        (Bist_ControlType)((0x80100000UL) | BIST_MBIST_PTR_VAL(BIST_MBIST_18))
    },
    {
        (Bist_ChannelType)BIST_MBIST_18,
#endif /* #if (SAFETY_BASE_S32K389 == 1) */
        (Bist_ControlType)(0x00100000UL)
    },
    {
        (Bist_ChannelType)BIST_LBIST_0,
        (Bist_ControlType)((0x00001108UL) | BIST_LBIST_PTR_VAL(BIST_NIL))
    }
#endif /* #if (SAFETY_BASE_S32K314 == 1) || (SAFETY_BASE_S32K322 == 1) || (SAFETY_BASE_S32K324 == 1) || (SAFETY_BASE_S32K328 == 1) \
|| (SAFETY_BASE_S32K338 == 1) || (SAFETY_BASE_S32K341 == 1) || (SAFETY_BASE_S32K342 == 1) || (SAFETY_BASE_S32K344 == 1) \
|| (SAFETY_BASE_S32K348 == 1) || (SAFETY_BASE_S32K356 == 1) || (SAFETY_BASE_S32K358 == 1) || (SAFETY_BASE_S32K388 == 1) \
|| (SAFETY_BASE_S32K389 == 1)*/
#if (SAFETY_BASE_S32K310 == 1) || (SAFETY_BASE_S32K311 == 1) || (SAFETY_BASE_S32K312 == 1)
        (Bist_ControlType)((0x00100000UL) | BIST_LBIST_PTR_VAL(BIST_NIL))
    }
#endif /* #if (SAFETY_BASE_S32K310 == 1) || (SAFETY_BASE_S32K311 == 1) || (SAFETY_BASE_S32K312 == 1) */
#else
    {
        (Bist_ChannelType)BIST_MBIST_1,
        (Bist_ControlType)((0x80100000UL) | BIST_MBIST_PTR_VAL(BIST_MBIST_2))
    },
    {
        (Bist_ChannelType)BIST_MBIST_2,
        (Bist_ControlType)((0x80100000UL) | BIST_MBIST_PTR_VAL(BIST_MBIST_3))
    },
    {
        (Bist_ChannelType)BIST_MBIST_3,
        (Bist_ControlType)((0x80100000UL) | BIST_MBIST_PTR_VAL(BIST_MBIST_4))
    },
    {
        (Bist_ChannelType)BIST_MBIST_4,
        (Bist_ControlType)((0x80100000UL) | BIST_MBIST_PTR_VAL(BIST_MBIST_5))
    },
    {
        (Bist_ChannelType)BIST_MBIST_5,
        (Bist_ControlType)((0x80100000UL) | BIST_MBIST_PTR_VAL(BIST_MBIST_6))
    },
    {
        (Bist_ChannelType)BIST_MBIST_6,
        (Bist_ControlType)((0x80100000UL) | BIST_MBIST_PTR_VAL(BIST_MBIST_7))
    },
    {
        (Bist_ChannelType)BIST_MBIST_7,
        (Bist_ControlType)((0x80100000UL) | BIST_MBIST_PTR_VAL(BIST_MBIST_8))
    },
    {
        (Bist_ChannelType)BIST_MBIST_8,
        (Bist_ControlType)((0x80100000UL) | BIST_MBIST_PTR_VAL(BIST_MBIST_9))
    },
    {
        (Bist_ChannelType)BIST_MBIST_9,
        (Bist_ControlType)((0x80100000UL) | BIST_MBIST_PTR_VAL(BIST_MBIST_10))
    },
    {
        (Bist_ChannelType)BIST_MBIST_10,
        (Bist_ControlType)((0x80100000UL) | BIST_MBIST_PTR_VAL(BIST_MBIST_11))
    },
    {
        (Bist_ChannelType)BIST_MBIST_11,
        (Bist_ControlType)(0x00100000UL)
    },
    {
        (Bist_ChannelType)BIST_LBIST_0,
        (Bist_ControlType)((0x00001108UL) | BIST_LBIST_PTR_VAL(BIST_NIL))
    }
#endif /* #if (SAFETY_BASE_S32K3XX == 1) */
};

static const Bist_ChannelConfigType BistDiagConfig[BIST_DIAGNOSTICCFG_NB] =
{
#if (SAFETY_BASE_S32K3XX == 1)
    {
        (Bist_ChannelType)BIST_MBIST_0,
        (Bist_ControlType)((0x80100000UL) | BIST_MBIST_PTR_VAL(BIST_MBIST_1))
    },
    {
        (Bist_ChannelType)BIST_MBIST_1,
        (Bist_ControlType)((0x80100000UL) | BIST_MBIST_PTR_VAL(BIST_MBIST_2))
    },
    {
        (Bist_ChannelType)BIST_MBIST_2,
        (Bist_ControlType)((0x80100000UL) | BIST_MBIST_PTR_VAL(BIST_MBIST_3))
    },
    {
        (Bist_ChannelType)BIST_MBIST_3,
        (Bist_ControlType)((0x80100000UL) | BIST_MBIST_PTR_VAL(BIST_MBIST_4))
    },
    {
        (Bist_ChannelType)BIST_MBIST_4,
#if (SAFETY_BASE_S32K314 == 1) || (SAFETY_BASE_S32K322 == 1) || (SAFETY_BASE_S32K324 == 1) || (SAFETY_BASE_S32K328 == 1) \
|| (SAFETY_BASE_S32K338 == 1) || (SAFETY_BASE_S32K341 == 1) || (SAFETY_BASE_S32K342 == 1) || (SAFETY_BASE_S32K344 == 1) \
|| (SAFETY_BASE_S32K348 == 1) || (SAFETY_BASE_S32K356 == 1) || (SAFETY_BASE_S32K358 == 1) || (SAFETY_BASE_S32K388 == 1) \
|| (SAFETY_BASE_S32K389 == 1)
        (Bist_ControlType)((0x80100000UL) | BIST_MBIST_PTR_VAL(BIST_MBIST_5))
    },
    {
        (Bist_ChannelType)BIST_MBIST_5,
        (Bist_ControlType)((0x80100000UL) | BIST_MBIST_PTR_VAL(BIST_MBIST_6))
    },
    {
        (Bist_ChannelType)BIST_MBIST_6,
        (Bist_ControlType)((0x80100000UL) | BIST_MBIST_PTR_VAL(BIST_MBIST_7))
    },
    {
        (Bist_ChannelType)BIST_MBIST_7,
        (Bist_ControlType)((0x80100000UL) | BIST_MBIST_PTR_VAL(BIST_MBIST_8))
    },
    {
        (Bist_ChannelType)BIST_MBIST_8,
#if (SAFETY_BASE_S32K322 != 1) && (SAFETY_BASE_S32K341 != 1) && (SAFETY_BASE_S32K342 != 1)
        (Bist_ControlType)((0x80100000UL) | BIST_MBIST_PTR_VAL(BIST_MBIST_9))
    },
    {
        (Bist_ChannelType)BIST_MBIST_9,
        (Bist_ControlType)((0x80100000UL) | BIST_MBIST_PTR_VAL(BIST_MBIST_10))
    },
    {
        (Bist_ChannelType)BIST_MBIST_10,
        (Bist_ControlType)((0x80100000UL) | BIST_MBIST_PTR_VAL(BIST_MBIST_11))
    },
    {
        (Bist_ChannelType)BIST_MBIST_11,
#if (SAFETY_BASE_S32K328 == 1) || (SAFETY_BASE_S32K338 == 1) || (SAFETY_BASE_S32K348 == 1) || (SAFETY_BASE_S32K356 == 1) \
|| (SAFETY_BASE_S32K358 == 1) || (SAFETY_BASE_S32K388 == 1) || (SAFETY_BASE_S32K389 == 1)
        (Bist_ControlType)((0x80100000UL) | BIST_MBIST_PTR_VAL(BIST_MBIST_12))
    },
    {
        (Bist_ChannelType)BIST_MBIST_12,
#endif /* #if (SAFETY_BASE_S32K328 == 1) || (SAFETY_BASE_S32K338 == 1) || (SAFETY_BASE_S32K348 == 1) || (SAFETY_BASE_S32K356 == 1) \
|| (SAFETY_BASE_S32K358 == 1) || (SAFETY_BASE_S32K388 == 1) || (SAFETY_BASE_S32K389 == 1) */
#endif /* #if (SAFETY_BASE_S32K322 != 1) && (SAFETY_BASE_S32K341 != 1) && (SAFETY_BASE_S32K342 != 1) */
#if (SAFETY_BASE_S32K388 == 1) || (SAFETY_BASE_S32K389 == 1)
        (Bist_ControlType)((0x80100000UL) | BIST_MBIST_PTR_VAL(BIST_MBIST_13))
    },
    {
        (Bist_ChannelType)BIST_MBIST_13,
        (Bist_ControlType)((0x80100000UL) | BIST_MBIST_PTR_VAL(BIST_MBIST_14))
    },
    {
        (Bist_ChannelType)BIST_MBIST_14,
        (Bist_ControlType)((0x80100000UL) | BIST_MBIST_PTR_VAL(BIST_MBIST_15))
    },
    {
        (Bist_ChannelType)BIST_MBIST_15,
        (Bist_ControlType)((0x80100000UL) | BIST_MBIST_PTR_VAL(BIST_MBIST_16))
    },
    {
        (Bist_ChannelType)BIST_MBIST_16,
        (Bist_ControlType)((0x80100000UL) | BIST_MBIST_PTR_VAL(BIST_MBIST_17))
    },
    {
        (Bist_ChannelType)BIST_MBIST_17,
#endif /* #if (SAFETY_BASE_S32K388 == 1) || (SAFETY_BASE_S32K389 == 1) */
#if (SAFETY_BASE_S32K389 == 1)
        (Bist_ControlType)((0x80100000UL) | BIST_MBIST_PTR_VAL(BIST_MBIST_18))
    },
    {
        (Bist_ChannelType)BIST_MBIST_18,
#endif /* #if (SAFETY_BASE_S32K389 == 1) */
        (Bist_ControlType)(0x00100000UL)
    },
    {
        (Bist_ChannelType)BIST_LBIST_0,
        (Bist_ControlType)((0x00001108UL) | BIST_LBIST_PTR_VAL(BIST_NIL))
    }
#endif /* #if (SAFETY_BASE_S32K314 == 1) || (SAFETY_BASE_S32K322 == 1) || (SAFETY_BASE_S32K324 == 1) || (SAFETY_BASE_S32K328 == 1) \
|| (SAFETY_BASE_S32K338 == 1) || (SAFETY_BASE_S32K341 == 1) || (SAFETY_BASE_S32K342 == 1) || (SAFETY_BASE_S32K344 == 1) \
|| (SAFETY_BASE_S32K348 == 1) || (SAFETY_BASE_S32K356 == 1) || (SAFETY_BASE_S32K358 == 1) || (SAFETY_BASE_S32K388 == 1) */
#if (SAFETY_BASE_S32K310 == 1) || (SAFETY_BASE_S32K311 == 1) || (SAFETY_BASE_S32K312 == 1)
        (Bist_ControlType)((0x00100000UL) | BIST_LBIST_PTR_VAL(BIST_NIL))
    }
#endif /* #if (SAFETY_BASE_S32K310 == 1) || (SAFETY_BASE_S32K311 == 1) || (SAFETY_BASE_S32K312 == 1) */
#else
    {
        (Bist_ChannelType)BIST_MBIST_0,
        (Bist_ControlType)((0x80100000UL) | BIST_MBIST_PTR_VAL(BIST_MBIST_1))
    },
    {
        (Bist_ChannelType)BIST_MBIST_1,
        (Bist_ControlType)((0x80100000UL) | BIST_MBIST_PTR_VAL(BIST_MBIST_2))
    },
    {
        (Bist_ChannelType)BIST_MBIST_2,
        (Bist_ControlType)((0x80100000UL) | BIST_MBIST_PTR_VAL(BIST_MBIST_3))
    },
    {
        (Bist_ChannelType)BIST_MBIST_3,
        (Bist_ControlType)((0x80100000UL) | BIST_MBIST_PTR_VAL(BIST_MBIST_4))
    },
    {
        (Bist_ChannelType)BIST_MBIST_4,
        (Bist_ControlType)((0x80100000UL) | BIST_MBIST_PTR_VAL(BIST_MBIST_5))
    },
    {
        (Bist_ChannelType)BIST_MBIST_5,
        (Bist_ControlType)((0x80100000UL) | BIST_MBIST_PTR_VAL(BIST_MBIST_6))
    },
    {
        (Bist_ChannelType)BIST_MBIST_6,
        (Bist_ControlType)((0x80100000UL) | BIST_MBIST_PTR_VAL(BIST_MBIST_7))
    },
    {
        (Bist_ChannelType)BIST_MBIST_7,
        (Bist_ControlType)((0x80100000UL) | BIST_MBIST_PTR_VAL(BIST_MBIST_8))
    },
    {
        (Bist_ChannelType)BIST_MBIST_8,
        (Bist_ControlType)((0x80100000UL) | BIST_MBIST_PTR_VAL(BIST_MBIST_9))
    },
    {
        (Bist_ChannelType)BIST_MBIST_9,
        (Bist_ControlType)((0x80100000UL) | BIST_MBIST_PTR_VAL(BIST_MBIST_10))
    },
    {
        (Bist_ChannelType)BIST_MBIST_10,
        (Bist_ControlType)((0x80100000UL) | BIST_MBIST_PTR_VAL(BIST_MBIST_11))
    },
    {
        (Bist_ChannelType)BIST_MBIST_11,
        (Bist_ControlType)(0x00100000UL)
    },
    {
        (Bist_ChannelType)BIST_LBIST_0,
        (Bist_ControlType)((0x00001108UL) | BIST_LBIST_PTR_VAL(BIST_NIL))
    }
#endif /* #if (SAFETY_BASE_S32K3XX == 1) */
};

/*==================================================================================================
 *                                      LOCAL VARIABLES
 ==================================================================================================*/

/*==================================================================================================
 *                                      GLOBAL CONSTANTS
 ==================================================================================================*/

/**
 * @brief This structure contains all the Bist configuration.
 */
const Bist_ConfigType bistCfg =
{
        (Bist_ChannelType) (BIST_SAFETYBOOTCFG_NB),
        &BistConfig
};

const Bist_ConfigType bistDiagCfg =
{
        (Bist_ChannelType) (BIST_DIAGNOSTICCFG_NB),
        &BistDiagConfig
};

#define BIST_STOP_SEC_CONST_UNSPECIFIED
#include "Bist_MemMap.h"

/*==================================================================================================
 *                                      GLOBAL VARIABLES
 ==================================================================================================*/

/*==================================================================================================
 *                                   LOCAL FUNCTION PROTOTYPES
 ==================================================================================================*/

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


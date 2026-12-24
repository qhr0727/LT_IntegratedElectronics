/**
 *   @file    Bist_Cfg.c
 *   @version 1.0.6
 *
 *   @brief   S32_SPD Bist - Configuration Source.
 *   @details This file implements Bist configuration.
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
*   Copyright 2019-2024 NXP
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
#include "S32_SAF_Version.h"
#include "Bist_Cfg.h"

/*==================================================================================================
*                              SOURCE FILE VERSION INFORMATION
==================================================================================================*/
#define BIST_CFG_SW_MAJOR_VERSION_C         1
#define BIST_CFG_SW_MINOR_VERSION_C         0
#define BIST_CFG_SW_PATCH_VERSION_C         6

/*==================================================================================================
*                                     FILE VERSION CHECKS
==================================================================================================*/
/* Check if current file and S32_SPD version header file are of the same software version */
#if ((BIST_CFG_SW_MAJOR_VERSION_C != S32_SAF_SW_MAJOR_VERSION) || \
     (BIST_CFG_SW_MINOR_VERSION_C != S32_SAF_SW_MINOR_VERSION) || \
     (BIST_CFG_SW_PATCH_VERSION_C != S32_SAF_SW_PATCH_VERSION))
#error "Software Version Numbers of Bist_Cfg.c and S32_SPD version are different"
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

/*==================================================================================================
*                                      LOCAL VARIABLES
==================================================================================================*/

/*==================================================================================================
*                                   LOCAL FUNCTION PROTOTYPES
==================================================================================================*/

/*==================================================================================================
*                                      GLOBAL CONSTANTS
==================================================================================================*/

/*==================================================================================================
*                                   GLOBAL FUNCTION PROTOTYPES
==================================================================================================*/

/*==================================================================================================
*                                      GLOBAL VARIABLES
==================================================================================================*/
#define BIST_START_SEC_CONFIG_DATA_UNSPECIFIED
#include "Bist_MemMap.h"
const Bist_ControlType Bist_SafetyBootLbistMasks[BIST_LBIST_LIST_SIZE] = { 0x1UL };
const Bist_ControlType Bist_SafetyBootMbistMasks[BIST_MBIST_LIST_SIZE] = { 0xFFEUL };

const Bist_ControlType Bist_DiagnosticLbistMasks[BIST_LBIST_LIST_SIZE] = { 0x1UL };
const Bist_ControlType Bist_DiagnosticMbistMasks[BIST_MBIST_LIST_SIZE] = { 0xFFFUL };

#define BIST_STOP_SEC_CONFIG_DATA_UNSPECIFIED
#include "Bist_MemMap.h"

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


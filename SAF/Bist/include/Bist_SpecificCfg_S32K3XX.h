/**
*   @file    Bist_SpecificCfg_S32K3XX.h
*   @version 1.0.6
*
*   @brief   S32_SPD Bist - platform specific self-test configuration header
*   @details This file contains self-test configuration data set declarations for the S32K3XX platform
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
*   Copyright 2020-2025 NXP
*   NXP Confidential and Proprietary. This software is owned or controlled by NXP and may only be used strictly
*   in accordance with the applicable license terms. By expressly accepting
*   such terms or by downloading, installing, activating and/or otherwise using
*   the software, you are agreeing that you have read, and that you agree to
*   comply with and are bound by, such license terms. If you do not agree to
*   be bound by the applicable license terms, then you may not retain,
*   install, activate or otherwise use the software.
==================================================================================================*/

#ifndef BIST_SPECIFICCFG_S32K3XX_H
#define BIST_SPECIFICCFG_S32K3XX_H

#ifdef __cplusplus
extern "C"{
#endif

/*==================================================================================================
*                                        INCLUDE FILES
* 1) system and project includes
* 2) needed interfaces from external units
* 3) internal and external interfaces from this unit
==================================================================================================*/
/**
* @file           Bist_SpecificCfg_S32K3XX.h
*/
#include "S32_SAF_Version.h"
#include "Bist_Types.h"
#include "Bist_SpecificTables_S32K3XX.h"
#include "Bist.h"

/*==================================================================================================
*                              SOURCE FILE VERSION INFORMATION
==================================================================================================*/
/**
* @file           Bist_SpecificCfg_S32K3XX.h
*/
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
    #error "Software Version Numbers of Bist_SpecificCfg_S32K3XX.h and S32_SPD version are different"
#endif

/*==================================================================================================
*                                          CONSTANTS
==================================================================================================*/


/*==================================================================================================
*                                      DEFINES AND MACROS
==================================================================================================*/


/*==================================================================================================
*                                             ENUMS
==================================================================================================*/


/*==================================================================================================
*                                STRUCTURES AND OTHER TYPEDEFS
==================================================================================================*/


/*==================================================================================================
*                                GLOBAL VARIABLE DECLARATIONS
==================================================================================================*/
#define BIST_START_SEC_CONST_UNSPECIFIED
#include "Bist_MemMap.h"

/**
 * @brief       Declaration of the configuration data sets.
 *
 * */
extern const Bist_ConfigType bistCfg;

extern const Bist_ConfigType bistDiagCfg;

#define BIST_STOP_SEC_CONST_UNSPECIFIED
#include "Bist_MemMap.h"
/*==================================================================================================
*                                    FUNCTION PROTOTYPES
==================================================================================================*/

#ifdef __cplusplus
}
#endif

#endif /*Bist*/

/** @} */

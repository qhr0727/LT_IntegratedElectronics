/**
*   @file    Bist_SpecificTables_S32K3XX.c
*   @version 1.0.6
*
*   @brief   S32_SPD Bist - constant definitions
*   @details This file contains specific LBIST constants needed for the execution setup.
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

#include "Bist_SpecificTables_S32K3XX.h"

/*==================================================================================================
*                              SOURCE FILE VERSION INFORMATION
==================================================================================================*/
/**
* @file           Bist_SpecificTables_S32K3XX.c
* @requirements   REQ0003, REQ0004
* @implements     DESIGN001, DESIGN002
*/
#define BIST_SW_MAJOR_VERSION_C               1
#define BIST_SW_MINOR_VERSION_C               0
#define BIST_SW_PATCH_VERSION_C               6

/*==================================================================================================
*                                     FILE VERSION CHECKS
==================================================================================================*/
/* Check if current file and S32_SPD version header file are of the same software version */
#if ((BIST_SW_MAJOR_VERSION_C != S32_SAF_SW_MAJOR_VERSION) || \
     (BIST_SW_MINOR_VERSION_C != S32_SAF_SW_MINOR_VERSION) || \
     (BIST_SW_PATCH_VERSION_C != S32_SAF_SW_PATCH_VERSION))
    #error "Software Version Numbers of Bist_SpecificTables_S32K3XX.c and S32_SPD version are different"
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
*                                      GLOBAL CONSTANTS
==================================================================================================*/
#define BIST_START_SEC_CONST_UNSPECIFIED
#include "Bist_MemMap.h"

#if !((1 == SAFETY_BASE_S32K310) || (1 == SAFETY_BASE_S32K311) || (1 == SAFETY_BASE_S32K312))
/**
* @brief          LBIST MISR values look-up table
*
*/
const Bist_MisrType Bist_MISR_LUT[] =
{
        {
#if (SAFETY_BASE_S32K342 == 1) || (SAFETY_BASE_S32K341 == 1) || (SAFETY_BASE_S32K322 == 1)
                (Bist_ControlType) 0x15E411A4UL,
                (Bist_ControlType) 0x307A7C25UL
#elif ((SAFETY_BASE_S32K356 == 1) || (SAFETY_BASE_S32K358 == 1) || (SAFETY_BASE_S32K328 == 1) || (SAFETY_BASE_S32K338 == 1) || (SAFETY_BASE_S32K348 == 1))
                (Bist_ControlType) 0xD5A13986UL,
                (Bist_ControlType) 0x54186545UL
#elif (SAFETY_BASE_S32K388 == 1)
                (Bist_ControlType) 0xB7680C28UL,
                (Bist_ControlType) 0x3C9E74F8UL
#elif (SAFETY_BASE_S32K389 == 1)
                (Bist_ControlType) 0x4637D60AUL,
                (Bist_ControlType) 0x6C0DC2D0UL
#elif (SAFETY_BASE_S32K3E == 1)
                (Bist_ControlType) 0x704D772BUL,
                (Bist_ControlType) 0x71C06887UL
#else
                (Bist_ControlType) 0x253B0C27UL,
                (Bist_ControlType) 0x73D053B5UL
#endif /* #if (SAFETY_BASE_S32K342 == 1) */
        }
};

/**
* @brief          BIST PC Stop look-up table
*
*/
const Bist_ControlType Bist_PCStop_LUT[] =
{
        0x000005DCUL
};
#endif /*  #if !((1 == SAFETY_BASE_S32K310) || (1 == SAFETY_BASE_S32K311) || (1 == SAFETY_BASE_S32K312)) */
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

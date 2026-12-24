/**
*   @file    Bist_InternalApi.h
*   @version 1.0.6
*
*   @brief   S32_SPD Bist - API header.
*   @details Contains declaration of the Bist API functions.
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
*   Copyright 2019-2025 NXP
*   NXP Confidential and Proprietary. This software is owned or controlled by NXP and may only be used strictly
*   in accordance with the applicable license terms. By expressly accepting
*   such terms or by downloading, installing, activating and/or otherwise using
*   the software, you are agreeing that you have read, and that you agree to
*   comply with and are bound by, such license terms. If you do not agree to
*   be bound by the applicable license terms, then you may not retain,
*   install, activate or otherwise use the software.
==================================================================================================*/

#ifndef BIST_INTERNALAPI_H
#define BIST_INTERNALAPI_H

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
#include "Bist.h"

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
    #error "Software Version Numbers of Bist_InternalApi.h and S32_SPD version are different"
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


/*==================================================================================================
*                                    FUNCTION PROTOTYPES
==================================================================================================*/
#define BIST_START_SEC_CODE
#include "Bist_MemMap.h"

Std_ReturnType Bist_StcuUnlock(void);
Bist_ControlType Bist_GetPtrVal(Bist_ChannelType channel);
Std_ReturnType Bist_ValidateHwStatus(void);
#define BIST_STOP_SEC_CODE
#include "Bist_MemMap.h"

#ifdef __cplusplus
}
#endif

#endif /*BIST_H*/

/** @} */

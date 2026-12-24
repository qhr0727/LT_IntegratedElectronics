/**
*   @file    Bist_Types.h
*   @version 1.0.6
*
*   @brief   S32_SPD Bist - Types Header.
*   @details Contains declarations of Bist types common for all platforms.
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
*   Copyright 2018-2025 NXP
*   NXP Confidential and Proprietary. This software is owned or controlled by NXP and may only be used strictly
*   in accordance with the applicable license terms. By expressly accepting
*   such terms or by downloading, installing, activating and/or otherwise using
*   the software, you are agreeing that you have read, and that you agree to
*   comply with and are bound by, such license terms. If you do not agree to
*   be bound by the applicable license terms, then you may not retain,
*   install, activate or otherwise use the software.
==================================================================================================*/

#ifndef BIST_TYPES_H
#define BIST_TYPES_H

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
#include "Platform_Types.h"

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
    #error "Software Version Numbers of Bist_Types.h and S32_SPD version are different"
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
/**
 * @brief       Enumerator that defines BIST configurations.
 **/
typedef enum
{
    BIST_SAFETYBOOT_CFG = 0U,
    BIST_DIAGNOSTIC_CFG
}Bist_TestType;

/**
* @brief          Defines possible states of the BIST hardware.
*
*/
typedef enum
{
    BIST_BUSY,
    BIST_ERROR,
    BIST_FAILED,
    BIST_NORUN,
    BIST_INTEGRITY_FAIL,
    BIST_OK,
} Bist_StatusType;

/*==================================================================================================
*                                STRUCTURES AND OTHER TYPEDEFS
==================================================================================================*/
/**
 * @brief       Bist_ChannelType
 * @details     Type for abstracting the Bist channel
 *
 */
typedef uint16 Bist_ChannelType;

/**
 * @brief       Bist_ControlType
 * @details     Type for abstracting values for registers configuration
 *
 */
typedef uint32 Bist_ControlType;


/**
 * @brief       Bist_MISRType
 * @details     Type for abstracting values of the MISR reg
 *
 */
typedef struct
{
    Bist_ControlType    Bist_MisrHigh;
    Bist_ControlType    Bist_MisrLow;
}Bist_MisrType;

/**
 * @brief       Structure that defines a BIST channel configuration.
 *
 * */
typedef struct
{
    Bist_ChannelType                BistNb;
    Bist_ControlType                Control;
} Bist_ChannelConfigType;

typedef struct
{
    Bist_ChannelType                bistNumChannels;
    const Bist_ChannelConfigType    (*pBistChannelList)[];
} Bist_ConfigType;

/*==================================================================================================
*                                GLOBAL VARIABLE DECLARATIONS
==================================================================================================*/


/*==================================================================================================
*                                    FUNCTION PROTOTYPES
==================================================================================================*/

#ifdef __cplusplus
}
#endif

#endif
/** @} */

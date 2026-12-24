/**
 *   @file    Bist_Cfg.h
 *   @version 1.0.6
 *
 *   @brief   S32_SPD Bist - Configuration Header.
 *   @details Contains declaration of the Bist configuration.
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

#ifndef BIST_CFG_H
#define BIST_CFG_H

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
#include "Bist_Types.h"
#include "SafetyBase_Cfg.h"

/*==================================================================================================
*                              SOURCE FILE VERSION INFORMATION
==================================================================================================*/
#define BIST_CFG_SW_MAJOR_VERSION         1
#define BIST_CFG_SW_MINOR_VERSION         0
#define BIST_CFG_SW_PATCH_VERSION         6

/*==================================================================================================
*                                     FILE VERSION CHECKS
==================================================================================================*/
/* Check if current file and S32_SPD version header file are of the same software version. */
#if ((BIST_CFG_SW_MAJOR_VERSION != S32_SAF_SW_MAJOR_VERSION) || \
     (BIST_CFG_SW_MINOR_VERSION != S32_SAF_SW_MINOR_VERSION) || \
     (BIST_CFG_SW_PATCH_VERSION != S32_SAF_SW_PATCH_VERSION))
#error "Software Version Numbers of Bist_Cfg.h and S32_SPD version are different"
#endif

/*==================================================================================================
*                                          CONSTANTS
==================================================================================================*/

/*==================================================================================================
*                                      DEFINES AND MACROS
==================================================================================================*/
/**
 * @brief Total number of available LBIST
 */
#define BIST_MAX_NUM_LBIST                  (1U)

/**
 * @brief Total number of available MBIST
 */
#define BIST_MAX_NUM_MBIST                  (12U)

/**
 * @brief Total number of LBIST result register
 */
#define BIST_LBIST_LIST_SIZE                (1U)

/**
 * @brief Total number of MBIST result register
 */
#define BIST_MBIST_LIST_SIZE                (1U)

/**
 * @brief Total number of BISTs in Safety Boot Configuration.
 */
#define BIST_SAFETYBOOTCFG_NB               (12U)

/**
 * @brief Total number of BISTs in Diagnostic Configuration.
 */
#define BIST_DIAGNOSTICCFG_NB               (13U)

/**
 * @brief Total number of available reset domains.
 */
#define BIST_MAX_NUM_RDS                    (1U)

/**
 * @brief Watchdog timer value for the SafetyBoot configuration.
 */
#define BIST_STCU_SAF_WDG_VAL               (0x000061a7UL)

/**
 * @brief Watchdog timer value for the Diagnostic configuration.
 */
#define BIST_STCU_DIAG_WDG_VAL              (0x000186a0UL)

/**
 * @brief List of LBISTs available on the platform.
 */
#define BIST_LBIST_0                        (0U)

/**
 * @brief List of MBISTs available on the platform.
 */
#define BIST_MBIST_0                        (1U)
#define BIST_MBIST_1                        (2U)
#define BIST_MBIST_2                        (3U)
#define BIST_MBIST_3                        (4U)
#define BIST_MBIST_4                        (5U)
#define BIST_MBIST_5                        (6U)
#define BIST_MBIST_6                        (7U)
#define BIST_MBIST_7                        (8U)
#define BIST_MBIST_8                        (9U)
#define BIST_MBIST_9                        (10U)
#define BIST_MBIST_10                       (11U)
#define BIST_MBIST_11                       (12U)

/**
 * @brief List of configured LBISTs LBUFMx registers
 */

/**
 * @brief List of configured MBISTs MBUFMx registers
 */


/*==================================================================================================
*                                             ENUMS
==================================================================================================*/

/*==================================================================================================
*                                STRUCTURES AND OTHER TYPEDEFS
==================================================================================================*/

/*==================================================================================================
*                                GLOBAL VARIABLE DECLARATIONS
==================================================================================================*/

#define BIST_START_SEC_CONFIG_DATA_UNSPECIFIED
#include "Bist_MemMap.h"
/**
* @brief      Arrays for masking out SafetyBoot configuration.
*/
extern const Bist_ControlType Bist_SafetyBootLbistMasks[BIST_LBIST_LIST_SIZE];
extern const Bist_ControlType Bist_SafetyBootMbistMasks[BIST_MBIST_LIST_SIZE];
extern const Bist_ControlType Bist_DiagnosticLbistMasks[BIST_LBIST_LIST_SIZE];
extern const Bist_ControlType Bist_DiagnosticMbistMasks[BIST_MBIST_LIST_SIZE];

#define BIST_STOP_SEC_CONFIG_DATA_UNSPECIFIED
#include "Bist_MemMap.h"

/*==================================================================================================
*                                    FUNCTION PROTOTYPES
==================================================================================================*/


#ifdef __cplusplus
}
#endif

#endif /*BIST_CFG_H*/
/** @} */


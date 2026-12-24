/*==================================================================================================
*   Project              : RTD AUTOSAR 4.9
*   Platform             : CORTEXM
*   Peripheral           : Stm_Pit_Rtc_Emios
*   Dependencies         : none
*
*   Autosar Version      : 4.9.0
*   Autosar Revision     : ASR_REL_4_9_REV_0000
*   Autosar Conf.Variant :
*   SW Version           : 7.0.1
*   Build Version        : S32K3_RTD_7_0_1_D2602_ASR_REL_4_9_REV_0000_20260206
*
*   Copyright 2020 - 2026 NXP
*
*   NXP Confidential and Proprietary. This software is owned or controlled by NXP and may only be 
*   used strictly in accordance with the applicable license terms. By expressly 
*   accepting such terms or by downloading, installing, activating and/or otherwise 
*   using the software, you are agreeing that you have read, and that you agree to 
*   comply with and are bound by, such license terms. If you do not agree to be 
*   bound by the applicable license terms, then you may not retain, install,
*   activate or otherwise use the software.
==================================================================================================*/
/**
 *   @file       Rtc_Ip$SAprefix$PBcfg.c
 *
 *   @addtogroup rtc_ip Rtc IPL
 *
 *   @{
 */

/*==================================================================================================*/
#ifdef __cplusplus
extern "C"{
#endif

 /*==================================================================================================
 *                                         INCLUDE FILES
 * 1) system and project includes
 * 2) needed interfaces from external units
 * 3) internal and external interfaces from this unit
 *================================================================================================*/
#include "Rtc_Ip_SA_PBcfg.h"
/*==================================================================================================
 *                              SOURCE FILE VERSION INFORMATION
 *================================================================================================*/
#define RTC_IP_VENDOR_ID_SA_PBCFG_C                    43
#define RTC_IP_AR_RELEASE_MAJOR_VERSION_SA_PBCFG_C     4
#define RTC_IP_AR_RELEASE_MINOR_VERSION_SA_PBCFG_C     9
#define RTC_IP_AR_RELEASE_REVISION_VERSION_SA_PBCFG_C  0
#define RTC_IP_SW_MAJOR_VERSION_SA_PBCFG_C             7
#define RTC_IP_SW_MINOR_VERSION_SA_PBCFG_C             0
#define RTC_IP_SW_PATCH_VERSION_SA_PBCFG_C             1
/*==================================================================================================
 *                                      FILE VERSION CHECKS
 *================================================================================================*/
#if (RTC_IP_VENDOR_ID_SA_PBCFG_C != RTC_IP_VENDOR_ID_SA_PBCFG_H)
    #error "Rtc_Ip_SA_PBcfg.c and Rtc_Ip_SA_PBcfg.h have different vendor ids"
#endif
/* Check if this header file and header file are of the same Autosar version */
#if ((RTC_IP_AR_RELEASE_MAJOR_VERSION_SA_PBCFG_C != RTC_IP_AR_RELEASE_MAJOR_VERSION_SA_PBCFG_H) || \
     (RTC_IP_AR_RELEASE_MINOR_VERSION_SA_PBCFG_C != RTC_IP_AR_RELEASE_MINOR_VERSION_SA_PBCFG_H) || \
     (RTC_IP_AR_RELEASE_REVISION_VERSION_SA_PBCFG_C != RTC_IP_AR_RELEASE_REVISION_VERSION_SA_PBCFG_H) \
    )
    #error "AutoSar Version Numbers of Rtc_Ip_SA_PBcfg.c and Rtc_Ip_SA_PBcfg.h are different"
#endif
/* Check if this header file and header file are of the same Software version */
#if ((RTC_IP_SW_MAJOR_VERSION_SA_PBCFG_C != RTC_IP_SW_MAJOR_VERSION_SA_PBCFG_H) || \
     (RTC_IP_SW_MINOR_VERSION_SA_PBCFG_C != RTC_IP_SW_MINOR_VERSION_SA_PBCFG_H) || \
     (RTC_IP_SW_PATCH_VERSION_SA_PBCFG_C != RTC_IP_SW_PATCH_VERSION_SA_PBCFG_H) \
    )
    #error "Software Version Numbers of Rtc_Ip_SA_PBcfg.c and Rtc_Ip_SA_PBcfg.h are different"
#endif
/*================================================================================================*/

/*==================================================================================================
 *                                       GLOBAL VARIABLES
 *================================================================================================*/
#define GPT_START_SEC_CODE
#include "Gpt_MemMap.h"
#define GPT_STOP_SEC_CODE
#include "Gpt_MemMap.h"

/*==================================================================================================
 *                                       GLOBAL CONSTANTS
 *================================================================================================*/
#define GPT_START_SEC_CONFIG_DATA_UNSPECIFIED
#include "Gpt_MemMap.h"
const Rtc_Ip_ConfigType RTC_0_InitConfig_PB =
{
    /**< @brief RTC Debug Mode */
    (boolean)(FALSE), /**< @brief Enable Freeze Bit */
    /** @brief DivBy512 Prescaler enable */
    (boolean)(FALSE), /**< @brief Disable */
    /** @brief DivBy32 Prescaler enable */
    (boolean)(FALSE), /**< @brief Disable */
    /**< @brief Rtc clock source  */
    RTC_IP_CLOCK_SOURCE_2,
     /** @brief RTC callback name */
    NULL_PTR,
     /** @brief RTC callbackparam  */
    (uint8)0,
     /** @brief RTC channelMode  */
    RTC_IP_CH_MODE_CONTINUOUS
};
#define GPT_STOP_SEC_CONFIG_DATA_UNSPECIFIED
#include "Gpt_MemMap.h"
/*==================================================================================================
 *                                       GLOBAL FUNCTIONS
 *================================================================================================*/
 
/*==================================================================================================
 *                                       LOCAL VARIABLES
 *================================================================================================*/

/*==================================================================================================
 *                          LOCAL TYPEDEFS (STRUCTURES, UNIONS, ENUMS)
 *================================================================================================*/

/*==================================================================================================
 *                                       LOCAL MACROS
 *================================================================================================*/

/*==================================================================================================
 *                                      LOCAL CONSTANTS
 *================================================================================================*/

/*==================================================================================================
 *                                       LOCAL FUNCTIONS
 *================================================================================================*/

/*==================================================================================================
 *                                   LOCAL FUNCTION PROTOTYPES
 *================================================================================================*/

#ifdef __cplusplus
}
#endif /*RTC_IP_PBCFG_C*/
/** @} */

/*==================================================================================================
*   Project              : RTD AUTOSAR 4.9
*   Platform             : CORTEXM
*   Peripheral           : 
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
*   @file Xbic_Ip_PBcfg.c
*
*   @addtogroup Xbic_IP Xbic IPV Driver
*   @{
*/

#ifdef __cplusplus
extern "C"{
#endif

/*==================================================================================================
*                                        INCLUDE FILES
* 1) system and project includes
* 2) needed interfaces from external units
* 3) internal and external interfaces from this unit
==================================================================================================*/
#include "Xbic_Ip.h"

/*==================================================================================================
*                              SOURCE FILE VERSION INFORMATION
==================================================================================================*/
#define RM_XBIC_IP_PBCFG_VENDOR_ID_C                     43
#define RM_XBIC_IP_PBCFG_AR_RELEASE_MAJOR_VERSION_C      4
#define RM_XBIC_IP_PBCFG_AR_RELEASE_MINOR_VERSION_C      9
#define RM_XBIC_IP_PBCFG_AR_RELEASE_REVISION_VERSION_C   0
#define RM_XBIC_IP_PBCFG_SW_MAJOR_VERSION_C              7
#define RM_XBIC_IP_PBCFG_SW_MINOR_VERSION_C              0
#define RM_XBIC_IP_PBCFG_SW_PATCH_VERSION_C              1
/*==================================================================================================
*                                     FILE VERSION CHECKS
==================================================================================================*/
/* Checks against Xbic_Ip.h */
#if (RM_XBIC_IP_PBCFG_VENDOR_ID_C != RM_XBIC_IP_VENDOR_ID)
    #error "Xbic_Ip_PBcfg.c and Xbic_Ip.h have different vendor ids"
#endif
#if ((RM_XBIC_IP_PBCFG_AR_RELEASE_MAJOR_VERSION_C    != RM_XBIC_IP_AR_RELEASE_MAJOR_VERSION) || \
     (RM_XBIC_IP_PBCFG_AR_RELEASE_MINOR_VERSION_C    != RM_XBIC_IP_AR_RELEASE_MINOR_VERSION) || \
     (RM_XBIC_IP_PBCFG_AR_RELEASE_REVISION_VERSION_C != RM_XBIC_IP_AR_RELEASE_REVISION_VERSION) \
    )
     #error "AUTOSAR Version Numbers of Xbic_Ip_PBcfg.c and Xbic_Ip.h are different"
#endif
#if ((RM_XBIC_IP_PBCFG_SW_MAJOR_VERSION_C != RM_XBIC_IP_SW_MAJOR_VERSION) || \
     (RM_XBIC_IP_PBCFG_SW_MINOR_VERSION_C != RM_XBIC_IP_SW_MINOR_VERSION) || \
     (RM_XBIC_IP_PBCFG_SW_PATCH_VERSION_C != RM_XBIC_IP_SW_PATCH_VERSION) \
    )
    #error "Software Version Numbers of Xbic_Ip_PBcfg.c and Xbic_Ip.h are different"
#endif

/*==================================================================================================
*                           LOCAL TYPEDEFS (STRUCTURES, UNIONS, ENUMS)
==================================================================================================*/

/*==================================================================================================
*                                          LOCAL MACROS
==================================================================================================*/

/*==================================================================================================
*                                         LOCAL CONSTANTS
==================================================================================================*/

/*==================================================================================================
*                                         LOCAL VARIABLES
==================================================================================================*/

/*==================================================================================================
*                                        GLOBAL CONSTANTS
==================================================================================================*/

/*==================================================================================================
*                                        GLOBAL VARIABLES
==================================================================================================*/
#define RM_START_SEC_CONFIG_DATA_UNSPECIFIED
#include "Rm_MemMap.h"

const Xbic_Ip_ConfigType Xbic_Config =
{   /*Value of MCR registers to enable(bit1)/disable(bit0) for Slave port EDC Error Detection (SEn) and Master Port For Feedback Integrity Check (MEn)*/
    {
        0xFFFF0000U, /* XBIC_0 */
        0xF0FB0000U, /* XBIC_1 */
        0xC0800000U, /* XBIC_2 */
        0xE0800000U, /* XBIC_3 */
        0xC0800000U, /* XBIC_4 */
        0xC0800000U  /* XBIC_5 */
    }
};

#define RM_STOP_SEC_CONFIG_DATA_UNSPECIFIED
#include "Rm_MemMap.h"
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


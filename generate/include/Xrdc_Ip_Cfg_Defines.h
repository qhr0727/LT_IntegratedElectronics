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

#ifndef XRDC_IP_CFG_DEFINES_H
#define XRDC_IP_CFG_DEFINES_H

/**
*   @file Xrdc_Ip_Cfg_Defines.h
*
*   @addtogroup XRDC_IP XRDC IPV Driver
*   @{
*/


#ifdef __cplusplus
extern "C"{
#endif

/*==================================================================================================
*                                         INCLUDE FILES
* 1) system and project includes
* 2) needed interfaces from external units
* 3) internal and external interfaces from this unit
==================================================================================================*/
/**
 * Include specific header file
 */
#include "Std_Types.h"
#include "S32K39_XRDC.h"

/*==================================================================================================
*                              SOURCE FILE VERSION INFORMATION
==================================================================================================*/
#define RM_XRDC_IP_CFG_DEFINES_VENDOR_ID                    43
#define RM_XRDC_IP_CFG_DEFINES_AR_RELEASE_MAJOR_VERSION     4
#define RM_XRDC_IP_CFG_DEFINES_AR_RELEASE_MINOR_VERSION     9
#define RM_XRDC_IP_CFG_DEFINES_AR_RELEASE_REVISION_VERSION  0
#define RM_XRDC_IP_CFG_DEFINES_SW_MAJOR_VERSION             7
#define RM_XRDC_IP_CFG_DEFINES_SW_MINOR_VERSION             0
#define RM_XRDC_IP_CFG_DEFINES_SW_PATCH_VERSION             1

/*==================================================================================================
*                                   FILE VERSION CHECKS
==================================================================================================*/
#ifndef DISABLE_MCAL_INTERMODULE_ASR_CHECK
/* Checks against Std_Types.h */
#if ((RM_XRDC_IP_CFG_DEFINES_AR_RELEASE_MAJOR_VERSION != STD_AR_RELEASE_MAJOR_VERSION) || \
    (RM_XRDC_IP_CFG_DEFINES_AR_RELEASE_MINOR_VERSION  != STD_AR_RELEASE_MINOR_VERSION))
    #error "AutoSar Version Numbers of Xrdc_Ip_Cfg_Defines.h and Std_Types.h are different"
#endif
#endif

/*==================================================================================================
*                                 GLOBAL VARIABLE DECLARATIONS
==================================================================================================*/

/*==================================================================================================
*                                             ENUMS
==================================================================================================*/


/*==================================================================================================
*                                           CONSTANTS
==================================================================================================*/

/*==================================================================================================
*                                       DEFINES AND MACROS
==================================================================================================*/
#define RM_IP_ENABLE_XRDC                           (STD_ON)

#define XRDC_IP_DEV_ERROR_DETECT                    (STD_OFF)

#define XRDC_IP_REGISTER_LOCK                       (STD_OFF)


#define XRDC_COUNT                                  (uint32)(1UL)

#define XRDC_NUMBER_OF_DOMAINID                     (uint32)(4UL)

#define XRDC_BASE_ADDRS                             {IP_XRDC_BASE}

#define XRDC_MOD_BASEADDR_ADDR32(instance)          (Xrdc_Ip_InstanceAddress[instance])

#define XRDC_CR_OFFSET                              (uint32)(0x0U)

#define XRDC_HWCFG0_OFFSET                          (uint32)(0xF0U)
#define XRDC_HWCFG1_OFFSET                          (uint32)(0xF4U)
#define XRDC_HWCFG2_OFFSET                          (uint32)(0xF8U)

#define XRDC_DERRLOC_OFFSET                         (uint32)(0x200U)

#define XRDC_DERR_W_OFFSET                          (uint32)(0x400U)

#define XRDC_PID_OFFSET                             (uint32)(0x700U)

#define XRDC_MDA_W_DFMT0_OFFSET                     (uint32)(0x800U)

#define XRDC_PDAC_W0_OFFSET                         (uint32)(0x1000U)

#define XRDC_PDAC_W1_OFFSET                         (uint32)(0x1004U)

#define XRDC_MRGD_OFFSET                            (uint32)(0x2000U)

#define XRDC_MAX_OF_ERROR_RECORDED                  (uint32)(20UL)

#define XRDC_MAX_OF_MRC_ERROR_RECORDED              ((uint32)16U)

/*==================================================================================================
*                                 STRUCTURES AND OTHER TYPEDEFS
==================================================================================================*/

/*==================================================================================================
*                                      FUNCTION PROTOTYPES
==================================================================================================*/


#ifdef __cplusplus
}
#endif

/** @} */

#endif /* XRDC_IP_CFG_DEFINES_H */



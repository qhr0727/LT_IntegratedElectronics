/*==================================================================================================
*   Project              : RTD AUTOSAR 4.9
*   Platform             : CORTEXM
*   Peripheral           : ADC_SAR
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
*   @file
*
*   @addtogroup sd_adc_ip Sd Adc IPL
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
#include "Sdadc_Ip_PBcfg.h"


/*==================================================================================================
*                              SOURCE FILE VERSION INFORMATION
==================================================================================================*/

#define SDADC_IP_VENDOR_ID_PBCFG_C                     43
#define SDADC_IP_AR_RELEASE_MAJOR_VERSION_PBCFG_C      4
#define SDADC_IP_AR_RELEASE_MINOR_VERSION_PBCFG_C      9
#define SDADC_IP_AR_RELEASE_REVISION_VERSION_PBCFG_C   0
#define SDADC_IP_SW_MAJOR_VERSION_PBCFG_C              7
#define SDADC_IP_SW_MINOR_VERSION_PBCFG_C              0
#define SDADC_IP_SW_PATCH_VERSION_PBCFG_C              1

/*==================================================================================================
*                                     FILE VERSION CHECKS
==================================================================================================*/
/* Check if SDADC_Ip_PBcfg.c file and SDADC_Ip_PBcfg.h file are of the same vendor */
#if (SDADC_IP_VENDOR_ID_PBCFG_C != SDADC_IP_VENDOR_ID_PBCFG)
    #error "SDADC_Ip_PBcfg.c and SDADC_Ip_PBcfg.h have different vendor ids"
#endif

/* Check if SDADC_Ip_PBcfg.c file and SDADC_Ip_PBcfg.h file are of the same Autosar version */
#if ((SDADC_IP_AR_RELEASE_MAJOR_VERSION_PBCFG_C != SDADC_IP_AR_RELEASE_MAJOR_VERSION_PBCFG) || \
     (SDADC_IP_AR_RELEASE_MINOR_VERSION_PBCFG_C != SDADC_IP_AR_RELEASE_MINOR_VERSION_PBCFG) || \
     (SDADC_IP_AR_RELEASE_REVISION_VERSION_PBCFG_C != SDADC_IP_AR_RELEASE_REVISION_VERSION_PBCFG) \
    )
    #error "AutoSar Version Numbers of SDADC_Ip_PBcfg.c and SDADC_Ip_PBcfg.h are different"
#endif

/* Check if SDADC_Ip_PBcfg.c file and SDADC_Ip_PBcfg.h file are of the same Software version */
#if ((SDADC_IP_SW_MAJOR_VERSION_PBCFG_C != SDADC_IP_SW_MAJOR_VERSION_PBCFG) || \
     (SDADC_IP_SW_MINOR_VERSION_PBCFG_C != SDADC_IP_SW_MINOR_VERSION_PBCFG) || \
     (SDADC_IP_SW_PATCH_VERSION_PBCFG_C != SDADC_IP_SW_PATCH_VERSION_PBCFG) \
    )
  #error "Software Version Numbers of SDADC_Ip_PBcfg.c and SDADC_Ip_PBcfg.h are different"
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

#define ADC_START_SEC_CONFIG_DATA_UNSPECIFIED
#include "Adc_MemMap.h"
/**
* @brief    SDADC Ip List of Channels Configuration for Logical ID 0 corresponding to the SDADC_0 configuration variant  
*/
static const Sdadc_Ip_ChannelType SdadcIpChansConfig_0[1] =
{
    SDADC_IP_CHAN_AN0_AN1,    /* ChanIndex */
};



/**
* @brief    SD ADC Ip Config for Logical ID 0 corresponding to the SDADC_0 configuration variant  
*/
const Sdadc_Ip_ConfigType SdadcIpConfig_0 =
{
    SDADC_IP_INPUT_GAIN_1,  /* InputGain */
    SDADC_IP_DECIMATION_RATE_1280,  /* DecimaRate */
    255U,  /* OutputSetDelay */
    SDADC_IP_RESOLUTION_16,  /* Resolution */

    16U,  /* CalibSkipped */
    16U,  /* CalibAverage */

    SDADC_IP_TRIGGER_DISABLE,  /* TrigSelect - Not used by HLD */
    SDADC_IP_TRIGGER_FALLING_EDGE,  /* TrigEdge - Not used by HLD */

    1U,  /* NumChannels */
    SdadcIpChansConfig_0,  /* ChannelConfigsPtr */

    (boolean)FALSE,  /* WrapAroundEnable - Not used by HLD*/
    0U,  /* Wraparound - Not used by HLD */

    (boolean)TRUE,  /* FifoEnable - Always enabled for HLD usage*/
    (boolean)FALSE,  /* FifoOverwrite */
    7U,  /* FifoThreshold */

    (boolean)FALSE,  /* WdgEnable */
    0U,  /* WdgUpperThreshold */
    0U,  /* WdgLowerThreshold */

    (boolean)FALSE,  /* StopInDebug - Not used by HLD */

#if (SDADC_IP_DSPSS_ENABLED == STD_ON)
    NULL_PTR,  /* DspssConfig */
#endif

    /* Notifications */
    NULL_PTR,  /* FifoFullNotification */
    NULL_PTR,  /* FifoOverrunNotification - Not used by HLD*/
    NULL_PTR  /* WdgCrossOverNotification */
};



#define ADC_STOP_SEC_CONFIG_DATA_UNSPECIFIED
#include "Adc_MemMap.h"


/*==================================================================================================
*                                      LOCAL VARIABLES
==================================================================================================*/

/*==================================================================================================
*                                      GLOBAL CONSTANTS
==================================================================================================*/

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


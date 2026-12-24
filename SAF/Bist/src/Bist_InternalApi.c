/**
*   @file    Bist_InternalApi.c
*   @version 1.0.6
*
*   @brief   S32_SPD Bist - API source.
*   @details This file implements Bist API.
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
#include "SafetyBase_Cfg.h"
#include "Bist_InternalApi.h"
#include "SafetyBase.h"
#include "Bist_Reg_Common.h"

/*==================================================================================================
*                              SOURCE FILE VERSION INFORMATION
==================================================================================================*/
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
    #error "Software Version Numbers of Bist_InternalApi.c and S32_SPD version are different"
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


/*==================================================================================================
*                                      GLOBAL VARIABLES
==================================================================================================*/


/*==================================================================================================
*                                   LOCAL FUNCTION PROTOTYPES
==================================================================================================*/


/*==================================================================================================
*                                       LOCAL FUNCTIONS
==================================================================================================*/
#define BIST_START_SEC_CODE
#include "Bist_MemMap.h"

/*==================================================================================================
*                                       GLOBAL FUNCTIONS
==================================================================================================*/
/**
* @brief          This function validates status of the BIST HW.
* @details        This function returns information about the availability of the BIST HW.
*
* @return         There are 2 possible return values.
*
* @retval E_OK        When the BIST HW is available.
* @retval E_NOT_OK    When the BIST HW is busy.
*
*/
Std_ReturnType Bist_ValidateHwStatus(void)
{
    Std_ReturnType RetVal = (Std_ReturnType)E_NOT_OK;

    /* Fault injection testing point */
    SBASE_FAULT_INJECTION_POINT( BIST_FIP_VALIDATEHW_0 );
    if(((SAFETYBASE_REG_READ32(BIST_STCU_RUNSW_REG)) & BIST_STCU_RUNSW_RUN_BIT) == BIST_STCU_RUNSW_RUN_BIT)
    {
        RetVal = (Std_ReturnType)E_NOT_OK;
    }
    else
    {
        RetVal = (Std_ReturnType)E_OK;
    }
    return RetVal;
}

/**
* @brief          This function unlocks the STCU2 IP.
* @details        This function allows to configure STCU2 HW to schedule the BISTs execution.
*
* @return         There are 2 possible return values.
*
* @retval E_OK        STCU2 is unlocked.
* @retval E_NOT_OK    STCU2 is not unlocked.
*
*/
Std_ReturnType Bist_StcuUnlock(void)
{
    Std_ReturnType RetVal = (Std_ReturnType)E_NOT_OK;

    SAFETYBASE_REG_WRITE32(BIST_STCU_SKC_REG, BIST_STCU_SEC_KEY1);
    SAFETYBASE_REG_WRITE32(BIST_STCU_SKC_REG, BIST_STCU_SEC_KEY2);

    /* Fault injection testing point */
    SBASE_FAULT_INJECTION_POINT( BIST_FIP_STCUUNLOCK_0 );
    if(((SAFETYBASE_REG_READ32(BIST_STCU_CFG_REG)) & BIST_STCU_CFG_WRP_BIT) == BIST_STCU_CFG_WRP_BIT)
    {
        RetVal = (Std_ReturnType)E_NOT_OK;
    }
    else
    {
        RetVal = (Std_ReturnType)E_OK;
    }
    return RetVal;
}

/**
* @brief          This function returns BIST PTR value.
* @details        This function returns value that can be written into the PTR field in the M/LBIST configuration register.
*
* @param[out]     channel   specify the BIST channel to be executed.
*
* @retval         Bist_ControlType      Value for the PTR bitfield.
*
*/
Bist_ControlType Bist_GetPtrVal(Bist_ChannelType channel)
{
    Bist_ControlType PtrVal = channel;
#if !((1 == SAFETY_BASE_S32K310) || (1 == SAFETY_BASE_S32K311) || (1 == SAFETY_BASE_S32K312))

    /* Fault injection testing point */
    SBASE_FAULT_INJECTION_POINT( BIST_FIP_GETPTRVAL_0 );

    if(channel >= BIST_MAX_NUM_LBIST)
    {
#endif /*  #if !((1 == SAFETY_BASE_S32K310) || (1 == SAFETY_BASE_S32K311) || (1 == SAFETY_BASE_S32K312)) */
        PtrVal = (PtrVal - BIST_MAX_NUM_LBIST) + BIST_MBIST_PTR_OFFSET;
#if !((1 == SAFETY_BASE_S32K310) || (1 == SAFETY_BASE_S32K311) || (1 == SAFETY_BASE_S32K312))
    }
#endif /*  #if !((1 == SAFETY_BASE_S32K310) || (1 == SAFETY_BASE_S32K311) || (1 == SAFETY_BASE_S32K312)) */
    return (Bist_ControlType) (PtrVal << BIST_PTR_OFFSET);
}

#define BIST_STOP_SEC_CODE
#include "Bist_MemMap.h"

#ifdef __cplusplus
}
#endif

/** @} */

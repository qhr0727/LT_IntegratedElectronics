/**
*   @file    Bist.c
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
*   Copyright 2017-2025 NXP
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
#include "SafetyBase_Cfg.h"
#include "Bist.h"
#include "Bist_General_Ext.h"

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
    #error "Software Version Numbers of Bist.c and S32_SPD version are different"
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
#define BIST_START_SEC_CODE
#include "Bist_MemMap.h"
/*==================================================================================================
*                                       LOCAL FUNCTIONS
==================================================================================================*/
/*==================================================================================================
*                                       GLOBAL FUNCTIONS
==================================================================================================*/
/**
* @brief          This function starts the Online Self-Test.
* @details        This function initializes all relevant BIST HW registers with parameters provided
*                 in the given configuration set and starts the on-line self-testing procedure.
*
* @param[in]      BistTest      Enum defining the configuration set to be run.
*
* @return         There are 2 possible return values.
* @retval E_OK          The command has been accepted.
* @retval E_NOT_OK      The command has not been accepted (e.g. because of busy BIST HW).
*
* @api            The object is an API and must be documented in the user manual.
*
* @implements     Bist_Run_activity
*
*/
Std_ReturnType Bist_Run(Bist_TestType BistTest)
{
    Std_ReturnType RetVal;
    RetVal = Bist_Specific_Run(BistTest);
    return (Std_ReturnType)RetVal;
}

/**
* @brief          This function returns the status of BIST execution.
*
* @return         There are 5 possible return values:
* @retval BIST_BUSY             BIST HW is running.
* @retval BIST_ERROR            Internal BIST error.
* @retval BIST_FAILED           At least one LBIST or MBIST failed in a previous BIST run.
*                               Failures in memories are reported regardless of whether
*                               they are correctable or not.
* @retval BIST_NORUN            BIST execution was interrupted,
*                               no data are available in the status register.
* @retval BIST_INTEGRITY_FAIL   BIST execution was not properly finished,
*                               some of the configured BIST was not or
*                               unexpected BIST was run.
* @retval BIST_OK               Otherwise.
*
*
* @api            The object is an API and must be documented in the user manual.
*
* @implements     Bist_GetExecStatus_activity
*
*/
Bist_StatusType Bist_GetExecStatus(Bist_TestType BistTest)
{
    Bist_StatusType RetVal = Bist_Specific_GetExecStatus(BistTest);
    return RetVal;
}

/**
* @brief          This function returns the raw content of the error status register.
*
* @return         Raw content of the error status register.
*
* @api            The object is an API and must be documented in the user manual.
*
* @implements     Bist_GetRawErrorStatus_activity
*
*/
uint32 Bist_GetRawErrorStatus(void)
{
    uint32 RetVal = Bist_Specific_GetRawErrorStatus();
    return RetVal;
}

/**
* @brief          This function retrieves failed BISTs.
* @details        This function fills the bit arrays LBistList and MBistList with the
*                 LBISTs and MBISTs failed in a previous BIST run, respectively. The
*                 meaning of the bit values is following:
*                       0 - completed successfully (or not executed).
*                       1 - execution failed. Failures in memories are reported regardless
*                           of whether they are correctable or not. The list of the MBISTs
*                           with non-correctable fault(s) can be provided by \ref Bist_RunMemDiagnosis.
*
* @param[out]     LBistList   Already allocated bit array to be filled with the status
*                             of LBISTs execution; n-th bit determines the status of LBISTn.
* @param[out]     MBistList   Already allocated bit array to be filled with the status
*                             of MBISTs execution; n-th bit determines the status of MBISTn.
*
* @return         There are 2 possible return values.
*
* @retval E_OK        Complete list was provided.
* @retval E_NOT_OK    Complete list was not provided (e.g. because of busy BIST HW
*                     or internal error).
*
* @api            The object is an API and must be documented in the user manual.
*
* @implements     Bist_GetFailLists_activity
*
*/
Std_ReturnType Bist_GetFailLists(Bist_LBistListType LBistList, Bist_MBistListType MBistList)
{
    Std_ReturnType RetVal = Bist_Specific_GetFailLists(LBistList, MBistList);
    return (Std_ReturnType)RetVal;
}

/**
* @brief          This function retrieves failed BISTs per coresponding Reset Domains.
* @details        This function fills the bit arrays Bist_LBistRDList and Bist_MBistRDList with the
*                 Reset Domain signatures failed in a previous BIST run, respectively. The
*                 meaning of the bit values is following:
*                       0 - completed successfully (or not executed).
*                       1 - execution failed. Failures in memories are reported regardless
*                           of whether they are correctable or not.
*
* @param[out]     Bist_LBistRDList  Already allocated bit array to be filled with the status
*                                   of LBISTs execution; n-th bit determines the status of LBIST RDn.
* @param[out]     Bist_MBistRDList  Already allocated bit array to be filled with the status
*                                   of MBISTs execution; n-th bit determines the status of MBIST RDn.
*
* @return         There are 2 possible return values.
*
* @retval E_OK        Complete list was provided.
* @retval E_NOT_OK    Complete list was not provided (e.g. because of busy BIST HW
*                     or internal error).
*
* @api            The object is an API and must be documented in the user manual.
*
* @implements     Bist_GetFailRDs_activity
*
*/
Std_ReturnType Bist_GetFailRDs (Bist_LBistRDListType *Bist_LBistRDList, Bist_MBistRDListType *Bist_MBistRDList)
{
    Std_ReturnType RetVal = Bist_Specific_GetFailRDs (Bist_LBistRDList, Bist_MBistRDList);
    return (Std_ReturnType)RetVal;
}



#define BIST_STOP_SEC_CODE
#include "Bist_MemMap.h"

#ifdef __cplusplus
}
#endif

/** @} */

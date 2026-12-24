/**
*   @file    Bist_General_S32K3XX.c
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
#include "S32_SAF_Version.h"
#include "Bist_General_Ext.h"
#include "Bist_Reg_Common.h"
#include "Bist_SpecificCfg_S32K3XX.h"
#include "Bist_SpecificTables_S32K3XX.h"
#include "Bist_Cfg.h"
#include "Bist_InternalApi.h"
#include "SafetyBase_StdRegMacros.h"
#include "SafetyBase.h"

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
    #error "Software Version Numbers of Bist_General_S32K3XX.c and S32_SPD version are different"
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

static Std_ReturnType Bist_HasBistRun(void);
static Std_ReturnType Bist_IntegrityTest(Bist_TestType BistTest);
static Std_ReturnType Bist_SelfTestTrigger(void);

/*==================================================================================================
*                                       LOCAL FUNCTIONS
==================================================================================================*/
/**
* @brief          This function returns information if any BIST run or not.
*
* @return         There are 2 possible return values:
*
* @retval E_OK      BIST execution was not interrupted.
* @retval E_NOT_OK  No BIST data are available.
*
*/
static Std_ReturnType Bist_HasBistRun(void)
{
    Std_ReturnType retVal = E_NOT_OK;

#if !((1 == SAFETY_BASE_S32K310) || (1 == SAFETY_BASE_S32K311) || (1 == SAFETY_BASE_S32K312))
    if(SAFETYBASE_REG_READ32(BIST_STCU_LB_END_REG(0U)) != (uint32)0UL)
    {
        retVal = E_OK;
    }
#endif /* #if !((1 == SAFETY_BASE_S32K310) || (1 == SAFETY_BASE_S32K311) || (1 == SAFETY_BASE_S32K312)) */

    if(SAFETYBASE_REG_READ32(BIST_STCU_MB_END_REG(0U)) != (uint32)0UL)
    {
        retVal = E_OK;
    }

    return retVal;
}

/**
* @brief          This function run the integrity test.
*
* @return         There are 2 possible return values:
*
* @retval E_OK      BIST execution was done properly.
* @retval E_NOT_OK  BIST HW was not properly configured.
*
*/
static Std_ReturnType Bist_IntegrityTest(Bist_TestType BistTest)
{
    Std_ReturnType retVal = E_OK;
    Bist_ControlType MbistEnd;
#if !((1 == SAFETY_BASE_S32K310) || (1 == SAFETY_BASE_S32K311) || (1 == SAFETY_BASE_S32K312))
    Bist_ControlType LbistEnd;
    LbistEnd = SAFETYBASE_REG_READ32(BIST_STCU_LB_END_REG(0U));
    /* Fault injection testing point */
    SBASE_FAULT_INJECTION_POINT( BIST_FIP_INTTEST_0 );
    if(BIST_SAFETYBOOT_CFG == BistTest)
    {
        if((Bist_SafetyBootLbistMasks[0U] & LbistEnd) != Bist_SafetyBootLbistMasks[0U])
        {
            retVal = E_NOT_OK;
        }
    }
    if(BIST_DIAGNOSTIC_CFG == BistTest)
    {
        if((Bist_DiagnosticLbistMasks[0U] & LbistEnd) != Bist_DiagnosticLbistMasks[0U])
        {
            retVal = E_NOT_OK;
        }
    }
#endif /* !((1 == SAFETY_BASE_S32K310) || (1 == SAFETY_BASE_S32K311) || (1 == SAFETY_BASE_S32K312)) */

    MbistEnd = SAFETYBASE_REG_READ32(BIST_STCU_MB_END_REG(0U));
    /* Fault injection testing point */
    SBASE_FAULT_INJECTION_POINT( BIST_FIP_INTTEST_1 );
    if(BIST_SAFETYBOOT_CFG == BistTest)
    {
        if((Bist_SafetyBootMbistMasks[0U] & MbistEnd) != Bist_SafetyBootMbistMasks[0U])
        {
            retVal = E_NOT_OK;
        }
    }
    if(BIST_DIAGNOSTIC_CFG == BistTest)
    {
        if((Bist_DiagnosticMbistMasks[0U] & MbistEnd) != Bist_DiagnosticMbistMasks[0U])
        {
            retVal = E_NOT_OK;
        }
    }

    return retVal;
}

static Std_ReturnType Bist_SelfTestTrigger(void)
{
    Std_ReturnType status = E_OK;

    status = Bist_StcuUnlock();
#ifdef BIST_EOUT_CTRL_EN
    SAFETYBASE_REG_WRITE32(BIST_DCMRWD2_EOUT_REG, BIST_EOUT_CTRL_MASK);
#endif /* BIST_EOUT_CTRL_EN */
    if ((Std_ReturnType)E_OK == status)
    {
        /* Fault injection testing point */
        SBASE_FAULT_INJECTION_POINT( BIST_FIP_SELFTESTTRIGGER_0 );

        SAFETYBASE_REG_WRITE32(BIST_MC_RGM_ERCTRL_REG, BIST_MC_RGM_EASSERT_MASK);
        /* Start L/MBIST execution */
        SAFETYBASE_REG_WRITE32(BIST_STCU_RUNSW_REG, BIST_STCU_RUNSW_RUN_BIT);

        /* Fault injection testing point */
        SBASE_FAULT_INJECTION_POINT( BIST_FIP_SELFTESTTRIGGER_1 );
    }

    return status;
}
/*==================================================================================================
*                                       GLOBAL FUNCTIONS
==================================================================================================*/

/**
* @brief          This function starts the Online Self-Test.
* @details        This function initializes all relevant HW registers with parameters provided in
*                 the given configuration set and starts the on-line self-testing procedure.
*
* @param[in]      ConfigPtr      Pointer to the configuration set.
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
Std_ReturnType Bist_Specific_Run(Bist_TestType BistTest)
{
    Std_ReturnType status = Bist_StcuUnlock();
    const Bist_ConfigType * currentCfg;
    Bist_ChannelType BistChannelNum = 0U;
    Bist_ChannelType i;
    Bist_ChannelType CurentBistChannel = 0U;
    Bist_ControlType BistCtrl = 0UL;

    currentCfg = &bistCfg;
    if((BIST_SAFETYBOOT_CFG == BistTest) && ((Std_ReturnType)E_OK == status))
    {
        status = E_OK;
        SAFETYBASE_REG_WRITE32(BIST_STCU_WDG_REG, (BIST_STCU_SAF_WDG_VAL));
    }
    else if((BIST_DIAGNOSTIC_CFG == BistTest) && ((Std_ReturnType)E_OK == status))
    {
        currentCfg = &bistDiagCfg;
        status = E_OK;
        SAFETYBASE_REG_WRITE32(BIST_STCU_WDG_REG, (BIST_STCU_DIAG_WDG_VAL));
    }
    else
    {
        status = E_NOT_OK;
    }

    if((Std_ReturnType)E_OK == status)
    {
        status |= Bist_ValidateHwStatus();

        /* STCU2 Channel Configuration */
        BistChannelNum = currentCfg -> bistNumChannels;
        /* ALGOSEL and BSTART config */
        SAFETYBASE_REG_WRITE32(BIST_STCU_ALGOSEL, BIST_ALGOSEL_VAL);
        SAFETYBASE_REG_WRITE32(BIST_STCU_BSTART, BIST_BSTART_VAL);
        /* General STCU2 Configuration */
        BistCtrl = Bist_GetPtrVal((*(currentCfg->pBistChannelList))[0].BistNb);
#if !((1 == SAFETY_BASE_S32K310) || (1 == SAFETY_BASE_S32K311) || (1 == SAFETY_BASE_S32K312))
        BistCtrl |= BIST_STCU_LB_DELAY_VAL;
#endif /* #if !((1 == SAFETY_BASE_S32K310) || (1 == SAFETY_BASE_S32K311) || (1 == SAFETY_BASE_S32K312)) */
        SAFETYBASE_REG_WRITE32(BIST_STCU_CFG_REG, BistCtrl);
    }
    for( i = 0U; (i < BistChannelNum) && ((Std_ReturnType)E_OK == status); i++ )
    {
        CurentBistChannel = (*(currentCfg->pBistChannelList))[i].BistNb;
#if !((1 == SAFETY_BASE_S32K310) || (1 == SAFETY_BASE_S32K311) || (1 == SAFETY_BASE_S32K312))
        if(CurentBistChannel < BIST_MAX_NUM_LBIST)
        {
            /* LBIST Configuration */
            BistCtrl = (*(currentCfg->pBistChannelList))[i].Control;
            SAFETYBASE_REG_WRITE32(BIST_STCU_LB_CTRL_REG(CurentBistChannel), BistCtrl);
            SAFETYBASE_REG_WRITE32(BIST_STCU_LB_PCS_REG(CurentBistChannel), Bist_PCStop_LUT[CurentBistChannel]);
            SAFETYBASE_REG_WRITE32(BIST_STCU_LB_MICREL_REG(CurentBistChannel), Bist_MISR_LUT[CurentBistChannel].Bist_MisrLow);
            SAFETYBASE_REG_WRITE32(BIST_STCU_LB_MICREH_REG(CurentBistChannel), Bist_MISR_LUT[CurentBistChannel].Bist_MisrHigh);
            SAFETYBASE_REG_WRITE32(BIST_ST_GPR_REG0, BIST_PCS_DISABLE_MACRO);
#ifdef BIST_LBUFM0
            SAFETYBASE_REG_WRITE32(BIST_STCU_LBUFM0_ADD, BIST_LBUFM0);
#endif
        }
        else
        {
#endif /* #if !((1 == SAFETY_BASE_S32K310) || (1 == SAFETY_BASE_S32K311) || (1 == SAFETY_BASE_S32K312)) */
            /* MBIST Configuration */
            CurentBistChannel = CurentBistChannel - BIST_MAX_NUM_LBIST;
            BistCtrl = (*(currentCfg->pBistChannelList))[i].Control;
            SAFETYBASE_REG_WRITE32(BIST_STCU_MB_CTRL_REG(CurentBistChannel), BistCtrl);
#if !((1 == SAFETY_BASE_S32K310) || (1 == SAFETY_BASE_S32K311) || (1 == SAFETY_BASE_S32K312))
#ifdef BIST_MBUFM0
            SAFETYBASE_REG_WRITE32(BIST_STCU_MBUFM0_ADD, BIST_MBUFM0);
#endif
        }
#endif /* #if !((1 == SAFETY_BASE_S32K310) || (1 == SAFETY_BASE_S32K311) || (1 == SAFETY_BASE_S32K312)) */
    }
    if ((Std_ReturnType)E_OK == status)
    {
        status |= Bist_SelfTestTrigger();
    }

    return (Std_ReturnType)status;
}

/**
* @brief          This function returns the status of BIST execution.
*
* @return         There are 4 possible return values:
* @retval BIST_BUSY     BIST HW is running.
* @retval BIST_ERROR    Internal BIST error.
* @retval BIST_FAILED   At least one LBIST or MBIST failed in a previous BIST run.
*                       Failures in memories are reported regardless of whether
*                       they are correctable or not.
* @retval BIST_OK       Otherwise.
*
*
* @api            The object is an API and must be documented in the user manual.
*
* @implements     Bist_GetExecStatus_activity
*
*/
Bist_StatusType Bist_Specific_GetExecStatus(Bist_TestType BistTest)
{
    Bist_StatusType status = BIST_OK;
    Std_ReturnType BistIntegrity = Bist_IntegrityTest(BistTest);
    Std_ReturnType BistEndFlag = Bist_HasBistRun();
    uint32 ReadRunSw = SAFETYBASE_REG_READ32(BIST_STCU_RUNSW_REG);
    uint32 ReadErrStat = SAFETYBASE_REG_READ32(BIST_STCU_ERR_STAT);

    /* Fault injection testing point */
    SBASE_FAULT_INJECTION_POINT( BIST_FIP_GETEXECTSTATUS_0 );
    if((ReadRunSw & BIST_STCU_RUNSW_RUN_BIT) != BIST_STCU_RUNSW_RUN_BIT)
    {
        if(((ReadErrStat & BIST_STCU_INT_ERR_MASK) > 0UL ) || (BistTest > BIST_DIAGNOSTIC_CFG))
        {
            status = BIST_ERROR;
        }
        else
        {
            if((ReadErrStat & BIST_STCU_BIST_FAIL_MASK) > 0UL)
            {
                status = BIST_FAILED;
            }
            if((Std_ReturnType)E_NOT_OK == BistEndFlag)
            {
                status = BIST_NORUN;
            }
            if(((Std_ReturnType)E_NOT_OK == BistIntegrity) && ((Std_ReturnType)E_OK == BistEndFlag))
            {
                status = BIST_INTEGRITY_FAIL;
            }
        }
    }
    else
    {
        status = BIST_BUSY;
    }

    return status;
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
uint32 Bist_Specific_GetRawErrorStatus(void)
{
    uint32 status = 0x0UL;
    uint32 ReadRunSw = SAFETYBASE_REG_READ32(BIST_STCU_RUNSW_REG);

    /* Fault injection testing point */
    SBASE_FAULT_INJECTION_POINT( BIST_FIP_GETRAWTSTATUS_0 );
    if((ReadRunSw & BIST_STCU_RUNSW_RUN_BIT) != BIST_STCU_RUNSW_RUN_BIT)
    {
        status = SAFETYBASE_REG_READ32(BIST_STCU_ERR_STAT);
    }
    else
    {
        status = (uint32)BIST_EXECUTION_RUNNING;
    }

    return status;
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
Std_ReturnType Bist_Specific_GetFailLists(Bist_LBistListType LBistList, Bist_MBistListType MBistList)
{
    Bist_ControlType BistStatus;
    Bist_ControlType BistEnd;
    Std_ReturnType status = Bist_ValidateHwStatus();

    status |= Bist_HasBistRun();

    if((Std_ReturnType)E_OK == status)
    {
#if ((1 == SAFETY_BASE_S32K310) || (1 == SAFETY_BASE_S32K311) || (1 == SAFETY_BASE_S32K312))
        LBistList[0U] = 0;
#else
        BistStatus = ~(SAFETYBASE_REG_READ32(BIST_STCU_LB_STAT_REG(0U)));
        BistEnd = SAFETYBASE_REG_READ32(BIST_STCU_LB_END_REG(0U));

        LBistList[0U] = (BistStatus & BistEnd);

#endif /* #if ((1 == SAFETY_BASE_S32K310) || (1 == SAFETY_BASE_S32K311) || (1 == SAFETY_BASE_S32K312)) */
        BistStatus = ~(SAFETYBASE_REG_READ32(BIST_STCU_MB_STAT_REG(0U)));
        BistEnd = SAFETYBASE_REG_READ32(BIST_STCU_MB_END_REG(0U));

        MBistList[0U] = (BistStatus & BistEnd);

    }

    return status;
}

Std_ReturnType Bist_Specific_GetFailRDs (Bist_LBistRDListType *Bist_LBistRDList, Bist_MBistRDListType *Bist_MBistRDList)
{
    Bist_LBistListType LBISTsList;
    Bist_MBistListType MBISTsList;
    Std_ReturnType status = Bist_Specific_GetFailLists(LBISTsList, MBISTsList);

    if((Std_ReturnType)E_OK == status)
    {
        if((LBISTsList[0U] & Bist_DiagnosticLbistMasks[0U]) > 0UL)
        {
            *Bist_LBistRDList = BIST_RD_FAILED;
        }

        if((MBISTsList[0U] & Bist_DiagnosticMbistMasks[0U]) > 0UL)
        {
            *Bist_MBistRDList = BIST_RD_FAILED;
        }
    }

    return status;
}

#define BIST_STOP_SEC_CODE
#include "Bist_MemMap.h"

#ifdef __cplusplus
}
#endif

/** @} */

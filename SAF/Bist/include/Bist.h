/**
*   @file    Bist.h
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
*   Copyright 2017-2025 NXP
*   NXP Confidential and Proprietary. This software is owned or controlled by NXP and may only be used strictly
*   in accordance with the applicable license terms. By expressly accepting
*   such terms or by downloading, installing, activating and/or otherwise using
*   the software, you are agreeing that you have read, and that you agree to
*   comply with and are bound by, such license terms. If you do not agree to
*   be bound by the applicable license terms, then you may not retain,
*   install, activate or otherwise use the software.
==================================================================================================*/

#ifndef BIST_H
#define BIST_H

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
#include "Std_Types.h"
#include "Bist_Types.h"
#include "Bist_Cfg.h"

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
    #error "Software Version Numbers of Bist.h and S32_SPD version are different"
#endif

/*==================================================================================================
*                                          CONSTANTS
==================================================================================================*/


/*==================================================================================================
*                                      DEFINES AND MACROS
==================================================================================================*/
/**
* @brief     Access macro for querying collected fault status.
* @details   This macro provides access to the individual fault status from the
*            collection filled by a call to the Bist_GetFailLists() function.
* @param[in] pList Collected fault status field.
* @param[in] nFault Fault ID to be queried.
* @return    logical
* @retval       ==0  The given fault is not asserted or the ID is not valid.
* @retval       !=0  The given fault is asserted.
* @api
*/
/**
* @implements     BIST_LBIST_FAULT_PENDING_Activity
*
*/
#define BIST_LBIST_FAULT_PENDING( pList, nFault )                                                   \
    ( ((nFault) < (BIST_MAX_NUM_LBIST))      ?                                                      \
            ((pList[nFault / 32U]) &                                                      \
            (1UL << ((nFault) % (32U)))                                                   \
            )    /* nFault in range */ :                                                            \
            0UL /* invalid nFault */                                                                \
    )

/**
* @brief     Access macro for querying collected fault status.
* @details   This macro provides access to the individual fault status from the
*            collection filled by a call to the Bist_GetFailLists() function.
* @param[in] pList Collected fault status field.
* @param[in] nFault Fault ID to be queried.
* @return    logical
* @retval       ==0  The given fault is not asserted or the ID is not valid.
* @retval       !=0  The given fault is asserted.
* @api
*/
/**
* @implements     BIST_MBIST_FAULT_PENDING_Activity
*
*/
#define BIST_MBIST_FAULT_PENDING( pList, nFault )                                                   \
   (((nFault) < (BIST_MAX_NUM_MBIST))      ?                                                        \
            ((pList[(nFault) / (32U)]) &                                                  \
            (1UL << ((nFault) % (32U)))                                                   \
            )    /* nFault in range */ :                                                            \
            0UL /* invalid nFault */                                                                \
    )
/*==================================================================================================
*                                             ENUMS
==================================================================================================*/


/*==================================================================================================
*                                STRUCTURES AND OTHER TYPEDEFS
==================================================================================================*/
/**
* @brief          Bit array to define set of LBISTs.
*
*/
typedef uint32 Bist_LBistListType[BIST_LBIST_LIST_SIZE];

/**
* @brief          Bit array to define set of MBISTs.
*
*/
typedef uint32 Bist_MBistListType[BIST_MBIST_LIST_SIZE];

/**
* @brief          Bit array to define LBIST per reset Domains.
*
*/
typedef uint8 Bist_LBistRDListType;

/**
* @brief          Bit array to define MBIST per reset Domains.
*
*/
typedef uint8 Bist_MBistRDListType;

/*==================================================================================================
*                                GLOBAL VARIABLE DECLARATIONS
==================================================================================================*/


/*==================================================================================================
*                                    FUNCTION PROTOTYPES
==================================================================================================*/

#define BIST_START_SEC_CODE
#include "Bist_MemMap.h"

Std_ReturnType Bist_Run(Bist_TestType BistTest);
Bist_StatusType Bist_GetExecStatus(Bist_TestType BistTest);
uint32 Bist_GetRawErrorStatus(void);
Std_ReturnType Bist_GetFailLists(Bist_LBistListType LBistList, Bist_MBistListType MBistList);
Std_ReturnType Bist_GetFailRDs (Bist_LBistRDListType *Bist_LBistRDList, Bist_MBistRDListType *Bist_MBistRDList);


#define BIST_STOP_SEC_CODE
#include "Bist_MemMap.h"

#ifdef __cplusplus
}
#endif

#endif /*BIST_H*/

/** @} */

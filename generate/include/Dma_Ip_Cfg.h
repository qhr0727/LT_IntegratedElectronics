/*==================================================================================================
*   Project              : RTD AUTOSAR 4.9
*   Platform             : CORTEXM
*   Peripheral           : DMA,CACHE,TRGMUX,LCU,EMIOS,FLEXIO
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
*
*   NXP Confidential and Proprietary. This software is owned or controlled by NXP and may only be 
*   used strictly in accordance with the applicable license terms. By expressly 
*   accepting such terms or by downloading, installing, activating and/or otherwise 
*   using the software, you are agreeing that you have read, and that you agree to 
*   comply with and are bound by, such license terms. If you do not agree to be 
*   bound by the applicable license terms, then you may not retain, install,
*   activate or otherwise use the software.
==================================================================================================*/

#ifndef DMA_IP_CFG_H_
#define DMA_IP_CFG_H_

#ifdef __cplusplus
extern "C"
{
#endif

/*==================================================================================================
                                         INCLUDE FILES
 1) system and project includes
 2) needed interfaces from external units
 3) internal and external interfaces from this unit
==================================================================================================*/
#include "Dma_Ip_Types.h"
#include "Dma_Ip_Sa_PBcfg.h"

/*==================================================================================================
                               SOURCE FILE VERSION INFORMATION
==================================================================================================*/
#define DMA_IP_CFG_VENDOR_ID                       43
#define DMA_IP_CFG_AR_RELEASE_MAJOR_VERSION        4
#define DMA_IP_CFG_AR_RELEASE_MINOR_VERSION        9
#define DMA_IP_CFG_AR_RELEASE_REVISION_VERSION     0
#define DMA_IP_CFG_SW_MAJOR_VERSION                7
#define DMA_IP_CFG_SW_MINOR_VERSION                0
#define DMA_IP_CFG_SW_PATCH_VERSION                1

/*==================================================================================================
                                      FILE VERSION CHECKS
==================================================================================================*/
/* Check if header file and Dma_Ip_Types.h file are of the same vendor */
#if (DMA_IP_CFG_VENDOR_ID != DMA_IP_TYPES_VENDOR_ID)
    #error "Dma_Ip_Cfg.h and Dma_Ip_Types.h have different vendor ids"
#endif

/* Check if header file and Dma_Ip_Types.h file are of the same Autosar version */
#if ((DMA_IP_CFG_AR_RELEASE_MAJOR_VERSION != DMA_IP_TYPES_AR_RELEASE_MAJOR_VERSION) || \
     (DMA_IP_CFG_AR_RELEASE_MINOR_VERSION != DMA_IP_TYPES_AR_RELEASE_MINOR_VERSION) || \
     (DMA_IP_CFG_AR_RELEASE_REVISION_VERSION != DMA_IP_TYPES_AR_RELEASE_REVISION_VERSION) \
    )
    #error "AutoSar Version Numbers of Dma_Ip_Cfg.h and Dma_Ip_Types.h are different"
#endif

/* Check if header file and Dma_Ip_Types.h file are of the same Software version */
#if ((DMA_IP_CFG_SW_MAJOR_VERSION != DMA_IP_TYPES_SW_MAJOR_VERSION) || \
     (DMA_IP_CFG_SW_MINOR_VERSION != DMA_IP_TYPES_SW_MINOR_VERSION) || \
     (DMA_IP_CFG_SW_PATCH_VERSION != DMA_IP_TYPES_SW_PATCH_VERSION) \
    )
    #error "Software Version Numbers of Dma_Ip_Cfg.h and Dma_Ip_Types.h are different"
#endif

/* Check if header file and Dma_Ip_Sa_PBcfg.h file are of the same vendor */
#if (DMA_IP_CFG_VENDOR_ID != DMA_IP_SA_PBCFG_VENDOR_ID)
    #error "Dma_Ip_Cfg.h and Dma_Ip_Sa_PBcfg.h have different vendor ids"
#endif
/* Check if header file and Dma_Ip_Sa_PBcfg.h file are of the same Autosar version */
#if ((DMA_IP_CFG_AR_RELEASE_MAJOR_VERSION != DMA_IP_SA_PBCFG_AR_RELEASE_MAJOR_VERSION) || \
        (DMA_IP_CFG_AR_RELEASE_MINOR_VERSION != DMA_IP_SA_PBCFG_AR_RELEASE_MINOR_VERSION) || \
        (DMA_IP_CFG_AR_RELEASE_REVISION_VERSION != DMA_IP_SA_PBCFG_AR_RELEASE_REVISION_VERSION) \
    )
    #error "AutoSar Version Numbers of Dma_Ip_Cfg.h and Dma_Ip_Sa_PBcfg.h are different"
#endif
/* Check if header file and Dma_Ip_Sa_PBcfg.h file are of the same Software version */
#if ((DMA_IP_CFG_SW_MAJOR_VERSION != DMA_IP_SA_PBCFG_SW_MAJOR_VERSION) || \
        (DMA_IP_CFG_SW_MINOR_VERSION != DMA_IP_SA_PBCFG_SW_MINOR_VERSION) || \
        (DMA_IP_CFG_SW_PATCH_VERSION != DMA_IP_SA_PBCFG_SW_PATCH_VERSION) \
    )
    #error "Software Version Numbers of Dma_Ip_Cfg.h and Dma_Ip_Sa_PBcfg.h are different"
#endif
    
/*******************************************************************************
 * Definitions
 ******************************************************************************/


/* Number Of Configured Standard Alone Logic Instances */
#define SA_DMA_IP_NOF_CFG_LOGIC_INSTANCES   ((uint32)1U)


/* Standard Alone Logic Instance 0 */
#define SA_DMA_LOGIC_INST_0    ((uint32)0U)

/* Number Of Configured Standard Alone Logic Channels */
#define SA_DMA_IP_NOF_CFG_LOGIC_CHANNELS   ((uint32)8U)

/* Standard Alone Logic Channel 0 */
#define SA_DMA_LOGIC_CH_0      ((uint8)0U)

/* Standard Alone Logic Channel 1 */
#define SA_DMA_LOGIC_CH_1      ((uint8)1U)

/* Standard Alone Logic Channel 2 */
#define SA_DMA_LOGIC_CH_2      ((uint8)2U)

/* Standard Alone Logic Channel 3 */
#define SA_DMA_LOGIC_CH_3      ((uint8)3U)

/* Standard Alone Logic Channel 4 */
#define SA_DMA_LOGIC_CH_4      ((uint8)4U)

/* Standard Alone Logic Channel 5 */
#define SA_DMA_LOGIC_CH_5      ((uint8)5U)

/* Standard Alone Logic Channel 6 */
#define SA_DMA_LOGIC_CH_6      ((uint8)6U)

/* Standard Alone Logic Channel 7 */
#define SA_DMA_LOGIC_CH_7      ((uint8)7U)

#define MCL_START_SEC_CONFIG_DATA_UNSPECIFIED
/* @violates @ref Mcl_Dma_h_REF_1 MISRA 2012 Required Directive 4.10, Precautions shall be taken in order to prevent the contents of a header file being included more than once. */
#include "Mcl_MemMap.h"
extern const Dma_Ip_InitType Dma_Ip_Sa_xDmaInitPB;

extern const Dma_Ip_LogicChannelConfigType Dma_Ip_xLogicChannelResetConfig;

extern const Dma_Ip_LogicInstanceConfigType Dma_Ip_xLogicInstanceResetConfig;

#define MCL_STOP_SEC_CONFIG_DATA_UNSPECIFIED
/* @violates @ref Mcl_Dma_h_REF_1 MISRA 2012 Required Directive 4.10, Precautions shall be taken in order to prevent the contents of a header file being included more than once. */
#include "Mcl_MemMap.h"

#define MCL_START_SEC_CODE
/* @violates @ref Mcl_Dma_h_REF_1 MISRA 2012 Required Directive 4.10, Precautions shall be taken in order to prevent the contents of a header file being included more than once. */
#include "Mcl_MemMap.h"
/* Dma 0 */
ISR(Dma0_Ch0_Ch1_IrqHandler);
ISR(Dma0_Ch2_Ch3_IrqHandler);
ISR(Dma0_Ch4_Ch5_IrqHandler);
ISR(Dma0_Ch6_Ch7_IrqHandler);
ISR(Dma0_Ch8_Ch9_IrqHandler);
ISR(Dma0_Ch10_Ch11_IrqHandler);
ISR(Dma0_Ch12_Ch13_IrqHandler);
ISR(Dma0_Ch14_Ch15_IrqHandler);
ISR(Dma0_Ch16_Ch17_IrqHandler);
ISR(Dma0_Ch18_Ch19_IrqHandler);
ISR(Dma0_Ch20_Ch21_IrqHandler);
ISR(Dma0_Ch22_Ch23_IrqHandler);
ISR(Dma0_Ch24_Ch25_IrqHandler);
ISR(Dma0_Ch26_Ch27_IrqHandler);
ISR(Dma0_Ch28_Ch29_IrqHandler);
ISR(Dma0_Ch30_Ch31_IrqHandler);

/* Dma 1 */
ISR(Dma1_Ch0_Ch1_IrqHandler);
ISR(Dma1_Ch2_Ch3_IrqHandler);
ISR(Dma1_Ch4_Ch5_IrqHandler);
ISR(Dma1_Ch6_Ch7_IrqHandler);
ISR(Dma1_Ch8_Ch9_IrqHandler);
ISR(Dma1_Ch10_Ch11_IrqHandler);
ISR(Dma1_Ch12_Ch13_IrqHandler);
ISR(Dma1_Ch14_Ch15_IrqHandler);
ISR(Dma1_Ch16_Ch17_IrqHandler);
ISR(Dma1_Ch18_Ch19_IrqHandler);
ISR(Dma1_Ch20_Ch21_IrqHandler);
ISR(Dma1_Ch22_Ch23_IrqHandler);
ISR(Dma1_Ch24_Ch25_IrqHandler);
ISR(Dma1_Ch26_Ch27_IrqHandler);
ISR(Dma1_Ch28_Ch29_IrqHandler);
ISR(Dma1_Ch30_Ch31_IrqHandler);
#define MCL_STOP_SEC_CODE
/* @violates @ref Mcl_Dma_h_REF_1 MISRA 2012 Required Directive 4.10, Precautions shall be taken in order to prevent the contents of a header file being included more than once. */
#include "Mcl_MemMap.h"

#ifdef __cplusplus
}
#endif

#endif /* DMA_IP_CFG_H_ */

/*==================================================================================================
 *                                        END OF FILE
==================================================================================================*/


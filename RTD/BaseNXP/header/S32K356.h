/*
** ######################################################################################################
**     Processor:           S32K356_M7
**     Compiler:            Keil ARM C/C++ Compiler
**     Reference manual:    S32K3xx RM Rev.11
**     Version:             rev. 1.0, 2025-07-29
**     Build:               b241126
**
**     Abstract:
**         Peripheral Access Layer for S32K356_M7
**
**     Copyright 1997-2016 Freescale Semiconductor, Inc.
**     Copyright 2016-2025 NXP
**
**     NXP Confidential and Proprietary. This software is owned or controlled
**     by NXP and may only be used strictly in accordance with the applicable
**     license terms. By expressly accepting such terms or by downloading,
**     installing, activating and/or otherwise using the software, you are
**     agreeing that you have read, and that you agree to comply with and are
**     bound by, such license terms. If you do not agree to be bound by the
**     applicable license terms, then you may not retain, install, activate
**     or otherwise use the software.
**
**     http:                 www.nxp.com
**     mail:                 support@nxp.com
**
** 1.0  Jalaj Awasthi 29-July-25   Initial of S32K356 release based on    
**                                 RM Rev.11(Resued from S32K358 headers).                                                                                  
**                                                                        
** ##########################################################################################################
*/

/*!
 * @file S32K356.h
 * @version 1.3
 * @date 2024-11-27
 * @brief Peripheral Access Layer for S32K356
 *
 * This file contains register definitions and macros for easy access to their
 * bit fields.
 *
 * This file assumes LITTLE endian system.
 */

/* Prevention from multiple including the same memory map */
#if !defined(S32K356_H_)  /* Check if memory map has not been already included */
#define S32K356_H_

/* ----------------------------------------------------------------------------
   -- IP Header Files
   ---------------------------------------------------------------------------- */

/* IP Header Files List */
#include "S32K356_ADC.h"
#include "S32K356_AXBS_LITE.h"
#include "S32K356_BCTU.h"
#include "S32K356_CMU_FC.h"
#include "S32K356_CMU_FM.h"
#include "S32K356_CONFIGURATION_GPR.h"
#include "S32K356_CRC.h"
#include "S32K356_DCM.h"
#include "S32K356_DCM_GPR.h"
#include "S32K356_DMA.h"
#include "S32K356_DMAMUX.h"
#include "S32K356_DMA_TCD.h"
#include "S32K356_EIM.h"
#include "S32K356_EMIOS.h"
#include "S32K356_ERM.h"
#include "S32K356_FCCU.h"
#include "S32K356_FIRC.h"
#include "S32K356_FLASH.h"
#include "S32K356_FLEXCAN.h"
#include "S32K356_FLEXIO.h"
#include "S32K356_FXOSC.h"
#include "S32K356_GMAC.h"
#include "S32K356_INTM.h"
#include "S32K356_JDC.h"
#include "S32K356_LCU.h"
#include "S32K356_LPCMP.h"
#include "S32K356_LPI2C.h"
#include "S32K356_LPSPI.h"
#include "S32K356_LPUART.h"
#include "S32K356_MCM_CM7.h"
#include "S32K356_MC_CGM.h"
#include "S32K356_MC_ME.h"
#include "S32K356_MC_RGM.h"
#include "S32K356_MDM_AP.h"
#include "S32K356_MSCM.h"
#include "S32K356_MU.h"
#include "S32K356_PFLASH.h"
#include "S32K356_PIT.h"
#include "S32K356_PLL.h"
#include "S32K356_PMC.h"
#include "S32K356_PRAMC.h"
#include "S32K356_QUADSPI.h"
#include "S32K356_QUADSPI_ARDB.h"
#include "S32K356_RTC.h"
#include "S32K356_SAI.h"
#include "S32K356_SDA_AP.h"
#include "S32K356_SELFTEST_GPR.h"
#include "S32K356_SEMA42.h"
#include "S32K356_SIRC.h"
#include "S32K356_SIUL2.h"
#include "S32K356_STCU.h"
#include "S32K356_STM.h"
#include "S32K356_SWT.h"
#include "S32K356_SXOSC.h"
#include "S32K356_TEMPSENSE.h"
#include "S32K356_TRGMUX.h"
#include "S32K356_TSPC.h"
#include "S32K356_USDHC.h"
#include "S32K356_VIRT_WRAPPER.h"
#include "S32K356_WKPU.h"
#include "S32K356_XBIC.h"
#include "S32K356_XRDC.h"

#endif  /* #if !defined(S32K356_H_) */

/*
** ###################################################################################
**     Processor:           S32K36_M7
**     Compiler:            Keil ARM C/C++ Compiler
**     Reference manual:    S32K36
**     Version:             rev. 1.0, 2024-11-27
**     Build:               b241127
**
**     Abstract:
**         Peripheral Access Layer for S32K36_M7
**
**     Copyright 1997-2016 Freescale Semiconductor, Inc.
**     Copyright 2016-2024 NXP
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
**     Revisions:
**
**     -rev.1.0 Ankush Arora 27-Nov-24   1)Initial release based on 
**                                         RM Rev.4
**
** ###################################################################################
*/

/*!
 * @file S32K36.h
 * @version 1.0
 * @date 2024-11-27
 * @brief Peripheral Access Layer for S32K36
 *
 * This file contains register definitions and macros for easy access to their
 * bit fields.
 *
 * This file assumes LITTLE endian system.
 */

/* Prevention from multiple including the same memory map */
#if !defined(S32K36_H_)  /* Check if memory map has not been already included */
#define S32K36_H_

/* ----------------------------------------------------------------------------
   -- IP Header Files
   ---------------------------------------------------------------------------- */

/* IP Header Files List */
#include "S32K36_ADC.h"
#include "S32K36_ADC_BIST.h"
#include "S32K36_ADC_BIST_FIR.h"
#include "S32K36_AXBS_LITE.h"
#include "S32K36_BCTU.h"
#include "S32K36_CMU_FC.h"
#include "S32K36_CMU_FM.h"
#include "S32K36_CONFIGURATION_GPR.h"
#include "S32K36_CRC.h"
#include "S32K36_DCM.h"
#include "S32K36_DCM_GPR.h"
#include "S32K36_DIGRF_TOP.h"
#include "S32K36_DMA.h"
#include "S32K36_DMAMUX.h"
#include "S32K36_DSPI_MSC.h"
#include "S32K36_DSPSS.h"
#include "S32K36_D_IP_SWG_SYN.h"
#include "S32K36_EIM.h"
#include "S32K36_EIM_1.h"
#include "S32K36_EIM_2.h"
#include "S32K36_EMAC.h"
#include "S32K36_EMIOS.h"
#include "S32K36_ERM.h"
#include "S32K36_ETPU.h"
#include "S32K36_FCCU.h"
#include "S32K36_FIRC.h"
#include "S32K36_FLASH.h"
#include "S32K36_FLEXCAN.h"
#include "S32K36_FLEXIO.h"
#include "S32K36_FLEXPWM.h"
#include "S32K36_FXOSC.h"
#include "S32K36_IGF.h"
#include "S32K36_INTM.h"
#include "S32K36_JDC.h"
#include "S32K36_LCU.h"
#include "S32K36_LPCMP.h"
#include "S32K36_LPI2C.h"
#include "S32K36_LPSPI.h"
#include "S32K36_LPUART.h"
#include "S32K36_MCM_CM7.h"
#include "S32K36_MC_CGM.h"
#include "S32K36_MC_ME.h"
#include "S32K36_MC_RGM.h"
#include "S32K36_MDM_AP.h"
#include "S32K36_MSCM.h"
#include "S32K36_MU.h"
#include "S32K36_OMU_CM7.h"
#include "S32K36_PFLASH.h"
#include "S32K36_PIT.h"
#include "S32K36_PLL.h"
#include "S32K36_PMC.h"
#include "S32K36_PRAMC.h"
#include "S32K36_QUADSPI.h"
#include "S32K36_QUADSPI_ARDB.h"
#include "S32K36_RTC.h"
#include "S32K36_SDADC.h"
#include "S32K36_SDA_AP.h"
#include "S32K36_SELFTEST_GPR.h"
#include "S32K36_SEMA42.h"
#include "S32K36_SIPI1.h"
#include "S32K36_SIRC.h"
#include "S32K36_SIUL2.h"
#include "S32K36_STCU.h"
#include "S32K36_STM.h"
#include "S32K36_SWT.h"
#include "S32K36_TCD_0.h"
#include "S32K36_TCD_1.h"
#include "S32K36_TEMPSENSE.h"
#include "S32K36_TRGMUX_APP.h"
#include "S32K36_TRGMUX_MSC.h"
#include "S32K36_VIRT_WRAPPER.h"
#include "S32K36_WKPU.h"
#include "S32K36_XBIC.h"
#include "S32K36_XRDC.h"

#endif  /* #if !defined(S32K36_H_) */

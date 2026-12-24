/*
** ###############################################################################################
**     Processor:           S32K389_M7
**     Compiler:            Keil ARM C/C++ Compiler
**     Reference manual:    S32K3xx RM Rev 10
**     Version:             rev. 1.3, 2025-04-21
**     Build:               b250421
**
**     Abstract:
**         Peripheral Access Layer for S32K389_M7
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
**     Revisions:
**     - rev. 1.0 Jalaj Awasthi 22-Apr-24  Initial release based on
**                                         S32K3xx RM Rev.9 Draft A.
**
**     - rev. 1.1 Jalaj Awasthi 19-July-24 1)Initial release based on
**                                         S32K3xx RM Rev.9 RC.                  
**                                         2)DCM_GPR-                           
**                                         -In Register DCMROD3                 
**                                         Bt fields PF3_CODE_ECC_ERR and       
**                                         PF3_DATA_ECC_ERR removed.            
**                                         -In DCMRWD3 register                 
**                                         Bit fields PF3_CODE_ECC_ERR_EN and   
**                                         PF3_DATA_ECC_ERR_EN are removed.     
**                                         -In DCMRWD17 register                
**                                         Bit fie lds PF1_0_CODE_ECC_ERR_EN,    
**                                         PF1_0_DATA_ECC_ERR_EN,               
**                                         PF1_1_CODE_ECC_ERR_EN,               
**                                         PF1_1_DATA_ECC_ERR_EN,...            
**                                         ..PRAM3_FCCU_ALARM_EN are added.     
**                                         -In DCMRWD20 register                
**                                         Bit fields FLEXCAN8_DBG_DIS_CM7_3,   
**                                         FLEXCAN10_DBG_DIS_CM7_3,             
**                                         FLEXCAN11_DBG_DIS_CM7_3 are added.   
**                                         -In DCMRWF2 register                 
**                                         Bit field MAC_TX_RX_CLK_MUX_BYPASS   
**                                         is added.                            
**                                         -In DCMRWF4 register                 
**                                         Bit field MAC2_TX_RX_CLK_MUX_BYPASS  
**                                         is added.                            
**                                         -In DCMROD9 register                 
**                                         Bit fields AES_KP_CRC_SAFETY_ERR,    
**                                         PF1_0_CODE_ECC_ERR, PF1_0_DATA_ECC_ERR, 
**                                         PF1_1_CODE_ECC_ERR, PF1_1_DATA_ECC_ERR, 
**                                         FLASH1_EDC_ERR, FLASH1_ADDR_ENC_ERR, 
**                                         FLASH1_REF_ERR, FLASH1_RST_ERR,      
**                                         FLASH1_ECC_ERR, PRAM3_ECC_ERR,       
**                                         PRAM3_FCCU_ALARM are added.          
**                                         -In DCMRWD7 register                 
**                                         Bit field FLEXCAN9_DBG_DIS_CM7_0,    
**                                         FLEXCAN10_DBG_DIS_CM7_0,             
**                                         FLEXCAN11_DBG_DIS_CM7_0 bit          
**                                         fields are added.                    
**                                         -In DCMRWD9 register                 
**                                         Bit field FLEXCAN8_DBG_DIS_CM7_1,    
**                                         FLEXCAN10_DBG_DIS_CM7_1,             
**                                         FLEXCAN11_DBG_DIS_CM7_1 are added.   
**                                         -In DCMRWD13 register                
**                                         Bit field FLEXCAN8_DBG_DIS_CM7_2,    
**                                         FLEXCAN10_DBG_DIS_CM7_2,             
**                                         FLEXCAN11_DBG_DIS_CM7_2 are added.   
**                                         3)GMAC-                              
**                                         -In DMA_SAFETY_INTERRUPT_STATUS      
**                                         register                             
**                                         Bit fields DECIS and DEUIS are removed.
**                                         4)MC_CGM-                            
**                                         -Registers MUX_12_CSC, MUX_12_CSS,   
**                                         MUX_12_DC_0, MUX_12_DIV_UPD_STAT     
**                                         are removed.                         
**                                         Registers MUX_17_CSC, MUX_17_CSS,    
**                                         MUX_17_DC_0, MUX_17_DIV_UPD_STAT     
**                                         are removed.                         
**                                         5)QuadSPI-                           
**                                         -In BUF0CR register                  
**                                         Bit field HP_EN is removed.          
**                                         Register SPNDST is removed.          
**                                         6)PRAMC_3 instance is added.         
**                                         XBIC_AXBS_PRAM_TCM instance is added.
**                                         7)XRDC-                              
**                                         Registers MRGD_W0_84 to MRGD_W3_95   
**                                         are added. 
**                          
**   - rev. 1.2 Jalaj Awasthi 25-Oct-24    1)Initial release based on
**                                         S32K3xx RM Rev.10 Draft A.
**                                         2)DCM_GPR-
**                                         -DCMROD9 Register:
**                                         -Following bit fields are added:
**                                          PF1_1_CMP_ALARM PF0_0_CMP_ALARM
**                                          PF1_1_CHK_CMP_ALARM
**                                          PF1_0_CHK_CMP_ALARM
**                                          PF0_0_CHK_CMP_ALARM
**                                          PF0_1_CHK_CMP_ALARM PF1_0_CMP_ALARM
**                                          PF0_1_CMP_ALARM
**                                         -DCMRWD17 Register:
**                                         -Following bit fields are added:
**                                          PF0_1_CMP_EN PF1_0_CMP_EN
**                                          PF0_1_CHK_CMP_EN PF1_1_CHK_CMP_EN
**                                          PF1_0_CHK_CMP_EN PF1_1_CMP_EN
**                                          PF0_0_CHK_CMP_EN PF0_0_CMP_EN
**                                         3)FLEXCAN-
**                                         -MCR Register:
**                                         -Bit fields TPOE and TPOV are
**                                          removed.
**                                         -CTRL1 Register:
**                                         -Bit field ROM is removed.
**                                         -ESR1 Register:
**                                         -ATP and PTA is removed.
**                                         -CTRL2 Register:
**                                         -Bit fields RETRY and FLT_RXN are
**                                          removed.
**                                         -ESR2 Register:
**                                         -Bit field RX_PIN_ST is removed.
**                                         -ET and FLTCONF_IE are removed
**                                         4)MC_CGM-
**                                         -MUX_5_CSC Register:
**                                         -Bit field size of SELCTL is changed
**                                          from 6 to 5.
**                                         -MUX_6_CSC Register:
**                                         -Bit field size of SELCTL is changed
**                                          from 6 to 5.
**                                         -MUX_5_CSS Register:
**                                         -Bit field size of SELSTAT is changed
**                                          from 6 to 5.
**                                         -MUX_6_CSS Register:
**                                         -Bit field size of SELSTAT is changed
**                                          from 6 to 5.
**                                         5)MSCM-
**                                         -XN_CTRL Register:
**                                          -Bit field PRAM_3 is added.
**                                         -ENEDC Register:
**                                         -Following bit fields are added:
**                                          PF0_P0_ACHK PF0_P1_ACHK
**                                          ADD_TCM_BACKDOOR PF1_P0_ACHK and bit
**                                          fields ADD_PF1, ADD_PF2, ADD_PF0 are
**                                          removed.
**                                         -ENEDC1 Register:
**                                          -Bit field PFLASH_3 is removed and
**                                           bit fields PF1_P1_ACHK, PRAM3_WCHK,
**                                           PRAM3_ACHK are added.
**                                         6)PFLASH0-
**                                         -PFCR is unrolled to PFCR0, PFCR1,
**                                          PFCR2, PFCR3
**                                         -PFCR4 Register:
**                                          -Bit field DERR_SUP is added.
**                                         7)PFLASH1-
**                                         -PFCR is unrolled to PFCR0, PFCR1,
**                                          PFCR2, PFCR3
**                                         -PFCR4 Register:
**                                         -Bit field DERR_SUP is added.
**                                         8)FLASH0 and FLASH1 Instances are
**                                          added.
**
**    - rev. 1.3 Jalaj Awasthi 21-Apr-25   1)Initial release based on              
**                                         S32K3xx RM Rev.10                       
**                                         2)DCM-                                  
**                                         -In DCMSTAT register                    
**                                         Bit field DCMOTAS is removed.           
**                                         3)DCM_GPR-                              
**                                         -In DCMROD6 register                    
**                                         Bit field QSPI_FLASHA_ECC_ERR is removed.
**                                         -In DCMRWD14 register                   
**                                         Bit field QSPI_FLASHA_ECC_ERR_EN is     
**                                         removed.                                
**                                                                                                
** ##############################################################################################
*/

/*!
 * @file S32K389.h
 * @version 1.3
 * @date 2025-04-21
 * @brief Peripheral Access Layer for S32K389
 *
 * This file contains register definitions and macros for easy access to their
 * bit fields.
 *
 * This file assumes LITTLE endian system.
 */

/* Prevention from multiple including the same memory map */
#if !defined(S32K389_H_)  /* Check if memory map has not been already included */
#define S32K389_H_

/* ----------------------------------------------------------------------------
   -- IP Header Files
   ---------------------------------------------------------------------------- */

/* IP Header Files List */
#include "S32K389_ACE.h"
#include "S32K389_ADC.h"
#include "S32K389_AES_ACCEL.h"
#include "S32K389_AXBS_LITE.h"
#include "S32K389_BCTU.h"
#include "S32K389_CMU_FC.h"
#include "S32K389_CMU_FM.h"
#include "S32K389_CONFIGURATION_GPR.h"
#include "S32K389_CRC.h"
#include "S32K389_DCM.h"
#include "S32K389_DCM_GPR.h"
#include "S32K389_DMA.h"
#include "S32K389_DMAMUX.h"
#include "S32K389_DMA_TCD.h"
#include "S32K389_EIM.h"
#include "S32K389_EMIOS.h"
#include "S32K389_ERM.h"
#include "S32K389_FCCU.h"
#include "S32K389_FEED_DMA_MP.h"
#include "S32K389_FEED_DMA_TCD.h"
#include "S32K389_FIRC.h"
#include "S32K389_FLASH.h"
#include "S32K389_FLEXCAN.h"
#include "S32K389_FLEXIO.h"
#include "S32K389_FXOSC.h"
#include "S32K389_GMAC.h"
#include "S32K389_INTM.h"
#include "S32K389_JDC.h"
#include "S32K389_LCU.h"
#include "S32K389_LPCMP.h"
#include "S32K389_LPI2C.h"
#include "S32K389_LPSPI.h"
#include "S32K389_LPUART.h"
#include "S32K389_MCM_CM7.h"
#include "S32K389_MC_CGM.h"
#include "S32K389_MC_ME.h"
#include "S32K389_MC_RGM.h"
#include "S32K389_MDM_AP.h"
#include "S32K389_MSCM.h"
#include "S32K389_MU.h"
#include "S32K389_PFLASH0.h"
#include "S32K389_PFLASH1.h"
#include "S32K389_PIT.h"
#include "S32K389_PLL.h"
#include "S32K389_PMC.h"
#include "S32K389_PRAMC.h"
#include "S32K389_QUADSPI.h"
#include "S32K389_QUADSPI_ARDB.h"
#include "S32K389_RESULT_DMA_MP.h"
#include "S32K389_RESULT_DMA_TCD.h"
#include "S32K389_RTC.h"
#include "S32K389_SAI.h"
#include "S32K389_SDA_AP.h"
#include "S32K389_SELFTEST_GPR.h"
#include "S32K389_SEMA42.h"
#include "S32K389_SIRC.h"
#include "S32K389_SIUL2.h"
#include "S32K389_STCU.h"
#include "S32K389_STM.h"
#include "S32K389_SWT.h"
#include "S32K389_SXOSC.h"
#include "S32K389_TEMPSENSE.h"
#include "S32K389_TRGMUX.h"
#include "S32K389_TSPC.h"
#include "S32K389_VIRT_WRAPPER.h"
#include "S32K389_WKPU.h"
#include "S32K389_XBIC.h"
#include "S32K389_XRDC.h"

#endif  /* #if !defined(S32K389_H_) */

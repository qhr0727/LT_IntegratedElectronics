/*
** ###################################################################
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
** ###################################################################
*/

/*!
 * @file S32K36_TRGMUX_APP.h
 * @version 1.0
 * @date 2024-11-27
 * @brief Peripheral Access Layer for S32K36_TRGMUX_APP
 *
 * This file contains register definitions and macros for easy access to their
 * bit fields.
 *
 * This file assumes LITTLE endian system.
 */

/**
* @page misra_violations MISRA-C:2012 violations
*
* @section [global]
* Violates MISRA 2012 Advisory Rule 2.3, local typedef not referenced
* The SoC header defines typedef for all modules.
*
* @section [global]
* Violates MISRA 2012 Advisory Rule 2.5, local macro not referenced
* The SoC header defines macros for all modules and registers.
*
* @section [global]
* Violates MISRA 2012 Advisory Directive 4.9, Function-like macro
* These are generated macros used for accessing the bit-fields from registers.
*
* @section [global]
* Violates MISRA 2012 Required Rule 5.1, identifier clash
* The supported compilers use more than 31 significant characters for identifiers.
*
* @section [global]
* Violates MISRA 2012 Required Rule 5.2, identifier clash
* The supported compilers use more than 31 significant characters for identifiers.
*
* @section [global]
* Violates MISRA 2012 Required Rule 5.4, identifier clash
* The supported compilers use more than 31 significant characters for identifiers.
*
* @section [global]
* Violates MISRA 2012 Required Rule 5.5, identifier clash
* The supported compilers use more than 31 significant characters for identifiers.
*
* @section [global]
* Violates MISRA 2012 Required Rule 21.1, defined macro '__I' is reserved to the compiler
* This type qualifier is needed to ensure correct I/O access and addressing.
*/

/* Prevention from multiple including the same memory map */
#if !defined(S32K36_TRGMUX_APP_H_)  /* Check if memory map has not been already included */
#define S32K36_TRGMUX_APP_H_

#include "S32K36_COMMON.h"

/* ----------------------------------------------------------------------------
   -- TRGMUX_APP Peripheral Access Layer
   ---------------------------------------------------------------------------- */

/*!
 * @addtogroup TRGMUX_APP_Peripheral_Access_Layer TRGMUX_APP Peripheral Access Layer
 * @{
 */

/** TRGMUX_APP - Register Layout Typedef */
typedef struct {
  __IO uint32_t ADC12_0;                           /**< TRGMUX ADC12_0, offset: 0x0 */
  __IO uint32_t ADC12_1;                           /**< TRGMUX ADC12_1, offset: 0x4 */
  __IO uint32_t ADC12_2;                           /**< TRGMUX ADC12_2, offset: 0x8 */
  __IO uint32_t ADC12_3;                           /**< TRGMUX ADC12_3, offset: 0xC */
  __IO uint32_t ADC12_4;                           /**< TRGMUX ADC12_4, offset: 0x10 */
  __IO uint32_t ADC12_5;                           /**< TRGMUX ADC12_5, offset: 0x14 */
  __IO uint32_t ADC12_6;                           /**< TRGMUX ADC12_6, offset: 0x18 */
  __IO uint32_t SD_0;                              /**< TRGMUX SD_0, offset: 0x1C */
  __IO uint32_t SD_1;                              /**< TRGMUX SD_1, offset: 0x20 */
  __IO uint32_t SD_2;                              /**< TRGMUX SD_2, offset: 0x24 */
  __IO uint32_t SD_3;                              /**< TRGMUX SD_3, offset: 0x28 */
  __IO uint32_t LPCMP_0;                           /**< TRGMUX LPCMP_0, offset: 0x2C */
  __IO uint32_t LPCMP_1;                           /**< TRGMUX LPCMP_1, offset: 0x30 */
  __IO uint32_t BCTU_0;                            /**< TRGMUX BCTU_0, offset: 0x34 */
  __IO uint32_t BCTU_1;                            /**< TRGMUX BCTU_1, offset: 0x38 */
  __IO uint32_t SWG_0;                             /**< TRGMUX SWG_0, offset: 0x3C */
  __IO uint32_t SWG_1;                             /**< TRGMUX SWG_1, offset: 0x40 */
  __IO uint32_t EMIOS012_ODIS;                     /**< TRGMUX eMIOS012_ODIS, offset: 0x44 */
  __IO uint32_t EMIOS0_IPP_0;                      /**< TRGMUX eMIOS0_ipp_0, offset: 0x48 */
  __IO uint32_t EMIOS0_IPP_1;                      /**< TRGMUX eMIOS0_ipp_1, offset: 0x4C */
  __IO uint32_t EMIOS0_IPP_2;                      /**< TRGMUX eMIOS0_ipp_2, offset: 0x50 */
  __IO uint32_t EMIOS0_IPP_3;                      /**< TRGMUX eMIOS0_ipp_3, offset: 0x54 */
  __IO uint32_t ETPU_A_INPUT;                      /**< TRGMUX eTPU_A_input, offset: 0x58 */
  __IO uint32_t ETPU_AB_INPUT;                     /**< TRGMUX eTPU_AB_input, offset: 0x5C */
  __IO uint32_t ETPU_B_INPUT;                      /**< TRGMUX eTPU_B_input, offset: 0x60 */
  __IO uint32_t PWM0_FAULT;                        /**< TRGMUX PWM0_fault, offset: 0x64 */
  __IO uint32_t PWM1_FAULT;                        /**< TRGMUX PWM1_fault, offset: 0x68 */
  __IO uint32_t PWM_EXT_SYNC;                      /**< TRGMUX PWM_EXT_SYNC, offset: 0x6C */
  __IO uint32_t PWM_EXT_AB_0;                      /**< TRGMUX PWM_EXT_AB_0, offset: 0x70 */
  __IO uint32_t PWM_EXT_AB_1;                      /**< TRGMUX PWM_EXT_AB_1, offset: 0x74 */
  __IO uint32_t PWM_EXT_CLK_FORCE;                 /**< TRGMUX PWM_EXT_CLK_FORCE, offset: 0x78 */
  __IO uint32_t FLEXIO;                            /**< TRGMUX FlexIO, offset: 0x7C */
  __IO uint32_t SIUL_OUT_0;                        /**< TRGMUX SIUL_OUT_0, offset: 0x80 */
  __IO uint32_t SIUL_OUT_1;                        /**< TRGMUX SIUL_OUT_1, offset: 0x84 */
  __IO uint32_t SIUL_OUT_2;                        /**< TRGMUX SIUL_OUT_2, offset: 0x88 */
  __IO uint32_t SIUL_OUT_3;                        /**< TRGMUX SIUL_OUT_3, offset: 0x8C */
  __IO uint32_t LPSPI_0;                           /**< TRGMUX LPSPI_0, offset: 0x90 */
  __IO uint32_t LPSPI_1;                           /**< TRGMUX LPSPI_1, offset: 0x94 */
  __IO uint32_t LPSPI_2;                           /**< TRGMUX LPSPI_2, offset: 0x98 */
  __IO uint32_t LPUART_0;                          /**< TRGMUX LPUART_0, offset: 0x9C */
  __IO uint32_t LPUART_1;                          /**< TRGMUX LPUART_1, offset: 0xA0 */
  __IO uint32_t LPUART_2;                          /**< TRGMUX LPUART_2, offset: 0xA4 */
  __IO uint32_t LPUART_3;                          /**< TRGMUX LPUART_3, offset: 0xA8 */
  __IO uint32_t DSPI_MSC;                          /**< TRGMUX DSPI_MSC, offset: 0xAC */
  __IO uint32_t LCU0_SYNC;                         /**< TRGMUX LCU0_sync, offset: 0xB0 */
  __IO uint32_t LCU0_FORCE;                        /**< TRGMUX LCU0_force, offset: 0xB4 */
  __IO uint32_t LCU0_0;                            /**< TRGMUX LCU0_0, offset: 0xB8 */
  __IO uint32_t LCU0_1;                            /**< TRGMUX LCU0_1, offset: 0xBC */
  __IO uint32_t LCU0_2;                            /**< TRGMUX LCU0_2, offset: 0xC0 */
  __IO uint32_t LCU1_SYNC;                         /**< TRGMUX LCU1_sync, offset: 0xC4 */
  __IO uint32_t LCU1_FORCE;                        /**< TRGMUX LCU1_force, offset: 0xC8 */
  __IO uint32_t LCU1_0;                            /**< TRGMUX LCU1_0, offset: 0xCC */
  __IO uint32_t LCU1_1;                            /**< TRGMUX LCU1_1, offset: 0xD0 */
  __IO uint32_t LCU1_2;                            /**< TRGMUX LCU1_2, offset: 0xD4 */
  __IO uint32_t TRGMUX_MSC_OUT_0;                  /**< TRGMUX TRGMUX_MSC_OUT_0, offset: 0xD8 */
  __IO uint32_t TRGMUX_MSC_OUT_1;                  /**< TRGMUX TRGMUX_MSC_OUT_1, offset: 0xDC */
  __IO uint32_t TRGMUX_MSC_OUT_2;                  /**< TRGMUX TRGMUX_MSC_OUT_2, offset: 0xE0 */
  __IO uint32_t COOLFLUX_OUT;                      /**< TRGMUX COOLFLUX_OUT, offset: 0xE4 */
  __IO uint32_t CM7_RXEV;                          /**< TRGMUX CM7_RXEV, offset: 0xE8 */
  __IO uint32_t ETPU1_ODIS;                        /**< TRGMUX eTPU1_odis, offset: 0xEC */
  __IO uint32_t ETPU2_ODIS;                        /**< TRGMUX eTPU2_odis, offset: 0xF0 */
  __IO uint32_t LPI2C_0_TRIGGERED;                 /**< TRGMUX LPI2C_0_Triggered, offset: 0xF4 */
} TRGMUX_APP_Type, *TRGMUX_APP_MemMapPtr;

/** Number of instances of the TRGMUX_APP module. */
#define TRGMUX_APP_INSTANCE_COUNT                (1u)

/* TRGMUX_APP - Peripheral instance base addresses */
/** Peripheral TRGMUX_APP base address */
#define IP_TRGMUX_APP_BASE                       (0x40080000u)
/** Peripheral TRGMUX_APP base pointer */
#define IP_TRGMUX_APP                            ((TRGMUX_APP_Type *)IP_TRGMUX_APP_BASE)
/** Array initializer of TRGMUX_APP peripheral base addresses */
#define IP_TRGMUX_APP_BASE_ADDRS                 { IP_TRGMUX_APP_BASE }
/** Array initializer of TRGMUX_APP peripheral base pointers */
#define IP_TRGMUX_APP_BASE_PTRS                  { IP_TRGMUX_APP }

/* ----------------------------------------------------------------------------
   -- TRGMUX_APP Register Masks
   ---------------------------------------------------------------------------- */

/*!
 * @addtogroup TRGMUX_APP_Register_Masks TRGMUX_APP Register Masks
 * @{
 */

/*! @name ADC12_0 - TRGMUX ADC12_0 */
/*! @{ */

#define TRGMUX_APP_ADC12_0_SEL0_MASK             (0x7FU)
#define TRGMUX_APP_ADC12_0_SEL0_SHIFT            (0U)
#define TRGMUX_APP_ADC12_0_SEL0_WIDTH            (7U)
#define TRGMUX_APP_ADC12_0_SEL0(x)               (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_ADC12_0_SEL0_SHIFT)) & TRGMUX_APP_ADC12_0_SEL0_MASK)

#define TRGMUX_APP_ADC12_0_SEL1_MASK             (0x7F00U)
#define TRGMUX_APP_ADC12_0_SEL1_SHIFT            (8U)
#define TRGMUX_APP_ADC12_0_SEL1_WIDTH            (7U)
#define TRGMUX_APP_ADC12_0_SEL1(x)               (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_ADC12_0_SEL1_SHIFT)) & TRGMUX_APP_ADC12_0_SEL1_MASK)

#define TRGMUX_APP_ADC12_0_SEL2_MASK             (0x7F0000U)
#define TRGMUX_APP_ADC12_0_SEL2_SHIFT            (16U)
#define TRGMUX_APP_ADC12_0_SEL2_WIDTH            (7U)
#define TRGMUX_APP_ADC12_0_SEL2(x)               (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_ADC12_0_SEL2_SHIFT)) & TRGMUX_APP_ADC12_0_SEL2_MASK)

#define TRGMUX_APP_ADC12_0_LK_MASK               (0x80000000U)
#define TRGMUX_APP_ADC12_0_LK_SHIFT              (31U)
#define TRGMUX_APP_ADC12_0_LK_WIDTH              (1U)
#define TRGMUX_APP_ADC12_0_LK(x)                 (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_ADC12_0_LK_SHIFT)) & TRGMUX_APP_ADC12_0_LK_MASK)
/*! @} */

/*! @name ADC12_1 - TRGMUX ADC12_1 */
/*! @{ */

#define TRGMUX_APP_ADC12_1_SEL0_MASK             (0x7FU)
#define TRGMUX_APP_ADC12_1_SEL0_SHIFT            (0U)
#define TRGMUX_APP_ADC12_1_SEL0_WIDTH            (7U)
#define TRGMUX_APP_ADC12_1_SEL0(x)               (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_ADC12_1_SEL0_SHIFT)) & TRGMUX_APP_ADC12_1_SEL0_MASK)

#define TRGMUX_APP_ADC12_1_SEL1_MASK             (0x7F00U)
#define TRGMUX_APP_ADC12_1_SEL1_SHIFT            (8U)
#define TRGMUX_APP_ADC12_1_SEL1_WIDTH            (7U)
#define TRGMUX_APP_ADC12_1_SEL1(x)               (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_ADC12_1_SEL1_SHIFT)) & TRGMUX_APP_ADC12_1_SEL1_MASK)

#define TRGMUX_APP_ADC12_1_SEL2_MASK             (0x7F0000U)
#define TRGMUX_APP_ADC12_1_SEL2_SHIFT            (16U)
#define TRGMUX_APP_ADC12_1_SEL2_WIDTH            (7U)
#define TRGMUX_APP_ADC12_1_SEL2(x)               (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_ADC12_1_SEL2_SHIFT)) & TRGMUX_APP_ADC12_1_SEL2_MASK)

#define TRGMUX_APP_ADC12_1_LK_MASK               (0x80000000U)
#define TRGMUX_APP_ADC12_1_LK_SHIFT              (31U)
#define TRGMUX_APP_ADC12_1_LK_WIDTH              (1U)
#define TRGMUX_APP_ADC12_1_LK(x)                 (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_ADC12_1_LK_SHIFT)) & TRGMUX_APP_ADC12_1_LK_MASK)
/*! @} */

/*! @name ADC12_2 - TRGMUX ADC12_2 */
/*! @{ */

#define TRGMUX_APP_ADC12_2_SEL0_MASK             (0x7FU)
#define TRGMUX_APP_ADC12_2_SEL0_SHIFT            (0U)
#define TRGMUX_APP_ADC12_2_SEL0_WIDTH            (7U)
#define TRGMUX_APP_ADC12_2_SEL0(x)               (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_ADC12_2_SEL0_SHIFT)) & TRGMUX_APP_ADC12_2_SEL0_MASK)

#define TRGMUX_APP_ADC12_2_SEL1_MASK             (0x7F00U)
#define TRGMUX_APP_ADC12_2_SEL1_SHIFT            (8U)
#define TRGMUX_APP_ADC12_2_SEL1_WIDTH            (7U)
#define TRGMUX_APP_ADC12_2_SEL1(x)               (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_ADC12_2_SEL1_SHIFT)) & TRGMUX_APP_ADC12_2_SEL1_MASK)

#define TRGMUX_APP_ADC12_2_SEL2_MASK             (0x7F0000U)
#define TRGMUX_APP_ADC12_2_SEL2_SHIFT            (16U)
#define TRGMUX_APP_ADC12_2_SEL2_WIDTH            (7U)
#define TRGMUX_APP_ADC12_2_SEL2(x)               (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_ADC12_2_SEL2_SHIFT)) & TRGMUX_APP_ADC12_2_SEL2_MASK)

#define TRGMUX_APP_ADC12_2_LK_MASK               (0x80000000U)
#define TRGMUX_APP_ADC12_2_LK_SHIFT              (31U)
#define TRGMUX_APP_ADC12_2_LK_WIDTH              (1U)
#define TRGMUX_APP_ADC12_2_LK(x)                 (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_ADC12_2_LK_SHIFT)) & TRGMUX_APP_ADC12_2_LK_MASK)
/*! @} */

/*! @name ADC12_3 - TRGMUX ADC12_3 */
/*! @{ */

#define TRGMUX_APP_ADC12_3_SEL0_MASK             (0x7FU)
#define TRGMUX_APP_ADC12_3_SEL0_SHIFT            (0U)
#define TRGMUX_APP_ADC12_3_SEL0_WIDTH            (7U)
#define TRGMUX_APP_ADC12_3_SEL0(x)               (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_ADC12_3_SEL0_SHIFT)) & TRGMUX_APP_ADC12_3_SEL0_MASK)

#define TRGMUX_APP_ADC12_3_SEL1_MASK             (0x7F00U)
#define TRGMUX_APP_ADC12_3_SEL1_SHIFT            (8U)
#define TRGMUX_APP_ADC12_3_SEL1_WIDTH            (7U)
#define TRGMUX_APP_ADC12_3_SEL1(x)               (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_ADC12_3_SEL1_SHIFT)) & TRGMUX_APP_ADC12_3_SEL1_MASK)

#define TRGMUX_APP_ADC12_3_SEL2_MASK             (0x7F0000U)
#define TRGMUX_APP_ADC12_3_SEL2_SHIFT            (16U)
#define TRGMUX_APP_ADC12_3_SEL2_WIDTH            (7U)
#define TRGMUX_APP_ADC12_3_SEL2(x)               (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_ADC12_3_SEL2_SHIFT)) & TRGMUX_APP_ADC12_3_SEL2_MASK)

#define TRGMUX_APP_ADC12_3_LK_MASK               (0x80000000U)
#define TRGMUX_APP_ADC12_3_LK_SHIFT              (31U)
#define TRGMUX_APP_ADC12_3_LK_WIDTH              (1U)
#define TRGMUX_APP_ADC12_3_LK(x)                 (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_ADC12_3_LK_SHIFT)) & TRGMUX_APP_ADC12_3_LK_MASK)
/*! @} */

/*! @name ADC12_4 - TRGMUX ADC12_4 */
/*! @{ */

#define TRGMUX_APP_ADC12_4_SEL0_MASK             (0x7FU)
#define TRGMUX_APP_ADC12_4_SEL0_SHIFT            (0U)
#define TRGMUX_APP_ADC12_4_SEL0_WIDTH            (7U)
#define TRGMUX_APP_ADC12_4_SEL0(x)               (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_ADC12_4_SEL0_SHIFT)) & TRGMUX_APP_ADC12_4_SEL0_MASK)

#define TRGMUX_APP_ADC12_4_SEL1_MASK             (0x7F00U)
#define TRGMUX_APP_ADC12_4_SEL1_SHIFT            (8U)
#define TRGMUX_APP_ADC12_4_SEL1_WIDTH            (7U)
#define TRGMUX_APP_ADC12_4_SEL1(x)               (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_ADC12_4_SEL1_SHIFT)) & TRGMUX_APP_ADC12_4_SEL1_MASK)

#define TRGMUX_APP_ADC12_4_SEL2_MASK             (0x7F0000U)
#define TRGMUX_APP_ADC12_4_SEL2_SHIFT            (16U)
#define TRGMUX_APP_ADC12_4_SEL2_WIDTH            (7U)
#define TRGMUX_APP_ADC12_4_SEL2(x)               (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_ADC12_4_SEL2_SHIFT)) & TRGMUX_APP_ADC12_4_SEL2_MASK)

#define TRGMUX_APP_ADC12_4_LK_MASK               (0x80000000U)
#define TRGMUX_APP_ADC12_4_LK_SHIFT              (31U)
#define TRGMUX_APP_ADC12_4_LK_WIDTH              (1U)
#define TRGMUX_APP_ADC12_4_LK(x)                 (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_ADC12_4_LK_SHIFT)) & TRGMUX_APP_ADC12_4_LK_MASK)
/*! @} */

/*! @name ADC12_5 - TRGMUX ADC12_5 */
/*! @{ */

#define TRGMUX_APP_ADC12_5_SEL0_MASK             (0x7FU)
#define TRGMUX_APP_ADC12_5_SEL0_SHIFT            (0U)
#define TRGMUX_APP_ADC12_5_SEL0_WIDTH            (7U)
#define TRGMUX_APP_ADC12_5_SEL0(x)               (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_ADC12_5_SEL0_SHIFT)) & TRGMUX_APP_ADC12_5_SEL0_MASK)

#define TRGMUX_APP_ADC12_5_SEL1_MASK             (0x7F00U)
#define TRGMUX_APP_ADC12_5_SEL1_SHIFT            (8U)
#define TRGMUX_APP_ADC12_5_SEL1_WIDTH            (7U)
#define TRGMUX_APP_ADC12_5_SEL1(x)               (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_ADC12_5_SEL1_SHIFT)) & TRGMUX_APP_ADC12_5_SEL1_MASK)

#define TRGMUX_APP_ADC12_5_SEL2_MASK             (0x7F0000U)
#define TRGMUX_APP_ADC12_5_SEL2_SHIFT            (16U)
#define TRGMUX_APP_ADC12_5_SEL2_WIDTH            (7U)
#define TRGMUX_APP_ADC12_5_SEL2(x)               (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_ADC12_5_SEL2_SHIFT)) & TRGMUX_APP_ADC12_5_SEL2_MASK)

#define TRGMUX_APP_ADC12_5_LK_MASK               (0x80000000U)
#define TRGMUX_APP_ADC12_5_LK_SHIFT              (31U)
#define TRGMUX_APP_ADC12_5_LK_WIDTH              (1U)
#define TRGMUX_APP_ADC12_5_LK(x)                 (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_ADC12_5_LK_SHIFT)) & TRGMUX_APP_ADC12_5_LK_MASK)
/*! @} */

/*! @name ADC12_6 - TRGMUX ADC12_6 */
/*! @{ */

#define TRGMUX_APP_ADC12_6_SEL0_MASK             (0x7FU)
#define TRGMUX_APP_ADC12_6_SEL0_SHIFT            (0U)
#define TRGMUX_APP_ADC12_6_SEL0_WIDTH            (7U)
#define TRGMUX_APP_ADC12_6_SEL0(x)               (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_ADC12_6_SEL0_SHIFT)) & TRGMUX_APP_ADC12_6_SEL0_MASK)

#define TRGMUX_APP_ADC12_6_SEL1_MASK             (0x7F00U)
#define TRGMUX_APP_ADC12_6_SEL1_SHIFT            (8U)
#define TRGMUX_APP_ADC12_6_SEL1_WIDTH            (7U)
#define TRGMUX_APP_ADC12_6_SEL1(x)               (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_ADC12_6_SEL1_SHIFT)) & TRGMUX_APP_ADC12_6_SEL1_MASK)

#define TRGMUX_APP_ADC12_6_SEL2_MASK             (0x7F0000U)
#define TRGMUX_APP_ADC12_6_SEL2_SHIFT            (16U)
#define TRGMUX_APP_ADC12_6_SEL2_WIDTH            (7U)
#define TRGMUX_APP_ADC12_6_SEL2(x)               (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_ADC12_6_SEL2_SHIFT)) & TRGMUX_APP_ADC12_6_SEL2_MASK)

#define TRGMUX_APP_ADC12_6_LK_MASK               (0x80000000U)
#define TRGMUX_APP_ADC12_6_LK_SHIFT              (31U)
#define TRGMUX_APP_ADC12_6_LK_WIDTH              (1U)
#define TRGMUX_APP_ADC12_6_LK(x)                 (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_ADC12_6_LK_SHIFT)) & TRGMUX_APP_ADC12_6_LK_MASK)
/*! @} */

/*! @name SD_0 - TRGMUX SD_0 */
/*! @{ */

#define TRGMUX_APP_SD_0_SEL0_MASK                (0x7FU)
#define TRGMUX_APP_SD_0_SEL0_SHIFT               (0U)
#define TRGMUX_APP_SD_0_SEL0_WIDTH               (7U)
#define TRGMUX_APP_SD_0_SEL0(x)                  (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_SD_0_SEL0_SHIFT)) & TRGMUX_APP_SD_0_SEL0_MASK)

#define TRGMUX_APP_SD_0_LK_MASK                  (0x80000000U)
#define TRGMUX_APP_SD_0_LK_SHIFT                 (31U)
#define TRGMUX_APP_SD_0_LK_WIDTH                 (1U)
#define TRGMUX_APP_SD_0_LK(x)                    (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_SD_0_LK_SHIFT)) & TRGMUX_APP_SD_0_LK_MASK)
/*! @} */

/*! @name SD_1 - TRGMUX SD_1 */
/*! @{ */

#define TRGMUX_APP_SD_1_SEL0_MASK                (0x7FU)
#define TRGMUX_APP_SD_1_SEL0_SHIFT               (0U)
#define TRGMUX_APP_SD_1_SEL0_WIDTH               (7U)
#define TRGMUX_APP_SD_1_SEL0(x)                  (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_SD_1_SEL0_SHIFT)) & TRGMUX_APP_SD_1_SEL0_MASK)

#define TRGMUX_APP_SD_1_LK_MASK                  (0x80000000U)
#define TRGMUX_APP_SD_1_LK_SHIFT                 (31U)
#define TRGMUX_APP_SD_1_LK_WIDTH                 (1U)
#define TRGMUX_APP_SD_1_LK(x)                    (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_SD_1_LK_SHIFT)) & TRGMUX_APP_SD_1_LK_MASK)
/*! @} */

/*! @name SD_2 - TRGMUX SD_2 */
/*! @{ */

#define TRGMUX_APP_SD_2_SEL0_MASK                (0x7FU)
#define TRGMUX_APP_SD_2_SEL0_SHIFT               (0U)
#define TRGMUX_APP_SD_2_SEL0_WIDTH               (7U)
#define TRGMUX_APP_SD_2_SEL0(x)                  (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_SD_2_SEL0_SHIFT)) & TRGMUX_APP_SD_2_SEL0_MASK)

#define TRGMUX_APP_SD_2_LK_MASK                  (0x80000000U)
#define TRGMUX_APP_SD_2_LK_SHIFT                 (31U)
#define TRGMUX_APP_SD_2_LK_WIDTH                 (1U)
#define TRGMUX_APP_SD_2_LK(x)                    (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_SD_2_LK_SHIFT)) & TRGMUX_APP_SD_2_LK_MASK)
/*! @} */

/*! @name SD_3 - TRGMUX SD_3 */
/*! @{ */

#define TRGMUX_APP_SD_3_SEL0_MASK                (0x7FU)
#define TRGMUX_APP_SD_3_SEL0_SHIFT               (0U)
#define TRGMUX_APP_SD_3_SEL0_WIDTH               (7U)
#define TRGMUX_APP_SD_3_SEL0(x)                  (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_SD_3_SEL0_SHIFT)) & TRGMUX_APP_SD_3_SEL0_MASK)

#define TRGMUX_APP_SD_3_LK_MASK                  (0x80000000U)
#define TRGMUX_APP_SD_3_LK_SHIFT                 (31U)
#define TRGMUX_APP_SD_3_LK_WIDTH                 (1U)
#define TRGMUX_APP_SD_3_LK(x)                    (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_SD_3_LK_SHIFT)) & TRGMUX_APP_SD_3_LK_MASK)
/*! @} */

/*! @name LPCMP_0 - TRGMUX LPCMP_0 */
/*! @{ */

#define TRGMUX_APP_LPCMP_0_SEL0_MASK             (0x7FU)
#define TRGMUX_APP_LPCMP_0_SEL0_SHIFT            (0U)
#define TRGMUX_APP_LPCMP_0_SEL0_WIDTH            (7U)
#define TRGMUX_APP_LPCMP_0_SEL0(x)               (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_LPCMP_0_SEL0_SHIFT)) & TRGMUX_APP_LPCMP_0_SEL0_MASK)

#define TRGMUX_APP_LPCMP_0_LK_MASK               (0x80000000U)
#define TRGMUX_APP_LPCMP_0_LK_SHIFT              (31U)
#define TRGMUX_APP_LPCMP_0_LK_WIDTH              (1U)
#define TRGMUX_APP_LPCMP_0_LK(x)                 (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_LPCMP_0_LK_SHIFT)) & TRGMUX_APP_LPCMP_0_LK_MASK)
/*! @} */

/*! @name LPCMP_1 - TRGMUX LPCMP_1 */
/*! @{ */

#define TRGMUX_APP_LPCMP_1_SEL0_MASK             (0x7FU)
#define TRGMUX_APP_LPCMP_1_SEL0_SHIFT            (0U)
#define TRGMUX_APP_LPCMP_1_SEL0_WIDTH            (7U)
#define TRGMUX_APP_LPCMP_1_SEL0(x)               (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_LPCMP_1_SEL0_SHIFT)) & TRGMUX_APP_LPCMP_1_SEL0_MASK)

#define TRGMUX_APP_LPCMP_1_LK_MASK               (0x80000000U)
#define TRGMUX_APP_LPCMP_1_LK_SHIFT              (31U)
#define TRGMUX_APP_LPCMP_1_LK_WIDTH              (1U)
#define TRGMUX_APP_LPCMP_1_LK(x)                 (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_LPCMP_1_LK_SHIFT)) & TRGMUX_APP_LPCMP_1_LK_MASK)
/*! @} */

/*! @name BCTU_0 - TRGMUX BCTU_0 */
/*! @{ */

#define TRGMUX_APP_BCTU_0_SEL0_MASK              (0x7FU)
#define TRGMUX_APP_BCTU_0_SEL0_SHIFT             (0U)
#define TRGMUX_APP_BCTU_0_SEL0_WIDTH             (7U)
#define TRGMUX_APP_BCTU_0_SEL0(x)                (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_BCTU_0_SEL0_SHIFT)) & TRGMUX_APP_BCTU_0_SEL0_MASK)

#define TRGMUX_APP_BCTU_0_SEL1_MASK              (0x7F00U)
#define TRGMUX_APP_BCTU_0_SEL1_SHIFT             (8U)
#define TRGMUX_APP_BCTU_0_SEL1_WIDTH             (7U)
#define TRGMUX_APP_BCTU_0_SEL1(x)                (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_BCTU_0_SEL1_SHIFT)) & TRGMUX_APP_BCTU_0_SEL1_MASK)

#define TRGMUX_APP_BCTU_0_SEL2_MASK              (0x7F0000U)
#define TRGMUX_APP_BCTU_0_SEL2_SHIFT             (16U)
#define TRGMUX_APP_BCTU_0_SEL2_WIDTH             (7U)
#define TRGMUX_APP_BCTU_0_SEL2(x)                (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_BCTU_0_SEL2_SHIFT)) & TRGMUX_APP_BCTU_0_SEL2_MASK)

#define TRGMUX_APP_BCTU_0_LK_MASK                (0x80000000U)
#define TRGMUX_APP_BCTU_0_LK_SHIFT               (31U)
#define TRGMUX_APP_BCTU_0_LK_WIDTH               (1U)
#define TRGMUX_APP_BCTU_0_LK(x)                  (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_BCTU_0_LK_SHIFT)) & TRGMUX_APP_BCTU_0_LK_MASK)
/*! @} */

/*! @name BCTU_1 - TRGMUX BCTU_1 */
/*! @{ */

#define TRGMUX_APP_BCTU_1_SEL0_MASK              (0x7FU)
#define TRGMUX_APP_BCTU_1_SEL0_SHIFT             (0U)
#define TRGMUX_APP_BCTU_1_SEL0_WIDTH             (7U)
#define TRGMUX_APP_BCTU_1_SEL0(x)                (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_BCTU_1_SEL0_SHIFT)) & TRGMUX_APP_BCTU_1_SEL0_MASK)

#define TRGMUX_APP_BCTU_1_SEL1_MASK              (0x7F00U)
#define TRGMUX_APP_BCTU_1_SEL1_SHIFT             (8U)
#define TRGMUX_APP_BCTU_1_SEL1_WIDTH             (7U)
#define TRGMUX_APP_BCTU_1_SEL1(x)                (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_BCTU_1_SEL1_SHIFT)) & TRGMUX_APP_BCTU_1_SEL1_MASK)

#define TRGMUX_APP_BCTU_1_SEL2_MASK              (0x7F0000U)
#define TRGMUX_APP_BCTU_1_SEL2_SHIFT             (16U)
#define TRGMUX_APP_BCTU_1_SEL2_WIDTH             (7U)
#define TRGMUX_APP_BCTU_1_SEL2(x)                (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_BCTU_1_SEL2_SHIFT)) & TRGMUX_APP_BCTU_1_SEL2_MASK)

#define TRGMUX_APP_BCTU_1_LK_MASK                (0x80000000U)
#define TRGMUX_APP_BCTU_1_LK_SHIFT               (31U)
#define TRGMUX_APP_BCTU_1_LK_WIDTH               (1U)
#define TRGMUX_APP_BCTU_1_LK(x)                  (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_BCTU_1_LK_SHIFT)) & TRGMUX_APP_BCTU_1_LK_MASK)
/*! @} */

/*! @name SWG_0 - TRGMUX SWG_0 */
/*! @{ */

#define TRGMUX_APP_SWG_0_SEL0_MASK               (0x7FU)
#define TRGMUX_APP_SWG_0_SEL0_SHIFT              (0U)
#define TRGMUX_APP_SWG_0_SEL0_WIDTH              (7U)
#define TRGMUX_APP_SWG_0_SEL0(x)                 (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_SWG_0_SEL0_SHIFT)) & TRGMUX_APP_SWG_0_SEL0_MASK)

#define TRGMUX_APP_SWG_0_LK_MASK                 (0x80000000U)
#define TRGMUX_APP_SWG_0_LK_SHIFT                (31U)
#define TRGMUX_APP_SWG_0_LK_WIDTH                (1U)
#define TRGMUX_APP_SWG_0_LK(x)                   (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_SWG_0_LK_SHIFT)) & TRGMUX_APP_SWG_0_LK_MASK)
/*! @} */

/*! @name SWG_1 - TRGMUX SWG_1 */
/*! @{ */

#define TRGMUX_APP_SWG_1_SEL0_MASK               (0x7FU)
#define TRGMUX_APP_SWG_1_SEL0_SHIFT              (0U)
#define TRGMUX_APP_SWG_1_SEL0_WIDTH              (7U)
#define TRGMUX_APP_SWG_1_SEL0(x)                 (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_SWG_1_SEL0_SHIFT)) & TRGMUX_APP_SWG_1_SEL0_MASK)

#define TRGMUX_APP_SWG_1_LK_MASK                 (0x80000000U)
#define TRGMUX_APP_SWG_1_LK_SHIFT                (31U)
#define TRGMUX_APP_SWG_1_LK_WIDTH                (1U)
#define TRGMUX_APP_SWG_1_LK(x)                   (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_SWG_1_LK_SHIFT)) & TRGMUX_APP_SWG_1_LK_MASK)
/*! @} */

/*! @name EMIOS012_ODIS - TRGMUX eMIOS012_ODIS */
/*! @{ */

#define TRGMUX_APP_EMIOS012_ODIS_SEL0_MASK       (0x7FU)
#define TRGMUX_APP_EMIOS012_ODIS_SEL0_SHIFT      (0U)
#define TRGMUX_APP_EMIOS012_ODIS_SEL0_WIDTH      (7U)
#define TRGMUX_APP_EMIOS012_ODIS_SEL0(x)         (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_EMIOS012_ODIS_SEL0_SHIFT)) & TRGMUX_APP_EMIOS012_ODIS_SEL0_MASK)

#define TRGMUX_APP_EMIOS012_ODIS_SEL1_MASK       (0x7F00U)
#define TRGMUX_APP_EMIOS012_ODIS_SEL1_SHIFT      (8U)
#define TRGMUX_APP_EMIOS012_ODIS_SEL1_WIDTH      (7U)
#define TRGMUX_APP_EMIOS012_ODIS_SEL1(x)         (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_EMIOS012_ODIS_SEL1_SHIFT)) & TRGMUX_APP_EMIOS012_ODIS_SEL1_MASK)

#define TRGMUX_APP_EMIOS012_ODIS_SEL2_MASK       (0x7F0000U)
#define TRGMUX_APP_EMIOS012_ODIS_SEL2_SHIFT      (16U)
#define TRGMUX_APP_EMIOS012_ODIS_SEL2_WIDTH      (7U)
#define TRGMUX_APP_EMIOS012_ODIS_SEL2(x)         (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_EMIOS012_ODIS_SEL2_SHIFT)) & TRGMUX_APP_EMIOS012_ODIS_SEL2_MASK)

#define TRGMUX_APP_EMIOS012_ODIS_SEL3_MASK       (0x7F000000U)
#define TRGMUX_APP_EMIOS012_ODIS_SEL3_SHIFT      (24U)
#define TRGMUX_APP_EMIOS012_ODIS_SEL3_WIDTH      (7U)
#define TRGMUX_APP_EMIOS012_ODIS_SEL3(x)         (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_EMIOS012_ODIS_SEL3_SHIFT)) & TRGMUX_APP_EMIOS012_ODIS_SEL3_MASK)

#define TRGMUX_APP_EMIOS012_ODIS_LK_MASK         (0x80000000U)
#define TRGMUX_APP_EMIOS012_ODIS_LK_SHIFT        (31U)
#define TRGMUX_APP_EMIOS012_ODIS_LK_WIDTH        (1U)
#define TRGMUX_APP_EMIOS012_ODIS_LK(x)           (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_EMIOS012_ODIS_LK_SHIFT)) & TRGMUX_APP_EMIOS012_ODIS_LK_MASK)
/*! @} */

/*! @name EMIOS0_IPP_0 - TRGMUX eMIOS0_ipp_0 */
/*! @{ */

#define TRGMUX_APP_EMIOS0_IPP_0_SEL0_MASK        (0x7FU)
#define TRGMUX_APP_EMIOS0_IPP_0_SEL0_SHIFT       (0U)
#define TRGMUX_APP_EMIOS0_IPP_0_SEL0_WIDTH       (7U)
#define TRGMUX_APP_EMIOS0_IPP_0_SEL0(x)          (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_EMIOS0_IPP_0_SEL0_SHIFT)) & TRGMUX_APP_EMIOS0_IPP_0_SEL0_MASK)

#define TRGMUX_APP_EMIOS0_IPP_0_SEL1_MASK        (0x7F00U)
#define TRGMUX_APP_EMIOS0_IPP_0_SEL1_SHIFT       (8U)
#define TRGMUX_APP_EMIOS0_IPP_0_SEL1_WIDTH       (7U)
#define TRGMUX_APP_EMIOS0_IPP_0_SEL1(x)          (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_EMIOS0_IPP_0_SEL1_SHIFT)) & TRGMUX_APP_EMIOS0_IPP_0_SEL1_MASK)

#define TRGMUX_APP_EMIOS0_IPP_0_SEL2_MASK        (0x7F0000U)
#define TRGMUX_APP_EMIOS0_IPP_0_SEL2_SHIFT       (16U)
#define TRGMUX_APP_EMIOS0_IPP_0_SEL2_WIDTH       (7U)
#define TRGMUX_APP_EMIOS0_IPP_0_SEL2(x)          (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_EMIOS0_IPP_0_SEL2_SHIFT)) & TRGMUX_APP_EMIOS0_IPP_0_SEL2_MASK)

#define TRGMUX_APP_EMIOS0_IPP_0_SEL3_MASK        (0x7F000000U)
#define TRGMUX_APP_EMIOS0_IPP_0_SEL3_SHIFT       (24U)
#define TRGMUX_APP_EMIOS0_IPP_0_SEL3_WIDTH       (7U)
#define TRGMUX_APP_EMIOS0_IPP_0_SEL3(x)          (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_EMIOS0_IPP_0_SEL3_SHIFT)) & TRGMUX_APP_EMIOS0_IPP_0_SEL3_MASK)

#define TRGMUX_APP_EMIOS0_IPP_0_LK_MASK          (0x80000000U)
#define TRGMUX_APP_EMIOS0_IPP_0_LK_SHIFT         (31U)
#define TRGMUX_APP_EMIOS0_IPP_0_LK_WIDTH         (1U)
#define TRGMUX_APP_EMIOS0_IPP_0_LK(x)            (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_EMIOS0_IPP_0_LK_SHIFT)) & TRGMUX_APP_EMIOS0_IPP_0_LK_MASK)
/*! @} */

/*! @name EMIOS0_IPP_1 - TRGMUX eMIOS0_ipp_1 */
/*! @{ */

#define TRGMUX_APP_EMIOS0_IPP_1_SEL0_MASK        (0x7FU)
#define TRGMUX_APP_EMIOS0_IPP_1_SEL0_SHIFT       (0U)
#define TRGMUX_APP_EMIOS0_IPP_1_SEL0_WIDTH       (7U)
#define TRGMUX_APP_EMIOS0_IPP_1_SEL0(x)          (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_EMIOS0_IPP_1_SEL0_SHIFT)) & TRGMUX_APP_EMIOS0_IPP_1_SEL0_MASK)

#define TRGMUX_APP_EMIOS0_IPP_1_SEL1_MASK        (0x7F00U)
#define TRGMUX_APP_EMIOS0_IPP_1_SEL1_SHIFT       (8U)
#define TRGMUX_APP_EMIOS0_IPP_1_SEL1_WIDTH       (7U)
#define TRGMUX_APP_EMIOS0_IPP_1_SEL1(x)          (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_EMIOS0_IPP_1_SEL1_SHIFT)) & TRGMUX_APP_EMIOS0_IPP_1_SEL1_MASK)

#define TRGMUX_APP_EMIOS0_IPP_1_SEL2_MASK        (0x7F0000U)
#define TRGMUX_APP_EMIOS0_IPP_1_SEL2_SHIFT       (16U)
#define TRGMUX_APP_EMIOS0_IPP_1_SEL2_WIDTH       (7U)
#define TRGMUX_APP_EMIOS0_IPP_1_SEL2(x)          (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_EMIOS0_IPP_1_SEL2_SHIFT)) & TRGMUX_APP_EMIOS0_IPP_1_SEL2_MASK)

#define TRGMUX_APP_EMIOS0_IPP_1_SEL3_MASK        (0x7F000000U)
#define TRGMUX_APP_EMIOS0_IPP_1_SEL3_SHIFT       (24U)
#define TRGMUX_APP_EMIOS0_IPP_1_SEL3_WIDTH       (7U)
#define TRGMUX_APP_EMIOS0_IPP_1_SEL3(x)          (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_EMIOS0_IPP_1_SEL3_SHIFT)) & TRGMUX_APP_EMIOS0_IPP_1_SEL3_MASK)

#define TRGMUX_APP_EMIOS0_IPP_1_LK_MASK          (0x80000000U)
#define TRGMUX_APP_EMIOS0_IPP_1_LK_SHIFT         (31U)
#define TRGMUX_APP_EMIOS0_IPP_1_LK_WIDTH         (1U)
#define TRGMUX_APP_EMIOS0_IPP_1_LK(x)            (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_EMIOS0_IPP_1_LK_SHIFT)) & TRGMUX_APP_EMIOS0_IPP_1_LK_MASK)
/*! @} */

/*! @name EMIOS0_IPP_2 - TRGMUX eMIOS0_ipp_2 */
/*! @{ */

#define TRGMUX_APP_EMIOS0_IPP_2_SEL0_MASK        (0x7FU)
#define TRGMUX_APP_EMIOS0_IPP_2_SEL0_SHIFT       (0U)
#define TRGMUX_APP_EMIOS0_IPP_2_SEL0_WIDTH       (7U)
#define TRGMUX_APP_EMIOS0_IPP_2_SEL0(x)          (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_EMIOS0_IPP_2_SEL0_SHIFT)) & TRGMUX_APP_EMIOS0_IPP_2_SEL0_MASK)

#define TRGMUX_APP_EMIOS0_IPP_2_SEL1_MASK        (0x7F00U)
#define TRGMUX_APP_EMIOS0_IPP_2_SEL1_SHIFT       (8U)
#define TRGMUX_APP_EMIOS0_IPP_2_SEL1_WIDTH       (7U)
#define TRGMUX_APP_EMIOS0_IPP_2_SEL1(x)          (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_EMIOS0_IPP_2_SEL1_SHIFT)) & TRGMUX_APP_EMIOS0_IPP_2_SEL1_MASK)

#define TRGMUX_APP_EMIOS0_IPP_2_SEL2_MASK        (0x7F0000U)
#define TRGMUX_APP_EMIOS0_IPP_2_SEL2_SHIFT       (16U)
#define TRGMUX_APP_EMIOS0_IPP_2_SEL2_WIDTH       (7U)
#define TRGMUX_APP_EMIOS0_IPP_2_SEL2(x)          (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_EMIOS0_IPP_2_SEL2_SHIFT)) & TRGMUX_APP_EMIOS0_IPP_2_SEL2_MASK)

#define TRGMUX_APP_EMIOS0_IPP_2_SEL3_MASK        (0x7F000000U)
#define TRGMUX_APP_EMIOS0_IPP_2_SEL3_SHIFT       (24U)
#define TRGMUX_APP_EMIOS0_IPP_2_SEL3_WIDTH       (7U)
#define TRGMUX_APP_EMIOS0_IPP_2_SEL3(x)          (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_EMIOS0_IPP_2_SEL3_SHIFT)) & TRGMUX_APP_EMIOS0_IPP_2_SEL3_MASK)

#define TRGMUX_APP_EMIOS0_IPP_2_LK_MASK          (0x80000000U)
#define TRGMUX_APP_EMIOS0_IPP_2_LK_SHIFT         (31U)
#define TRGMUX_APP_EMIOS0_IPP_2_LK_WIDTH         (1U)
#define TRGMUX_APP_EMIOS0_IPP_2_LK(x)            (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_EMIOS0_IPP_2_LK_SHIFT)) & TRGMUX_APP_EMIOS0_IPP_2_LK_MASK)
/*! @} */

/*! @name EMIOS0_IPP_3 - TRGMUX eMIOS0_ipp_3 */
/*! @{ */

#define TRGMUX_APP_EMIOS0_IPP_3_SEL0_MASK        (0x7FU)
#define TRGMUX_APP_EMIOS0_IPP_3_SEL0_SHIFT       (0U)
#define TRGMUX_APP_EMIOS0_IPP_3_SEL0_WIDTH       (7U)
#define TRGMUX_APP_EMIOS0_IPP_3_SEL0(x)          (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_EMIOS0_IPP_3_SEL0_SHIFT)) & TRGMUX_APP_EMIOS0_IPP_3_SEL0_MASK)

#define TRGMUX_APP_EMIOS0_IPP_3_SEL1_MASK        (0x7F00U)
#define TRGMUX_APP_EMIOS0_IPP_3_SEL1_SHIFT       (8U)
#define TRGMUX_APP_EMIOS0_IPP_3_SEL1_WIDTH       (7U)
#define TRGMUX_APP_EMIOS0_IPP_3_SEL1(x)          (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_EMIOS0_IPP_3_SEL1_SHIFT)) & TRGMUX_APP_EMIOS0_IPP_3_SEL1_MASK)

#define TRGMUX_APP_EMIOS0_IPP_3_LK_MASK          (0x80000000U)
#define TRGMUX_APP_EMIOS0_IPP_3_LK_SHIFT         (31U)
#define TRGMUX_APP_EMIOS0_IPP_3_LK_WIDTH         (1U)
#define TRGMUX_APP_EMIOS0_IPP_3_LK(x)            (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_EMIOS0_IPP_3_LK_SHIFT)) & TRGMUX_APP_EMIOS0_IPP_3_LK_MASK)
/*! @} */

/*! @name ETPU_A_INPUT - TRGMUX eTPU_A_input */
/*! @{ */

#define TRGMUX_APP_ETPU_A_INPUT_SEL0_MASK        (0x7FU)
#define TRGMUX_APP_ETPU_A_INPUT_SEL0_SHIFT       (0U)
#define TRGMUX_APP_ETPU_A_INPUT_SEL0_WIDTH       (7U)
#define TRGMUX_APP_ETPU_A_INPUT_SEL0(x)          (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_ETPU_A_INPUT_SEL0_SHIFT)) & TRGMUX_APP_ETPU_A_INPUT_SEL0_MASK)

#define TRGMUX_APP_ETPU_A_INPUT_SEL1_MASK        (0x7F00U)
#define TRGMUX_APP_ETPU_A_INPUT_SEL1_SHIFT       (8U)
#define TRGMUX_APP_ETPU_A_INPUT_SEL1_WIDTH       (7U)
#define TRGMUX_APP_ETPU_A_INPUT_SEL1(x)          (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_ETPU_A_INPUT_SEL1_SHIFT)) & TRGMUX_APP_ETPU_A_INPUT_SEL1_MASK)

#define TRGMUX_APP_ETPU_A_INPUT_SEL2_MASK        (0x7F0000U)
#define TRGMUX_APP_ETPU_A_INPUT_SEL2_SHIFT       (16U)
#define TRGMUX_APP_ETPU_A_INPUT_SEL2_WIDTH       (7U)
#define TRGMUX_APP_ETPU_A_INPUT_SEL2(x)          (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_ETPU_A_INPUT_SEL2_SHIFT)) & TRGMUX_APP_ETPU_A_INPUT_SEL2_MASK)

#define TRGMUX_APP_ETPU_A_INPUT_SEL3_MASK        (0x7F000000U)
#define TRGMUX_APP_ETPU_A_INPUT_SEL3_SHIFT       (24U)
#define TRGMUX_APP_ETPU_A_INPUT_SEL3_WIDTH       (7U)
#define TRGMUX_APP_ETPU_A_INPUT_SEL3(x)          (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_ETPU_A_INPUT_SEL3_SHIFT)) & TRGMUX_APP_ETPU_A_INPUT_SEL3_MASK)

#define TRGMUX_APP_ETPU_A_INPUT_LK_MASK          (0x80000000U)
#define TRGMUX_APP_ETPU_A_INPUT_LK_SHIFT         (31U)
#define TRGMUX_APP_ETPU_A_INPUT_LK_WIDTH         (1U)
#define TRGMUX_APP_ETPU_A_INPUT_LK(x)            (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_ETPU_A_INPUT_LK_SHIFT)) & TRGMUX_APP_ETPU_A_INPUT_LK_MASK)
/*! @} */

/*! @name ETPU_AB_INPUT - TRGMUX eTPU_AB_input */
/*! @{ */

#define TRGMUX_APP_ETPU_AB_INPUT_SEL0_MASK       (0x7FU)
#define TRGMUX_APP_ETPU_AB_INPUT_SEL0_SHIFT      (0U)
#define TRGMUX_APP_ETPU_AB_INPUT_SEL0_WIDTH      (7U)
#define TRGMUX_APP_ETPU_AB_INPUT_SEL0(x)         (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_ETPU_AB_INPUT_SEL0_SHIFT)) & TRGMUX_APP_ETPU_AB_INPUT_SEL0_MASK)

#define TRGMUX_APP_ETPU_AB_INPUT_SEL1_MASK       (0x7F00U)
#define TRGMUX_APP_ETPU_AB_INPUT_SEL1_SHIFT      (8U)
#define TRGMUX_APP_ETPU_AB_INPUT_SEL1_WIDTH      (7U)
#define TRGMUX_APP_ETPU_AB_INPUT_SEL1(x)         (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_ETPU_AB_INPUT_SEL1_SHIFT)) & TRGMUX_APP_ETPU_AB_INPUT_SEL1_MASK)

#define TRGMUX_APP_ETPU_AB_INPUT_SEL2_MASK       (0x7F0000U)
#define TRGMUX_APP_ETPU_AB_INPUT_SEL2_SHIFT      (16U)
#define TRGMUX_APP_ETPU_AB_INPUT_SEL2_WIDTH      (7U)
#define TRGMUX_APP_ETPU_AB_INPUT_SEL2(x)         (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_ETPU_AB_INPUT_SEL2_SHIFT)) & TRGMUX_APP_ETPU_AB_INPUT_SEL2_MASK)

#define TRGMUX_APP_ETPU_AB_INPUT_SEL3_MASK       (0x7F000000U)
#define TRGMUX_APP_ETPU_AB_INPUT_SEL3_SHIFT      (24U)
#define TRGMUX_APP_ETPU_AB_INPUT_SEL3_WIDTH      (7U)
#define TRGMUX_APP_ETPU_AB_INPUT_SEL3(x)         (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_ETPU_AB_INPUT_SEL3_SHIFT)) & TRGMUX_APP_ETPU_AB_INPUT_SEL3_MASK)

#define TRGMUX_APP_ETPU_AB_INPUT_LK_MASK         (0x80000000U)
#define TRGMUX_APP_ETPU_AB_INPUT_LK_SHIFT        (31U)
#define TRGMUX_APP_ETPU_AB_INPUT_LK_WIDTH        (1U)
#define TRGMUX_APP_ETPU_AB_INPUT_LK(x)           (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_ETPU_AB_INPUT_LK_SHIFT)) & TRGMUX_APP_ETPU_AB_INPUT_LK_MASK)
/*! @} */

/*! @name ETPU_B_INPUT - TRGMUX eTPU_B_input */
/*! @{ */

#define TRGMUX_APP_ETPU_B_INPUT_SEL0_MASK        (0x7FU)
#define TRGMUX_APP_ETPU_B_INPUT_SEL0_SHIFT       (0U)
#define TRGMUX_APP_ETPU_B_INPUT_SEL0_WIDTH       (7U)
#define TRGMUX_APP_ETPU_B_INPUT_SEL0(x)          (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_ETPU_B_INPUT_SEL0_SHIFT)) & TRGMUX_APP_ETPU_B_INPUT_SEL0_MASK)

#define TRGMUX_APP_ETPU_B_INPUT_SEL1_MASK        (0x7F00U)
#define TRGMUX_APP_ETPU_B_INPUT_SEL1_SHIFT       (8U)
#define TRGMUX_APP_ETPU_B_INPUT_SEL1_WIDTH       (7U)
#define TRGMUX_APP_ETPU_B_INPUT_SEL1(x)          (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_ETPU_B_INPUT_SEL1_SHIFT)) & TRGMUX_APP_ETPU_B_INPUT_SEL1_MASK)

#define TRGMUX_APP_ETPU_B_INPUT_SEL2_MASK        (0x7F0000U)
#define TRGMUX_APP_ETPU_B_INPUT_SEL2_SHIFT       (16U)
#define TRGMUX_APP_ETPU_B_INPUT_SEL2_WIDTH       (7U)
#define TRGMUX_APP_ETPU_B_INPUT_SEL2(x)          (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_ETPU_B_INPUT_SEL2_SHIFT)) & TRGMUX_APP_ETPU_B_INPUT_SEL2_MASK)

#define TRGMUX_APP_ETPU_B_INPUT_SEL3_MASK        (0x7F000000U)
#define TRGMUX_APP_ETPU_B_INPUT_SEL3_SHIFT       (24U)
#define TRGMUX_APP_ETPU_B_INPUT_SEL3_WIDTH       (7U)
#define TRGMUX_APP_ETPU_B_INPUT_SEL3(x)          (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_ETPU_B_INPUT_SEL3_SHIFT)) & TRGMUX_APP_ETPU_B_INPUT_SEL3_MASK)

#define TRGMUX_APP_ETPU_B_INPUT_LK_MASK          (0x80000000U)
#define TRGMUX_APP_ETPU_B_INPUT_LK_SHIFT         (31U)
#define TRGMUX_APP_ETPU_B_INPUT_LK_WIDTH         (1U)
#define TRGMUX_APP_ETPU_B_INPUT_LK(x)            (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_ETPU_B_INPUT_LK_SHIFT)) & TRGMUX_APP_ETPU_B_INPUT_LK_MASK)
/*! @} */

/*! @name PWM0_FAULT - TRGMUX PWM0_fault */
/*! @{ */

#define TRGMUX_APP_PWM0_FAULT_SEL0_MASK          (0x7FU)
#define TRGMUX_APP_PWM0_FAULT_SEL0_SHIFT         (0U)
#define TRGMUX_APP_PWM0_FAULT_SEL0_WIDTH         (7U)
#define TRGMUX_APP_PWM0_FAULT_SEL0(x)            (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_PWM0_FAULT_SEL0_SHIFT)) & TRGMUX_APP_PWM0_FAULT_SEL0_MASK)

#define TRGMUX_APP_PWM0_FAULT_SEL1_MASK          (0x7F00U)
#define TRGMUX_APP_PWM0_FAULT_SEL1_SHIFT         (8U)
#define TRGMUX_APP_PWM0_FAULT_SEL1_WIDTH         (7U)
#define TRGMUX_APP_PWM0_FAULT_SEL1(x)            (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_PWM0_FAULT_SEL1_SHIFT)) & TRGMUX_APP_PWM0_FAULT_SEL1_MASK)

#define TRGMUX_APP_PWM0_FAULT_SEL2_MASK          (0x7F0000U)
#define TRGMUX_APP_PWM0_FAULT_SEL2_SHIFT         (16U)
#define TRGMUX_APP_PWM0_FAULT_SEL2_WIDTH         (7U)
#define TRGMUX_APP_PWM0_FAULT_SEL2(x)            (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_PWM0_FAULT_SEL2_SHIFT)) & TRGMUX_APP_PWM0_FAULT_SEL2_MASK)

#define TRGMUX_APP_PWM0_FAULT_SEL3_MASK          (0x7F000000U)
#define TRGMUX_APP_PWM0_FAULT_SEL3_SHIFT         (24U)
#define TRGMUX_APP_PWM0_FAULT_SEL3_WIDTH         (7U)
#define TRGMUX_APP_PWM0_FAULT_SEL3(x)            (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_PWM0_FAULT_SEL3_SHIFT)) & TRGMUX_APP_PWM0_FAULT_SEL3_MASK)

#define TRGMUX_APP_PWM0_FAULT_LK_MASK            (0x80000000U)
#define TRGMUX_APP_PWM0_FAULT_LK_SHIFT           (31U)
#define TRGMUX_APP_PWM0_FAULT_LK_WIDTH           (1U)
#define TRGMUX_APP_PWM0_FAULT_LK(x)              (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_PWM0_FAULT_LK_SHIFT)) & TRGMUX_APP_PWM0_FAULT_LK_MASK)
/*! @} */

/*! @name PWM1_FAULT - TRGMUX PWM1_fault */
/*! @{ */

#define TRGMUX_APP_PWM1_FAULT_SEL0_MASK          (0x7FU)
#define TRGMUX_APP_PWM1_FAULT_SEL0_SHIFT         (0U)
#define TRGMUX_APP_PWM1_FAULT_SEL0_WIDTH         (7U)
#define TRGMUX_APP_PWM1_FAULT_SEL0(x)            (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_PWM1_FAULT_SEL0_SHIFT)) & TRGMUX_APP_PWM1_FAULT_SEL0_MASK)

#define TRGMUX_APP_PWM1_FAULT_SEL1_MASK          (0x7F00U)
#define TRGMUX_APP_PWM1_FAULT_SEL1_SHIFT         (8U)
#define TRGMUX_APP_PWM1_FAULT_SEL1_WIDTH         (7U)
#define TRGMUX_APP_PWM1_FAULT_SEL1(x)            (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_PWM1_FAULT_SEL1_SHIFT)) & TRGMUX_APP_PWM1_FAULT_SEL1_MASK)

#define TRGMUX_APP_PWM1_FAULT_SEL2_MASK          (0x7F0000U)
#define TRGMUX_APP_PWM1_FAULT_SEL2_SHIFT         (16U)
#define TRGMUX_APP_PWM1_FAULT_SEL2_WIDTH         (7U)
#define TRGMUX_APP_PWM1_FAULT_SEL2(x)            (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_PWM1_FAULT_SEL2_SHIFT)) & TRGMUX_APP_PWM1_FAULT_SEL2_MASK)

#define TRGMUX_APP_PWM1_FAULT_SEL3_MASK          (0x7F000000U)
#define TRGMUX_APP_PWM1_FAULT_SEL3_SHIFT         (24U)
#define TRGMUX_APP_PWM1_FAULT_SEL3_WIDTH         (7U)
#define TRGMUX_APP_PWM1_FAULT_SEL3(x)            (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_PWM1_FAULT_SEL3_SHIFT)) & TRGMUX_APP_PWM1_FAULT_SEL3_MASK)

#define TRGMUX_APP_PWM1_FAULT_LK_MASK            (0x80000000U)
#define TRGMUX_APP_PWM1_FAULT_LK_SHIFT           (31U)
#define TRGMUX_APP_PWM1_FAULT_LK_WIDTH           (1U)
#define TRGMUX_APP_PWM1_FAULT_LK(x)              (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_PWM1_FAULT_LK_SHIFT)) & TRGMUX_APP_PWM1_FAULT_LK_MASK)
/*! @} */

/*! @name PWM_EXT_SYNC - TRGMUX PWM_EXT_SYNC */
/*! @{ */

#define TRGMUX_APP_PWM_EXT_SYNC_SEL0_MASK        (0x7FU)
#define TRGMUX_APP_PWM_EXT_SYNC_SEL0_SHIFT       (0U)
#define TRGMUX_APP_PWM_EXT_SYNC_SEL0_WIDTH       (7U)
#define TRGMUX_APP_PWM_EXT_SYNC_SEL0(x)          (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_PWM_EXT_SYNC_SEL0_SHIFT)) & TRGMUX_APP_PWM_EXT_SYNC_SEL0_MASK)

#define TRGMUX_APP_PWM_EXT_SYNC_SEL1_MASK        (0x7F00U)
#define TRGMUX_APP_PWM_EXT_SYNC_SEL1_SHIFT       (8U)
#define TRGMUX_APP_PWM_EXT_SYNC_SEL1_WIDTH       (7U)
#define TRGMUX_APP_PWM_EXT_SYNC_SEL1(x)          (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_PWM_EXT_SYNC_SEL1_SHIFT)) & TRGMUX_APP_PWM_EXT_SYNC_SEL1_MASK)

#define TRGMUX_APP_PWM_EXT_SYNC_SEL2_MASK        (0x7F0000U)
#define TRGMUX_APP_PWM_EXT_SYNC_SEL2_SHIFT       (16U)
#define TRGMUX_APP_PWM_EXT_SYNC_SEL2_WIDTH       (7U)
#define TRGMUX_APP_PWM_EXT_SYNC_SEL2(x)          (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_PWM_EXT_SYNC_SEL2_SHIFT)) & TRGMUX_APP_PWM_EXT_SYNC_SEL2_MASK)

#define TRGMUX_APP_PWM_EXT_SYNC_SEL3_MASK        (0x7F000000U)
#define TRGMUX_APP_PWM_EXT_SYNC_SEL3_SHIFT       (24U)
#define TRGMUX_APP_PWM_EXT_SYNC_SEL3_WIDTH       (7U)
#define TRGMUX_APP_PWM_EXT_SYNC_SEL3(x)          (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_PWM_EXT_SYNC_SEL3_SHIFT)) & TRGMUX_APP_PWM_EXT_SYNC_SEL3_MASK)

#define TRGMUX_APP_PWM_EXT_SYNC_LK_MASK          (0x80000000U)
#define TRGMUX_APP_PWM_EXT_SYNC_LK_SHIFT         (31U)
#define TRGMUX_APP_PWM_EXT_SYNC_LK_WIDTH         (1U)
#define TRGMUX_APP_PWM_EXT_SYNC_LK(x)            (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_PWM_EXT_SYNC_LK_SHIFT)) & TRGMUX_APP_PWM_EXT_SYNC_LK_MASK)
/*! @} */

/*! @name PWM_EXT_AB_0 - TRGMUX PWM_EXT_AB_0 */
/*! @{ */

#define TRGMUX_APP_PWM_EXT_AB_0_SEL0_MASK        (0x7FU)
#define TRGMUX_APP_PWM_EXT_AB_0_SEL0_SHIFT       (0U)
#define TRGMUX_APP_PWM_EXT_AB_0_SEL0_WIDTH       (7U)
#define TRGMUX_APP_PWM_EXT_AB_0_SEL0(x)          (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_PWM_EXT_AB_0_SEL0_SHIFT)) & TRGMUX_APP_PWM_EXT_AB_0_SEL0_MASK)

#define TRGMUX_APP_PWM_EXT_AB_0_SEL1_MASK        (0x7F00U)
#define TRGMUX_APP_PWM_EXT_AB_0_SEL1_SHIFT       (8U)
#define TRGMUX_APP_PWM_EXT_AB_0_SEL1_WIDTH       (7U)
#define TRGMUX_APP_PWM_EXT_AB_0_SEL1(x)          (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_PWM_EXT_AB_0_SEL1_SHIFT)) & TRGMUX_APP_PWM_EXT_AB_0_SEL1_MASK)

#define TRGMUX_APP_PWM_EXT_AB_0_SEL2_MASK        (0x7F0000U)
#define TRGMUX_APP_PWM_EXT_AB_0_SEL2_SHIFT       (16U)
#define TRGMUX_APP_PWM_EXT_AB_0_SEL2_WIDTH       (7U)
#define TRGMUX_APP_PWM_EXT_AB_0_SEL2(x)          (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_PWM_EXT_AB_0_SEL2_SHIFT)) & TRGMUX_APP_PWM_EXT_AB_0_SEL2_MASK)

#define TRGMUX_APP_PWM_EXT_AB_0_SEL3_MASK        (0x7F000000U)
#define TRGMUX_APP_PWM_EXT_AB_0_SEL3_SHIFT       (24U)
#define TRGMUX_APP_PWM_EXT_AB_0_SEL3_WIDTH       (7U)
#define TRGMUX_APP_PWM_EXT_AB_0_SEL3(x)          (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_PWM_EXT_AB_0_SEL3_SHIFT)) & TRGMUX_APP_PWM_EXT_AB_0_SEL3_MASK)

#define TRGMUX_APP_PWM_EXT_AB_0_LK_MASK          (0x80000000U)
#define TRGMUX_APP_PWM_EXT_AB_0_LK_SHIFT         (31U)
#define TRGMUX_APP_PWM_EXT_AB_0_LK_WIDTH         (1U)
#define TRGMUX_APP_PWM_EXT_AB_0_LK(x)            (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_PWM_EXT_AB_0_LK_SHIFT)) & TRGMUX_APP_PWM_EXT_AB_0_LK_MASK)
/*! @} */

/*! @name PWM_EXT_AB_1 - TRGMUX PWM_EXT_AB_1 */
/*! @{ */

#define TRGMUX_APP_PWM_EXT_AB_1_SEL0_MASK        (0x7FU)
#define TRGMUX_APP_PWM_EXT_AB_1_SEL0_SHIFT       (0U)
#define TRGMUX_APP_PWM_EXT_AB_1_SEL0_WIDTH       (7U)
#define TRGMUX_APP_PWM_EXT_AB_1_SEL0(x)          (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_PWM_EXT_AB_1_SEL0_SHIFT)) & TRGMUX_APP_PWM_EXT_AB_1_SEL0_MASK)

#define TRGMUX_APP_PWM_EXT_AB_1_SEL1_MASK        (0x7F00U)
#define TRGMUX_APP_PWM_EXT_AB_1_SEL1_SHIFT       (8U)
#define TRGMUX_APP_PWM_EXT_AB_1_SEL1_WIDTH       (7U)
#define TRGMUX_APP_PWM_EXT_AB_1_SEL1(x)          (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_PWM_EXT_AB_1_SEL1_SHIFT)) & TRGMUX_APP_PWM_EXT_AB_1_SEL1_MASK)

#define TRGMUX_APP_PWM_EXT_AB_1_SEL2_MASK        (0x7F0000U)
#define TRGMUX_APP_PWM_EXT_AB_1_SEL2_SHIFT       (16U)
#define TRGMUX_APP_PWM_EXT_AB_1_SEL2_WIDTH       (7U)
#define TRGMUX_APP_PWM_EXT_AB_1_SEL2(x)          (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_PWM_EXT_AB_1_SEL2_SHIFT)) & TRGMUX_APP_PWM_EXT_AB_1_SEL2_MASK)

#define TRGMUX_APP_PWM_EXT_AB_1_SEL3_MASK        (0x7F000000U)
#define TRGMUX_APP_PWM_EXT_AB_1_SEL3_SHIFT       (24U)
#define TRGMUX_APP_PWM_EXT_AB_1_SEL3_WIDTH       (7U)
#define TRGMUX_APP_PWM_EXT_AB_1_SEL3(x)          (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_PWM_EXT_AB_1_SEL3_SHIFT)) & TRGMUX_APP_PWM_EXT_AB_1_SEL3_MASK)

#define TRGMUX_APP_PWM_EXT_AB_1_LK_MASK          (0x80000000U)
#define TRGMUX_APP_PWM_EXT_AB_1_LK_SHIFT         (31U)
#define TRGMUX_APP_PWM_EXT_AB_1_LK_WIDTH         (1U)
#define TRGMUX_APP_PWM_EXT_AB_1_LK(x)            (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_PWM_EXT_AB_1_LK_SHIFT)) & TRGMUX_APP_PWM_EXT_AB_1_LK_MASK)
/*! @} */

/*! @name PWM_EXT_CLK_FORCE - TRGMUX PWM_EXT_CLK_FORCE */
/*! @{ */

#define TRGMUX_APP_PWM_EXT_CLK_FORCE_SEL0_MASK   (0x7FU)
#define TRGMUX_APP_PWM_EXT_CLK_FORCE_SEL0_SHIFT  (0U)
#define TRGMUX_APP_PWM_EXT_CLK_FORCE_SEL0_WIDTH  (7U)
#define TRGMUX_APP_PWM_EXT_CLK_FORCE_SEL0(x)     (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_PWM_EXT_CLK_FORCE_SEL0_SHIFT)) & TRGMUX_APP_PWM_EXT_CLK_FORCE_SEL0_MASK)

#define TRGMUX_APP_PWM_EXT_CLK_FORCE_SEL1_MASK   (0x7F00U)
#define TRGMUX_APP_PWM_EXT_CLK_FORCE_SEL1_SHIFT  (8U)
#define TRGMUX_APP_PWM_EXT_CLK_FORCE_SEL1_WIDTH  (7U)
#define TRGMUX_APP_PWM_EXT_CLK_FORCE_SEL1(x)     (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_PWM_EXT_CLK_FORCE_SEL1_SHIFT)) & TRGMUX_APP_PWM_EXT_CLK_FORCE_SEL1_MASK)

#define TRGMUX_APP_PWM_EXT_CLK_FORCE_SEL2_MASK   (0x7F0000U)
#define TRGMUX_APP_PWM_EXT_CLK_FORCE_SEL2_SHIFT  (16U)
#define TRGMUX_APP_PWM_EXT_CLK_FORCE_SEL2_WIDTH  (7U)
#define TRGMUX_APP_PWM_EXT_CLK_FORCE_SEL2(x)     (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_PWM_EXT_CLK_FORCE_SEL2_SHIFT)) & TRGMUX_APP_PWM_EXT_CLK_FORCE_SEL2_MASK)

#define TRGMUX_APP_PWM_EXT_CLK_FORCE_LK_MASK     (0x80000000U)
#define TRGMUX_APP_PWM_EXT_CLK_FORCE_LK_SHIFT    (31U)
#define TRGMUX_APP_PWM_EXT_CLK_FORCE_LK_WIDTH    (1U)
#define TRGMUX_APP_PWM_EXT_CLK_FORCE_LK(x)       (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_PWM_EXT_CLK_FORCE_LK_SHIFT)) & TRGMUX_APP_PWM_EXT_CLK_FORCE_LK_MASK)
/*! @} */

/*! @name FLEXIO - TRGMUX FlexIO */
/*! @{ */

#define TRGMUX_APP_FLEXIO_SEL0_MASK              (0x7FU)
#define TRGMUX_APP_FLEXIO_SEL0_SHIFT             (0U)
#define TRGMUX_APP_FLEXIO_SEL0_WIDTH             (7U)
#define TRGMUX_APP_FLEXIO_SEL0(x)                (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_FLEXIO_SEL0_SHIFT)) & TRGMUX_APP_FLEXIO_SEL0_MASK)

#define TRGMUX_APP_FLEXIO_SEL1_MASK              (0x7F00U)
#define TRGMUX_APP_FLEXIO_SEL1_SHIFT             (8U)
#define TRGMUX_APP_FLEXIO_SEL1_WIDTH             (7U)
#define TRGMUX_APP_FLEXIO_SEL1(x)                (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_FLEXIO_SEL1_SHIFT)) & TRGMUX_APP_FLEXIO_SEL1_MASK)

#define TRGMUX_APP_FLEXIO_SEL2_MASK              (0x7F0000U)
#define TRGMUX_APP_FLEXIO_SEL2_SHIFT             (16U)
#define TRGMUX_APP_FLEXIO_SEL2_WIDTH             (7U)
#define TRGMUX_APP_FLEXIO_SEL2(x)                (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_FLEXIO_SEL2_SHIFT)) & TRGMUX_APP_FLEXIO_SEL2_MASK)

#define TRGMUX_APP_FLEXIO_SEL3_MASK              (0x7F000000U)
#define TRGMUX_APP_FLEXIO_SEL3_SHIFT             (24U)
#define TRGMUX_APP_FLEXIO_SEL3_WIDTH             (7U)
#define TRGMUX_APP_FLEXIO_SEL3(x)                (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_FLEXIO_SEL3_SHIFT)) & TRGMUX_APP_FLEXIO_SEL3_MASK)

#define TRGMUX_APP_FLEXIO_LK_MASK                (0x80000000U)
#define TRGMUX_APP_FLEXIO_LK_SHIFT               (31U)
#define TRGMUX_APP_FLEXIO_LK_WIDTH               (1U)
#define TRGMUX_APP_FLEXIO_LK(x)                  (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_FLEXIO_LK_SHIFT)) & TRGMUX_APP_FLEXIO_LK_MASK)
/*! @} */

/*! @name SIUL_OUT_0 - TRGMUX SIUL_OUT_0 */
/*! @{ */

#define TRGMUX_APP_SIUL_OUT_0_SEL0_MASK          (0x7FU)
#define TRGMUX_APP_SIUL_OUT_0_SEL0_SHIFT         (0U)
#define TRGMUX_APP_SIUL_OUT_0_SEL0_WIDTH         (7U)
#define TRGMUX_APP_SIUL_OUT_0_SEL0(x)            (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_SIUL_OUT_0_SEL0_SHIFT)) & TRGMUX_APP_SIUL_OUT_0_SEL0_MASK)

#define TRGMUX_APP_SIUL_OUT_0_SEL1_MASK          (0x7F00U)
#define TRGMUX_APP_SIUL_OUT_0_SEL1_SHIFT         (8U)
#define TRGMUX_APP_SIUL_OUT_0_SEL1_WIDTH         (7U)
#define TRGMUX_APP_SIUL_OUT_0_SEL1(x)            (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_SIUL_OUT_0_SEL1_SHIFT)) & TRGMUX_APP_SIUL_OUT_0_SEL1_MASK)

#define TRGMUX_APP_SIUL_OUT_0_SEL2_MASK          (0x7F0000U)
#define TRGMUX_APP_SIUL_OUT_0_SEL2_SHIFT         (16U)
#define TRGMUX_APP_SIUL_OUT_0_SEL2_WIDTH         (7U)
#define TRGMUX_APP_SIUL_OUT_0_SEL2(x)            (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_SIUL_OUT_0_SEL2_SHIFT)) & TRGMUX_APP_SIUL_OUT_0_SEL2_MASK)

#define TRGMUX_APP_SIUL_OUT_0_SEL3_MASK          (0x7F000000U)
#define TRGMUX_APP_SIUL_OUT_0_SEL3_SHIFT         (24U)
#define TRGMUX_APP_SIUL_OUT_0_SEL3_WIDTH         (7U)
#define TRGMUX_APP_SIUL_OUT_0_SEL3(x)            (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_SIUL_OUT_0_SEL3_SHIFT)) & TRGMUX_APP_SIUL_OUT_0_SEL3_MASK)

#define TRGMUX_APP_SIUL_OUT_0_LK_MASK            (0x80000000U)
#define TRGMUX_APP_SIUL_OUT_0_LK_SHIFT           (31U)
#define TRGMUX_APP_SIUL_OUT_0_LK_WIDTH           (1U)
#define TRGMUX_APP_SIUL_OUT_0_LK(x)              (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_SIUL_OUT_0_LK_SHIFT)) & TRGMUX_APP_SIUL_OUT_0_LK_MASK)
/*! @} */

/*! @name SIUL_OUT_1 - TRGMUX SIUL_OUT_1 */
/*! @{ */

#define TRGMUX_APP_SIUL_OUT_1_SEL0_MASK          (0x7FU)
#define TRGMUX_APP_SIUL_OUT_1_SEL0_SHIFT         (0U)
#define TRGMUX_APP_SIUL_OUT_1_SEL0_WIDTH         (7U)
#define TRGMUX_APP_SIUL_OUT_1_SEL0(x)            (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_SIUL_OUT_1_SEL0_SHIFT)) & TRGMUX_APP_SIUL_OUT_1_SEL0_MASK)

#define TRGMUX_APP_SIUL_OUT_1_SEL1_MASK          (0x7F00U)
#define TRGMUX_APP_SIUL_OUT_1_SEL1_SHIFT         (8U)
#define TRGMUX_APP_SIUL_OUT_1_SEL1_WIDTH         (7U)
#define TRGMUX_APP_SIUL_OUT_1_SEL1(x)            (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_SIUL_OUT_1_SEL1_SHIFT)) & TRGMUX_APP_SIUL_OUT_1_SEL1_MASK)

#define TRGMUX_APP_SIUL_OUT_1_SEL2_MASK          (0x7F0000U)
#define TRGMUX_APP_SIUL_OUT_1_SEL2_SHIFT         (16U)
#define TRGMUX_APP_SIUL_OUT_1_SEL2_WIDTH         (7U)
#define TRGMUX_APP_SIUL_OUT_1_SEL2(x)            (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_SIUL_OUT_1_SEL2_SHIFT)) & TRGMUX_APP_SIUL_OUT_1_SEL2_MASK)

#define TRGMUX_APP_SIUL_OUT_1_SEL3_MASK          (0x7F000000U)
#define TRGMUX_APP_SIUL_OUT_1_SEL3_SHIFT         (24U)
#define TRGMUX_APP_SIUL_OUT_1_SEL3_WIDTH         (7U)
#define TRGMUX_APP_SIUL_OUT_1_SEL3(x)            (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_SIUL_OUT_1_SEL3_SHIFT)) & TRGMUX_APP_SIUL_OUT_1_SEL3_MASK)

#define TRGMUX_APP_SIUL_OUT_1_LK_MASK            (0x80000000U)
#define TRGMUX_APP_SIUL_OUT_1_LK_SHIFT           (31U)
#define TRGMUX_APP_SIUL_OUT_1_LK_WIDTH           (1U)
#define TRGMUX_APP_SIUL_OUT_1_LK(x)              (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_SIUL_OUT_1_LK_SHIFT)) & TRGMUX_APP_SIUL_OUT_1_LK_MASK)
/*! @} */

/*! @name SIUL_OUT_2 - TRGMUX SIUL_OUT_2 */
/*! @{ */

#define TRGMUX_APP_SIUL_OUT_2_SEL0_MASK          (0x7FU)
#define TRGMUX_APP_SIUL_OUT_2_SEL0_SHIFT         (0U)
#define TRGMUX_APP_SIUL_OUT_2_SEL0_WIDTH         (7U)
#define TRGMUX_APP_SIUL_OUT_2_SEL0(x)            (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_SIUL_OUT_2_SEL0_SHIFT)) & TRGMUX_APP_SIUL_OUT_2_SEL0_MASK)

#define TRGMUX_APP_SIUL_OUT_2_SEL1_MASK          (0x7F00U)
#define TRGMUX_APP_SIUL_OUT_2_SEL1_SHIFT         (8U)
#define TRGMUX_APP_SIUL_OUT_2_SEL1_WIDTH         (7U)
#define TRGMUX_APP_SIUL_OUT_2_SEL1(x)            (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_SIUL_OUT_2_SEL1_SHIFT)) & TRGMUX_APP_SIUL_OUT_2_SEL1_MASK)

#define TRGMUX_APP_SIUL_OUT_2_SEL2_MASK          (0x7F0000U)
#define TRGMUX_APP_SIUL_OUT_2_SEL2_SHIFT         (16U)
#define TRGMUX_APP_SIUL_OUT_2_SEL2_WIDTH         (7U)
#define TRGMUX_APP_SIUL_OUT_2_SEL2(x)            (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_SIUL_OUT_2_SEL2_SHIFT)) & TRGMUX_APP_SIUL_OUT_2_SEL2_MASK)

#define TRGMUX_APP_SIUL_OUT_2_SEL3_MASK          (0x7F000000U)
#define TRGMUX_APP_SIUL_OUT_2_SEL3_SHIFT         (24U)
#define TRGMUX_APP_SIUL_OUT_2_SEL3_WIDTH         (7U)
#define TRGMUX_APP_SIUL_OUT_2_SEL3(x)            (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_SIUL_OUT_2_SEL3_SHIFT)) & TRGMUX_APP_SIUL_OUT_2_SEL3_MASK)

#define TRGMUX_APP_SIUL_OUT_2_LK_MASK            (0x80000000U)
#define TRGMUX_APP_SIUL_OUT_2_LK_SHIFT           (31U)
#define TRGMUX_APP_SIUL_OUT_2_LK_WIDTH           (1U)
#define TRGMUX_APP_SIUL_OUT_2_LK(x)              (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_SIUL_OUT_2_LK_SHIFT)) & TRGMUX_APP_SIUL_OUT_2_LK_MASK)
/*! @} */

/*! @name SIUL_OUT_3 - TRGMUX SIUL_OUT_3 */
/*! @{ */

#define TRGMUX_APP_SIUL_OUT_3_SEL0_MASK          (0x7FU)
#define TRGMUX_APP_SIUL_OUT_3_SEL0_SHIFT         (0U)
#define TRGMUX_APP_SIUL_OUT_3_SEL0_WIDTH         (7U)
#define TRGMUX_APP_SIUL_OUT_3_SEL0(x)            (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_SIUL_OUT_3_SEL0_SHIFT)) & TRGMUX_APP_SIUL_OUT_3_SEL0_MASK)

#define TRGMUX_APP_SIUL_OUT_3_SEL1_MASK          (0x7F00U)
#define TRGMUX_APP_SIUL_OUT_3_SEL1_SHIFT         (8U)
#define TRGMUX_APP_SIUL_OUT_3_SEL1_WIDTH         (7U)
#define TRGMUX_APP_SIUL_OUT_3_SEL1(x)            (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_SIUL_OUT_3_SEL1_SHIFT)) & TRGMUX_APP_SIUL_OUT_3_SEL1_MASK)

#define TRGMUX_APP_SIUL_OUT_3_SEL2_MASK          (0x7F0000U)
#define TRGMUX_APP_SIUL_OUT_3_SEL2_SHIFT         (16U)
#define TRGMUX_APP_SIUL_OUT_3_SEL2_WIDTH         (7U)
#define TRGMUX_APP_SIUL_OUT_3_SEL2(x)            (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_SIUL_OUT_3_SEL2_SHIFT)) & TRGMUX_APP_SIUL_OUT_3_SEL2_MASK)

#define TRGMUX_APP_SIUL_OUT_3_SEL3_MASK          (0x7F000000U)
#define TRGMUX_APP_SIUL_OUT_3_SEL3_SHIFT         (24U)
#define TRGMUX_APP_SIUL_OUT_3_SEL3_WIDTH         (7U)
#define TRGMUX_APP_SIUL_OUT_3_SEL3(x)            (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_SIUL_OUT_3_SEL3_SHIFT)) & TRGMUX_APP_SIUL_OUT_3_SEL3_MASK)

#define TRGMUX_APP_SIUL_OUT_3_LK_MASK            (0x80000000U)
#define TRGMUX_APP_SIUL_OUT_3_LK_SHIFT           (31U)
#define TRGMUX_APP_SIUL_OUT_3_LK_WIDTH           (1U)
#define TRGMUX_APP_SIUL_OUT_3_LK(x)              (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_SIUL_OUT_3_LK_SHIFT)) & TRGMUX_APP_SIUL_OUT_3_LK_MASK)
/*! @} */

/*! @name LPSPI_0 - TRGMUX LPSPI_0 */
/*! @{ */

#define TRGMUX_APP_LPSPI_0_SEL0_MASK             (0x7FU)
#define TRGMUX_APP_LPSPI_0_SEL0_SHIFT            (0U)
#define TRGMUX_APP_LPSPI_0_SEL0_WIDTH            (7U)
#define TRGMUX_APP_LPSPI_0_SEL0(x)               (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_LPSPI_0_SEL0_SHIFT)) & TRGMUX_APP_LPSPI_0_SEL0_MASK)

#define TRGMUX_APP_LPSPI_0_LK_MASK               (0x80000000U)
#define TRGMUX_APP_LPSPI_0_LK_SHIFT              (31U)
#define TRGMUX_APP_LPSPI_0_LK_WIDTH              (1U)
#define TRGMUX_APP_LPSPI_0_LK(x)                 (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_LPSPI_0_LK_SHIFT)) & TRGMUX_APP_LPSPI_0_LK_MASK)
/*! @} */

/*! @name LPSPI_1 - TRGMUX LPSPI_1 */
/*! @{ */

#define TRGMUX_APP_LPSPI_1_SEL0_MASK             (0x7FU)
#define TRGMUX_APP_LPSPI_1_SEL0_SHIFT            (0U)
#define TRGMUX_APP_LPSPI_1_SEL0_WIDTH            (7U)
#define TRGMUX_APP_LPSPI_1_SEL0(x)               (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_LPSPI_1_SEL0_SHIFT)) & TRGMUX_APP_LPSPI_1_SEL0_MASK)

#define TRGMUX_APP_LPSPI_1_LK_MASK               (0x80000000U)
#define TRGMUX_APP_LPSPI_1_LK_SHIFT              (31U)
#define TRGMUX_APP_LPSPI_1_LK_WIDTH              (1U)
#define TRGMUX_APP_LPSPI_1_LK(x)                 (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_LPSPI_1_LK_SHIFT)) & TRGMUX_APP_LPSPI_1_LK_MASK)
/*! @} */

/*! @name LPSPI_2 - TRGMUX LPSPI_2 */
/*! @{ */

#define TRGMUX_APP_LPSPI_2_SEL0_MASK             (0x7FU)
#define TRGMUX_APP_LPSPI_2_SEL0_SHIFT            (0U)
#define TRGMUX_APP_LPSPI_2_SEL0_WIDTH            (7U)
#define TRGMUX_APP_LPSPI_2_SEL0(x)               (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_LPSPI_2_SEL0_SHIFT)) & TRGMUX_APP_LPSPI_2_SEL0_MASK)

#define TRGMUX_APP_LPSPI_2_LK_MASK               (0x80000000U)
#define TRGMUX_APP_LPSPI_2_LK_SHIFT              (31U)
#define TRGMUX_APP_LPSPI_2_LK_WIDTH              (1U)
#define TRGMUX_APP_LPSPI_2_LK(x)                 (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_LPSPI_2_LK_SHIFT)) & TRGMUX_APP_LPSPI_2_LK_MASK)
/*! @} */

/*! @name LPUART_0 - TRGMUX LPUART_0 */
/*! @{ */

#define TRGMUX_APP_LPUART_0_SEL0_MASK            (0x7FU)
#define TRGMUX_APP_LPUART_0_SEL0_SHIFT           (0U)
#define TRGMUX_APP_LPUART_0_SEL0_WIDTH           (7U)
#define TRGMUX_APP_LPUART_0_SEL0(x)              (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_LPUART_0_SEL0_SHIFT)) & TRGMUX_APP_LPUART_0_SEL0_MASK)

#define TRGMUX_APP_LPUART_0_LK_MASK              (0x80000000U)
#define TRGMUX_APP_LPUART_0_LK_SHIFT             (31U)
#define TRGMUX_APP_LPUART_0_LK_WIDTH             (1U)
#define TRGMUX_APP_LPUART_0_LK(x)                (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_LPUART_0_LK_SHIFT)) & TRGMUX_APP_LPUART_0_LK_MASK)
/*! @} */

/*! @name LPUART_1 - TRGMUX LPUART_1 */
/*! @{ */

#define TRGMUX_APP_LPUART_1_SEL0_MASK            (0x7FU)
#define TRGMUX_APP_LPUART_1_SEL0_SHIFT           (0U)
#define TRGMUX_APP_LPUART_1_SEL0_WIDTH           (7U)
#define TRGMUX_APP_LPUART_1_SEL0(x)              (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_LPUART_1_SEL0_SHIFT)) & TRGMUX_APP_LPUART_1_SEL0_MASK)

#define TRGMUX_APP_LPUART_1_LK_MASK              (0x80000000U)
#define TRGMUX_APP_LPUART_1_LK_SHIFT             (31U)
#define TRGMUX_APP_LPUART_1_LK_WIDTH             (1U)
#define TRGMUX_APP_LPUART_1_LK(x)                (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_LPUART_1_LK_SHIFT)) & TRGMUX_APP_LPUART_1_LK_MASK)
/*! @} */

/*! @name LPUART_2 - TRGMUX LPUART_2 */
/*! @{ */

#define TRGMUX_APP_LPUART_2_SEL0_MASK            (0x7FU)
#define TRGMUX_APP_LPUART_2_SEL0_SHIFT           (0U)
#define TRGMUX_APP_LPUART_2_SEL0_WIDTH           (7U)
#define TRGMUX_APP_LPUART_2_SEL0(x)              (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_LPUART_2_SEL0_SHIFT)) & TRGMUX_APP_LPUART_2_SEL0_MASK)

#define TRGMUX_APP_LPUART_2_LK_MASK              (0x80000000U)
#define TRGMUX_APP_LPUART_2_LK_SHIFT             (31U)
#define TRGMUX_APP_LPUART_2_LK_WIDTH             (1U)
#define TRGMUX_APP_LPUART_2_LK(x)                (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_LPUART_2_LK_SHIFT)) & TRGMUX_APP_LPUART_2_LK_MASK)
/*! @} */

/*! @name LPUART_3 - TRGMUX LPUART_3 */
/*! @{ */

#define TRGMUX_APP_LPUART_3_SEL0_MASK            (0x7FU)
#define TRGMUX_APP_LPUART_3_SEL0_SHIFT           (0U)
#define TRGMUX_APP_LPUART_3_SEL0_WIDTH           (7U)
#define TRGMUX_APP_LPUART_3_SEL0(x)              (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_LPUART_3_SEL0_SHIFT)) & TRGMUX_APP_LPUART_3_SEL0_MASK)

#define TRGMUX_APP_LPUART_3_LK_MASK              (0x80000000U)
#define TRGMUX_APP_LPUART_3_LK_SHIFT             (31U)
#define TRGMUX_APP_LPUART_3_LK_WIDTH             (1U)
#define TRGMUX_APP_LPUART_3_LK(x)                (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_LPUART_3_LK_SHIFT)) & TRGMUX_APP_LPUART_3_LK_MASK)
/*! @} */

/*! @name DSPI_MSC - TRGMUX DSPI_MSC */
/*! @{ */

#define TRGMUX_APP_DSPI_MSC_SEL0_MASK            (0x7FU)
#define TRGMUX_APP_DSPI_MSC_SEL0_SHIFT           (0U)
#define TRGMUX_APP_DSPI_MSC_SEL0_WIDTH           (7U)
#define TRGMUX_APP_DSPI_MSC_SEL0(x)              (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_DSPI_MSC_SEL0_SHIFT)) & TRGMUX_APP_DSPI_MSC_SEL0_MASK)

#define TRGMUX_APP_DSPI_MSC_SEL1_MASK            (0x7F00U)
#define TRGMUX_APP_DSPI_MSC_SEL1_SHIFT           (8U)
#define TRGMUX_APP_DSPI_MSC_SEL1_WIDTH           (7U)
#define TRGMUX_APP_DSPI_MSC_SEL1(x)              (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_DSPI_MSC_SEL1_SHIFT)) & TRGMUX_APP_DSPI_MSC_SEL1_MASK)

#define TRGMUX_APP_DSPI_MSC_LK_MASK              (0x80000000U)
#define TRGMUX_APP_DSPI_MSC_LK_SHIFT             (31U)
#define TRGMUX_APP_DSPI_MSC_LK_WIDTH             (1U)
#define TRGMUX_APP_DSPI_MSC_LK(x)                (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_DSPI_MSC_LK_SHIFT)) & TRGMUX_APP_DSPI_MSC_LK_MASK)
/*! @} */

/*! @name LCU0_SYNC - TRGMUX LCU0_sync */
/*! @{ */

#define TRGMUX_APP_LCU0_SYNC_SEL0_MASK           (0x7FU)
#define TRGMUX_APP_LCU0_SYNC_SEL0_SHIFT          (0U)
#define TRGMUX_APP_LCU0_SYNC_SEL0_WIDTH          (7U)
#define TRGMUX_APP_LCU0_SYNC_SEL0(x)             (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_LCU0_SYNC_SEL0_SHIFT)) & TRGMUX_APP_LCU0_SYNC_SEL0_MASK)

#define TRGMUX_APP_LCU0_SYNC_SEL1_MASK           (0x7F00U)
#define TRGMUX_APP_LCU0_SYNC_SEL1_SHIFT          (8U)
#define TRGMUX_APP_LCU0_SYNC_SEL1_WIDTH          (7U)
#define TRGMUX_APP_LCU0_SYNC_SEL1(x)             (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_LCU0_SYNC_SEL1_SHIFT)) & TRGMUX_APP_LCU0_SYNC_SEL1_MASK)

#define TRGMUX_APP_LCU0_SYNC_LK_MASK             (0x80000000U)
#define TRGMUX_APP_LCU0_SYNC_LK_SHIFT            (31U)
#define TRGMUX_APP_LCU0_SYNC_LK_WIDTH            (1U)
#define TRGMUX_APP_LCU0_SYNC_LK(x)               (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_LCU0_SYNC_LK_SHIFT)) & TRGMUX_APP_LCU0_SYNC_LK_MASK)
/*! @} */

/*! @name LCU0_FORCE - TRGMUX LCU0_force */
/*! @{ */

#define TRGMUX_APP_LCU0_FORCE_SEL0_MASK          (0x7FU)
#define TRGMUX_APP_LCU0_FORCE_SEL0_SHIFT         (0U)
#define TRGMUX_APP_LCU0_FORCE_SEL0_WIDTH         (7U)
#define TRGMUX_APP_LCU0_FORCE_SEL0(x)            (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_LCU0_FORCE_SEL0_SHIFT)) & TRGMUX_APP_LCU0_FORCE_SEL0_MASK)

#define TRGMUX_APP_LCU0_FORCE_SEL1_MASK          (0x7F00U)
#define TRGMUX_APP_LCU0_FORCE_SEL1_SHIFT         (8U)
#define TRGMUX_APP_LCU0_FORCE_SEL1_WIDTH         (7U)
#define TRGMUX_APP_LCU0_FORCE_SEL1(x)            (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_LCU0_FORCE_SEL1_SHIFT)) & TRGMUX_APP_LCU0_FORCE_SEL1_MASK)

#define TRGMUX_APP_LCU0_FORCE_SEL2_MASK          (0x7F0000U)
#define TRGMUX_APP_LCU0_FORCE_SEL2_SHIFT         (16U)
#define TRGMUX_APP_LCU0_FORCE_SEL2_WIDTH         (7U)
#define TRGMUX_APP_LCU0_FORCE_SEL2(x)            (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_LCU0_FORCE_SEL2_SHIFT)) & TRGMUX_APP_LCU0_FORCE_SEL2_MASK)

#define TRGMUX_APP_LCU0_FORCE_SEL3_MASK          (0x7F000000U)
#define TRGMUX_APP_LCU0_FORCE_SEL3_SHIFT         (24U)
#define TRGMUX_APP_LCU0_FORCE_SEL3_WIDTH         (7U)
#define TRGMUX_APP_LCU0_FORCE_SEL3(x)            (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_LCU0_FORCE_SEL3_SHIFT)) & TRGMUX_APP_LCU0_FORCE_SEL3_MASK)

#define TRGMUX_APP_LCU0_FORCE_LK_MASK            (0x80000000U)
#define TRGMUX_APP_LCU0_FORCE_LK_SHIFT           (31U)
#define TRGMUX_APP_LCU0_FORCE_LK_WIDTH           (1U)
#define TRGMUX_APP_LCU0_FORCE_LK(x)              (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_LCU0_FORCE_LK_SHIFT)) & TRGMUX_APP_LCU0_FORCE_LK_MASK)
/*! @} */

/*! @name LCU0_0 - TRGMUX LCU0_0 */
/*! @{ */

#define TRGMUX_APP_LCU0_0_SEL0_MASK              (0x7FU)
#define TRGMUX_APP_LCU0_0_SEL0_SHIFT             (0U)
#define TRGMUX_APP_LCU0_0_SEL0_WIDTH             (7U)
#define TRGMUX_APP_LCU0_0_SEL0(x)                (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_LCU0_0_SEL0_SHIFT)) & TRGMUX_APP_LCU0_0_SEL0_MASK)

#define TRGMUX_APP_LCU0_0_SEL1_MASK              (0x7F00U)
#define TRGMUX_APP_LCU0_0_SEL1_SHIFT             (8U)
#define TRGMUX_APP_LCU0_0_SEL1_WIDTH             (7U)
#define TRGMUX_APP_LCU0_0_SEL1(x)                (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_LCU0_0_SEL1_SHIFT)) & TRGMUX_APP_LCU0_0_SEL1_MASK)

#define TRGMUX_APP_LCU0_0_SEL2_MASK              (0x7F0000U)
#define TRGMUX_APP_LCU0_0_SEL2_SHIFT             (16U)
#define TRGMUX_APP_LCU0_0_SEL2_WIDTH             (7U)
#define TRGMUX_APP_LCU0_0_SEL2(x)                (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_LCU0_0_SEL2_SHIFT)) & TRGMUX_APP_LCU0_0_SEL2_MASK)

#define TRGMUX_APP_LCU0_0_SEL3_MASK              (0x7F000000U)
#define TRGMUX_APP_LCU0_0_SEL3_SHIFT             (24U)
#define TRGMUX_APP_LCU0_0_SEL3_WIDTH             (7U)
#define TRGMUX_APP_LCU0_0_SEL3(x)                (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_LCU0_0_SEL3_SHIFT)) & TRGMUX_APP_LCU0_0_SEL3_MASK)

#define TRGMUX_APP_LCU0_0_LK_MASK                (0x80000000U)
#define TRGMUX_APP_LCU0_0_LK_SHIFT               (31U)
#define TRGMUX_APP_LCU0_0_LK_WIDTH               (1U)
#define TRGMUX_APP_LCU0_0_LK(x)                  (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_LCU0_0_LK_SHIFT)) & TRGMUX_APP_LCU0_0_LK_MASK)
/*! @} */

/*! @name LCU0_1 - TRGMUX LCU0_1 */
/*! @{ */

#define TRGMUX_APP_LCU0_1_SEL0_MASK              (0x7FU)
#define TRGMUX_APP_LCU0_1_SEL0_SHIFT             (0U)
#define TRGMUX_APP_LCU0_1_SEL0_WIDTH             (7U)
#define TRGMUX_APP_LCU0_1_SEL0(x)                (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_LCU0_1_SEL0_SHIFT)) & TRGMUX_APP_LCU0_1_SEL0_MASK)

#define TRGMUX_APP_LCU0_1_SEL1_MASK              (0x7F00U)
#define TRGMUX_APP_LCU0_1_SEL1_SHIFT             (8U)
#define TRGMUX_APP_LCU0_1_SEL1_WIDTH             (7U)
#define TRGMUX_APP_LCU0_1_SEL1(x)                (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_LCU0_1_SEL1_SHIFT)) & TRGMUX_APP_LCU0_1_SEL1_MASK)

#define TRGMUX_APP_LCU0_1_SEL2_MASK              (0x7F0000U)
#define TRGMUX_APP_LCU0_1_SEL2_SHIFT             (16U)
#define TRGMUX_APP_LCU0_1_SEL2_WIDTH             (7U)
#define TRGMUX_APP_LCU0_1_SEL2(x)                (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_LCU0_1_SEL2_SHIFT)) & TRGMUX_APP_LCU0_1_SEL2_MASK)

#define TRGMUX_APP_LCU0_1_SEL3_MASK              (0x7F000000U)
#define TRGMUX_APP_LCU0_1_SEL3_SHIFT             (24U)
#define TRGMUX_APP_LCU0_1_SEL3_WIDTH             (7U)
#define TRGMUX_APP_LCU0_1_SEL3(x)                (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_LCU0_1_SEL3_SHIFT)) & TRGMUX_APP_LCU0_1_SEL3_MASK)

#define TRGMUX_APP_LCU0_1_LK_MASK                (0x80000000U)
#define TRGMUX_APP_LCU0_1_LK_SHIFT               (31U)
#define TRGMUX_APP_LCU0_1_LK_WIDTH               (1U)
#define TRGMUX_APP_LCU0_1_LK(x)                  (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_LCU0_1_LK_SHIFT)) & TRGMUX_APP_LCU0_1_LK_MASK)
/*! @} */

/*! @name LCU0_2 - TRGMUX LCU0_2 */
/*! @{ */

#define TRGMUX_APP_LCU0_2_SEL0_MASK              (0x7FU)
#define TRGMUX_APP_LCU0_2_SEL0_SHIFT             (0U)
#define TRGMUX_APP_LCU0_2_SEL0_WIDTH             (7U)
#define TRGMUX_APP_LCU0_2_SEL0(x)                (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_LCU0_2_SEL0_SHIFT)) & TRGMUX_APP_LCU0_2_SEL0_MASK)

#define TRGMUX_APP_LCU0_2_SEL1_MASK              (0x7F00U)
#define TRGMUX_APP_LCU0_2_SEL1_SHIFT             (8U)
#define TRGMUX_APP_LCU0_2_SEL1_WIDTH             (7U)
#define TRGMUX_APP_LCU0_2_SEL1(x)                (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_LCU0_2_SEL1_SHIFT)) & TRGMUX_APP_LCU0_2_SEL1_MASK)

#define TRGMUX_APP_LCU0_2_SEL2_MASK              (0x7F0000U)
#define TRGMUX_APP_LCU0_2_SEL2_SHIFT             (16U)
#define TRGMUX_APP_LCU0_2_SEL2_WIDTH             (7U)
#define TRGMUX_APP_LCU0_2_SEL2(x)                (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_LCU0_2_SEL2_SHIFT)) & TRGMUX_APP_LCU0_2_SEL2_MASK)

#define TRGMUX_APP_LCU0_2_SEL3_MASK              (0x7F000000U)
#define TRGMUX_APP_LCU0_2_SEL3_SHIFT             (24U)
#define TRGMUX_APP_LCU0_2_SEL3_WIDTH             (7U)
#define TRGMUX_APP_LCU0_2_SEL3(x)                (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_LCU0_2_SEL3_SHIFT)) & TRGMUX_APP_LCU0_2_SEL3_MASK)

#define TRGMUX_APP_LCU0_2_LK_MASK                (0x80000000U)
#define TRGMUX_APP_LCU0_2_LK_SHIFT               (31U)
#define TRGMUX_APP_LCU0_2_LK_WIDTH               (1U)
#define TRGMUX_APP_LCU0_2_LK(x)                  (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_LCU0_2_LK_SHIFT)) & TRGMUX_APP_LCU0_2_LK_MASK)
/*! @} */

/*! @name LCU1_SYNC - TRGMUX LCU1_sync */
/*! @{ */

#define TRGMUX_APP_LCU1_SYNC_SEL0_MASK           (0x7FU)
#define TRGMUX_APP_LCU1_SYNC_SEL0_SHIFT          (0U)
#define TRGMUX_APP_LCU1_SYNC_SEL0_WIDTH          (7U)
#define TRGMUX_APP_LCU1_SYNC_SEL0(x)             (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_LCU1_SYNC_SEL0_SHIFT)) & TRGMUX_APP_LCU1_SYNC_SEL0_MASK)

#define TRGMUX_APP_LCU1_SYNC_SEL1_MASK           (0x7F00U)
#define TRGMUX_APP_LCU1_SYNC_SEL1_SHIFT          (8U)
#define TRGMUX_APP_LCU1_SYNC_SEL1_WIDTH          (7U)
#define TRGMUX_APP_LCU1_SYNC_SEL1(x)             (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_LCU1_SYNC_SEL1_SHIFT)) & TRGMUX_APP_LCU1_SYNC_SEL1_MASK)

#define TRGMUX_APP_LCU1_SYNC_LK_MASK             (0x80000000U)
#define TRGMUX_APP_LCU1_SYNC_LK_SHIFT            (31U)
#define TRGMUX_APP_LCU1_SYNC_LK_WIDTH            (1U)
#define TRGMUX_APP_LCU1_SYNC_LK(x)               (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_LCU1_SYNC_LK_SHIFT)) & TRGMUX_APP_LCU1_SYNC_LK_MASK)
/*! @} */

/*! @name LCU1_FORCE - TRGMUX LCU1_force */
/*! @{ */

#define TRGMUX_APP_LCU1_FORCE_SEL0_MASK          (0x7FU)
#define TRGMUX_APP_LCU1_FORCE_SEL0_SHIFT         (0U)
#define TRGMUX_APP_LCU1_FORCE_SEL0_WIDTH         (7U)
#define TRGMUX_APP_LCU1_FORCE_SEL0(x)            (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_LCU1_FORCE_SEL0_SHIFT)) & TRGMUX_APP_LCU1_FORCE_SEL0_MASK)

#define TRGMUX_APP_LCU1_FORCE_SEL1_MASK          (0x7F00U)
#define TRGMUX_APP_LCU1_FORCE_SEL1_SHIFT         (8U)
#define TRGMUX_APP_LCU1_FORCE_SEL1_WIDTH         (7U)
#define TRGMUX_APP_LCU1_FORCE_SEL1(x)            (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_LCU1_FORCE_SEL1_SHIFT)) & TRGMUX_APP_LCU1_FORCE_SEL1_MASK)

#define TRGMUX_APP_LCU1_FORCE_SEL2_MASK          (0x7F0000U)
#define TRGMUX_APP_LCU1_FORCE_SEL2_SHIFT         (16U)
#define TRGMUX_APP_LCU1_FORCE_SEL2_WIDTH         (7U)
#define TRGMUX_APP_LCU1_FORCE_SEL2(x)            (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_LCU1_FORCE_SEL2_SHIFT)) & TRGMUX_APP_LCU1_FORCE_SEL2_MASK)

#define TRGMUX_APP_LCU1_FORCE_SEL3_MASK          (0x7F000000U)
#define TRGMUX_APP_LCU1_FORCE_SEL3_SHIFT         (24U)
#define TRGMUX_APP_LCU1_FORCE_SEL3_WIDTH         (7U)
#define TRGMUX_APP_LCU1_FORCE_SEL3(x)            (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_LCU1_FORCE_SEL3_SHIFT)) & TRGMUX_APP_LCU1_FORCE_SEL3_MASK)

#define TRGMUX_APP_LCU1_FORCE_LK_MASK            (0x80000000U)
#define TRGMUX_APP_LCU1_FORCE_LK_SHIFT           (31U)
#define TRGMUX_APP_LCU1_FORCE_LK_WIDTH           (1U)
#define TRGMUX_APP_LCU1_FORCE_LK(x)              (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_LCU1_FORCE_LK_SHIFT)) & TRGMUX_APP_LCU1_FORCE_LK_MASK)
/*! @} */

/*! @name LCU1_0 - TRGMUX LCU1_0 */
/*! @{ */

#define TRGMUX_APP_LCU1_0_SEL0_MASK              (0x7FU)
#define TRGMUX_APP_LCU1_0_SEL0_SHIFT             (0U)
#define TRGMUX_APP_LCU1_0_SEL0_WIDTH             (7U)
#define TRGMUX_APP_LCU1_0_SEL0(x)                (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_LCU1_0_SEL0_SHIFT)) & TRGMUX_APP_LCU1_0_SEL0_MASK)

#define TRGMUX_APP_LCU1_0_SEL1_MASK              (0x7F00U)
#define TRGMUX_APP_LCU1_0_SEL1_SHIFT             (8U)
#define TRGMUX_APP_LCU1_0_SEL1_WIDTH             (7U)
#define TRGMUX_APP_LCU1_0_SEL1(x)                (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_LCU1_0_SEL1_SHIFT)) & TRGMUX_APP_LCU1_0_SEL1_MASK)

#define TRGMUX_APP_LCU1_0_SEL2_MASK              (0x7F0000U)
#define TRGMUX_APP_LCU1_0_SEL2_SHIFT             (16U)
#define TRGMUX_APP_LCU1_0_SEL2_WIDTH             (7U)
#define TRGMUX_APP_LCU1_0_SEL2(x)                (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_LCU1_0_SEL2_SHIFT)) & TRGMUX_APP_LCU1_0_SEL2_MASK)

#define TRGMUX_APP_LCU1_0_SEL3_MASK              (0x7F000000U)
#define TRGMUX_APP_LCU1_0_SEL3_SHIFT             (24U)
#define TRGMUX_APP_LCU1_0_SEL3_WIDTH             (7U)
#define TRGMUX_APP_LCU1_0_SEL3(x)                (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_LCU1_0_SEL3_SHIFT)) & TRGMUX_APP_LCU1_0_SEL3_MASK)

#define TRGMUX_APP_LCU1_0_LK_MASK                (0x80000000U)
#define TRGMUX_APP_LCU1_0_LK_SHIFT               (31U)
#define TRGMUX_APP_LCU1_0_LK_WIDTH               (1U)
#define TRGMUX_APP_LCU1_0_LK(x)                  (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_LCU1_0_LK_SHIFT)) & TRGMUX_APP_LCU1_0_LK_MASK)
/*! @} */

/*! @name LCU1_1 - TRGMUX LCU1_1 */
/*! @{ */

#define TRGMUX_APP_LCU1_1_SEL0_MASK              (0x7FU)
#define TRGMUX_APP_LCU1_1_SEL0_SHIFT             (0U)
#define TRGMUX_APP_LCU1_1_SEL0_WIDTH             (7U)
#define TRGMUX_APP_LCU1_1_SEL0(x)                (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_LCU1_1_SEL0_SHIFT)) & TRGMUX_APP_LCU1_1_SEL0_MASK)

#define TRGMUX_APP_LCU1_1_SEL1_MASK              (0x7F00U)
#define TRGMUX_APP_LCU1_1_SEL1_SHIFT             (8U)
#define TRGMUX_APP_LCU1_1_SEL1_WIDTH             (7U)
#define TRGMUX_APP_LCU1_1_SEL1(x)                (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_LCU1_1_SEL1_SHIFT)) & TRGMUX_APP_LCU1_1_SEL1_MASK)

#define TRGMUX_APP_LCU1_1_SEL2_MASK              (0x7F0000U)
#define TRGMUX_APP_LCU1_1_SEL2_SHIFT             (16U)
#define TRGMUX_APP_LCU1_1_SEL2_WIDTH             (7U)
#define TRGMUX_APP_LCU1_1_SEL2(x)                (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_LCU1_1_SEL2_SHIFT)) & TRGMUX_APP_LCU1_1_SEL2_MASK)

#define TRGMUX_APP_LCU1_1_SEL3_MASK              (0x7F000000U)
#define TRGMUX_APP_LCU1_1_SEL3_SHIFT             (24U)
#define TRGMUX_APP_LCU1_1_SEL3_WIDTH             (7U)
#define TRGMUX_APP_LCU1_1_SEL3(x)                (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_LCU1_1_SEL3_SHIFT)) & TRGMUX_APP_LCU1_1_SEL3_MASK)

#define TRGMUX_APP_LCU1_1_LK_MASK                (0x80000000U)
#define TRGMUX_APP_LCU1_1_LK_SHIFT               (31U)
#define TRGMUX_APP_LCU1_1_LK_WIDTH               (1U)
#define TRGMUX_APP_LCU1_1_LK(x)                  (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_LCU1_1_LK_SHIFT)) & TRGMUX_APP_LCU1_1_LK_MASK)
/*! @} */

/*! @name LCU1_2 - TRGMUX LCU1_2 */
/*! @{ */

#define TRGMUX_APP_LCU1_2_SEL0_MASK              (0x7FU)
#define TRGMUX_APP_LCU1_2_SEL0_SHIFT             (0U)
#define TRGMUX_APP_LCU1_2_SEL0_WIDTH             (7U)
#define TRGMUX_APP_LCU1_2_SEL0(x)                (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_LCU1_2_SEL0_SHIFT)) & TRGMUX_APP_LCU1_2_SEL0_MASK)

#define TRGMUX_APP_LCU1_2_SEL1_MASK              (0x7F00U)
#define TRGMUX_APP_LCU1_2_SEL1_SHIFT             (8U)
#define TRGMUX_APP_LCU1_2_SEL1_WIDTH             (7U)
#define TRGMUX_APP_LCU1_2_SEL1(x)                (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_LCU1_2_SEL1_SHIFT)) & TRGMUX_APP_LCU1_2_SEL1_MASK)

#define TRGMUX_APP_LCU1_2_SEL2_MASK              (0x7F0000U)
#define TRGMUX_APP_LCU1_2_SEL2_SHIFT             (16U)
#define TRGMUX_APP_LCU1_2_SEL2_WIDTH             (7U)
#define TRGMUX_APP_LCU1_2_SEL2(x)                (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_LCU1_2_SEL2_SHIFT)) & TRGMUX_APP_LCU1_2_SEL2_MASK)

#define TRGMUX_APP_LCU1_2_SEL3_MASK              (0x7F000000U)
#define TRGMUX_APP_LCU1_2_SEL3_SHIFT             (24U)
#define TRGMUX_APP_LCU1_2_SEL3_WIDTH             (7U)
#define TRGMUX_APP_LCU1_2_SEL3(x)                (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_LCU1_2_SEL3_SHIFT)) & TRGMUX_APP_LCU1_2_SEL3_MASK)

#define TRGMUX_APP_LCU1_2_LK_MASK                (0x80000000U)
#define TRGMUX_APP_LCU1_2_LK_SHIFT               (31U)
#define TRGMUX_APP_LCU1_2_LK_WIDTH               (1U)
#define TRGMUX_APP_LCU1_2_LK(x)                  (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_LCU1_2_LK_SHIFT)) & TRGMUX_APP_LCU1_2_LK_MASK)
/*! @} */

/*! @name TRGMUX_MSC_OUT_0 - TRGMUX TRGMUX_MSC_OUT_0 */
/*! @{ */

#define TRGMUX_APP_TRGMUX_MSC_OUT_0_SEL0_MASK    (0x7FU)
#define TRGMUX_APP_TRGMUX_MSC_OUT_0_SEL0_SHIFT   (0U)
#define TRGMUX_APP_TRGMUX_MSC_OUT_0_SEL0_WIDTH   (7U)
#define TRGMUX_APP_TRGMUX_MSC_OUT_0_SEL0(x)      (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_TRGMUX_MSC_OUT_0_SEL0_SHIFT)) & TRGMUX_APP_TRGMUX_MSC_OUT_0_SEL0_MASK)

#define TRGMUX_APP_TRGMUX_MSC_OUT_0_SEL1_MASK    (0x7F00U)
#define TRGMUX_APP_TRGMUX_MSC_OUT_0_SEL1_SHIFT   (8U)
#define TRGMUX_APP_TRGMUX_MSC_OUT_0_SEL1_WIDTH   (7U)
#define TRGMUX_APP_TRGMUX_MSC_OUT_0_SEL1(x)      (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_TRGMUX_MSC_OUT_0_SEL1_SHIFT)) & TRGMUX_APP_TRGMUX_MSC_OUT_0_SEL1_MASK)

#define TRGMUX_APP_TRGMUX_MSC_OUT_0_SEL2_MASK    (0x7F0000U)
#define TRGMUX_APP_TRGMUX_MSC_OUT_0_SEL2_SHIFT   (16U)
#define TRGMUX_APP_TRGMUX_MSC_OUT_0_SEL2_WIDTH   (7U)
#define TRGMUX_APP_TRGMUX_MSC_OUT_0_SEL2(x)      (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_TRGMUX_MSC_OUT_0_SEL2_SHIFT)) & TRGMUX_APP_TRGMUX_MSC_OUT_0_SEL2_MASK)

#define TRGMUX_APP_TRGMUX_MSC_OUT_0_SEL3_MASK    (0x7F000000U)
#define TRGMUX_APP_TRGMUX_MSC_OUT_0_SEL3_SHIFT   (24U)
#define TRGMUX_APP_TRGMUX_MSC_OUT_0_SEL3_WIDTH   (7U)
#define TRGMUX_APP_TRGMUX_MSC_OUT_0_SEL3(x)      (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_TRGMUX_MSC_OUT_0_SEL3_SHIFT)) & TRGMUX_APP_TRGMUX_MSC_OUT_0_SEL3_MASK)

#define TRGMUX_APP_TRGMUX_MSC_OUT_0_LK_MASK      (0x80000000U)
#define TRGMUX_APP_TRGMUX_MSC_OUT_0_LK_SHIFT     (31U)
#define TRGMUX_APP_TRGMUX_MSC_OUT_0_LK_WIDTH     (1U)
#define TRGMUX_APP_TRGMUX_MSC_OUT_0_LK(x)        (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_TRGMUX_MSC_OUT_0_LK_SHIFT)) & TRGMUX_APP_TRGMUX_MSC_OUT_0_LK_MASK)
/*! @} */

/*! @name TRGMUX_MSC_OUT_1 - TRGMUX TRGMUX_MSC_OUT_1 */
/*! @{ */

#define TRGMUX_APP_TRGMUX_MSC_OUT_1_SEL0_MASK    (0x7FU)
#define TRGMUX_APP_TRGMUX_MSC_OUT_1_SEL0_SHIFT   (0U)
#define TRGMUX_APP_TRGMUX_MSC_OUT_1_SEL0_WIDTH   (7U)
#define TRGMUX_APP_TRGMUX_MSC_OUT_1_SEL0(x)      (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_TRGMUX_MSC_OUT_1_SEL0_SHIFT)) & TRGMUX_APP_TRGMUX_MSC_OUT_1_SEL0_MASK)

#define TRGMUX_APP_TRGMUX_MSC_OUT_1_SEL1_MASK    (0x7F00U)
#define TRGMUX_APP_TRGMUX_MSC_OUT_1_SEL1_SHIFT   (8U)
#define TRGMUX_APP_TRGMUX_MSC_OUT_1_SEL1_WIDTH   (7U)
#define TRGMUX_APP_TRGMUX_MSC_OUT_1_SEL1(x)      (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_TRGMUX_MSC_OUT_1_SEL1_SHIFT)) & TRGMUX_APP_TRGMUX_MSC_OUT_1_SEL1_MASK)

#define TRGMUX_APP_TRGMUX_MSC_OUT_1_SEL2_MASK    (0x7F0000U)
#define TRGMUX_APP_TRGMUX_MSC_OUT_1_SEL2_SHIFT   (16U)
#define TRGMUX_APP_TRGMUX_MSC_OUT_1_SEL2_WIDTH   (7U)
#define TRGMUX_APP_TRGMUX_MSC_OUT_1_SEL2(x)      (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_TRGMUX_MSC_OUT_1_SEL2_SHIFT)) & TRGMUX_APP_TRGMUX_MSC_OUT_1_SEL2_MASK)

#define TRGMUX_APP_TRGMUX_MSC_OUT_1_SEL3_MASK    (0x7F000000U)
#define TRGMUX_APP_TRGMUX_MSC_OUT_1_SEL3_SHIFT   (24U)
#define TRGMUX_APP_TRGMUX_MSC_OUT_1_SEL3_WIDTH   (7U)
#define TRGMUX_APP_TRGMUX_MSC_OUT_1_SEL3(x)      (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_TRGMUX_MSC_OUT_1_SEL3_SHIFT)) & TRGMUX_APP_TRGMUX_MSC_OUT_1_SEL3_MASK)

#define TRGMUX_APP_TRGMUX_MSC_OUT_1_LK_MASK      (0x80000000U)
#define TRGMUX_APP_TRGMUX_MSC_OUT_1_LK_SHIFT     (31U)
#define TRGMUX_APP_TRGMUX_MSC_OUT_1_LK_WIDTH     (1U)
#define TRGMUX_APP_TRGMUX_MSC_OUT_1_LK(x)        (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_TRGMUX_MSC_OUT_1_LK_SHIFT)) & TRGMUX_APP_TRGMUX_MSC_OUT_1_LK_MASK)
/*! @} */

/*! @name TRGMUX_MSC_OUT_2 - TRGMUX TRGMUX_MSC_OUT_2 */
/*! @{ */

#define TRGMUX_APP_TRGMUX_MSC_OUT_2_SEL0_MASK    (0x7FU)
#define TRGMUX_APP_TRGMUX_MSC_OUT_2_SEL0_SHIFT   (0U)
#define TRGMUX_APP_TRGMUX_MSC_OUT_2_SEL0_WIDTH   (7U)
#define TRGMUX_APP_TRGMUX_MSC_OUT_2_SEL0(x)      (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_TRGMUX_MSC_OUT_2_SEL0_SHIFT)) & TRGMUX_APP_TRGMUX_MSC_OUT_2_SEL0_MASK)

#define TRGMUX_APP_TRGMUX_MSC_OUT_2_SEL1_MASK    (0x7F00U)
#define TRGMUX_APP_TRGMUX_MSC_OUT_2_SEL1_SHIFT   (8U)
#define TRGMUX_APP_TRGMUX_MSC_OUT_2_SEL1_WIDTH   (7U)
#define TRGMUX_APP_TRGMUX_MSC_OUT_2_SEL1(x)      (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_TRGMUX_MSC_OUT_2_SEL1_SHIFT)) & TRGMUX_APP_TRGMUX_MSC_OUT_2_SEL1_MASK)

#define TRGMUX_APP_TRGMUX_MSC_OUT_2_LK_MASK      (0x80000000U)
#define TRGMUX_APP_TRGMUX_MSC_OUT_2_LK_SHIFT     (31U)
#define TRGMUX_APP_TRGMUX_MSC_OUT_2_LK_WIDTH     (1U)
#define TRGMUX_APP_TRGMUX_MSC_OUT_2_LK(x)        (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_TRGMUX_MSC_OUT_2_LK_SHIFT)) & TRGMUX_APP_TRGMUX_MSC_OUT_2_LK_MASK)
/*! @} */

/*! @name COOLFLUX_OUT - TRGMUX COOLFLUX_OUT */
/*! @{ */

#define TRGMUX_APP_COOLFLUX_OUT_SEL0_MASK        (0x7FU)
#define TRGMUX_APP_COOLFLUX_OUT_SEL0_SHIFT       (0U)
#define TRGMUX_APP_COOLFLUX_OUT_SEL0_WIDTH       (7U)
#define TRGMUX_APP_COOLFLUX_OUT_SEL0(x)          (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_COOLFLUX_OUT_SEL0_SHIFT)) & TRGMUX_APP_COOLFLUX_OUT_SEL0_MASK)

#define TRGMUX_APP_COOLFLUX_OUT_SEL1_MASK        (0x7F00U)
#define TRGMUX_APP_COOLFLUX_OUT_SEL1_SHIFT       (8U)
#define TRGMUX_APP_COOLFLUX_OUT_SEL1_WIDTH       (7U)
#define TRGMUX_APP_COOLFLUX_OUT_SEL1(x)          (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_COOLFLUX_OUT_SEL1_SHIFT)) & TRGMUX_APP_COOLFLUX_OUT_SEL1_MASK)

#define TRGMUX_APP_COOLFLUX_OUT_SEL2_MASK        (0x7F0000U)
#define TRGMUX_APP_COOLFLUX_OUT_SEL2_SHIFT       (16U)
#define TRGMUX_APP_COOLFLUX_OUT_SEL2_WIDTH       (7U)
#define TRGMUX_APP_COOLFLUX_OUT_SEL2(x)          (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_COOLFLUX_OUT_SEL2_SHIFT)) & TRGMUX_APP_COOLFLUX_OUT_SEL2_MASK)

#define TRGMUX_APP_COOLFLUX_OUT_SEL3_MASK        (0x7F000000U)
#define TRGMUX_APP_COOLFLUX_OUT_SEL3_SHIFT       (24U)
#define TRGMUX_APP_COOLFLUX_OUT_SEL3_WIDTH       (7U)
#define TRGMUX_APP_COOLFLUX_OUT_SEL3(x)          (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_COOLFLUX_OUT_SEL3_SHIFT)) & TRGMUX_APP_COOLFLUX_OUT_SEL3_MASK)

#define TRGMUX_APP_COOLFLUX_OUT_LK_MASK          (0x80000000U)
#define TRGMUX_APP_COOLFLUX_OUT_LK_SHIFT         (31U)
#define TRGMUX_APP_COOLFLUX_OUT_LK_WIDTH         (1U)
#define TRGMUX_APP_COOLFLUX_OUT_LK(x)            (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_COOLFLUX_OUT_LK_SHIFT)) & TRGMUX_APP_COOLFLUX_OUT_LK_MASK)
/*! @} */

/*! @name CM7_RXEV - TRGMUX CM7_RXEV */
/*! @{ */

#define TRGMUX_APP_CM7_RXEV_SEL0_MASK            (0x7FU)
#define TRGMUX_APP_CM7_RXEV_SEL0_SHIFT           (0U)
#define TRGMUX_APP_CM7_RXEV_SEL0_WIDTH           (7U)
#define TRGMUX_APP_CM7_RXEV_SEL0(x)              (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_CM7_RXEV_SEL0_SHIFT)) & TRGMUX_APP_CM7_RXEV_SEL0_MASK)

#define TRGMUX_APP_CM7_RXEV_SEL1_MASK            (0x7F00U)
#define TRGMUX_APP_CM7_RXEV_SEL1_SHIFT           (8U)
#define TRGMUX_APP_CM7_RXEV_SEL1_WIDTH           (7U)
#define TRGMUX_APP_CM7_RXEV_SEL1(x)              (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_CM7_RXEV_SEL1_SHIFT)) & TRGMUX_APP_CM7_RXEV_SEL1_MASK)

#define TRGMUX_APP_CM7_RXEV_SEL2_MASK            (0x7F0000U)
#define TRGMUX_APP_CM7_RXEV_SEL2_SHIFT           (16U)
#define TRGMUX_APP_CM7_RXEV_SEL2_WIDTH           (7U)
#define TRGMUX_APP_CM7_RXEV_SEL2(x)              (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_CM7_RXEV_SEL2_SHIFT)) & TRGMUX_APP_CM7_RXEV_SEL2_MASK)

#define TRGMUX_APP_CM7_RXEV_LK_MASK              (0x80000000U)
#define TRGMUX_APP_CM7_RXEV_LK_SHIFT             (31U)
#define TRGMUX_APP_CM7_RXEV_LK_WIDTH             (1U)
#define TRGMUX_APP_CM7_RXEV_LK(x)                (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_CM7_RXEV_LK_SHIFT)) & TRGMUX_APP_CM7_RXEV_LK_MASK)
/*! @} */

/*! @name ETPU1_ODIS - TRGMUX eTPU1_odis */
/*! @{ */

#define TRGMUX_APP_ETPU1_ODIS_SEL0_MASK          (0x7FU)
#define TRGMUX_APP_ETPU1_ODIS_SEL0_SHIFT         (0U)
#define TRGMUX_APP_ETPU1_ODIS_SEL0_WIDTH         (7U)
#define TRGMUX_APP_ETPU1_ODIS_SEL0(x)            (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_ETPU1_ODIS_SEL0_SHIFT)) & TRGMUX_APP_ETPU1_ODIS_SEL0_MASK)

#define TRGMUX_APP_ETPU1_ODIS_SEL1_MASK          (0x7F00U)
#define TRGMUX_APP_ETPU1_ODIS_SEL1_SHIFT         (8U)
#define TRGMUX_APP_ETPU1_ODIS_SEL1_WIDTH         (7U)
#define TRGMUX_APP_ETPU1_ODIS_SEL1(x)            (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_ETPU1_ODIS_SEL1_SHIFT)) & TRGMUX_APP_ETPU1_ODIS_SEL1_MASK)

#define TRGMUX_APP_ETPU1_ODIS_SEL2_MASK          (0x7F0000U)
#define TRGMUX_APP_ETPU1_ODIS_SEL2_SHIFT         (16U)
#define TRGMUX_APP_ETPU1_ODIS_SEL2_WIDTH         (7U)
#define TRGMUX_APP_ETPU1_ODIS_SEL2(x)            (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_ETPU1_ODIS_SEL2_SHIFT)) & TRGMUX_APP_ETPU1_ODIS_SEL2_MASK)

#define TRGMUX_APP_ETPU1_ODIS_SEL3_MASK          (0x7F000000U)
#define TRGMUX_APP_ETPU1_ODIS_SEL3_SHIFT         (24U)
#define TRGMUX_APP_ETPU1_ODIS_SEL3_WIDTH         (7U)
#define TRGMUX_APP_ETPU1_ODIS_SEL3(x)            (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_ETPU1_ODIS_SEL3_SHIFT)) & TRGMUX_APP_ETPU1_ODIS_SEL3_MASK)

#define TRGMUX_APP_ETPU1_ODIS_LK_MASK            (0x80000000U)
#define TRGMUX_APP_ETPU1_ODIS_LK_SHIFT           (31U)
#define TRGMUX_APP_ETPU1_ODIS_LK_WIDTH           (1U)
#define TRGMUX_APP_ETPU1_ODIS_LK(x)              (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_ETPU1_ODIS_LK_SHIFT)) & TRGMUX_APP_ETPU1_ODIS_LK_MASK)
/*! @} */

/*! @name ETPU2_ODIS - TRGMUX eTPU2_odis */
/*! @{ */

#define TRGMUX_APP_ETPU2_ODIS_SEL0_MASK          (0x7FU)
#define TRGMUX_APP_ETPU2_ODIS_SEL0_SHIFT         (0U)
#define TRGMUX_APP_ETPU2_ODIS_SEL0_WIDTH         (7U)
#define TRGMUX_APP_ETPU2_ODIS_SEL0(x)            (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_ETPU2_ODIS_SEL0_SHIFT)) & TRGMUX_APP_ETPU2_ODIS_SEL0_MASK)

#define TRGMUX_APP_ETPU2_ODIS_SEL1_MASK          (0x7F00U)
#define TRGMUX_APP_ETPU2_ODIS_SEL1_SHIFT         (8U)
#define TRGMUX_APP_ETPU2_ODIS_SEL1_WIDTH         (7U)
#define TRGMUX_APP_ETPU2_ODIS_SEL1(x)            (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_ETPU2_ODIS_SEL1_SHIFT)) & TRGMUX_APP_ETPU2_ODIS_SEL1_MASK)

#define TRGMUX_APP_ETPU2_ODIS_SEL2_MASK          (0x7F0000U)
#define TRGMUX_APP_ETPU2_ODIS_SEL2_SHIFT         (16U)
#define TRGMUX_APP_ETPU2_ODIS_SEL2_WIDTH         (7U)
#define TRGMUX_APP_ETPU2_ODIS_SEL2(x)            (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_ETPU2_ODIS_SEL2_SHIFT)) & TRGMUX_APP_ETPU2_ODIS_SEL2_MASK)

#define TRGMUX_APP_ETPU2_ODIS_SEL3_MASK          (0x7F000000U)
#define TRGMUX_APP_ETPU2_ODIS_SEL3_SHIFT         (24U)
#define TRGMUX_APP_ETPU2_ODIS_SEL3_WIDTH         (7U)
#define TRGMUX_APP_ETPU2_ODIS_SEL3(x)            (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_ETPU2_ODIS_SEL3_SHIFT)) & TRGMUX_APP_ETPU2_ODIS_SEL3_MASK)

#define TRGMUX_APP_ETPU2_ODIS_LK_MASK            (0x80000000U)
#define TRGMUX_APP_ETPU2_ODIS_LK_SHIFT           (31U)
#define TRGMUX_APP_ETPU2_ODIS_LK_WIDTH           (1U)
#define TRGMUX_APP_ETPU2_ODIS_LK(x)              (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_ETPU2_ODIS_LK_SHIFT)) & TRGMUX_APP_ETPU2_ODIS_LK_MASK)
/*! @} */

/*! @name LPI2C_0_TRIGGERED - TRGMUX LPI2C_0_Triggered */
/*! @{ */

#define TRGMUX_APP_LPI2C_0_TRIGGERED_SEL0_MASK   (0x7FU)
#define TRGMUX_APP_LPI2C_0_TRIGGERED_SEL0_SHIFT  (0U)
#define TRGMUX_APP_LPI2C_0_TRIGGERED_SEL0_WIDTH  (7U)
#define TRGMUX_APP_LPI2C_0_TRIGGERED_SEL0(x)     (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_LPI2C_0_TRIGGERED_SEL0_SHIFT)) & TRGMUX_APP_LPI2C_0_TRIGGERED_SEL0_MASK)

#define TRGMUX_APP_LPI2C_0_TRIGGERED_LK_MASK     (0x80000000U)
#define TRGMUX_APP_LPI2C_0_TRIGGERED_LK_SHIFT    (31U)
#define TRGMUX_APP_LPI2C_0_TRIGGERED_LK_WIDTH    (1U)
#define TRGMUX_APP_LPI2C_0_TRIGGERED_LK(x)       (((uint32_t)(((uint32_t)(x)) << TRGMUX_APP_LPI2C_0_TRIGGERED_LK_SHIFT)) & TRGMUX_APP_LPI2C_0_TRIGGERED_LK_MASK)
/*! @} */

/*!
 * @}
 */ /* end of group TRGMUX_APP_Register_Masks */

/*!
 * @}
 */ /* end of group TRGMUX_APP_Peripheral_Access_Layer */

#endif  /* #if !defined(S32K36_TRGMUX_APP_H_) */

/*==================================================================================================
*   Project              : RTD AUTOSAR 4.9
*   Platform             : CORTEXM
*   Peripheral           : 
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

#ifndef DMA_MUX_IP_CFG_DEFINES_H
#define DMA_MUX_IP_CFG_DEFINES_H

/**
*   @file Dma_Mux_Ip_CfgDefines.h
*
*   @addtogroup DMA_MUX_IP DMA_MUX IPV Driver
*   @{
*/

#ifdef __cplusplus
extern "C"{
#endif

/*==================================================================================================
                                         INCLUDE FILES
==================================================================================================*/
/**
 * Include specific header file
 */
#include "Std_Types.h" 
#include "S32K39_DMAMUX.h"
/*==================================================================================================
*                              SOURCE FILE VERSION INFORMATION
==================================================================================================*/
#define RM_DMA_MUX_IP_CFG_DEFINES_VENDOR_ID                    43
#define RM_DMA_MUX_IP_CFG_DEFINES_AR_RELEASE_MAJOR_VERSION     4
#define RM_DMA_MUX_IP_CFG_DEFINES_AR_RELEASE_MINOR_VERSION     9
#define RM_DMA_MUX_IP_CFG_DEFINES_AR_RELEASE_REVISION_VERSION  0
#define RM_DMA_MUX_IP_CFG_DEFINES_SW_MAJOR_VERSION             7
#define RM_DMA_MUX_IP_CFG_DEFINES_SW_MINOR_VERSION             0
#define RM_DMA_MUX_IP_CFG_DEFINES_SW_PATCH_VERSION             1

/*==================================================================================================
                                      FILE VERSION CHECKS
==================================================================================================*/
#ifndef DISABLE_MCAL_INTERMODULE_ASR_CHECK
/* Checks against Std_Types.h */
#if ((RM_DMA_MUX_IP_CFG_DEFINES_AR_RELEASE_MAJOR_VERSION != STD_AR_RELEASE_MAJOR_VERSION) || \
    (RM_DMA_MUX_IP_CFG_DEFINES_AR_RELEASE_MINOR_VERSION  != STD_AR_RELEASE_MINOR_VERSION))
    #error "AutoSar Version Numbers of Dma_Mux_Ip_Cfg_Defines.h and Std_Types.h are different"
#endif
#endif

/*==================================================================================================
*                                       LOCAL MACROS
==================================================================================================*/

#define RM_IP_ENABLE_DMA_MUX                (STD_ON)
/** @brief    Development error checking */
#define DMA_MUX_IP_DEV_ERROR_DETECT         (STD_ON)


#define DMA_MUX_IP_INSTANCE_COUNT            (4UL)
#define DMA_MUX_IP_INSTANCE_BASE_PTRS        {IP_DMAMUX_0, IP_DMAMUX_1, IP_DMAMUX_2, IP_DMAMUX_3}
#define DMA_MUX_IP_GATE_OFFSET(x)           ((x) ^ ((uint8)3UL))

/* Define the DMA_MUX instance by index number in the DMA_MUX instance list*/
#define DMA_MUX_INSTANCE_0                 (0U)
#define DMA_MUX_INSTANCE_1                 (1U)
#define DMA_MUX_INSTANCE_2                 (2U)
#define DMA_MUX_INSTANCE_3                 (3U)


/* Sources of DMA_MUX_INSTANCE_0 */
#define DMA_MUX_0_REQ_DISABLED                                        (0U)
#define DMA_MUX_0_SIUL_0                                              (1U)
#define DMA_MUX_0_SIUL_1                                              (2U)
#define DMA_MUX_0_SIUL_2                                              (3U)
#define DMA_MUX_0_SIUL_3                                              (4U)
#define DMA_MUX_0_SIUL_4                                              (5U)
#define DMA_MUX_0_SIUL_5                                              (6U)
#define DMA_MUX_0_SIUL_6                                              (7U)
#define DMA_MUX_0_SIUL_7                                              (8U)
#define DMA_MUX_0_I3C1_RX                                             (27U)
#define DMA_MUX_0_I3C1_TX                                             (28U)
#define DMA_MUX_0_FLEXCAN0_REQUEST                                    (29U)
#define DMA_MUX_0_FLEXCAN1_REQUEST                                    (30U)
#define DMA_MUX_0_FLEXCAN2_REQUEST                                    (31U)
#define DMA_MUX_0_FLEXCAN3_REQUEST                                    (32U)
#define DMA_MUX_0_FLEXIO_SHIFTER0                                     (33U)
#define DMA_MUX_0_FLEXIO_TIMER0                                       (33U)
#define DMA_MUX_0_FLEXIO_SHIFTER1                                     (34U)
#define DMA_MUX_0_FLEXIO_TIMER1                                       (34U)
#define DMA_MUX_0_FLEXIO_SHIFTER2                                     (35U)
#define DMA_MUX_0_FLEXIO_TIMER2                                       (35U)
#define DMA_MUX_0_FLEXIO_SHIFTER3                                     (36U)
#define DMA_MUX_0_FLEXIO_TIMER3                                       (36U)
#define DMA_MUX_0_LPUART0_TRANSMIT                                    (37U)
#define DMA_MUX_0_LPUART0_RECEIVE                                     (38U)
#define DMA_MUX_0_LPUART1_TRANSMIT                                    (39U)
#define DMA_MUX_0_LPUART1_RECEIVE                                     (40U)
#define DMA_MUX_0_LPI2C0_RX                                           (41U)
#define DMA_MUX_0_LPI2C0_RX_SLAVE                                     (41U)
#define DMA_MUX_0_LPI2C0_TX                                           (42U)
#define DMA_MUX_0_LPI2C0_TX_SLAVE                                     (42U)
#define DMA_MUX_0_LPSPI0_TX                                           (43U)
#define DMA_MUX_0_LPSPI0_RX                                           (44U)
#define DMA_MUX_0_LPSPI1_TX                                           (45U)
#define DMA_MUX_0_LPSPI1_RX                                           (46U)
#define DMA_MUX_0_LPSPI2_TX                                           (47U)
#define DMA_MUX_0_LPSPI2_RX                                           (48U)
#define DMA_MUX_0_LPSPI3_TX                                           (49U)
#define DMA_MUX_0_LPSPI3_RX                                           (50U)
#define DMA_MUX_0_I3C0_RX                                             (51U)
#define DMA_MUX_0_I3C0_TX                                             (52U)
#define DMA_MUX_0_QSPI_RX_BUFFER_DRAIN                                (53U)
#define DMA_MUX_0_QSPI_TX_BUFFER_FILL                                 (54U)
#define DMA_MUX_0_LPCMP0_COUT_REQUEST                                 (61U)
#define DMA_MUX_0_REQ_ALWAYS_ON_0                                     (62U)
#define DMA_MUX_0_REQ_ALWAYS_ON_1                                     (63U)

/* Sources of DMA_MUX_INSTANCE_1 */
#define DMA_MUX_1_REQ_DISABLED                                        (0U)
#define DMA_MUX_1_SIUL_8                                              (1U)
#define DMA_MUX_1_SIUL_9                                              (2U)
#define DMA_MUX_1_SIUL_10                                             (3U)
#define DMA_MUX_1_SIUL_11                                             (4U)
#define DMA_MUX_1_SIUL_12                                             (5U)
#define DMA_MUX_1_SIUL_13                                             (6U)
#define DMA_MUX_1_SIUL_14                                             (7U)
#define DMA_MUX_1_SIUL_15                                             (8U)
#define DMA_MUX_1_MSC_DSPI_TX_FIFO_FULL                               (15U)
#define DMA_MUX_1_MSC_DSPI_RX_FIFO_DRAIN                              (16U)
#define DMA_MUX_1_MSC_DSPI_CMD_FIFO_FULL                              (17U)
#define DMA_MUX_1_MSC_DSPI_DSI_DATA_MATCH                             (18U)
#define DMA_MUX_1_ENET_IEEE_1588_PTP_TIMER_CH0                        (27U)
#define DMA_MUX_1_ENET_IEEE_1588_PTP_TIMER_CH1                        (27U)
#define DMA_MUX_1_ENET_IEEE_1588_PTP_TIMER_CH2                        (27U)
#define DMA_MUX_1_ENET_IEEE_1588_PTP_TIMER_CH3                        (27U)
#define DMA_MUX_1_FLEXCAN4_REQUEST                                    (30U)
#define DMA_MUX_1_FLEXCAN5_REQUEST                                    (31U)
#define DMA_MUX_1_FLEXIO_FLEXIO_SHIFTER4                              (34U)
#define DMA_MUX_1_FLEXIO_FLEXIO_TIMER4                                (34U)
#define DMA_MUX_1_FLEXIO_FLEXIO_SHIFTER5                              (35U)
#define DMA_MUX_1_FLEXIO_FLEXIO_TIMER5                                (35U)
#define DMA_MUX_1_FLEXIO_FLEXIO_SHIFTER6                              (36U)
#define DMA_MUX_1_FLEXIO_FLEXIO_TIMER6                                (36U)
#define DMA_MUX_1_FLEXIO_FLEXIO_SHIFTER7                              (37U)
#define DMA_MUX_1_FLEXIO_FLEXIO_TIMER7                                (37U)
#define DMA_MUX_1_LPUART2_TRANSMIT                                    (38U)
#define DMA_MUX_1_LPUART2_RECEIVE                                     (39U)
#define DMA_MUX_1_LPUART3_TRANSMIT                                    (40U)
#define DMA_MUX_1_LPUART3_RECEIVE                                     (41U)
#define DMA_MUX_1_LPUART_MSC_RECEIVE                                  (49U)
#define DMA_MUX_1_LPI2C1_RX                                           (50U)
#define DMA_MUX_1_LPI2C1_RX_SLAVE                                     (50U)
#define DMA_MUX_1_LPI2C1_TX                                           (51U)
#define DMA_MUX_1_LPI2C1_TX_SLAVE                                     (51U)
#define DMA_MUX_1_LPSPI4_TX                                           (52U)
#define DMA_MUX_1_LPSPI4_RX                                           (53U)
#define DMA_MUX_1_LPSPI5_TX                                           (54U)
#define DMA_MUX_1_LPSPI5_RX                                           (55U)
#define DMA_MUX_1_LPCMP1_COUT_REQUEST                                 (60U)
#define DMA_MUX_1_REQ_ALWAYS_ON_0                                     (62U)
#define DMA_MUX_1_REQ_ALWAYS_ON_1                                     (63U)

/* Sources of DMA_MUX_INSTANCE_2 */
#define DMA_MUX_2_REQ_DISABLED                                        (0U)
#define DMA_MUX_2_BCTU0_FIFO0_REQUEST                                 (1U)
#define DMA_MUX_2_BCTU0_FIFO1_REQUEST                                 (2U)
#define DMA_MUX_2_BCTU0_FIFO2_REQUEST                                 (3U)
#define DMA_MUX_2_BCTU0_0                                             (4U)
#define DMA_MUX_2_BCTU0_1                                             (5U)
#define DMA_MUX_2_BCTU0_2                                             (6U)
#define DMA_MUX_2_LCU0_REQ_0                                          (7U)
#define DMA_MUX_2_LCU0_REQ_1                                          (8U)
#define DMA_MUX_2_LCU0_REQ_2                                          (9U)
#define DMA_MUX_2_EMIOS0_0                                            (10U)
#define DMA_MUX_2_EMIOS0_1                                            (11U)
#define DMA_MUX_2_EMIOS0_9                                            (12U)
#define DMA_MUX_2_EMIOS0_10                                           (13U)
#define DMA_MUX_2_ETPU_ENGINE_1_0                                     (16U)
#define DMA_MUX_2_ETPU_ENGINE_1_1                                     (17U)
#define DMA_MUX_2_ETPU_ENGINE_1_2                                     (18U)
#define DMA_MUX_2_ETPU_ENGINE_1_3                                     (19U)
#define DMA_MUX_2_ETPU_ENGINE_1_4                                     (20U)
#define DMA_MUX_2_ETPU_ENGINE_1_5                                     (21U)
#define DMA_MUX_2_ETPU_ENGINE_1_6                                     (22U)
#define DMA_MUX_2_ETPU_ENGINE_1_7                                     (23U)
#define DMA_MUX_2_ETPU_ENGINE_2_8                                     (24U)
#define DMA_MUX_2_ETPU_ENGINE_2_9                                     (25U)
#define DMA_MUX_2_ETPU_ENGINE_2_10                                    (26U)
#define DMA_MUX_2_ETPU_ENGINE_2_11                                    (27U)
#define DMA_MUX_2_ETPU_ENGINE_2_12                                    (28U)
#define DMA_MUX_2_ETPU_ENGINE_2_15                                    (29U)
#define DMA_MUX_2_ETPU_ENGINE_1_16                                    (30U)
#define DMA_MUX_2_ETPU_ENGINE_1_17                                    (31U)
#define DMA_MUX_2_ETPU_ENGINE_1_18                                    (32U)
#define DMA_MUX_2_ETPU_ENGINE_1_19                                    (33U)
#define DMA_MUX_2_ETPU_ENGINE_1_20                                    (34U)
#define DMA_MUX_2_ETPU_ENGINE_1_21                                    (35U)
#define DMA_MUX_2_ETPU_ENGINE_1_22                                    (36U)
#define DMA_MUX_2_ETPU_ENGINE_1_23                                    (37U)
#define DMA_MUX_2_ETPU_ENGINE_2_24                                    (38U)
#define DMA_MUX_2_ETPU_ENGINE_2_25                                    (39U)
#define DMA_MUX_2_EFLEXPWM_0_FLEXPWM_VAL0                             (40U)
#define DMA_MUX_2_EFLEXPWM_0_FLEXPWM_CAP0                             (41U)
#define DMA_MUX_2_EFLEXPWM_1_FLEXPWM_VAL1                             (42U)
#define DMA_MUX_2_EFLEXPWM_1_FLEXPWM_CAP1                             (43U)
#define DMA_MUX_2_EFLEXPWM_0_FLEXPWM_VAL2                             (44U)
#define DMA_MUX_2_EFLEXPWM_0_FLEXPWM_CAP2                             (45U)
#define DMA_MUX_2_EFLEXPWM_1_FLEXPWM_VAL3                             (46U)
#define DMA_MUX_2_EFLEXPWM_1_FLEXPWM_CAP3                             (47U)
#define DMA_MUX_2_SIPI1_REQ_CHANNEL0                                  (49U)
#define DMA_MUX_2_SIPI1_REQ_CHANNEL1                                  (50U)
#define DMA_MUX_2_SIPI1_REQ_CHANNEL2                                  (51U)
#define DMA_MUX_2_SIPI1_REQ_CHANNEL3                                  (52U)
#define DMA_MUX_2_DAC_0_REQ_0                                         (53U)
#define DMA_MUX_2_SA_IP_ADC_C40ESF3_ADC_SD_0_EOC                      (54U)
#define DMA_MUX_2_SA_IP_ADC_C40ESF3_ADC_SD_1_EOC                      (55U)
#define DMA_MUX_2_COOLFLUX_DMA_TRIGGER_OUT_0                          (56U)
#define DMA_MUX_2_COOLFLUX_DMA_TRIGGER_OUT_1                          (57U)
#define DMA_MUX_2_COOLFLUX_DMA_TRIGGER_OUT_4                          (58U)
#define DMA_MUX_2_ADC0_ADC0_REQUEST                                   (59U)
#define DMA_MUX_2_ADC1_ADC1_REQUEST                                   (60U)
#define DMA_MUX_2_ADC2_ADC2_REQUEST                                   (61U)
#define DMA_MUX_2_REQ_ALWAYS_ON_0                                     (62U)
#define DMA_MUX_2_REQ_ALWAYS_ON_1                                     (63U)

/* Sources of DMA_MUX_INSTANCE_3 */
#define DMA_MUX_3_REQ_DISABLED                                        (0U)
#define DMA_MUX_3_BCTU1_FIFO0_REQUEST                                 (1U)
#define DMA_MUX_3_BCTU1_FIFO1_REQUEST                                 (2U)
#define DMA_MUX_3_BCTU1_FIFO2_REQUEST                                 (3U)
#define DMA_MUX_3_BCTU1_0                                             (5U)
#define DMA_MUX_3_BCTU1_1                                             (6U)
#define DMA_MUX_3_BCTU1_2                                             (7U)
#define DMA_MUX_3_BCTU1_3                                             (8U)
#define DMA_MUX_3_LCU1_REQ_0                                          (9U)
#define DMA_MUX_3_LCU1_REQ_1                                          (10U)
#define DMA_MUX_3_LCU1_REQ_2                                          (11U)
#define DMA_MUX_3_EMIOS0_16                                           (12U)
#define DMA_MUX_3_EMIOS0_17                                           (13U)
#define DMA_MUX_3_EMIOS0_18                                           (14U)
#define DMA_MUX_3_EMIOS0_19                                           (15U)
#define DMA_MUX_3_ETPU_ENGINE_2_0                                     (16U)
#define DMA_MUX_3_ETPU_ENGINE_2_1                                     (17U)
#define DMA_MUX_3_ETPU_ENGINE_2_2                                     (18U)
#define DMA_MUX_3_ETPU_ENGINE_2_3                                     (19U)
#define DMA_MUX_3_ETPU_ENGINE_2_4                                     (20U)
#define DMA_MUX_3_ETPU_ENGINE_2_5                                     (21U)
#define DMA_MUX_3_ETPU_ENGINE_2_6                                     (22U)
#define DMA_MUX_3_ETPU_ENGINE_2_7                                     (23U)
#define DMA_MUX_3_ETPU_ENGINE_1_8                                     (24U)
#define DMA_MUX_3_ETPU_ENGINE_1_9                                     (25U)
#define DMA_MUX_3_ETPU_ENGINE_1_10                                    (26U)
#define DMA_MUX_3_ETPU_ENGINE_1_11                                    (27U)
#define DMA_MUX_3_ETPU_ENGINE_1_12                                    (28U)
#define DMA_MUX_3_ETPU_ENGINE_1_15                                    (29U)
#define DMA_MUX_3_ETPU_ENGINE_2_16                                    (30U)
#define DMA_MUX_3_ETPU_ENGINE_2_17                                    (31U)
#define DMA_MUX_3_ETPU_ENGINE_2_18                                    (32U)
#define DMA_MUX_3_ETPU_ENGINE_2_19                                    (33U)
#define DMA_MUX_3_ETPU_ENGINE_2_20                                    (34U)
#define DMA_MUX_3_ETPU_ENGINE_2_21                                    (35U)
#define DMA_MUX_3_ETPU_ENGINE_2_22                                    (36U)
#define DMA_MUX_3_ETPU_ENGINE_2_23                                    (37U)
#define DMA_MUX_3_ETPU_ENGINE_1_24                                    (38U)
#define DMA_MUX_3_ETPU_ENGINE_1_25                                    (39U)
#define DMA_MUX_3_EFLEXPWM_1_FLEXPWM_VAL0                             (40U)
#define DMA_MUX_3_EFLEXPWM_1_FLEXPWM_CAP0                             (41U)
#define DMA_MUX_3_EFLEXPWM_0_FLEXPWM_VAL1                             (42U)
#define DMA_MUX_3_EFLEXPWM_0_FLEXPWM_CAP1                             (43U)
#define DMA_MUX_3_EFLEXPWM_1_FLEXPWM_VAL2                             (44U)
#define DMA_MUX_3_EFLEXPWM_1_FLEXPWM_CAP2                             (45U)
#define DMA_MUX_3_EFLEXPWM_0_FLEXPWM_VAL3                             (46U)
#define DMA_MUX_3_EFLEXPWM_0_FLEXPWM_CAP3                             (47U)
#define DMA_MUX_3_SA_IP_ADC_C40ESF3_REQUEST                           (51U)
#define DMA_MUX_3_SA_IP_ADC_C40ESF3_ADC_SD_2_EOC                      (53U)
#define DMA_MUX_3_SA_IP_ADC_C40ESF3_ADC_SD_3_EOC                      (54U)
#define DMA_MUX_3_COOLFLUX_DMA_TRIGGER_OUT_2                          (55U)
#define DMA_MUX_3_COOLFLUX_DMA_TRIGGER_OUT_3                          (56U)
#define DMA_MUX_3_COOLFLUX_DMA_TRIGGER_OUT_5                          (57U)
#define DMA_MUX_3_SA_IP_ADC_C40ESF3_ADC3_REQUEST                      (58U)
#define DMA_MUX_3_SA_IP_ADC_C40ESF3_ADC4_REQUEST                      (59U)
#define DMA_MUX_3_SA_IP_ADC_C40ESF3_ADC5_REQUEST                      (60U)
#define DMA_MUX_3_SA_IP_ADC_C40ESF3_ADC6_REQUEST                      (61U)
#define DMA_MUX_3_REQ_ALWAYS_ON_0                                     (62U)
#define DMA_MUX_3_REQ_ALWAYS_ON_1                                     (63U)

#ifdef __cplusplus
}
#endif

/** @} */

#endif /* DMA_MUX_IP_CFG_DEFINES_H */


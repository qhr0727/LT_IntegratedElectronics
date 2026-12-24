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

#ifndef MSCM_IP_CFG_DEFINES_H
#define MSCM_IP_CFG_DEFINES_H

/**
*   @file Mscm_Ip_Cfg_Defines.h
*
*   @addtogroup MSCM_IP MSCM IPV Driver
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
#include "S32K39_MSCM.h"
/*==================================================================================================
*                              SOURCE FILE VERSION INFORMATION
==================================================================================================*/
#define RM_MSCM_IP_CFG_DEFINES_VENDOR_ID                          43
#define RM_MSCM_IP_CFG_DEFINES_AR_RELEASE_MAJOR_VERSION           4
#define RM_MSCM_IP_CFG_DEFINES_AR_RELEASE_MINOR_VERSION           9
#define RM_MSCM_IP_CFG_DEFINES_AR_RELEASE_REVISION_VERSION        0
#define RM_MSCM_IP_CFG_DEFINES_SW_MAJOR_VERSION                   7
#define RM_MSCM_IP_CFG_DEFINES_SW_MINOR_VERSION                   0
#define RM_MSCM_IP_CFG_DEFINES_SW_PATCH_VERSION                   1

/*==================================================================================================
*                                   FILE VERSION CHECKS
==================================================================================================*/
#ifndef DISABLE_MCAL_INTERMODULE_ASR_CHECK
/* Checks against Std_Types.h */
#if ((RM_MSCM_IP_CFG_DEFINES_AR_RELEASE_MAJOR_VERSION    != STD_AR_RELEASE_MAJOR_VERSION) || \
    (RM_MSCM_IP_CFG_DEFINES_AR_RELEASE_MINOR_VERSION     != STD_AR_RELEASE_MINOR_VERSION))
    #error "AutoSar Version Numbers of Mscm_Ip_Cfg_Defines.h and Std_Types.h are different"
#endif
#endif

/*==================================================================================================
*                                       DEFINES AND MACROS
==================================================================================================*/
#define RM_IP_ENABLE_MSCM                           (STD_OFF)

/** @brief    Core Mask to write MSCM Register */
#define MSCM_IP_CORE_MASK                           (7U)

/** @brief    Development error checking */
#define MSCM_IP_DEV_ERROR_DETECT                    (STD_OFF)
/** @brief        Last implemented interrupt routing */
#define MSCM_IP_SPI_MAX                             (239U)
/** @brief        Number of SPI Routing Support */
#define MSCM_IP_SPI_COUNT                           (225U)

/** @brief        SPI Number Configuration */
#define MSCM_CPU_TO_CPU_INT0                            (0U)
#define MSCM_CPU_TO_CPU_INT1                            (1U)
#define MSCM_CPU_TO_CPU_INT2                            (2U)
#define MSCM_CPU_TO_CPU_INT3                            (3U)
#define MSCM_DMA_TCD_0_0                                (4U)
#define MSCM_DMA_TCD_2_0                                (5U)
#define MSCM_DMA_TCD_4_0                                (6U)
#define MSCM_DMA_TCD_6_0                                (7U)
#define MSCM_DMA_TCD_8_0                                (8U)
#define MSCM_DMA_TCD_10_0                               (9U)
#define MSCM_DMA_TCD_12_0                               (10U)
#define MSCM_DMA_TCD_14_0                               (11U)
#define MSCM_DMA_TCD_16_0                               (12U)
#define MSCM_DMA_TCD_18_0                               (13U)
#define MSCM_DMA_TCD_20_0                               (14U)
#define MSCM_DMA_TCD_22_0                               (15U)
#define MSCM_DMA_TCD_24_0                               (16U)
#define MSCM_DMA_TCD_26_0                               (17U)
#define MSCM_DMA_TCD_28_0                               (18U)
#define MSCM_DMA_TCD_30_0                               (19U)
#define MSCM_DMA_TCD_0_1                                (20U)
#define MSCM_DMA_TCD_2_1                                (21U)
#define MSCM_DMA_TCD_4_1                                (22U)
#define MSCM_DMA_TCD_6_1                                (23U)
#define MSCM_DMA_TCD_8_1                                (24U)
#define MSCM_DMA_TCD_10_1                               (25U)
#define MSCM_DMA_TCD_12_1                               (26U)
#define MSCM_DMA_TCD_14_1                               (27U)
#define MSCM_DMA_TCD_16_1                               (28U)
#define MSCM_DMA_TCD_18_1                               (29U)
#define MSCM_DMA_TCD_20_1                               (30U)
#define MSCM_DMA_TCD_22_1                               (31U)
#define MSCM_DMA_TCD_24_1                               (32U)
#define MSCM_DMA_TCD_26_1                               (33U)
#define MSCM_DMA_TCD_28_1                               (34U)
#define MSCM_DMA_TCD_30_1                               (35U)
#define MSCM_ERROR_REPORTING_MODULE_0                   (36U)
#define MSCM_ERROR_REPORTING_MODULE_1                   (37U)
#define MSCM_MCM                                        (38U)
#define MSCM_SYSTEM_TIMER_MODULE_0                      (39U)
#define MSCM_SYSTEM_TIMER_MODULE_1                      (40U)
#define MSCM_SYSTEM_TIMER_MODULE_2                      (41U)
#define MSCM_WATCHDOG_0                                 (42U)
#define MSCM_WATCHDOG_1                                 (43U)
#define MSCM_WATCHDOG_2                                 (44U)
#define MSCM_CTI_INTERRUPT_0                            (45U)
#define MSCM_CTI_INTERRUPT_1                            (46U)
#define MSCM_CTI_INTERRUPT_2                            (47U)
#define MSCM_FLASH_0                                    (48U)
#define MSCM_FLASH_1                                    (49U)
#define MSCM_FLASH_2                                    (50U)
#define MSCM_RESET_GENERATION_MODULE                    (51U)
#define MSCM_PMC                                        (52U)
#define MSCM_SIUL_IRQ0                                  (53U)
#define MSCM_SIUL_IRQ1                                  (54U)
#define MSCM_SIUL_IRQ2                                  (55U)
#define MSCM_SIUL_IRQ3                                  (56U)
#define MSCM_ETPU_0                                     (57U)
#define MSCM_ETPU_1                                     (58U)
#define MSCM_ETPU_2                                     (59U)
#define MSCM_ETPU_3                                     (60U)
#define MSCM_EMIOS_0_0                                  (61U)
#define MSCM_EMIOS_0_1                                  (62U)
#define MSCM_EMIOS_0_2                                  (63U)
#define MSCM_EMIOS_0_3                                  (64U)
#define MSCM_EMIOS_0_4                                  (65U)
#define MSCM_EMIOS_0_5                                  (66U)
#define MSCM_ZIPWIRE_0                                  (67U)
#define MSCM_ZIPWIRE_1                                  (68U)
#define MSCM_ZIPWIRE_2                                  (69U)
#define MSCM_ZIPWIRE_3                                  (70U)
#define MSCM_ZIPWIRE_4                                  (71U)
#define MSCM_ZIPWIRE_5                                  (72U)
#define MSCM_ZIPWIRE_6                                  (73U)
#define MSCM_ZIPWIRE_7                                  (74U)
#define MSCM_ZIPWIRE_8                                  (75U)
#define MSCM_ZIPWIRE_9                                  (76U)
#define MSCM_ZIPWIRE_10                                 (77U)
#define MSCM_ZIPWIRE_11                                 (78U)
#define MSCM_ETPU_4                                     (79U)
#define MSCM_ETPU_5                                     (80U)
#define MSCM_ETPU_6                                     (81U)
#define MSCM_ETPU_7                                     (82U)
#define MSCM_WAKEUP_UNIT                                (83U)
#define MSCM_CMU0                                       (84U)
#define MSCM_CMU1                                       (85U)
#define MSCM_CMU2                                       (86U)
#define MSCM_BODY_CROSS_TRIGGERING_UNIT_0               (87U)
#define MSCM_BODY_CROSS_TRIGGERING_UNIT_1               (88U)
#define MSCM_ETPU_8                                     (89U)
#define MSCM_ETPU_9                                     (90U)
#define MSCM_ETPU_10                                    (91U)
#define MSCM_LOGIC_CONTROL_UNIT_0                       (92U)
#define MSCM_LOGIC_CONTROL_UNIT_1                       (93U)
#define MSCM_ETPU_11                                    (94U)
#define MSCM_ETPU_12                                    (95U)
#define MSCM_PIT_0                                      (96U)
#define MSCM_PIT_1                                      (97U)
#define MSCM_PIT_2                                      (98U)
#define MSCM_ETPU_13                                    (99U)
#define MSCM_ETPU_14                                    (100U)
#define MSCM_ETPU_15                                    (101U)
#define MSCM_RTC                                        (102U)
#define MSCM_ETPU_16                                    (103U)
#define MSCM_ETPU_17                                    (104U)
#define MSCM_EMAC_0                                     (105U)
#define MSCM_EMAC_1                                     (106U)
#define MSCM_EMAC_2                                     (107U)
#define MSCM_EMAC_3                                     (108U)
#define MSCM_FLEXCAN0_0                                 (109U)
#define MSCM_FLEXCAN0_1                                 (110U)
#define MSCM_FLEXCAN0_2                                 (111U)
#define MSCM_FLEXCAN0_3                                 (112U)
#define MSCM_FLEXCAN1_0                                 (113U)
#define MSCM_FLEXCAN1_1                                 (114U)
#define MSCM_FLEXCAN1_2                                 (115U)
#define MSCM_FLEXCAN2_0                                 (116U)
#define MSCM_FLEXCAN2_1                                 (117U)
#define MSCM_FLEXCAN2_2                                 (118U)
#define MSCM_FLEXCAN3_0                                 (119U)
#define MSCM_FLEXCAN3_1                                 (120U)
#define MSCM_FLEXCAN4_0                                 (121U)
#define MSCM_FLEXCAN4_1                                 (122U)
#define MSCM_FLEXCAN5_0                                 (123U)
#define MSCM_FLEXCAN5_1                                 (124U)
#define MSCM_ETPU_18                                    (125U)
#define MSCM_ETPU_19                                    (126U)
#define MSCM_ETPU_20                                    (127U)
#define MSCM_ETPU_21                                    (128U)
#define MSCM_FLEXCAN1_3                                 (129U)
#define MSCM_FLEXCAN2_3                                 (130U)
#define MSCM_FLEXCAN3_2                                 (131U)
#define MSCM_FLEXCAN4_2                                 (132U)
#define MSCM_FLEXCAN5_2                                 (133U)
#define MSCM_ETPU_22                                    (134U)
#define MSCM_ETPU_23                                    (135U)
#define MSCM_ETPU_24                                    (136U)
#define MSCM_SWG_0                                      (137U)
#define MSCM_ETPU_25                                    (138U)
#define MSCM_FLEXIBLE_IO                                (139U)
#define MSCM_ETPU_26                                    (140U)
#define MSCM_LPUART_0                                   (141U)
#define MSCM_LPUART_1                                   (142U)
#define MSCM_LPUART_2                                   (143U)
#define MSCM_LPUART_3                                   (144U)
#define MSCM_LPUART_4                                   (145U)
#define MSCM_LPUART_5                                   (146U)
#define MSCM_ETPU_27                                    (147U)
#define MSCM_ETPU_28                                    (148U)
#define MSCM_ETPU_29                                    (149U)
#define MSCM_ETPU_30                                    (150U)
#define MSCM_ETPU_31                                    (151U)
#define MSCM_ETPU_32                                    (152U)
#define MSCM_ETPU_33                                    (153U)
#define MSCM_ETPU_34                                    (154U)
#define MSCM_ETPU_35                                    (155U)
#define MSCM_ETPU_36                                    (156U)
#define MSCM_ETPU_37                                    (157U)
#define MSCM_ETPU_38                                    (158U)
#define MSCM_ETPU_39                                    (159U)
#define MSCM_LPI2C_0                                    (161U)
#define MSCM_LPI2C_1                                    (162U)
#define MSCM_DSPI                                       (164U)
#define MSCM_LPSPI_0                                    (165U)
#define MSCM_LPSPI_1                                    (166U)
#define MSCM_LPSPI_2                                    (167U)
#define MSCM_LPSPI_3                                    (168U)
#define MSCM_LPSPI_4                                    (169U)
#define MSCM_LPSPI_5                                    (170U)
#define MSCM_ETPU_40                                    (171U)
#define MSCM_ETPU_41                                    (172U)
#define MSCM_QSPI                                       (173U)
#define MSCM_ETPU_42                                    (174U)
#define MSCM_ETPU_43                                    (175U)
#define MSCM_EFLEXPWM0_0                                (176U)
#define MSCM_EFLEXPWM1_0                                (177U)
#define MSCM_JDC_JTAG                                   (178U)
#define MSCM_SD_ADCS                                    (179U)
#define MSCM_ADC_0                                      (180U)
#define MSCM_ADC_1                                      (181U)
#define MSCM_ADC_2                                      (182U)
#define MSCM_LOW_POWER_COMPARATOR_0                     (183U)
#define MSCM_LOW_POWER_COMPARATOR_1                     (184U)
#define MSCM_ADC_3                                      (185U)
#define MSCM_ADC_4                                      (186U)
#define MSCM_ADC_5                                      (187U)
#define MSCM_ADC_6                                      (188U)
#define MSCM_FAULT_COLLECTION_CONTROL_UNIT_0            (189U)
#define MSCM_FAULT_COLLECTION_CONTROL_UNIT_1            (190U)
#define MSCM_SELF_TEST_CONTROL_UNIT                     (191U)
#define MSCM_HSE_EXCEPTION_0                            (192U)
#define MSCM_HSE_EXCEPTION_1                            (193U)
#define MSCM_HSE_EXCEPTION_2                            (194U)
#define MSCM_HSE_EXCEPTION_3                            (195U)
#define MSCM_HSE_EXCEPTION_4                            (196U)
#define MSCM_HSE_EXCEPTION_5                            (197U)
#define MSCM_ETPU_44                                    (198U)
#define MSCM_ETPU_45                                    (199U)
#define MSCM_ETPU_46                                    (200U)
#define MSCM_ETPU_47                                    (201U)
#define MSCM_MU_A_EXCEPTION_0                           (202U)
#define MSCM_MU_A_EXCEPTION_1                           (203U)
#define MSCM_MU_A_EXCEPTION_2                           (204U)
#define MSCM_MU_B_EXCEPTION_0                           (205U)
#define MSCM_MU_B_EXCEPTION_1                           (206U)
#define MSCM_MU_B_EXCEPTION_2                           (207U)
#define MSCM_SOC_RESET_SOURCES_BYPASS                   (212U)
#define MSCM_EFLEXPWM1_1                                (214U)
#define MSCM_EXTENDED_RESOURCE_DOMAIN_CONTROLLER        (216U)
#define MSCM_COOLFLUX_0                                 (224U)
#define MSCM_COOLFLUX_1                                 (225U)
#define MSCM_COOLFLUX_2                                 (226U)
#define MSCM_COOLFLUX_3                                 (227U)
#define MSCM_COOLFLUX_4                                 (228U)
#define MSCM_ETPU_48                                    (229U)
#define MSCM_ETPU_49                                    (230U)
#define MSCM_ETPU_50                                    (231U)
#define MSCM_SWG_1                                      (232U)
#define MSCM_ETPU_51                                    (233U)
#define MSCM_EFLEXPWM0_1                                (234U)
#define MSCM_EFLEXPWM0_2                                (235U)
#define MSCM_EFLEXPWM0_3                                (236U)
#define MSCM_EFLEXPWM0_4                                (237U)
#define MSCM_EFLEXPWM1_2                                (238U)
#define MSCM_EFLEXPWM1_3                                (239U)

#ifdef __cplusplus
}
#endif

/** @} */

#endif /* MSCM_IP_CFG_DEFINES_H */


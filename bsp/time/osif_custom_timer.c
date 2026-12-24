/**
 * @file    osif_custom_timer.c
 * @brief   基于 STM0 的 OsIf Custom 计时适配实现。
 *
 * @details 对接 RTD OsIf 的 Custom 计时接口，使用 STM0 自由运行计数器
 *          完成计数读取和增量计算，并依据有效计数频率进行微秒换算。
 *
 * @note    STM0 的硬件初始化与启动由 STM 模块负责。
 * @note    适用于单核、固定计数频率配置；初始化和频率设置在计时使用前完成，
 *          计时期间保持计数器连续运行，不得清零 CNT 或改变计数频率。
 */

/*==================================================================================================
*                                         INCLUDE FILES
==================================================================================================*/
#include "OsIf_Timer_Custom.h"

#include "Clock_Ip.h"
#include "OsIf_Cfg_TypesDef.h"
#include "Stm_Ip.h"
#include "Stm_Ip_SA_PBcfg.h"

/*==================================================================================================
*                              SOURCE FILE VERSION INFORMATION
==================================================================================================*/

/*==================================================================================================
*                                      FILE VERSION CHECKS
==================================================================================================*/

/*==================================================================================================
*                                          LOCAL DEFINIES
==================================================================================================*/

/*==================================================================================================
*                                       LOCAL MACROS
==================================================================================================*/

/*==================================================================================================
*                          LOCAL TYPEDEFS (STRUCTURES, UNIONS, ENUMS)
==================================================================================================*/

/*==================================================================================================
*                                       LOCAL CONSTANTS
==================================================================================================*/

/*==================================================================================================
*                                       LOCAL VARIABLES
==================================================================================================*/
/** @brief CNT 有效计数频率，单位为 Hz；0U 表示尚未设置。 */
static uint32 s_counterFrequencyHz = 0U;

/*==================================================================================================
*                                       GLOBAL CONSTANTS
==================================================================================================*/

/*==================================================================================================
*                                       GLOBAL VARIABLES
==================================================================================================*/

/*==================================================================================================
*                                   LOCAL FUNCTION PROTOTYPES
==================================================================================================*/

/*==================================================================================================
*                                   GLOBAL FUNCTION PROTOTYPES
==================================================================================================*/

/*==================================================================================================
*                                       LOCAL FUNCTIONS
==================================================================================================*/

/*==================================================================================================
*                                       GLOBAL FUNCTIONS
==================================================================================================*/
/**
 * @brief 初始化 Custom 计时适配层的计数频率。
 * @details 根据 STM0 输入时钟与 STM_0_InitConfig_PB 的分频配置计算 CNT 有效频率，并保存用于时间换算。
 * @pre 仅在启动阶段、计时使用前调用，且 Clock 已完成初始化。
 * @pre STM0 已使用 STM_0_InitConfig_PB 初始化并启动，此后未改变硬件分频。
 * @pre 计算得到的有效计数频率非零，且不超过 0xFFFFFFFFU。
 * @note 仅建立软件换算参数，不初始化、启动或清零 STM 硬件。
 */
void OsIf_Timer_Custom_Init(void)
{
    uint64 inputFrequencyHz;
    uint64 counterFrequencyHz;
    uint32 divider;

    inputFrequencyHz = Clock_Ip_GetClockFrequency(STM0_CLK);
    divider = (uint32)STM_0_InitConfig_PB.clockPrescaler + 1U;
    counterFrequencyHz = inputFrequencyHz / divider;

    OSIF_DEV_ASSERT(counterFrequencyHz > 0U);
    OSIF_DEV_ASSERT(counterFrequencyHz <= 0xFFFFFFFFU);

    OsIf_Timer_Custom_SetTimerFrequency((uint32)counterFrequencyHz);
}

/**
 * @brief 读取 STM0 的当前计数值。
 * @return STM0 CNT 的当前 32 位无符号计数值，单位为硬件计数 tick。
 * @pre STM0 时钟已就绪，且 STM0 已由 STM 模块初始化并启动。
 */
uint32 OsIf_Timer_Custom_GetCounter(void)
{
    return Stm_Ip_GetCounterValue(STM_0_IP_INSTANCE_NUMBER);
}

/**
 * @brief 计算相对上次参考值的计数增量，并更新参考值。
 * @param[in,out] CurrentRef 计数参考值指针；输入为上次读数，输出为本次读数。
 * @return 两次采样之间的无符号计数增量，单位为硬件计数 tick。
 * @pre CurrentRef 非空，首次使用前已保存 OsIf_Timer_Custom_GetCounter() 的返回值。
 * @pre STM0 已初始化并启动；相邻采样间隔小于 2^32 个计数，期间 CNT 未被重置。
 * @note 每个独立计时过程使用各自的参考值；累计时长需累加返回的计数增量。
 */
uint32 OsIf_Timer_Custom_GetElapsed(uint32 * const CurrentRef)
{
    uint32 currentCounter;
    uint32 elapsed;

    OSIF_DEV_ASSERT(CurrentRef != NULL_PTR);

    currentCounter = OsIf_Timer_Custom_GetCounter();
    elapsed = currentCounter - *CurrentRef;

    *CurrentRef = currentCounter;

    return elapsed;
}

/**
 * @brief 设置时间换算使用的有效计数频率。
 * @param[in] Freq STM 内部分频后的 CNT 计数频率，单位为 Hz，应大于零。
 * @pre 仅在启动阶段、计时使用前调用；Freq 应与 CNT 实际计数频率一致。
 * @note 仅保存软件换算参数，不修改 STM 硬件时钟、分频或计数值。
 */
void OsIf_Timer_Custom_SetTimerFrequency(uint32 Freq)
{
    OSIF_DEV_ASSERT(Freq > 0U);

    s_counterFrequencyHz = Freq;
}

/**
 * @brief 将微秒时间转换为 Custom 计数值。
 * @param[in] Micros 待转换的时间，单位为微秒，允许为 0U。
 * @return 向下取整后的计数值，单位为硬件计数 tick。
 * @pre 已通过 OsIf_Timer_Custom_Init() 或 OsIf_Timer_Custom_SetTimerFrequency() 设置非零有效计数频率。
 * @pre 换算结果不超过 32 位无符号整数上限 0xFFFFFFFFU。
 */
uint32 OsIf_Timer_Custom_MicrosToTicks(uint32 Micros)
{
    uint64 ticks;

    OSIF_DEV_ASSERT(s_counterFrequencyHz > 0U);

    ticks = ((uint64)Micros * s_counterFrequencyHz) / 1000000U;

    OSIF_DEV_ASSERT(ticks <= 0xFFFFFFFFU);

    return (uint32)ticks;
}

/** @file hal_platform.c  S32K396 Empty 单核启动。向量表搬移和核路由由 SystemInit 完成。 */
#include "hal_platform.h"
#include "s32k396_internal.h"
#include "Clock_Ip.h"
#include "OsIf_Timer_Custom.h"
#include "S32K39_DCM_GPR.h"
#include "S32K39_DMA.h"
#include "S32K39_MC_ME.h"
#include "S32K39_SCB.h"
#include "S32K39_STM.h"

hal_status_t hal_platform_init(void)
{
    /* 只使用 RTD 时钟配置。UART、CAN、SPI、EIRQ 的引脚和向量由各自 Port 接管。 */
    if (Clock_Ip_Init(&Clock_Ip_aClockConfig[0]) != CLOCK_IP_SUCCESS)
    {
        return HAL_STATUS_ERROR;
    }

    const uint32_t gates = MC_ME_PRTN1_COFB0_STAT_BLOCK29_MASK |
                           MC_ME_PRTN1_COFB0_STAT_BLOCK3_MASK;
    if ((S32_SCB->VTOR != 0x20000000UL) ||
        ((IP_MC_ME->PRTN1_COFB0_STAT & gates) != gates) ||
        (Clock_Ip_GetClockFrequency(STM0_CLK) != 16000000U) ||
        (Clock_Ip_GetClockFrequency(LPSPI0_CLK) != 80000000U))
    {
        return HAL_STATUS_NOT_READY;
    }

    /* 停驻的 M7_2 不能冻结由 M7_0 使用的 eDMA 和 LPSPI0。保留 M7_0 自身的调试冻结行为。 */
    IP_DCM_GPR->DCMRWD12 |= DCM_GPR_DCMRWD12_EDMA_DBG_DIS_CM7_2_MASK |
                            DCM_GPR_DCMRWD12_LPSPI0_DBG_DIS_CM7_2_MASK;
    IP_EDMA_0->CSR &= ~(DMA_CSR_HALT_MASK | DMA_CSR_HAE_MASK);
    IP_STM_0->CR = STM_CR_FRZ_MASK | STM_CR_CPS(15U) | STM_CR_TEN_MASK;
    S32_Barrier();
    return S32_TimeReady() ? HAL_STATUS_OK : HAL_STATUS_NOT_READY;
}

/* Clock_Ip 在时钟切换期间使用 OSIF_COUNTER_DUMMY。配置完成后，
 * OSIF_COUNTER_CUSTOM 复用 1 MHz STM0，SysTick 仍归 FreeRTOS。 */
uint32 OsIf_Timer_Custom_GetCounter(void)
{
    return S32_NowUs();
}

uint32 OsIf_Timer_Custom_GetElapsed(uint32 *const reference)
{
    const uint32 now = S32_NowUs();
    const uint32 elapsed = now - *reference;
    *reference = now;
    return elapsed;
}

uint32 OsIf_Timer_Custom_MicrosToTicks(uint32 micros)
{
    return micros;
}

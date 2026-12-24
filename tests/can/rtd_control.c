/**
 * @file rtd_control.c
 * @brief 隔离对照固件。使用 Empty 生成的引脚和 FlexCAN RTD 配置，不链接框架 CAN。
 * @note 仅观察地址被硬件拒收时的 ESR1。不开 CAN 中断，不提交发送，正常模式仍会参与 ACK。
 */
#include "can_bench.h"
#include <stdio.h>
#include "FlexCAN_Ip.h"
#include "FlexCAN_Ip_Sa_PBcfg.h"
#include "Siul2_Port_Ip.h"
#include "Siul2_Port_Ip_Cfg.h"
#include "S32K39_FLEXCAN.h"
#include "FreeRTOS.h"
#include "task.h"

static StaticTask_t s_control;
static StackType_t s_stack[384];
static volatile uint32_t s_errors, s_stuff, s_last;
static unsigned s_ready;

/** @brief 生成配置引用此回调。对照镜像屏蔽 NVIC，仅轮询。 */
void Can_EventCallback(uint8 instance, Flexcan_Ip_EventType event, uint32 index,
                       const Flexcan_Ip_StateType *state)
{
    (void)instance;
    (void)event;
    (void)index;
    (void)state;
}

/** @brief 生成配置要求的错误回调占位。错误由下方任务统一读取和确认。 */
void Can_ErrorCallback(uint8 instance, Flexcan_Ip_EventType event, uint32 status,
                       const Flexcan_Ip_StateType *state)
{
    (void)instance;
    (void)event;
    (void)status;
    (void)state;
}

/** @brief ESR1 错误详情为读清位。一次读取后检查原始位并仅确认 ERRINT。 */
static void Sample(void *arg)
{
    (void)arg;
    for (;;)
    {
        const uint32_t esr = FlexCAN_Ip_GetErrorStatus(0U);
        if ((esr & FLEXCAN_ESR1_ERRINT_MASK) != 0U)
        {
            ++s_errors;
            s_last = esr;
            if ((esr & FLEXCAN_ESR1_STFERR_MASK) != 0U) { ++s_stuff; }
            FlexCAN_Ip_ClearErrorStatus(0U, FLEXCAN_ESR1_ERRINT_MASK);
        }
        vTaskDelay(1U);
    }
}

void CanBench_Init(void)
{
    const Siul2_Port_Ip_PinSettingsConfig *pins = g_pin_mux_InitConfigArr_PortContainer_0_BOARD_InitPeripherals;
    unsigned configured = 0U;
    for (unsigned i = 0U; i < NUM_OF_CONFIGURED_PINS_PortContainer_0_BOARD_InitPeripherals; ++i)
    {
        if ((pins[i].pinPortIdx == 7U) || (pins[i].pinPortIdx == 6U))
        {
            if (Siul2_Port_Ip_Init(1U, &pins[i]) != SIUL2_PORT_SUCCESS) { return; }
            ++configured;
        }
    }
    const Flexcan_Ip_EnhancedIdTableType filters[] = {
        {.filterType = FLEXCAN_IP_ENHANCED_RX_FIFO_ONE_ID_FILTER, .isExtendedFrame = TRUE,
         .rtr1 = TRUE, .rtr2 = FALSE, .id1 = 0xFFU, .id2 = 0x05U},
        {.filterType = FLEXCAN_IP_ENHANCED_RX_FIFO_ONE_ID_FILTER, .isExtendedFrame = TRUE,
         .rtr1 = TRUE, .rtr2 = FALSE, .id1 = 0xFFU, .id2 = 0xFFU}
    };
    if ((configured != 2U) ||
        (FlexCAN_Ip_Init(0U, &FlexCAN_State0, &FlexCAN_Config0) != FLEXCAN_STATUS_SUCCESS) ||
        (FlexCAN_Ip_ConfigEnhancedRxFifo(0U, filters) != FLEXCAN_STATUS_SUCCESS) ||
        (FlexCAN_Ip_SetStartMode(0U) != FLEXCAN_STATUS_SUCCESS)) { return; }
    s_ready = (xTaskCreateStatic(Sample, "RtdCheck", 384U, NULL, 6U, s_stack, &s_control) != NULL);
}

size_t CanBench_Format(char *text, size_t size)
{
    const int n = snprintf(text, size,
                           "CAN0 RTD ready=%u err=%lu stuff=%lu esr=%08lx eprs=%08lx encbt=%08lx fifo=%08lx\r\n",
                           s_ready, (unsigned long)s_errors, (unsigned long)s_stuff, (unsigned long)s_last,
                           (unsigned long)IP_CAN_0->EPRS, (unsigned long)IP_CAN_0->ENCBT, (unsigned long)IP_CAN_0->ERFSR);
    return ((n > 0) && ((size_t)n < size)) ? (size_t)n : 0U;
}

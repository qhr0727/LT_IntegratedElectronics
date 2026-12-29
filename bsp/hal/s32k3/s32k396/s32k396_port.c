/**
 * @file s32k396_port.c
 * @brief 单核 M7_0 的硬件就绪检查、临界区、RAM 向量表和微秒时基。
 * @note 启动代码负责 PLL、分区、时钟门、MSCM 中断路由和向量表搬移。
 *       本模块不重配时钟树，不修改其他外设的中断入口。
 */
#include "s32k396_internal.h"
#include "s32k396_can_platform.h"
#include <stddef.h>
#include "hal_platform.h"
#include "S32K39_MC_RGM.h"
#include "S32K39_MC_ME.h"
#include "S32K39_MSCM.h"
#include "S32K39_NVIC.h"
#include "S32K39_SCB.h"
#include "S32K39_STM.h"

typedef struct
{
    uint32_t irq;
    void (*entry)(void);
    uint32_t previous;
    uint8_t priority;
    bool active;
} IrqSlot;

static IrqSlot s_irqs[] = {
    { .irq = SIUL_0_IRQn }, { .irq = SIUL_1_IRQn },
    { .irq = SIUL_2_IRQn }, { .irq = SIUL_3_IRQn },
    { .irq = LPSPI0_IRQn }, { .irq = LPSPI1_IRQn },
    { .irq = LPUART0_IRQn, .entry = S32_Uart0_Irq },
    { .irq = LPUART1_IRQn, .entry = S32_Uart1_Irq },
    { .irq = LPUART2_IRQn, .entry = S32_Uart2_Irq },
    { .irq = LPUART3_IRQn, .entry = S32_Uart3_Irq },
    { .irq = eDMA0_DMATCD_CH0_CH1_IRQn, .entry = S32_Dma0_Ch0_Ch1_Irq },
    { .irq = eDMA0_DMATCD_CH2_CH3_IRQn, .entry = S32_Dma0_Ch2_Ch3_Irq },
    { .irq = eDMA0_DMATCD_CH16_CH17_IRQn, .entry = S32_Dma0_Ch16_Ch17_Irq },
    { .irq = eDMA0_DMATCD_CH18_CH19_IRQn, .entry = S32_Dma0_Ch18_Ch19_Irq }
};

uint32_t S32_Lock(void)
{
    uint32_t key;
    __asm volatile ("mrs %0, primask\n\tcpsid i" : "=r"(key) :: "memory");
    return key;
}

void S32_Unlock(uint32_t key)
{
    __asm volatile ("msr primask, %0" :: "r"(key) : "memory");
}

void S32_Barrier(void)
{
    __asm volatile ("dsb sy\n\tisb sy" ::: "memory");
}

static IrqSlot *Slot(uint32_t irq)
{
    for (size_t i = 0; i < sizeof(s_irqs) / sizeof(s_irqs[0]); ++i)
    {
        if (s_irqs[i].irq == irq)
        {
            return &s_irqs[i];
        }
    }
    return NULL;
}

bool S32_ValidPriority(uint8_t priority)
{
    return priority < (1U << __NVIC_PRIO_BITS);
}

/** @brief 仅接管已禁用的 IRQ，或复用本移植层已安装的 DMA 共享向量。 */
static bool SlotReady(const IrqSlot *slot)
{
    if (slot == NULL)
    {
        return false;
    }
    const uint32_t irq = slot->irq;
    if ((S32_SCB->VTOR != 0x20000000UL) ||
        ((IP_MSCM->IRSPRC[irq] & MSCM_IRSPRC_M7_0_MASK) == 0U))
    {
        return false;
    }
    return slot->active || ((S32_NVIC->ISER[irq / 32U] & (1UL << (irq % 32U))) == 0U);
}

static bool IrqReady(uint32_t irq)
{
    return SlotReady(Slot(irq));
}

/* CAN0 可选 PTB0 或 PTB1，LPUART0 固定同时使用这两个焊盘。
 * 持锁更新独立的归属标记，避免检查冲突时跨外设引用对方的中断向量表。 */
static enum
{
    PTB01_FREE,
    PTB01_UART0,
    PTB01_CAN0
} s_ptb01Owner;

bool S32_UartReady(uint16_t instance)
{
    return (instance < 4U) && ((instance != 0U) || (s_ptb01Owner != PTB01_CAN0)) &&
           ((IP_MC_ME->PRTN1_COFB1_STAT & MC_ME_PRTN1_COFB1_STAT_BLOCK42_MASK) != 0U) &&
           ((IP_MC_ME->PRTN1_COFB2_STAT & (MC_ME_PRTN1_COFB2_STAT_BLOCK74_MASK << instance)) != 0U) &&
           IrqReady((uint32_t)LPUART0_IRQn + instance);
}

bool S32_DmaReady(uint8_t physical)
{
    if ((physical >= 4U) && ((physical < 16U) || (physical >= 20U)))
    {
        return false;
    }
    const uint32_t mux = physical / 16U;
    const uint32_t tcd = (mux == 0U)
        ? (IP_MC_ME->PRTN1_COFB0_STAT & (MC_ME_PRTN1_COFB0_STAT_BLOCK4_MASK << physical))
        : (IP_MC_ME->PRTN2_COFB0_STAT & (MC_ME_PRTN2_COFB0_STAT_BLOCK8_MASK << (physical - 16U)));
    return (tcd != 0U) &&
           ((IP_MC_ME->PRTN1_COFB0_STAT & MC_ME_PRTN1_COFB0_STAT_BLOCK3_MASK) != 0U) &&
           ((IP_MC_ME->PRTN1_COFB1_STAT & (MC_ME_PRTN1_COFB1_STAT_BLOCK32_MASK << mux)) != 0U) &&
           IrqReady((uint32_t)eDMA0_DMATCD_CH0_CH1_IRQn + physical / 2U);
}

static void EnableSlot(IrqSlot *slot, uint8_t priority)
{
    if (slot == NULL)
    {
        return;
    }
    const uint32_t irq = slot->irq;
    if (slot->active)
    {
        /* 独占的 DMA 共享向量允许重设优先级，不清除已有待决位。 */
        S32_NVIC->IP[irq] = (uint8_t)(priority << (8U - __NVIC_PRIO_BITS));
        return;
    }
    volatile uint32_t *vectors = (volatile uint32_t *)(uintptr_t)S32_SCB->VTOR;
    const uint32_t mask = 1UL << (irq % 32U);
    slot->previous = vectors[16U + irq];
    slot->priority = S32_NVIC->IP[irq];
    vectors[16U + irq] = (uint32_t)(uintptr_t)slot->entry;
    S32_NVIC->IP[irq] = (uint8_t)(priority << (8U - __NVIC_PRIO_BITS));
    S32_NVIC->ICPR[irq / 32U] = mask;
    slot->active = true;
    S32_Barrier();
    S32_NVIC->ISER[irq / 32U] = mask;
    S32_Barrier();
}

static void DisableSlot(IrqSlot *slot)
{
    if ((slot == NULL) || !slot->active)
    {
        return;
    }
    const uint32_t irq = slot->irq;
    const uint32_t mask = 1UL << (irq % 32U);
    S32_NVIC->ICER[irq / 32U] = mask;
    S32_Barrier();
    S32_NVIC->ICPR[irq / 32U] = mask;
    volatile uint32_t *vectors = (volatile uint32_t *)(uintptr_t)S32_SCB->VTOR;
    vectors[16U + irq] = slot->previous;
    S32_NVIC->IP[irq] = slot->priority;
    slot->active = false;
    S32_Barrier();
}

bool S32_TryEnableIrq(uint32_t irq, uint8_t priority, void (*entry)(void))
{
    if ((entry == NULL) || !S32_ValidPriority(priority) ||
        ((irq != LPSPI0_IRQn) && (irq != LPSPI1_IRQn) &&
         ((irq < SIUL_0_IRQn) || (irq > SIUL_3_IRQn))))
    {
        return false;
    }
    IrqSlot *slot = Slot(irq);
    if ((slot == NULL) || slot->active || !SlotReady(slot))
    {
        return false;
    }
    slot->entry = entry;
    EnableSlot(slot, priority);
    return true;
}

bool S32_IsBusPin(uint16_t port, uint16_t pin)
{
    switch (port)
    {
        case 0U: /* CAN0，LPSPI1 */
            return (pin == 6U) || (pin == 7U) || ((pin >= 18U) && (pin <= 20U));
        case 1U: /* LPUART0 */
            return pin <= 1U;
        case 2U: /* LPUART3 */
            return (pin == 19U) || (pin == 20U);
        case 3U: /* LPUART1，LPUART2，LPSPI0 */
            return (pin <= 1U) || (pin == 7U) || (pin == 8U) || ((pin >= 10U) && (pin <= 12U));
        default:
            return false;
    }
}

void S32_EnableIrq(uint32_t irq, uint8_t priority)
{
    EnableSlot(Slot(irq), priority);
    if (irq == LPUART0_IRQn)
    {
        s_ptb01Owner = PTB01_UART0;
    }
}

void S32_DisableIrq(uint32_t irq)
{
    DisableSlot(Slot(irq));
    if ((irq == LPUART0_IRQn) && (s_ptb01Owner == PTB01_UART0))
    {
        s_ptb01Owner = PTB01_FREE;
    }
}

/* _0 是控制器错误，_1 负责 MB0～31 及增强 FIFO。各实例的起始 IRQ 并非等距。
 * 单独放置数据段，未使用 -fdata-sections 时仍可独立裁剪两个中断表。 */
static IrqSlot s_canIrqs[][2] __attribute__((section(".data.s32_can_irqs"))) = {
    { { .irq = FlexCAN0_0_IRQn }, { .irq = FlexCAN0_1_IRQn } },
    { { .irq = FlexCAN1_0_IRQn }, { .irq = FlexCAN1_1_IRQn } },
    { { .irq = FlexCAN2_0_IRQn }, { .irq = FlexCAN2_1_IRQn } },
    { { .irq = FlexCAN3_0_IRQn }, { .irq = FlexCAN3_1_IRQn } },
    { { .irq = FlexCAN4_0_IRQn }, { .irq = FlexCAN4_1_IRQn } },
    { { .irq = FlexCAN5_0_IRQn }, { .irq = FlexCAN5_1_IRQn } }
};

bool S32_CanIrqsReady(uint16_t instance, bool usesUart0Pads)
{
    if ((instance >= sizeof(s_canIrqs) / sizeof(s_canIrqs[0])) ||
        (usesUart0Pads && (s_ptb01Owner == PTB01_UART0)))
    {
        return false;
    }
    const IrqSlot *pair = s_canIrqs[instance];
    return !pair[0].active && !pair[1].active && SlotReady(&pair[0]) && SlotReady(&pair[1]);
}

void S32_CanEnableIrqs(uint16_t instance, uint8_t priority, void (*handler)(void), bool usesUart0Pads)
{
    /* 动态绑定可避免只使用 UART/DMA 的映像引用 CAN 中断入口。 */
    if ((instance == 0U) && usesUart0Pads)
    {
        s_ptb01Owner = PTB01_CAN0;
    }
    for (size_t line = 0U; line < 2U; ++line)
    {
        IrqSlot *slot = &s_canIrqs[instance][line];
        slot->entry = handler;
        EnableSlot(slot, priority);
    }
}

void S32_CanDisableIrqs(uint16_t instance)
{
    DisableSlot(&s_canIrqs[instance][1]);
    DisableSlot(&s_canIrqs[instance][0]);
    if ((instance == 0U) && (s_ptb01Owner == PTB01_CAN0))
    {
        s_ptb01Owner = PTB01_FREE;
    }
}

bool S32_TimeReady(void)
{
    return ((IP_MC_ME->PRTN1_COFB0_STAT & MC_ME_PRTN1_COFB0_STAT_BLOCK29_MASK) != 0U) &&
           ((IP_STM_0->CR & (STM_CR_TEN_MASK | STM_CR_CPS_MASK)) ==
            (STM_CR_TEN_MASK | STM_CR_CPS(15U)));
}

uint32_t S32_NowUs(void)
{
    return IP_STM_0->CNT;
}

hal_status_t hal_platform_get_reset_flags(hal_platform_reset_flags_t *flags)
{
    if (flags == NULL)
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    flags->functional = IP_MC_RGM->FES;
    flags->destructive = IP_MC_RGM->DES;
    return HAL_STATUS_OK;
}

hal_status_t hal_platform_reset(void)
{
    /* 按 MC_ME 功能复位序列写入模式更新请求与连续的控制键。 */
    const uint32_t key = S32_Lock();
    S32_Barrier();
    IP_MC_ME->MODE_CONF = MC_ME_MODE_CONF_FUNC_RST_MASK;
    IP_MC_ME->MODE_UPD = MC_ME_MODE_UPD_MODE_UPD_MASK;
    IP_MC_ME->CTL_KEY = MC_ME_CTL_KEY_KEY(0x5AF0U);
    IP_MC_ME->CTL_KEY = MC_ME_CTL_KEY_KEY(0xA50FU);
    S32_Barrier();
    S32_Unlock(key);
    return HAL_STATUS_OK;
}

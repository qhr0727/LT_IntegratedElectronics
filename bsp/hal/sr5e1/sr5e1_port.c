/**
 * @file sr5e1_port.c
 * @brief SR5E1 M7 core platform helpers shared by independent HAL modules.
 * @note Startup owns the clock tree and vector table. The PORT only validates the
 *       linked vector entry and opens peripheral gates it directly uses.
 */
#include "sr5e1_internal.h"

#include <stddef.h>
#include "sr5e1xx.h"

static uint32_t s_uart_clock_hz;
static uint32_t s_can_clock_hz;
static bool s_time_ready;

typedef struct
{
    int32_t irq;
    void (*handler)(void);
    bool active;
} Sr5e1_IrqOwner;

static Sr5e1_IrqOwner s_irq_owners[24];

uint32_t SR5E1_Lock(void)
{
    uint32_t primask;
    __asm volatile("mrs %0, primask\n\tcpsid i" : "=r"(primask) :: "memory");
    return primask;
}

void SR5E1_Unlock(uint32_t key)
{
    __asm volatile("msr primask, %0" :: "r"(key) : "memory");
}

void SR5E1_Barrier(void)
{
    __asm volatile("dsb sy\n\tisb sy" ::: "memory");
}

bool SR5E1_ValidPriority(uint8_t priority)
{
    return priority < (1U << __NVIC_PRIO_BITS);
}

static bool VectorMatches(int32_t irq, void (*handler)(void))
{
    if ((irq < 0) || (irq >= 172) || (handler == NULL) || (SCB->VTOR == 0U))
    {
        return false;
    }
    const volatile uint32_t *vectors =
        (const volatile uint32_t *)(uintptr_t)SCB->VTOR;
    return vectors[16U + (uint32_t)irq] == (uint32_t)(uintptr_t)handler;
}

bool SR5E1_EnableIrq(int32_t irq, void (*handler)(void), uint8_t priority)
{
    if (!SR5E1_ValidPriority(priority) || !VectorMatches(irq, handler))
    {
        return false;
    }
    const uint32_t key = SR5E1_Lock();
    bool ok = false;
    bool owned = false;
    for (size_t i = 0U; i < sizeof(s_irq_owners) / sizeof(s_irq_owners[0]); ++i)
    {
        if (s_irq_owners[i].active && (s_irq_owners[i].irq == irq))
        {
            owned = s_irq_owners[i].handler == handler;
            break;
        }
    }
    if (owned)
    {
        ok = true;
    }
    else if (!NVIC_GetEnableIRQ((IRQn_Type)irq))
    {
        for (size_t i = 0U; i < sizeof(s_irq_owners) / sizeof(s_irq_owners[0]); ++i)
        {
            if (!s_irq_owners[i].active)
            {
                NVIC_ClearPendingIRQ((IRQn_Type)irq);
                NVIC_SetPriority((IRQn_Type)irq, priority);
                s_irq_owners[i] = (Sr5e1_IrqOwner){
                    .irq = irq, .handler = handler, .active = true
                };
                SR5E1_Barrier();
                NVIC_EnableIRQ((IRQn_Type)irq);
                SR5E1_Barrier();
                ok = true;
                break;
            }
        }
    }
    SR5E1_Unlock(key);
    return ok;
}

void SR5E1_DisableIrq(int32_t irq, void (*handler)(void))
{
    const uint32_t key = SR5E1_Lock();
    for (size_t i = 0U; i < sizeof(s_irq_owners) / sizeof(s_irq_owners[0]); ++i)
    {
        if (s_irq_owners[i].active && (s_irq_owners[i].irq == irq) &&
            (s_irq_owners[i].handler == handler))
        {
            NVIC_DisableIRQ((IRQn_Type)irq);
            SR5E1_Barrier();
            NVIC_ClearPendingIRQ((IRQn_Type)irq);
            s_irq_owners[i] = (Sr5e1_IrqOwner){0};
            break;
        }
    }
    SR5E1_Unlock(key);
}

bool SR5E1_PortInit(uint32_t uart_clock_hz,
                    uint32_t can_clock_hz,
                    uint32_t timer2_clock_hz)
{
    if ((uart_clock_hz == 0U) || (can_clock_hz == 0U) ||
        (timer2_clock_hz < 1000000U) || ((timer2_clock_hz % 1000000U) != 0U) ||
        ((timer2_clock_hz / 1000000U) > 65536U))
    {
        return false;
    }
    const uint32_t key = SR5E1_Lock();
    RCC->APB1LENR |= RCC_APB1LENR_TIM2;
    SR5E1_Barrier();
    if ((TIM2->CR1 & TIM_CR1_CEN) != 0U)
    {
        SR5E1_Unlock(key);
        return false;
    }
    TIM2->CR1 = 0U;
    TIM2->DIER = 0U;
    TIM2->PSC = (timer2_clock_hz / 1000000U) - 1U;
    TIM2->ARR = UINT32_MAX;
    TIM2->CNT = 0U;
    TIM2->EGR = TIM_EGR_UG;
    TIM2->SR = 0U;
    TIM2->CR1 = TIM_CR1_CEN;
    s_uart_clock_hz = uart_clock_hz;
    s_can_clock_hz = can_clock_hz;
    s_time_ready = true;
    SR5E1_Barrier();
    SR5E1_Unlock(key);
    return true;
}

bool SR5E1_TimeReady(void)
{
    return s_time_ready && ((TIM2->CR1 & TIM_CR1_CEN) != 0U);
}

uint32_t SR5E1_NowUs(void)
{
    return TIM2->CNT;
}

uint32_t SR5E1_UartClockHz(uint16_t instance)
{
    return (instance == 3U) ? s_uart_clock_hz : 0U;
}

uint32_t SR5E1_CanClockHz(uint16_t instance)
{
    return (instance == 1U) ? s_can_clock_hz : 0U;
}

bool SR5E1_UartReady(uint16_t instance)
{
    if ((instance != 3U) || (s_uart_clock_hz == 0U))
    {
        return false;
    }
    RCC->APB1LENR |= RCC_APB1LENR_UART3;
    SR5E1_Barrier();
    return (RCC->APB1LENR & RCC_APB1LENR_UART3) != 0U;
}

bool SR5E1_DmaReady(uint16_t logical_channel)
{
    if (logical_channel >= 16U)
    {
        return false;
    }
    RCC->AHB2LENR |= RCC_AHB2LENR_DMA1 | RCC_AHB2LENR_DMAMUX1;
    RCC->AHB1LENR |= RCC_AHB1LENR_DMA2;
    SR5E1_Barrier();
    if (logical_channel < 8U)
    {
        return (RCC->AHB2LENR & (RCC_AHB2LENR_DMA1 | RCC_AHB2LENR_DMAMUX1)) ==
               (RCC_AHB2LENR_DMA1 | RCC_AHB2LENR_DMAMUX1);
    }
    return (RCC->AHB1LENR & RCC_AHB1LENR_DMA2) != 0U;
}

bool SR5E1_CanReady(uint16_t instance)
{
    if ((instance != 1U) || (s_can_clock_hz == 0U))
    {
        return false;
    }
    /* SR5E1 shared message RAM requires all four FDCAN clocks before
     * enabling its gate. Keep them on as in StellarESDK 1.5 can_dev.c.
     * Only FDCAN1 is configured and started by this port. */
    const uint32_t controllers = RCC_APB2HENR_FDCAN1 | RCC_APB2HENR_FDCAN2 |
                                 RCC_APB2HENR_FDCAN3 | RCC_APB2HENR_FDCAN4;
    const uint32_t required = controllers | RCC_APB2HENR_FDCAN_MRAM;
    const uint32_t key = SR5E1_Lock();
    RCC->APB2HENR |= controllers;
    SR5E1_Barrier();
    if ((RCC->APB2HENR & controllers) == controllers)
    {
        RCC->APB2HENR |= RCC_APB2HENR_FDCAN_MRAM;
        SR5E1_Barrier();
    }
    const bool ready = (RCC->APB2HENR & required) == required;
    SR5E1_Unlock(key);
    return ready;
}

bool SR5E1_ConfigurePin(uint16_t port,
                        uint16_t pin,
                        uint8_t af,
                        bool output,
                        bool pull_up)
{
    if ((port >= 9U) || (pin >= 16U) || (af > 15U))
    {
        return false;
    }
    /* Only board routes validated for this PORT are exposed to HAL modules. */
    const bool uart_pin = (port == 4U) && ((pin == 9U) || (pin == 10U)) && (af == 7U);
    const bool can_pin = (port == 0U) && ((pin == 4U) || (pin == 5U)) && (af == 6U);
    if (!uart_pin && !can_pin)
    {
        return false;
    }
    GPIO_TypeDef *const gpio[] = {GPIOA, GPIOB, GPIOC, GPIOD, GPIOE,
                                  GPIOF, GPIOG, GPIOH, GPIOI};
    const uint32_t gpio_gate = RCC_AHB2LENR_GPIOA << port;
    const uint32_t key = SR5E1_Lock();
    RCC->AHB2LENR |= gpio_gate;
    SR5E1_Barrier();
    const uint32_t shift = (uint32_t)pin * 2U;
    gpio[port]->MODER = (gpio[port]->MODER & ~(3UL << shift)) | (2UL << shift);
    gpio[port]->OTYPER &= ~(1UL << pin);
    gpio[port]->OSPEEDR = (gpio[port]->OSPEEDR & ~(3UL << shift)) | (2UL << shift);
    gpio[port]->PUPDR = (gpio[port]->PUPDR & ~(3UL << shift)) |
                        ((pull_up ? 1UL : 0UL) << shift);
    const uint32_t afr_index = pin / 8U;
    const uint32_t afr_shift = (uint32_t)(pin % 8U) * 4U;
    gpio[port]->AFR[afr_index] = (gpio[port]->AFR[afr_index] & ~(15UL << afr_shift)) |
                                 ((uint32_t)af << afr_shift);
    (void)output;
    SR5E1_Barrier();
    SR5E1_Unlock(key);
    return true;
}

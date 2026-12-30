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
static uint32_t s_spi4_clock_hz;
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
    /* UART1/2/3 share CLOCK_UARTCLK even though their APB gates differ. */
    return (instance >= 1U && instance <= 3U) ? s_uart_clock_hz : 0U;
}

uint32_t SR5E1_CanClockHz(uint16_t instance)
{
    return (instance == 1U) ? s_can_clock_hz : 0U;
}

bool SR5E1_SpiBindClock(uint32_t spi4_clock_hz)
{
    if ((spi4_clock_hz == 0U) ||
        ((s_spi4_clock_hz != 0U) && (s_spi4_clock_hz != spi4_clock_hz)))
    {
        return false;
    }
    s_spi4_clock_hz = spi4_clock_hz;
    return true;
}

uint32_t SR5E1_SpiClockHz(uint16_t instance)
{
    return (instance == 4U) ? s_spi4_clock_hz : 0U;
}

bool SR5E1_SpiReady(uint16_t instance)
{
    if (SR5E1_SpiClockHz(instance) == 0U) { return false; }
    const uint32_t key = SR5E1_Lock();
    RCC->APB2LENR |= RCC_APB2LENR_SPI4;
    SR5E1_Barrier();
    const bool ready = (RCC->APB2LENR & RCC_APB2LENR_SPI4) != 0U;
    SR5E1_Unlock(key);
    return ready;
}

bool SR5E1_SpiReset(uint16_t instance)
{
    if (!SR5E1_SpiReady(instance)) { return false; }
    const uint32_t key = SR5E1_Lock();
    RCC->APB2LRSTR |= RCC_APB2LRSTR_SPI4;
    SR5E1_Barrier();
    RCC->APB2LRSTR &= ~RCC_APB2LRSTR_SPI4;
    SR5E1_Barrier();
    const bool released = (RCC->APB2LRSTR & RCC_APB2LRSTR_SPI4) == 0U;
    SR5E1_Unlock(key);
    return released;
}

void SR5E1_SpiChipSelect(bool asserted)
{
    /* PG8 is a software CS. BSRR keeps unrelated GPIO outputs intact. */
    GPIOG->BSRR = asserted ? GPIO_BSRR_BR8 : GPIO_BSRR_BS8;
    SR5E1_Barrier();
}

bool SR5E1_SpiConfigurePins(uint16_t instance)
{
    if (instance != 4U) { return false; }
    const uint32_t key = SR5E1_Lock();
    RCC->AHB2LENR |= RCC_AHB2LENR_GPIOG;
    SR5E1_Barrier();
    if ((RCC->AHB2LENR & RCC_AHB2LENR_GPIOG) == 0U)
    {
        SR5E1_Unlock(key);
        return false;
    }

    /* Preload CS high before driving the pin or switching SCK to AF5. */
    SR5E1_SpiChipSelect(false);
    const uint32_t pins = (1UL << 5U) | (1UL << 6U) | (1UL << 7U) | (1UL << 8U);
    const uint32_t fields = GPIO_MODER_MODE5 | GPIO_MODER_MODE6 |
                            GPIO_MODER_MODE7 | GPIO_MODER_MODE8;
    GPIOG->OTYPER &= ~pins;
    GPIOG->OSPEEDR |= fields;
    /* Keep the startup pull-up until the output driver is holding CS high. */
    GPIOG->MODER = (GPIOG->MODER & ~GPIO_MODER_MODE8) | GPIO_MODER_MODE8_0;
    GPIOG->PUPDR &= ~fields;
    GPIOG->IHYSTR &= ~fields;
    /* Only PG5 (SCK feedback) and PG6 (MISO) need their input paths. */
    GPIOG->TRIGENR = (GPIOG->TRIGENR & ~pins) | GPIO_TRIGENR_TR5 | GPIO_TRIGENR_TR6;
    GPIOG->SAFESELR &= ~pins;
    GPIOG->SAFEVALR &= ~pins;
    /* PG5..PG7 share AF5 and occupy the upper three nibbles of AFR[0]. */
    GPIOG->AFR[0] = (GPIOG->AFR[0] & ~(0xFFFUL << 20U)) | (0x555UL << 20U);
    GPIOG->MODER = (GPIOG->MODER & ~fields) | GPIO_MODER_MODE8_0 |
                   GPIO_MODER_MODE5_1 | GPIO_MODER_MODE6_1 | GPIO_MODER_MODE7_1;
    SR5E1_Barrier();
    SR5E1_Unlock(key);
    return true;
}

bool SR5E1_UartReady(uint16_t instance)
{
    if (SR5E1_UartClockHz(instance) == 0U) { return false; }
    volatile uint32_t *enable = (instance == 1U) ? &RCC->APB2LENR : &RCC->APB1LENR;
    const uint32_t gate = (instance == 1U) ? RCC_APB2LENR_UART1 :
                          (instance == 2U) ? RCC_APB1LENR_UART2 : RCC_APB1LENR_UART3;
    const uint32_t key = SR5E1_Lock();
    *enable |= gate;
    SR5E1_Barrier();
    const bool ready = (*enable & gate) != 0U;
    SR5E1_Unlock(key);
    return ready;
}

bool SR5E1_DmaReady(uint16_t logical_channel)
{
    if (logical_channel >= 16U)
    {
        return false;
    }
    /* DMAMUX1 is shared. Leave the other controller's clock to its owner. */
    if (logical_channel < 8U)
    {
        const uint32_t gates = RCC_AHB2LENR_DMA1 | RCC_AHB2LENR_DMAMUX1;
        RCC->AHB2LENR |= gates;
        SR5E1_Barrier();
        return (RCC->AHB2LENR & gates) == gates;
    }
    RCC->AHB2LENR |= RCC_AHB2LENR_DMAMUX1;
    RCC->AHB1LENR |= RCC_AHB1LENR_DMA2;
    SR5E1_Barrier();
    return ((RCC->AHB1LENR & RCC_AHB1LENR_DMA2) != 0U) &&
           ((RCC->AHB2LENR & RCC_AHB2LENR_DMAMUX1) != 0U);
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

static bool CanPin(uint16_t port, uint16_t pin)
{
    return (port == 0U) && ((pin == 4U) || (pin == 5U));
}

bool SR5E1_IsBusPin(uint16_t port, uint16_t pin)
{
    /* PG8 is a software CS, so a MODER check alone cannot protect it. */
    return SR5E1_UartOwnsPin(port, pin) || CanPin(port, pin) ||
           ((port == 6U) && (pin >= 5U) && (pin <= 8U));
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
    const bool uart_pin = (af == 7U) && SR5E1_UartOwnsPin(port, pin);
    const bool can_pin = CanPin(port, pin) && (af == 6U);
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
    if (uart_pin)
    {
        const uint32_t bit = 1UL << pin;
        gpio[port]->TRIGENR = (gpio[port]->TRIGENR & ~bit) | (output ? 0U : bit);
    }
    SR5E1_Barrier();
    SR5E1_Unlock(key);
    return true;
}

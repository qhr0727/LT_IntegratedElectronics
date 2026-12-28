/** 驱动、HAL、逻辑通道共用中断向量和运行时重配的单核主机验证。 */
#include <assert.h>
#include <stdio.h>
#include "FreeRTOS.h"
#include "gpio_driver.h"
#include "hal_gpio.h"
#include "sr5e1_internal.h"
#include "sr5e1xx.h"

GPIO_TypeDef ports[9];
RCC_TypeDef rcc;
SYSCFG_TypeDef syscfg;
EXTI_TypeDef exti;

static void (*vector)(void);
static uint8_t priority;
static uint32_t inject;
static bool inIsr;

static void Fire(uint32_t mask)
{
    assert(vector != NULL);
    exti.C1PR1 = mask;
    inIsr = true;
    vector();
    inIsr = false;
    exti.C1PR1 = 0U;
}

int xPortIsInsideInterrupt(void) { return inIsr; }
bool SR5E1_IsBusPin(uint16_t port, uint16_t pin) { return (port == 6U) && (pin == 8U); }
bool SR5E1_ValidPriority(uint8_t value) { return value <= 15U; }
uint32_t SR5E1_Lock(void) { return 0U; }
void SR5E1_Unlock(uint32_t key)
{
    (void)key;
    /* 使能完成即注入边沿，在初始化返回前检查用户上下文已发布。 */
    if ((exti.C1IMR1 & inject) != 0U)
    {
        const uint32_t pending = inject;
        inject = 0U;
        Fire(pending);
    }
}

void SR5E1_Barrier(void)
{
    GPIOI->ODR |= GPIOI->BSRR & 0xFFFFU;
    GPIOI->ODR &= ~(GPIOI->BSRR >> GPIO_BSRR_BR0_Pos);
    GPIOI->BSRR = 0U;
}

uint32_t NVIC_GetPriority(IRQn_Type irq)
{
    assert(irq == EXTI9_5_IRQn);
    return priority;
}

bool SR5E1_EnableIrq(int32_t irq, void (*handler)(void), uint8_t value)
{
    assert(irq == EXTI9_5_IRQn);
    assert((vector == NULL) || (vector == handler));
    vector = handler;
    priority = value;
    return true;
}

void SR5E1_DisableIrq(int32_t irq, void (*handler)(void))
{
    assert((irq == EXTI9_5_IRQn) && (vector == handler));
    vector = NULL;
}

typedef struct { uint16_t expected; unsigned hits; } Counter;
static unsigned legacyHits;
static void Legacy(void) { ++legacyHits; }
static void Edge(uint16_t channel, void *context)
{
    Counter *counter = context;
    assert(inIsr && (counter->expected == channel));
    ++counter->hits;
    Gpio_Config config = {0};
    assert(Gpio_GetConfig(channel, &config) == GPIO_NOT_READY);
    assert(Gpio_SetConfig(channel, &config) == GPIO_NOT_READY);
    assert(Gpio_DeinitHardware(channel) == GPIO_NOT_READY);
}

static void Interrupts(void)
{
    Counter a = {0U, 0U}, b = {1U, 0U};
    assert(Gpio_InitHardwareEx(0U, NULL, &a) == GPIO_INVALID_PARAM);
    assert(Gpio_InitHardwareEx(5U, Edge, &a) == GPIO_INVALID_PARAM);
    assert(Gpio_InitHardware(6U, NULL) == GPIO_NOT_SUPPORTED);
    inject = 1U << 5;
    assert(Gpio_InitHardwareEx(0U, Edge, &a) == GPIO_OK);
    assert(a.hits == 1U);
    assert(Gpio_InitHardware(0U, Legacy) == GPIO_BUSY);
    assert(Gpio_InitHardwareEx(1U, Edge, &b) == GPIO_OK);
    assert(Gpio_InitHardware(2U, Legacy) == GPIO_BUSY);
    assert(Gpio_DeinitHardware(2U) == GPIO_NOT_INITIALIZED);
    Fire((1U << 5) | (1U << 6));
    assert((a.hits == 2U) && (b.hits == 1U));

    Gpio_Config config;
    assert(Gpio_GetConfig(0U, &config) == GPIO_OK);
    assert(!config.output && (config.pull == GPIO_PULL_UP));
    config.pull = GPIO_PULL_DOWN;
    assert(Gpio_SetConfig(0U, &config) == GPIO_BUSY);
    assert(Gpio_DisableInterrupt(0U) == GPIO_OK);
    config.output = true;
    assert(Gpio_SetConfig(0U, &config) == GPIO_NOT_SUPPORTED);
    config.output = false;
    assert(Gpio_SetConfig(0U, &config) == GPIO_OK);
    assert((exti.FTSR1 & (1U << 5)) != 0U);
    Fire((1U << 5) | (1U << 6));
    assert((a.hits == 2U) && (b.hits == 2U));
    assert(Gpio_EnableInterrupt(0U) == GPIO_OK);
    Fire(1U << 5);
    assert(a.hits == 3U);
    assert(Gpio_DeinitHardware(0U) == GPIO_OK);
    assert(Gpio_DeinitHardware(1U) == GPIO_OK);
    assert(vector == NULL);

    /* 共享中断冲突清除后可重新绑定。旧接口不继承已释放的回调上下文。 */
    assert(Gpio_InitHardware(2U, Legacy) == GPIO_OK);
    Fire(1U << 7);
    assert(Gpio_DeinitHardware(2U) == GPIO_OK);
    assert(Gpio_InitHardware(0U, Legacy) == GPIO_OK);
    Fire(1U << 5);
    assert((legacyHits == 2U) && (a.hits == 3U));
    assert(Gpio_DeinitHardware(0U) == GPIO_OK);
}

/* SPI 使用普通 GPIO 作扩展片选时，两套入口须遵守相同的物理所有权。 */
static void Ownership(void)
{
    const hal_pin_t pin = {8U, 1U};
    const hal_gpio_config_t cs = { .direction = HAL_GPIO_OUTPUT, .initial_level = HAL_GPIO_HIGH };
    hal_gpio_t *handle = NULL;
    assert(hal_gpio_init(pin, &cs, &handle) == HAL_STATUS_OK);
    assert(Gpio_InitHardware(3U, NULL) == GPIO_BUSY);
    assert(hal_gpio_deinit(handle) == HAL_STATUS_OK);
    assert(Gpio_InitHardware(3U, NULL) == GPIO_OK);
    assert(hal_gpio_init(pin, &cs, &handle) == HAL_STATUS_BUSY);
    assert(Gpio_DeinitHardware(3U) == GPIO_OK);
}

static void Configuration(void)
{
    Gpio_Config config = { .output = true };
    assert(Gpio_GetConfig(3U, &config) == GPIO_NOT_INITIALIZED);
    assert(config.output);
    assert(Gpio_SetConfig(UINT16_MAX, &config) == GPIO_INVALID_PARAM);
    assert(Gpio_InitHardware(3U, NULL) == GPIO_OK);
    assert(Gpio_GetConfig(3U, &config) == GPIO_OK);
    assert(config.output && config.initialHigh);
    config.output = false;
    assert(Gpio_SetConfig(3U, &config) == GPIO_NOT_SUPPORTED);
    assert(Gpio_DeinitHardware(3U) == GPIO_OK);

    assert(Gpio_InitHardware(4U, NULL) == GPIO_OK);
    assert(Gpio_GetConfig(4U, &config) == GPIO_OK);
    assert(!config.output);
    assert(Gpio_Write(4U, true) == GPIO_NOT_READY);
    config.output = true;
    config.openDrain = true;
    config.initialHigh = true;
    config.pull = GPIO_PULL_UP;
    config.speed = GPIO_SPEED_HIGH;
    assert(Gpio_SetConfig(4U, &config) == GPIO_OK);
    bool high = false;
    assert((Gpio_GetOutput(4U, &high) == GPIO_OK) && high);
    assert((Gpio_Read(4U, &high) == GPIO_OK) && !high);
    config.initialHigh = false;
    assert(Gpio_SetConfig(4U, &config) == GPIO_OK);
    assert((Gpio_GetOutput(4U, &high) == GPIO_OK) && high);
    config.speed = (Gpio_Speed)99;
    assert(Gpio_SetConfig(4U, &config) == GPIO_INVALID_PARAM);
    assert(Gpio_GetConfig(4U, &config) == GPIO_OK);
    assert(config.output && config.openDrain && !config.initialHigh);
    assert((config.pull == GPIO_PULL_UP) && (config.speed == GPIO_SPEED_HIGH));
    config.output = false;
    assert(Gpio_SetConfig(4U, &config) == GPIO_OK);
    assert(Gpio_Toggle(4U) == GPIO_NOT_READY);
    assert(Gpio_DeinitHardware(4U) == GPIO_OK);
    assert(Gpio_InitHardware(4U, NULL) == GPIO_OK);
    assert(Gpio_GetConfig(4U, &config) == GPIO_OK);
    assert(!config.output && (config.pull == GPIO_PULL_NONE));
    assert(Gpio_DeinitHardware(4U) == GPIO_OK);
}

int main(void)
{
    Interrupts();
    Ownership();
    Configuration();
    puts("GPIO driver and SR5E1 register model passed");
    return 0;
}

/**
 * @file sr5e1_gpio.c
 * @brief SR5E1 核 1 独立 GPIO 与 EXTI0..15。SDK 负责上电配置，本模块独占 GPIO 中断向量。
 */
#include "hal_gpio.h"

#include <stddef.h>
#include "sr5e1_internal.h"
#include "sr5e1xx.h"

/* EXTI 线数由芯片固定。GPIO 句柄池按同时使用的普通引脚和扩展 SPI 片选配置。 */
#ifndef SR5E1_GPIO_HANDLE_COUNT
#define SR5E1_GPIO_HANDLE_COUNT 16U
#endif
enum { PIN_COUNT = 16U, HANDLE_COUNT = SR5E1_GPIO_HANDLE_COUNT };

static GPIO_TypeDef *const s_ports[] = {
    GPIOA, GPIOB, GPIOC, GPIOD, GPIOE, GPIOF, GPIOG, GPIOH, GPIOI
};
_Static_assert(HANDLE_COUNT > 0 && HANDLE_COUNT <= PIN_COUNT * (sizeof(s_ports) / sizeof(s_ports[0])),
               "Invalid GPIO handle pool size");

/* 仅保存本脚修改过的字段，共用时钟保持开启。 */
typedef struct
{
    uint8_t mode, type, speed, pull, hysteresis;
    bool input, high;
} PinState;

struct hal_gpio
{
    GPIO_TypeDef *port;
    hal_pin_t pin;
    PinState saved;
    hal_gpio_config_t config;
    hal_gpio_callback_t callback;
    void *context;
    uint8_t savedRoute;
    uint8_t priority;
    bool enabled;
};

/* 按同时使用量分配，不为每一个焊盘预留完整句柄。 */
static hal_gpio_t s_handles[HANDLE_COUNT];
static hal_gpio_t *s_lines[PIN_COUNT];

static bool ValidPin(hal_pin_t pin)
{
    return (pin.port < sizeof(s_ports) / sizeof(s_ports[0])) && (pin.pin < PIN_COUNT);
}

static bool Valid(const hal_gpio_t *gpio)
{
    for (size_t i = 0U; i < HANDLE_COUNT; ++i)
    {
        if (gpio == &s_handles[i]) { return gpio->port != NULL; }
    }
    return false;
}

static bool ValidConfig(const hal_gpio_config_t *cfg)
{
    return (cfg != NULL) && ((unsigned)cfg->direction <= HAL_GPIO_OUTPUT) &&
           ((unsigned)cfg->pull <= HAL_GPIO_PULL_DOWN) &&
           ((unsigned)cfg->type <= HAL_GPIO_OPEN_DRAIN) &&
           ((unsigned)cfg->speed <= HAL_GPIO_SPEED_VERY_HIGH) &&
           ((unsigned)cfg->initial_level <= HAL_GPIO_HIGH);
}

hal_status_t hal_gpio_get_capabilities(hal_pin_t pin, hal_gpio_capabilities_t *caps)
{
    if (!ValidPin(pin) || (caps == NULL)) { return HAL_STATUS_INVALID_PARAM; }
    if (SR5E1_IsBusPin(pin.port, pin.pin)) { return HAL_STATUS_NOT_SUPPORTED; }
    *caps = (hal_gpio_capabilities_t){
        .direction_mask = (1UL << HAL_GPIO_INPUT) | (1UL << HAL_GPIO_OUTPUT),
        .pull_mask = (1UL << HAL_GPIO_PULL_NONE) | (1UL << HAL_GPIO_PULL_UP) |
                     (1UL << HAL_GPIO_PULL_DOWN),
        .output_type_mask = (1UL << HAL_GPIO_PUSH_PULL) | (1UL << HAL_GPIO_OPEN_DRAIN),
        .speed_mask = (1UL << HAL_GPIO_SPEED_LOW) | (1UL << HAL_GPIO_SPEED_MEDIUM) |
                      (1UL << HAL_GPIO_SPEED_HIGH) | (1UL << HAL_GPIO_SPEED_VERY_HIGH),
        .trigger_mask = (1UL << HAL_GPIO_TRIGGER_RISING) | (1UL << HAL_GPIO_TRIGGER_FALLING) |
                        (1UL << HAL_GPIO_TRIGGER_BOTH)
    };
    return HAL_STATUS_OK;
}

static uint32_t Bit(const hal_gpio_t *gpio)
{
    return 1UL << gpio->pin.pin;
}

static PinState SavePin(const hal_gpio_t *gpio)
{
    GPIO_TypeDef *port = gpio->port;
    const uint32_t bit = Bit(gpio);
    const unsigned shift = 2U * gpio->pin.pin;
    return (PinState){
        .mode = (uint8_t)((port->MODER >> shift) & 3U),
        .type = (uint8_t)((port->OTYPER & bit) != 0U),
        .speed = (uint8_t)((port->OSPEEDR >> shift) & 3U),
        .pull = (uint8_t)((port->PUPDR >> shift) & 3U),
        .hysteresis = (uint8_t)((port->IHYSTR >> shift) & 3U),
        .input = (port->TRIGENR & bit) != 0U,
        .high = (port->ODR & bit) != 0U
    };
}

static void WriteLevel(hal_gpio_t *gpio, bool high)
{
    const uint32_t bit = Bit(gpio);
    gpio->port->BSRR = high ? bit : (bit << GPIO_BSRR_BR0_Pos);
}

/* 调用者持有临界区。切入输出前预装载锁存值，退出输出时先停止驱动。 */
static void ApplyPin(hal_gpio_t *gpio, PinState state, bool preload)
{
    GPIO_TypeDef *port = gpio->port;
    const uint32_t bit = Bit(gpio);
    const unsigned shift = 2U * gpio->pin.pin;
    const uint32_t fields = 3UL << shift;
    const uint32_t mode = (port->MODER & ~fields) | ((uint32_t)state.mode << shift);
    if (state.mode != 1U) { port->MODER = mode; }
    if (preload) { WriteLevel(gpio, state.high); }
    port->OTYPER = (port->OTYPER & ~bit) | (state.type ? bit : 0U);
    port->OSPEEDR = (port->OSPEEDR & ~fields) | ((uint32_t)state.speed << shift);
    port->PUPDR = (port->PUPDR & ~fields) | ((uint32_t)state.pull << shift);
    port->IHYSTR = (port->IHYSTR & ~fields) | ((uint32_t)state.hysteresis << shift);
    port->TRIGENR = (port->TRIGENR & ~bit) | (state.input ? bit : 0U);
    if (state.mode == 1U) { port->MODER = mode; }
    SR5E1_Barrier();
}

static void Configure(hal_gpio_t *gpio, const hal_gpio_config_t *cfg)
{
    /* SR5E1 的 PUPDR、OSPEEDR 编码与对应枚举一致。保留数字输入通路供 IDR 采样。 */
    const PinState state = {
        .mode = (cfg->direction == HAL_GPIO_OUTPUT) ? 1U : 0U,
        .type = (cfg->type == HAL_GPIO_OPEN_DRAIN) ? 1U : 0U,
        .speed = (uint8_t)cfg->speed, .pull = (uint8_t)cfg->pull,
        .input = true, .high = cfg->initial_level == HAL_GPIO_HIGH
    };
    ApplyPin(gpio, state, (cfg->direction == HAL_GPIO_OUTPUT) &&
                          (gpio->config.direction != HAL_GPIO_OUTPUT));
    gpio->config = *cfg;
}

hal_status_t hal_gpio_init(hal_pin_t pin, const hal_gpio_config_t *config, hal_gpio_t **handle)
{
    if (!ValidPin(pin) || !ValidConfig(config) || (handle == NULL))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    if (SR5E1_IsBusPin(pin.port, pin.pin)) { return HAL_STATUS_NOT_SUPPORTED; }
    const uint32_t key = SR5E1_Lock();
    hal_gpio_t *gpio = NULL;
    GPIO_TypeDef *port = s_ports[pin.port];
    for (size_t i = 0U; i < HANDLE_COUNT; ++i)
    {
        if ((s_handles[i].port == port) && (s_handles[i].pin.pin == pin.pin))
        {
            SR5E1_Unlock(key);
            return HAL_STATUS_BUSY;
        }
        if ((gpio == NULL) && (s_handles[i].port == NULL)) { gpio = &s_handles[i]; }
    }
    if (gpio == NULL)
    {
        SR5E1_Unlock(key);
        return HAL_STATUS_BUSY;
    }
    const uint32_t gate = RCC_AHB2LENR_GPIOA << pin.port;
    RCC->AHB2LENR |= gate;
    SR5E1_Barrier();
    if ((RCC->AHB2LENR & gate) == 0U)
    {
        SR5E1_Unlock(key);
        return HAL_STATUS_ERROR;
    }
    /* 不接管复用功能、硬件锁定或安全逻辑控制的引脚。 */
    const uint32_t bit = 1UL << pin.pin;
    const uint32_t lock = GPIO_LCKR_LCKK | bit;
    if ((((port->MODER >> (2U * pin.pin)) & 3U) == 2U) ||
        ((port->LCKR & lock) == lock) || ((port->SAFESELR & bit) != 0U))
    {
        SR5E1_Unlock(key);
        return HAL_STATUS_BUSY;
    }
    *gpio = (hal_gpio_t){ .port = port, .pin = pin };
    gpio->saved = SavePin(gpio);
    Configure(gpio, config);
    *handle = gpio;
    SR5E1_Unlock(key);
    return HAL_STATUS_OK;
}

hal_status_t hal_gpio_write(hal_gpio_t *gpio, hal_gpio_level_t level)
{
    if (!Valid(gpio) || ((unsigned)level > HAL_GPIO_HIGH)) { return HAL_STATUS_INVALID_PARAM; }
    if (gpio->config.direction != HAL_GPIO_OUTPUT) { return HAL_STATUS_NOT_READY; }
    WriteLevel(gpio, level == HAL_GPIO_HIGH);
    return HAL_STATUS_OK;
}

hal_status_t hal_gpio_read(const hal_gpio_t *gpio, hal_gpio_level_t *level)
{
    if (!Valid(gpio) || (level == NULL)) { return HAL_STATUS_INVALID_PARAM; }
    *level = ((gpio->port->IDR & Bit(gpio)) != 0U) ? HAL_GPIO_HIGH : HAL_GPIO_LOW;
    return HAL_STATUS_OK;
}

hal_status_t hal_gpio_get_output(const hal_gpio_t *gpio, hal_gpio_level_t *level)
{
    if (!Valid(gpio) || (level == NULL)) { return HAL_STATUS_INVALID_PARAM; }
    if (gpio->config.direction != HAL_GPIO_OUTPUT) { return HAL_STATUS_NOT_READY; }
    *level = ((gpio->port->ODR & Bit(gpio)) != 0U) ? HAL_GPIO_HIGH : HAL_GPIO_LOW;
    return HAL_STATUS_OK;
}

hal_status_t hal_gpio_toggle(hal_gpio_t *gpio)
{
    if (!Valid(gpio)) { return HAL_STATUS_INVALID_PARAM; }
    if (gpio->config.direction != HAL_GPIO_OUTPUT) { return HAL_STATUS_NOT_READY; }
    const uint32_t key = SR5E1_Lock();
    WriteLevel(gpio, (gpio->port->ODR & Bit(gpio)) == 0U);
    SR5E1_Unlock(key);
    return HAL_STATUS_OK;
}

/* 0..4 独占向量，5..9 和 10..15 分别共享向量。仅清除本组已使能的挂起位。 */
static void Dispatch(uint32_t mask)
{
    uint32_t pending = EXTI->C1PR1 & EXTI->C1IMR1 & mask;
    while (pending != 0U)
    {
        const unsigned line = (unsigned)__builtin_ctz(pending);
        const uint32_t bit = 1UL << line;
        pending &= ~bit;
        hal_gpio_t *gpio = s_lines[line];
        EXTI->C1PR1 = bit;  /* W1C，不能读改写。 */
        if ((gpio != NULL) && gpio->enabled && (gpio->callback != NULL))
        {
            gpio->callback(gpio, gpio->context);
        }
    }
    SR5E1_Barrier();
}

void Vector58(void) { Dispatch(1UL << 0U); }
void Vector5C(void) { Dispatch(1UL << 1U); }
void Vector60(void) { Dispatch(1UL << 2U); }
void Vector64(void) { Dispatch(1UL << 3U); }
void Vector68(void) { Dispatch(1UL << 4U); }
void VectorE0(void) { Dispatch(0x03E0U); }
void VectorE4(void) { Dispatch(0xFC00U); }

typedef struct
{
    IRQn_Type irq;
    void (*handler)(void);
    uint32_t mask;
} ExtiGroup;

static const ExtiGroup *Group(unsigned line)
{
    static const ExtiGroup groups[] = {
        { EXTI0_IRQn, Vector58, 1U << 0U }, { EXTI1_IRQn, Vector5C, 1U << 1U },
        { EXTI2_IRQn, Vector60, 1U << 2U }, { EXTI3_IRQn, Vector64, 1U << 3U },
        { EXTI4_IRQn, Vector68, 1U << 4U }, { EXTI9_5_IRQn, VectorE0, 0x03E0U },
        { EXTI15_10_IRQn, VectorE4, 0xFC00U }
    };
    return &groups[(line < 5U) ? line : ((line < 10U) ? 5U : 6U)];
}

static bool OwnsLine(const hal_gpio_t *gpio)
{
    return s_lines[gpio->pin.pin] == gpio;
}

static void SetRoute(unsigned line, unsigned port)
{
    const unsigned shift = (line % 4U) * 4U;
    const uint32_t mask = 15UL << shift;
    SYSCFG->EXTICR[line / 4U] = (SYSCFG->EXTICR[line / 4U] & ~mask) | (port << shift);
}

hal_status_t hal_gpio_config_interrupt(hal_gpio_t *gpio, const hal_gpio_interrupt_config_t *cfg)
{
    if (!Valid(gpio) || (cfg == NULL) || ((unsigned)cfg->trigger > HAL_GPIO_TRIGGER_BOTH) ||
        !SR5E1_ValidPriority(cfg->irq_priority))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    if (gpio->config.direction != HAL_GPIO_INPUT) { return HAL_STATUS_NOT_READY; }
    const uint32_t key = SR5E1_Lock();
    const unsigned line = gpio->pin.pin;
    const uint32_t bit = Bit(gpio);
    if (gpio->enabled || ((s_lines[line] != NULL) && !OwnsLine(gpio)) ||
        (((EXTI->C1IMR1 | EXTI->C1EMR1 | EXTI->C2IMR1 | EXTI->C2EMR1) & bit) != 0U) ||
        (!OwnsLine(gpio) && (((EXTI->RTSR1 | EXTI->FTSR1) & bit) != 0U)))
    {
        SR5E1_Unlock(key);
        return HAL_STATUS_BUSY;
    }
    RCC->APB2LENR |= RCC_APB2LENR_SYSCFG;
    SR5E1_Barrier();
    if ((RCC->APB2LENR & RCC_APB2LENR_SYSCFG) == 0U)
    {
        SR5E1_Unlock(key);
        return HAL_STATUS_ERROR;
    }
    if (!OwnsLine(gpio))
    {
        gpio->savedRoute = (uint8_t)((SYSCFG->EXTICR[line / 4U] >> (4U * (line % 4U))) & 15U);
        s_lines[line] = gpio;
    }
    gpio->priority = cfg->irq_priority;
    SetRoute(line, gpio->pin.port);
    EXTI->RTSR1 = (EXTI->RTSR1 & ~bit) | ((cfg->trigger != HAL_GPIO_TRIGGER_FALLING) ? bit : 0U);
    EXTI->FTSR1 = (EXTI->FTSR1 & ~bit) | ((cfg->trigger != HAL_GPIO_TRIGGER_RISING) ? bit : 0U);
    EXTI->C1PR1 = bit;
    SR5E1_Barrier();
    SR5E1_Unlock(key);
    return HAL_STATUS_OK;
}

hal_status_t hal_gpio_register_callback(hal_gpio_t *gpio, hal_gpio_callback_t callback,
                                        void *context)
{
    if (!Valid(gpio) || (callback == NULL)) { return HAL_STATUS_INVALID_PARAM; }
    if (gpio->enabled) { return HAL_STATUS_BUSY; }
    gpio->callback = callback;
    gpio->context = context;
    return HAL_STATUS_OK;
}

hal_status_t hal_gpio_unregister_callback(hal_gpio_t *gpio)
{
    if (!Valid(gpio)) { return HAL_STATUS_INVALID_PARAM; }
    if (gpio->enabled) { return HAL_STATUS_BUSY; }
    gpio->callback = NULL;
    gpio->context = NULL;
    return HAL_STATUS_OK;
}

hal_status_t hal_gpio_enable_interrupt(hal_gpio_t *gpio)
{
    if (!Valid(gpio)) { return HAL_STATUS_INVALID_PARAM; }
    if (!OwnsLine(gpio) || (gpio->callback == NULL)) { return HAL_STATUS_NOT_READY; }
    if (gpio->enabled) { return HAL_STATUS_OK; }
    const uint32_t key = SR5E1_Lock();
    const ExtiGroup *group = Group(gpio->pin.pin);
    if ((((EXTI->C1IMR1 & group->mask) != 0U) &&
         (NVIC_GetPriority(group->irq) != gpio->priority)) ||
        !SR5E1_EnableIrq(group->irq, group->handler, gpio->priority))
    {
        SR5E1_Unlock(key);
        return HAL_STATUS_BUSY;
    }
    gpio->enabled = true;
    EXTI->C1PR1 = Bit(gpio);
    EXTI->C1IMR1 |= Bit(gpio);
    SR5E1_Barrier();
    SR5E1_Unlock(key);
    return HAL_STATUS_OK;
}

static void DisableLine(hal_gpio_t *gpio)
{
    if (!gpio->enabled) { return; }
    const ExtiGroup *group = Group(gpio->pin.pin);
    EXTI->C1IMR1 &= ~Bit(gpio);
    gpio->enabled = false;
    if ((EXTI->C1IMR1 & group->mask) == 0U)
    {
        SR5E1_DisableIrq(group->irq, group->handler);
    }
    SR5E1_Barrier();
}

hal_status_t hal_gpio_disable_interrupt(hal_gpio_t *gpio)
{
    if (!Valid(gpio)) { return HAL_STATUS_INVALID_PARAM; }
    if (!OwnsLine(gpio)) { return HAL_STATUS_NOT_READY; }
    const uint32_t key = SR5E1_Lock();
    DisableLine(gpio);
    SR5E1_Unlock(key);
    return HAL_STATUS_OK;
}

hal_status_t hal_gpio_get_interrupt_status(const hal_gpio_t *gpio, bool *pending)
{
    if (!Valid(gpio) || (pending == NULL)) { return HAL_STATUS_INVALID_PARAM; }
    if (!OwnsLine(gpio)) { return HAL_STATUS_NOT_READY; }
    *pending = (EXTI->C1PR1 & Bit(gpio)) != 0U;
    return HAL_STATUS_OK;
}

hal_status_t hal_gpio_clear_interrupt_status(hal_gpio_t *gpio)
{
    if (!Valid(gpio)) { return HAL_STATUS_INVALID_PARAM; }
    if (!OwnsLine(gpio)) { return HAL_STATUS_NOT_READY; }
    EXTI->C1PR1 = Bit(gpio);
    SR5E1_Barrier();
    return HAL_STATUS_OK;
}

static void ReleaseLine(hal_gpio_t *gpio)
{
    if (!OwnsLine(gpio)) { return; }
    DisableLine(gpio);
    const uint32_t bit = Bit(gpio);
    EXTI->RTSR1 &= ~bit;
    EXTI->FTSR1 &= ~bit;
    EXTI->C1PR1 = bit;
    SetRoute(gpio->pin.pin, gpio->savedRoute);
    s_lines[gpio->pin.pin] = NULL;
}

hal_status_t hal_gpio_set_config(hal_gpio_t *gpio, const hal_gpio_config_t *config)
{
    if (!Valid(gpio) || !ValidConfig(config)) { return HAL_STATUS_INVALID_PARAM; }
    if (gpio->enabled) { return HAL_STATUS_BUSY; }
    const uint32_t key = SR5E1_Lock();
    if (config->direction == HAL_GPIO_OUTPUT) { ReleaseLine(gpio); }
    Configure(gpio, config);
    SR5E1_Unlock(key);
    return HAL_STATUS_OK;
}

hal_status_t hal_gpio_get_config(const hal_gpio_t *gpio, hal_gpio_config_t *config)
{
    if (!Valid(gpio) || (config == NULL)) { return HAL_STATUS_INVALID_PARAM; }
    *config = gpio->config;
    return HAL_STATUS_OK;
}

hal_status_t hal_gpio_deinit(hal_gpio_t *gpio)
{
    if (!Valid(gpio)) { return HAL_STATUS_INVALID_PARAM; }
    const uint32_t key = SR5E1_Lock();
    ReleaseLine(gpio);
    ApplyPin(gpio, gpio->saved, true);
    *gpio = (hal_gpio_t){0};
    SR5E1_Unlock(key);
    return HAL_STATUS_OK;
}

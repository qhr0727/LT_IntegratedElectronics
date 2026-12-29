/**
 * @file hal_gpio.c
 * @brief S32K396 176LQFP 单核 M7_0 的 SIUL2 GPIO 与外部中断。
 * @note 启动代码负责 SIUL2 时钟、访问权限和 MSCM 路由，禁止与 RTD ICU 同时管理同一中断组。
 */
#include "hal_gpio.h"

#include <stddef.h>
#include "s32k396_internal.h"
#include "S32K39_MC_ME.h"
#include "S32K39_SIUL2.h"

#ifndef S32K396_GPIO_HANDLE_COUNT
#define S32K396_GPIO_HANDLE_COUNT 16U
#endif
enum { PORT_WIDTH = 32, PORT_COUNT = 6, EIRQ_COUNT = 32, GROUP_SIZE = 8, IMCR_BASE = 16 };
_Static_assert(S32K396_GPIO_HANDLE_COUNT > 0U && S32K396_GPIO_HANDLE_COUNT <= 115U,
               "Invalid GPIO handle pool size");

/* 与 Empty_UART.mex 的封装一致。依据 S32DS S32K396_176LQFP/signal_configuration.xml，
 * 下标是 MSCR 号；未引出的焊盘留空。EIRQ 编号与端口内的 pin 编号并不等同。
 * 例如 PTB15 为 MSCR47、EIRQ29、IMCR[16 + 29] = ALT1。 */
typedef struct
{
    uint8_t line;
    uint8_t mux;  /* 0 表示不支持 EIRQ */
    bool slew;
    bool bonded;
} Pad;

static const Pad s_pads[PORT_COUNT * PORT_WIDTH] = {
    /* PTA */
    [  2] = {  2, 1, false, true }, [  3] = {  3, 1, false, true }, [  4] = {  4, 1, false, true },
    [  5] = {  5, 1, false, true }, [  6] = {  6, 1, false, true }, [  7] = {  7, 1, false, true },
    [  8] = { 16, 1, false, true }, [  9] = { 17, 1, false, true }, [ 10] = { 18, 1, true,  true },
    [ 17] = {  0, 0, false, true }, [ 18] = {  0, 2, false, true }, [ 19] = {  1, 2, false, true },
    [ 20] = {  2, 2, false, true }, [ 21] = {  3, 2, false, true }, [ 22] = {  0, 0, false, true },
    [ 24] = {  0, 0, false, true }, [ 25] = {  5, 2, false, true }, [ 28] = {  6, 2, false, true },
    [ 29] = {  0, 0, false, true }, [ 30] = {  7, 2, false, true }, [ 31] = {  0, 0, false, true },
    /* PTB */
    [ 32] = {  8, 1, false, true }, [ 33] = {  9, 1, false, true }, [ 35] = { 11, 1, true,  true },
    [ 36] = { 12, 1, false, true }, [ 37] = { 13, 1, false, true }, [ 42] = { 24, 1, false, true },
    [ 43] = { 25, 1, false, true }, [ 44] = { 26, 1, false, true }, [ 45] = { 27, 1, false, true },
    [ 46] = { 28, 1, false, true }, [ 47] = { 29, 1, false, true }, [ 48] = { 30, 1, false, true },
    [ 49] = { 31, 1, false, true }, [ 50] = {  0, 0, false, true }, [ 51] = {  0, 0, false, true },
    [ 52] = {  0, 0, true,  true }, [ 53] = {  8, 2, false, true }, [ 54] = {  9, 2, false, true },
    [ 55] = { 10, 2, false, true }, [ 56] = { 11, 2, false, true }, [ 57] = { 12, 2, true,  true },
    [ 58] = { 13, 2, false, true }, [ 59] = {  0, 0, false, true }, [ 60] = { 14, 2, true,  true },
    [ 61] = {  0, 0, true,  true },
    /* PTC */
    [ 64] = {  0, 3, true,  true }, [ 65] = {  1, 3, true,  true }, [ 66] = {  2, 3, true,  true },
    [ 67] = {  3, 3, true,  true }, [ 68] = {  4, 3, false, true }, [ 69] = {  5, 3, false, true },
    [ 72] = { 16, 2, false, true }, [ 73] = { 17, 2, false, true }, [ 74] = { 18, 2, false, true },
    [ 75] = { 19, 2, false, true }, [ 76] = { 20, 2, true,  true }, [ 77] = { 21, 2, false, true },
    [ 78] = { 22, 2, false, true }, [ 79] = { 23, 2, false, true }, [ 80] = {  0, 0, true,  true },
    [ 81] = {  0, 0, true,  true }, [ 82] = {  0, 0, true,  true }, [ 83] = {  0, 0, true,  true },
    [ 84] = { 16, 3, false, true }, [ 85] = { 17, 3, false, true }, [ 87] = { 18, 3, false, true },
    [ 88] = { 19, 3, false, true }, [ 89] = { 20, 3, false, true }, [ 90] = { 21, 3, false, true },
    [ 91] = { 22, 3, false, true }, [ 92] = {  0, 0, false, true }, [ 93] = { 23, 3, false, true },
    [ 94] = {  0, 0, false, true }, [ 95] = {  0, 0, false, true },
    /* PTD */
    [ 96] = {  8, 3, false, true }, [ 97] = {  9, 3, false, true }, [ 98] = { 10, 3, false, true },
    [ 99] = { 11, 3, false, true }, [100] = { 12, 3, false, true }, [101] = { 13, 3, true,  true },
    [102] = { 14, 3, true,  true }, [103] = { 15, 3, true,  true }, [104] = { 24, 2, true,  true },
    [105] = { 25, 2, true,  true }, [106] = { 26, 2, true,  true }, [107] = { 27, 2, true,  true },
    [108] = { 28, 2, true,  true }, [109] = { 29, 2, false, true }, [110] = { 30, 3, false, true },
    [111] = { 31, 2, false, true }, [112] = {  0, 0, false, true }, [113] = { 24, 3, false, true },
    [116] = { 25, 3, false, true }, [117] = { 26, 3, false, true }, [118] = { 27, 3, false, true },
    [119] = { 28, 3, false, true }, [120] = { 29, 3, false, true },
    /* PTE */
    [128] = {  0, 4, false, true }, [129] = {  1, 4, false, true }, [132] = {  4, 4, false, true },
    [133] = {  5, 4, false, true }, [135] = {  0, 0, false, true }, [136] = {  7, 4, true,  true },
    [137] = {  8, 4, false, true }, [138] = {  9, 4, false, true }, [139] = { 10, 4, false, true },
    [140] = { 11, 4, false, true }, [143] = { 14, 4, false, true }, [144] = { 15, 4, false, true },
    [151] = {  0, 0, false, true }, [154] = {  0, 0, false, true },
    /* PTF */
    [166] = {  6, 5, false, true }, [183] = {  0, 0, false, true }, [191] = {  0, 0, false, true },
};

struct hal_gpio
{
    hal_gpio_config_t config;
    hal_gpio_callback_t callback;
    void *context;
    uint32_t savedMscr;
    uint32_t savedImcr;
    uint16_t pad;
    uint8_t savedOutput;
    uint8_t priority;
    bool used;
    bool enabled;
};

static hal_gpio_t s_handles[S32K396_GPIO_HANDLE_COUNT];
static hal_gpio_t *s_lines[EIRQ_COUNT];

static bool Valid(const hal_gpio_t *gpio)
{
    for (size_t i = 0U; i < S32K396_GPIO_HANDLE_COUNT; ++i)
    {
        if (gpio == &s_handles[i]) { return gpio->used; }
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

static uint16_t PadIndex(hal_pin_t pin)
{
    return (uint16_t)(pin.port * PORT_WIDTH + pin.pin);
}

static hal_status_t CheckPin(hal_pin_t pin)
{
    if ((pin.port >= PORT_COUNT) || (pin.pin >= PORT_WIDTH) || !s_pads[PadIndex(pin)].bonded)
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    return S32_IsBusPin(pin.port, pin.pin) ? HAL_STATUS_NOT_SUPPORTED : HAL_STATUS_OK;
}

/* MSCR 无开漏位。固定边沿的焊盘仅提供 HIGH，支持 SRC 的焊盘另可选择 LOW。 */
static uint32_t SpeedMask(uint16_t pad)
{
    return (1U << HAL_GPIO_SPEED_HIGH) | (s_pads[pad].slew ? (1U << HAL_GPIO_SPEED_LOW) : 0U);
}

static bool Supported(uint16_t pad, const hal_gpio_config_t *cfg)
{
    return (cfg->direction == HAL_GPIO_INPUT) ||
           ((cfg->type == HAL_GPIO_PUSH_PULL) && ((SpeedMask(pad) & (1U << cfg->speed)) != 0U));
}

hal_status_t hal_gpio_get_capabilities(hal_pin_t pin, hal_gpio_capabilities_t *caps)
{
    if (caps == NULL) { return HAL_STATUS_INVALID_PARAM; }
    const hal_status_t status = CheckPin(pin);
    if (status != HAL_STATUS_OK) { return status; }
    const uint16_t pad = PadIndex(pin);
    *caps = (hal_gpio_capabilities_t){
        .direction_mask = (1U << HAL_GPIO_INPUT) | (1U << HAL_GPIO_OUTPUT),
        .pull_mask = (1U << HAL_GPIO_PULL_NONE) | (1U << HAL_GPIO_PULL_UP) |
                     (1U << HAL_GPIO_PULL_DOWN),
        .output_type_mask = (1U << HAL_GPIO_PUSH_PULL),
        .speed_mask = SpeedMask(pad),
        .trigger_mask = (s_pads[pad].mux == 0U) ? 0U :
                        (1U << HAL_GPIO_TRIGGER_RISING) | (1U << HAL_GPIO_TRIGGER_FALLING) |
                        (1U << HAL_GPIO_TRIGGER_BOTH)
    };
    return HAL_STATUS_OK;
}

/* 小端总线上每组四个字节依次为 3、2、1、0，单字节访问避免改动相邻引脚。 */
static volatile uint8_t *Output(uint16_t pad)
{
    return (volatile uint8_t *)IP_SIUL2 + offsetof(SIUL2_Type, GPDO3) + (pad ^ 3U);
}

static volatile const uint8_t *Input(uint16_t pad)
{
    return (volatile const uint8_t *)IP_SIUL2 + offsetof(SIUL2_Type, GPDI3) + (pad ^ 3U);
}

/* 关闭输出时先断开驱动，开启输出时先预装锁存器。输出模式也保留实际电平采样。 */
static void Apply(uint16_t pad, uint32_t mscr, uint8_t latch)
{
    if ((mscr & SIUL2_MSCR_OBE_MASK) == 0U) { IP_SIUL2->MSCR[pad] = mscr; }
    *Output(pad) = latch;
    if ((mscr & SIUL2_MSCR_OBE_MASK) != 0U) { IP_SIUL2->MSCR[pad] = mscr; }
    S32_Barrier();
}

static bool Configure(hal_gpio_t *gpio, const hal_gpio_config_t *cfg)
{
    const uint16_t pad = gpio->pad;
    const uint32_t oldMscr = IP_SIUL2->MSCR[pad];
    const uint8_t oldLatch = *Output(pad);
    uint8_t latch = oldLatch;
    uint32_t mscr = SIUL2_MSCR_IBE_MASK | (oldMscr & SIUL2_MSCR_DSE_MASK);
    if (cfg->pull != HAL_GPIO_PULL_NONE) { mscr |= SIUL2_MSCR_PUE_MASK; }
    if (cfg->pull == HAL_GPIO_PULL_UP) { mscr |= SIUL2_MSCR_PUS_MASK; }
    if (cfg->direction == HAL_GPIO_OUTPUT)
    {
        mscr |= SIUL2_MSCR_OBE_MASK;
        if (cfg->speed == HAL_GPIO_SPEED_LOW) { mscr |= SIUL2_MSCR_SRC_MASK; }
        if (gpio->config.direction != HAL_GPIO_OUTPUT) { latch = (uint8_t)cfg->initial_level; }
    }
    Apply(pad, mscr, latch);
    if ((IP_SIUL2->MSCR[pad] != mscr) || (*Output(pad) != latch))
    {
        Apply(pad, oldMscr, oldLatch);
        return false;
    }
    gpio->config = *cfg;
    return true;
}

hal_status_t hal_gpio_init(hal_pin_t pin, const hal_gpio_config_t *config, hal_gpio_t **handle)
{
    if (!ValidConfig(config) || (handle == NULL)) { return HAL_STATUS_INVALID_PARAM; }
    const hal_status_t status = CheckPin(pin);
    if (status != HAL_STATUS_OK) { return status; }
    const uint16_t pad = PadIndex(pin);
    if (!Supported(pad, config)) { return HAL_STATUS_NOT_SUPPORTED; }
    const uint32_t key = S32_Lock();
    if ((IP_MC_ME->PRTN1_COFB1_STAT & MC_ME_PRTN1_COFB1_STAT_BLOCK42_MASK) == 0U)
    {
        S32_Unlock(key);
        return HAL_STATUS_ERROR;
    }
    hal_gpio_t *gpio = NULL;
    for (size_t i = 0U; i < S32K396_GPIO_HANDLE_COUNT; ++i)
    {
        if (s_handles[i].used && (s_handles[i].pad == pad))
        {
            S32_Unlock(key);
            return HAL_STATUS_BUSY;
        }
        if (!s_handles[i].used && (gpio == NULL)) { gpio = &s_handles[i]; }
    }
    const uint32_t mscr = IP_SIUL2->MSCR[pad];
    const uint32_t mux = SIUL2_MSCR_SSS_0_MASK | SIUL2_MSCR_SSS_1_MASK |
                         SIUL2_MSCR_SSS_2_MASK | SIUL2_MSCR_SSS_3_MASK;
    /* PTA22 复位选 CLKOUT_STANDBY 但输入和输出均未开启，仅允许这一精确复位值。 */
    const bool resetA22 = (pad == 22U) && (mscr == 0x9U);
    if ((gpio == NULL) || (!resetA22 && ((mscr & (mux | SIUL2_MSCR_SMC_MASK)) != 0U)))
    {
        S32_Unlock(key);
        return HAL_STATUS_BUSY;
    }
    *gpio = (hal_gpio_t){ .pad = pad, .savedMscr = mscr, .savedOutput = *Output(pad) };
    if (!Configure(gpio, config))
    {
        S32_Unlock(key);
        return HAL_STATUS_BUSY;
    }
    gpio->used = true;
    *handle = gpio;
    S32_Unlock(key);
    return HAL_STATUS_OK;
}

hal_status_t hal_gpio_write(hal_gpio_t *gpio, hal_gpio_level_t level)
{
    if (!Valid(gpio) || ((unsigned)level > HAL_GPIO_HIGH)) { return HAL_STATUS_INVALID_PARAM; }
    if (gpio->config.direction != HAL_GPIO_OUTPUT) { return HAL_STATUS_NOT_READY; }
    *Output(gpio->pad) = (uint8_t)level;
    return HAL_STATUS_OK;
}

hal_status_t hal_gpio_toggle(hal_gpio_t *gpio)
{
    if (!Valid(gpio)) { return HAL_STATUS_INVALID_PARAM; }
    if (gpio->config.direction != HAL_GPIO_OUTPUT) { return HAL_STATUS_NOT_READY; }
    const uint32_t key = S32_Lock();
    *Output(gpio->pad) ^= 1U;
    S32_Unlock(key);
    return HAL_STATUS_OK;
}

hal_status_t hal_gpio_read(const hal_gpio_t *gpio, hal_gpio_level_t *level)
{
    if (!Valid(gpio) || (level == NULL)) { return HAL_STATUS_INVALID_PARAM; }
    *level = ((*Input(gpio->pad) & 1U) != 0U) ? HAL_GPIO_HIGH : HAL_GPIO_LOW;
    return HAL_STATUS_OK;
}

hal_status_t hal_gpio_get_output(const hal_gpio_t *gpio, hal_gpio_level_t *level)
{
    if (!Valid(gpio) || (level == NULL)) { return HAL_STATUS_INVALID_PARAM; }
    if (gpio->config.direction != HAL_GPIO_OUTPUT) { return HAL_STATUS_NOT_READY; }
    *level = ((*Output(gpio->pad) & 1U) != 0U) ? HAL_GPIO_HIGH : HAL_GPIO_LOW;
    return HAL_STATUS_OK;
}

hal_status_t hal_gpio_get_config(const hal_gpio_t *gpio, hal_gpio_config_t *config)
{
    if (!Valid(gpio) || (config == NULL)) { return HAL_STATUS_INVALID_PARAM; }
    *config = gpio->config;
    return HAL_STATUS_OK;
}

/* M7_0 的 4 个 SIUL2 向量分别管理 EIRQ 0..7、8..15、16..23、24..31。 */
static void Dispatch(unsigned first)
{
    const uint32_t pending = IP_SIUL2->DISR0 & IP_SIUL2->DIRER0 & ~IP_SIUL2->DIRSR0;
    for (unsigned line = first; line < first + GROUP_SIZE; ++line)
    {
        const uint32_t bit = 1U << line;
        hal_gpio_t *gpio = s_lines[line];
        if (((pending & bit) != 0U) && (gpio != NULL) && gpio->enabled)
        {
            IP_SIUL2->DISR0 = bit; /* W1C，仅清本线，避免吞掉其他同时到达的边沿。 */
            S32_Barrier();
            gpio->callback(gpio, gpio->context);
        }
    }
}

static void Eirq0_7(void)   { Dispatch(0U); }
static void Eirq8_15(void)  { Dispatch(8U); }
static void Eirq16_23(void) { Dispatch(16U); }
static void Eirq24_31(void) { Dispatch(24U); }

typedef struct
{
    uint32_t irq;
    void (*entry)(void);
    uint32_t enabled;
    uint8_t priority;
} Group;

static Group s_groups[EIRQ_COUNT / GROUP_SIZE] = {
    { .irq = SIUL_0_IRQn, .entry = Eirq0_7 },
    { .irq = SIUL_1_IRQn, .entry = Eirq8_15 },
    { .irq = SIUL_2_IRQn, .entry = Eirq16_23 },
    { .irq = SIUL_3_IRQn, .entry = Eirq24_31 }
};

static unsigned Line(const hal_gpio_t *gpio)
{
    return s_pads[gpio->pad].line;
}

static bool OwnsLine(const hal_gpio_t *gpio)
{
    return s_lines[Line(gpio)] == gpio;
}

hal_status_t hal_gpio_config_interrupt(hal_gpio_t *gpio, const hal_gpio_interrupt_config_t *config)
{
    if (!Valid(gpio) || (config == NULL) || ((unsigned)config->trigger > HAL_GPIO_TRIGGER_BOTH) ||
        !S32_ValidPriority(config->irq_priority))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    if (gpio->config.direction != HAL_GPIO_INPUT) { return HAL_STATUS_NOT_READY; }
    const Pad *pad = &s_pads[gpio->pad];
    if (pad->mux == 0U) { return HAL_STATUS_NOT_SUPPORTED; }
    const unsigned line = pad->line;
    const uint32_t bit = 1U << line;
    const uint32_t key = S32_Lock();
    const bool first = !OwnsLine(gpio);
    if (gpio->enabled || (((IP_SIUL2->DIRER0 | IP_SIUL2->DIRSR0 | IP_SIUL2->IFER0) & bit) != 0U) ||
        (first && ((s_lines[line] != NULL) ||
                   (((IP_SIUL2->IREER0 | IP_SIUL2->IFEER0) & bit) != 0U))))
    {
        S32_Unlock(key);
        return HAL_STATUS_BUSY;
    }
    if (first)
    {
        gpio->savedImcr = IP_SIUL2->IMCR[IMCR_BASE + line];
        IP_SIUL2->IMCR[IMCR_BASE + line] = SIUL2_IMCR_SSS(pad->mux);
        if (IP_SIUL2->IMCR[IMCR_BASE + line] != SIUL2_IMCR_SSS(pad->mux))
        {
            IP_SIUL2->IMCR[IMCR_BASE + line] = gpio->savedImcr;
            S32_Unlock(key);
            return HAL_STATUS_BUSY;
        }
        s_lines[line] = gpio;
    }
    gpio->priority = config->irq_priority;
    IP_SIUL2->IREER0 = (IP_SIUL2->IREER0 & ~bit) |
                       ((config->trigger != HAL_GPIO_TRIGGER_FALLING) ? bit : 0U);
    IP_SIUL2->IFEER0 = (IP_SIUL2->IFEER0 & ~bit) |
                       ((config->trigger != HAL_GPIO_TRIGGER_RISING) ? bit : 0U);
    IP_SIUL2->DISR0 = bit;
    S32_Barrier();
    S32_Unlock(key);
    return HAL_STATUS_OK;
}

hal_status_t hal_gpio_register_callback(hal_gpio_t *gpio, hal_gpio_callback_t callback, void *context)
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

    const unsigned line = Line(gpio);
    const uint32_t bit = 1U << line;
    const uint32_t mask = 0xFFU << ((line / GROUP_SIZE) * GROUP_SIZE);
    Group *group = &s_groups[line / GROUP_SIZE];
    const uint32_t key = S32_Lock();
    /* 仅在首次启用时安装向量，不重复修改已有共享向量的优先级。 */
    if (((IP_SIUL2->DIRER0 & ~IP_SIUL2->DIRSR0 & mask) != group->enabled) ||
        ((IP_SIUL2->DIRSR0 & bit) != 0U) ||
        ((group->enabled != 0U) && (group->priority != gpio->priority)) ||
        ((group->enabled == 0U) && !S32_TryEnableIrq(group->irq, gpio->priority, group->entry)))
    {
        S32_Unlock(key);
        return HAL_STATUS_BUSY;
    }
    group->priority = gpio->priority;
    group->enabled |= bit;
    gpio->enabled = true;
    IP_SIUL2->DISR0 = bit;
    IP_SIUL2->DIRER0 |= bit;
    S32_Barrier();
    S32_Unlock(key);
    return HAL_STATUS_OK;
}

static void DisableLine(hal_gpio_t *gpio)
{
    if (!gpio->enabled) { return; }
    const unsigned line = Line(gpio);
    const uint32_t bit = 1U << line;
    Group *group = &s_groups[line / GROUP_SIZE];
    IP_SIUL2->DIRER0 &= ~bit;
    gpio->enabled = false;
    group->enabled &= ~bit;
    S32_Barrier();
    if (group->enabled == 0U) { S32_DisableIrq(group->irq); }
}

hal_status_t hal_gpio_disable_interrupt(hal_gpio_t *gpio)
{
    if (!Valid(gpio)) { return HAL_STATUS_INVALID_PARAM; }
    if (!OwnsLine(gpio)) { return HAL_STATUS_NOT_READY; }
    const uint32_t key = S32_Lock();
    DisableLine(gpio);
    S32_Unlock(key);
    return HAL_STATUS_OK;
}

hal_status_t hal_gpio_get_interrupt_status(const hal_gpio_t *gpio, bool *pending)
{
    if (!Valid(gpio) || (pending == NULL)) { return HAL_STATUS_INVALID_PARAM; }
    if (!OwnsLine(gpio)) { return HAL_STATUS_NOT_READY; }
    *pending = (IP_SIUL2->DISR0 & (1U << Line(gpio))) != 0U;
    return HAL_STATUS_OK;
}

hal_status_t hal_gpio_clear_interrupt_status(hal_gpio_t *gpio)
{
    if (!Valid(gpio)) { return HAL_STATUS_INVALID_PARAM; }
    if (!OwnsLine(gpio)) { return HAL_STATUS_NOT_READY; }
    IP_SIUL2->DISR0 = 1U << Line(gpio);
    S32_Barrier();
    return HAL_STATUS_OK;
}

static void ReleaseLine(hal_gpio_t *gpio)
{
    if (!OwnsLine(gpio)) { return; }
    DisableLine(gpio);
    const unsigned line = Line(gpio);
    const uint32_t bit = 1U << line;
    IP_SIUL2->IREER0 &= ~bit;
    IP_SIUL2->IFEER0 &= ~bit;
    IP_SIUL2->DISR0 = bit;
    IP_SIUL2->IMCR[IMCR_BASE + line] = gpio->savedImcr;
    s_lines[line] = NULL;
    S32_Barrier();
}

hal_status_t hal_gpio_set_config(hal_gpio_t *gpio, const hal_gpio_config_t *config)
{
    if (!Valid(gpio) || !ValidConfig(config)) { return HAL_STATUS_INVALID_PARAM; }
    if (gpio->enabled) { return HAL_STATUS_BUSY; }
    if (!Supported(gpio->pad, config)) { return HAL_STATUS_NOT_SUPPORTED; }
    const uint32_t key = S32_Lock();
    const bool ok = Configure(gpio, config);
    if (ok && (config->direction == HAL_GPIO_OUTPUT)) { ReleaseLine(gpio); }
    S32_Unlock(key);
    return ok ? HAL_STATUS_OK : HAL_STATUS_BUSY;
}

hal_status_t hal_gpio_deinit(hal_gpio_t *gpio)
{
    if (!Valid(gpio)) { return HAL_STATUS_INVALID_PARAM; }
    const uint32_t key = S32_Lock();
    ReleaseLine(gpio);
    Apply(gpio->pad, gpio->savedMscr, gpio->savedOutput);
    *gpio = (hal_gpio_t){0};
    S32_Unlock(key);
    return HAL_STATUS_OK;
}

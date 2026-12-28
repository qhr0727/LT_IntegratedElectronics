/**
 * @file gpio_hw.c
 * @brief 在此处将 GPIO 逻辑通道、默认电气参数和中断配置转换为 HAL 参数。
 */
#include "gpio_driver.h"

#include <stddef.h>
#include "FreeRTOS.h"
#include "board_gpio_config.h"
#include "hal_gpio.h"

typedef struct
{
    hal_gpio_t *handle;
    Gpio_Callback callback;
    Gpio_EdgeCallback edgeCallback;
    void *context;
} GpioBinding;

static GpioBinding s_bindings[BOARD_GPIO_COUNT];

static Gpio_Status MapStatus(hal_status_t status)
{
    switch (status)
    {
        case HAL_STATUS_OK:            return GPIO_OK;
        case HAL_STATUS_BUSY:          return GPIO_BUSY;
        case HAL_STATUS_INVALID_PARAM: return GPIO_INVALID_PARAM;
        case HAL_STATUS_NOT_READY:     return GPIO_NOT_READY;
        case HAL_STATUS_NOT_SUPPORTED: return GPIO_NOT_SUPPORTED;
        default:                       return GPIO_ERROR;
    }
}

static bool MapBoard(const board_gpio_config_t *board, hal_gpio_config_t *config,
                     hal_gpio_interrupt_config_t *irq)
{
    switch (board->direction)
    {
        case BOARD_GPIO_INPUT:  config->direction = HAL_GPIO_INPUT; break;
        case BOARD_GPIO_OUTPUT: config->direction = HAL_GPIO_OUTPUT; break;
        default: return false;
    }
    switch (board->pull)
    {
        case BOARD_GPIO_PULL_NONE: config->pull = HAL_GPIO_PULL_NONE; break;
        case BOARD_GPIO_PULL_UP:   config->pull = HAL_GPIO_PULL_UP; break;
        case BOARD_GPIO_PULL_DOWN: config->pull = HAL_GPIO_PULL_DOWN; break;
        default: return false;
    }
    switch (board->type)
    {
        case BOARD_GPIO_PUSH_PULL:  config->type = HAL_GPIO_PUSH_PULL; break;
        case BOARD_GPIO_OPEN_DRAIN: config->type = HAL_GPIO_OPEN_DRAIN; break;
        default: return false;
    }
    switch (board->speed)
    {
        case BOARD_GPIO_SPEED_LOW:       config->speed = HAL_GPIO_SPEED_LOW; break;
        case BOARD_GPIO_SPEED_MEDIUM:    config->speed = HAL_GPIO_SPEED_MEDIUM; break;
        case BOARD_GPIO_SPEED_HIGH:      config->speed = HAL_GPIO_SPEED_HIGH; break;
        case BOARD_GPIO_SPEED_VERY_HIGH: config->speed = HAL_GPIO_SPEED_VERY_HIGH; break;
        default: return false;
    }
    switch (board->initial_level)
    {
        case BOARD_GPIO_LOW:  config->initial_level = HAL_GPIO_LOW; break;
        case BOARD_GPIO_HIGH: config->initial_level = HAL_GPIO_HIGH; break;
        default: return false;
    }
    switch (board->trigger)
    {
        case BOARD_GPIO_IRQ_NONE:    return true;
        case BOARD_GPIO_IRQ_RISING:  irq->trigger = HAL_GPIO_TRIGGER_RISING; break;
        case BOARD_GPIO_IRQ_FALLING: irq->trigger = HAL_GPIO_TRIGGER_FALLING; break;
        case BOARD_GPIO_IRQ_BOTH:    irq->trigger = HAL_GPIO_TRIGGER_BOTH; break;
        default: return false;
    }
    /* 回调允许调用 FreeRTOS 的 FromISR 接口。 */
    irq->irq_priority = board->irq_priority;
    return (config->direction == HAL_GPIO_INPUT) &&
           (irq->irq_priority >= configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY) &&
           (irq->irq_priority <= configLIBRARY_LOWEST_INTERRUPT_PRIORITY);
}

static void OnEdge(hal_gpio_t *handle, void *context)
{
    const GpioBinding *binding = context;
    if (binding->handle != handle) { return; }
    if (binding->edgeCallback != NULL)
    {
        binding->edgeCallback((uint16_t)(binding - s_bindings), binding->context);
    }
    else if (binding->callback != NULL)
    {
        binding->callback();
    }
}

static Gpio_Status CheckCapabilities(hal_pin_t pin, const hal_gpio_config_t *config,
                                     const hal_gpio_interrupt_config_t *irq)
{
    hal_gpio_capabilities_t caps;
    const hal_status_t status = hal_gpio_get_capabilities(pin, &caps);
    if (status != HAL_STATUS_OK) { return MapStatus(status); }
    if (((caps.direction_mask & (1UL << config->direction)) == 0U) ||
        ((caps.pull_mask & (1UL << config->pull)) == 0U) ||
        ((config->direction == HAL_GPIO_OUTPUT) &&
         (((caps.output_type_mask & (1UL << config->type)) == 0U) ||
          ((caps.speed_mask & (1UL << config->speed)) == 0U))) ||
        ((irq != NULL) && ((caps.trigger_mask & (1UL << irq->trigger)) == 0U)))
    {
        return GPIO_NOT_SUPPORTED;
    }
    return GPIO_OK;
}

static Gpio_Status Bind(uint16_t channel, Gpio_Callback callback,
                        Gpio_EdgeCallback edgeCallback, void *context)
{
    if (channel >= BOARD_GPIO_COUNT) { return GPIO_INVALID_PARAM; }
    if (xPortIsInsideInterrupt() != pdFALSE) { return GPIO_NOT_READY; }
    GpioBinding *binding = &s_bindings[channel];
    if (binding->handle != NULL) { return GPIO_BUSY; }

    const board_gpio_config_t *board = &board_gpio_configs[channel];
    const bool useIrq = board->trigger != BOARD_GPIO_IRQ_NONE;
    const hal_pin_t pin = { .port = board->pin.port, .pin = board->pin.pin };
    hal_gpio_config_t config;
    hal_gpio_interrupt_config_t irq = {0};
    if ((useIrq != ((callback != NULL) || (edgeCallback != NULL))) ||
        (!useIrq && (context != NULL)) || !MapBoard(board, &config, &irq))
    {
        return GPIO_INVALID_PARAM;
    }

    const Gpio_Status supported = CheckCapabilities(pin, &config, useIrq ? &irq : NULL);
    if (supported != GPIO_OK) { return supported; }

    hal_status_t status = hal_gpio_init(pin, &config, &binding->handle);
    if ((status != HAL_STATUS_OK) || !useIrq) { return MapStatus(status); }

    binding->callback = callback;
    binding->edgeCallback = edgeCallback;
    binding->context = context;
    status = hal_gpio_config_interrupt(binding->handle, &irq);
    if (status == HAL_STATUS_OK)
    {
        status = hal_gpio_register_callback(binding->handle, OnEdge, binding);
    }
    if (status == HAL_STATUS_OK)
    {
        status = hal_gpio_enable_interrupt(binding->handle);
    }
    if ((status != HAL_STATUS_OK) && (Gpio_DeinitHardware(channel) != GPIO_OK))
    {
        return GPIO_ERROR;
    }
    return MapStatus(status);
}

Gpio_Status Gpio_InitHardware(uint16_t channel, Gpio_Callback callback)
{
    return Bind(channel, callback, NULL, NULL);
}

Gpio_Status Gpio_InitHardwareEx(uint16_t channel, Gpio_EdgeCallback callback, void *context)
{
    return Bind(channel, NULL, callback, context);
}

Gpio_Status Gpio_DeinitHardware(uint16_t channel)
{
    if (channel >= BOARD_GPIO_COUNT) { return GPIO_INVALID_PARAM; }
    if (xPortIsInsideInterrupt() != pdFALSE) { return GPIO_NOT_READY; }
    GpioBinding *binding = &s_bindings[channel];
    if (binding->handle == NULL) { return GPIO_NOT_INITIALIZED; }
    const hal_status_t status = hal_gpio_deinit(binding->handle);
    if (status == HAL_STATUS_OK) { *binding = (GpioBinding){0}; }
    return MapStatus(status);
}

Gpio_Status Gpio_GetConfig(uint16_t channel, Gpio_Config *config)
{
    if ((channel >= BOARD_GPIO_COUNT) || (config == NULL)) { return GPIO_INVALID_PARAM; }
    if (xPortIsInsideInterrupt() != pdFALSE) { return GPIO_NOT_READY; }
    const hal_gpio_t *handle = s_bindings[channel].handle;
    if (handle == NULL) { return GPIO_NOT_INITIALIZED; }
    hal_gpio_config_t hw;
    const hal_status_t status = hal_gpio_get_config(handle, &hw);
    if (status != HAL_STATUS_OK) { return MapStatus(status); }
    Gpio_Config result = {
        .output = hw.direction == HAL_GPIO_OUTPUT,
        .openDrain = hw.type == HAL_GPIO_OPEN_DRAIN,
        .initialHigh = hw.initial_level == HAL_GPIO_HIGH
    };
    switch (hw.pull)
    {
        case HAL_GPIO_PULL_NONE: result.pull = GPIO_PULL_NONE; break;
        case HAL_GPIO_PULL_UP:   result.pull = GPIO_PULL_UP; break;
        case HAL_GPIO_PULL_DOWN: result.pull = GPIO_PULL_DOWN; break;
        default: return GPIO_NOT_SUPPORTED;
    }
    switch (hw.speed)
    {
        case HAL_GPIO_SPEED_LOW:       result.speed = GPIO_SPEED_LOW; break;
        case HAL_GPIO_SPEED_MEDIUM:    result.speed = GPIO_SPEED_MEDIUM; break;
        case HAL_GPIO_SPEED_HIGH:      result.speed = GPIO_SPEED_HIGH; break;
        case HAL_GPIO_SPEED_VERY_HIGH: result.speed = GPIO_SPEED_VERY_HIGH; break;
        default: return GPIO_NOT_SUPPORTED;
    }
    *config = result;
    return GPIO_OK;
}

Gpio_Status Gpio_SetConfig(uint16_t channel, const Gpio_Config *config)
{
    if ((channel >= BOARD_GPIO_COUNT) || (config == NULL)) { return GPIO_INVALID_PARAM; }
    if (xPortIsInsideInterrupt() != pdFALSE) { return GPIO_NOT_READY; }
    hal_gpio_t *handle = s_bindings[channel].handle;
    if (handle == NULL) { return GPIO_NOT_INITIALIZED; }
    const board_gpio_config_t *board = &board_gpio_configs[channel];
    /* 即使临时屏蔽中断，也不能切到输出并丢掉 EXTI 路由。 */
    if ((config->output != (board->direction == BOARD_GPIO_OUTPUT)) &&
        (!board->allow_direction_change || (board->trigger != BOARD_GPIO_IRQ_NONE)))
    {
        return GPIO_NOT_SUPPORTED;
    }
    hal_gpio_config_t hw = {
        .direction = config->output ? HAL_GPIO_OUTPUT : HAL_GPIO_INPUT,
        .type = config->openDrain ? HAL_GPIO_OPEN_DRAIN : HAL_GPIO_PUSH_PULL,
        .initial_level = config->initialHigh ? HAL_GPIO_HIGH : HAL_GPIO_LOW
    };
    switch (config->pull)
    {
        case GPIO_PULL_NONE: hw.pull = HAL_GPIO_PULL_NONE; break;
        case GPIO_PULL_UP:   hw.pull = HAL_GPIO_PULL_UP; break;
        case GPIO_PULL_DOWN: hw.pull = HAL_GPIO_PULL_DOWN; break;
        default: return GPIO_INVALID_PARAM;
    }
    switch (config->speed)
    {
        case GPIO_SPEED_LOW:       hw.speed = HAL_GPIO_SPEED_LOW; break;
        case GPIO_SPEED_MEDIUM:    hw.speed = HAL_GPIO_SPEED_MEDIUM; break;
        case GPIO_SPEED_HIGH:      hw.speed = HAL_GPIO_SPEED_HIGH; break;
        case GPIO_SPEED_VERY_HIGH: hw.speed = HAL_GPIO_SPEED_VERY_HIGH; break;
        default: return GPIO_INVALID_PARAM;
    }
    const hal_pin_t pin = { .port = board->pin.port, .pin = board->pin.pin };
    const Gpio_Status supported = CheckCapabilities(pin, &hw, NULL);
    if (supported != GPIO_OK) { return supported; }
    return MapStatus(hal_gpio_set_config(handle, &hw));
}

static Gpio_Status ReadLevel(uint16_t channel, bool *high, bool latch)
{
    if ((channel >= BOARD_GPIO_COUNT) || (high == NULL)) { return GPIO_INVALID_PARAM; }
    const hal_gpio_t *handle = s_bindings[channel].handle;
    if (handle == NULL) { return GPIO_NOT_INITIALIZED; }
    hal_gpio_level_t level;
    const hal_status_t status = latch ? hal_gpio_get_output(handle, &level)
                                      : hal_gpio_read(handle, &level);
    if (status == HAL_STATUS_OK) { *high = (level == HAL_GPIO_HIGH); }
    return MapStatus(status);
}

Gpio_Status Gpio_Read(uint16_t channel, bool *high)
{
    return ReadLevel(channel, high, false);
}

Gpio_Status Gpio_GetOutput(uint16_t channel, bool *high)
{
    return ReadLevel(channel, high, true);
}

Gpio_Status Gpio_Write(uint16_t channel, bool high)
{
    if (channel >= BOARD_GPIO_COUNT) { return GPIO_INVALID_PARAM; }
    hal_gpio_t *handle = s_bindings[channel].handle;
    if (handle == NULL) { return GPIO_NOT_INITIALIZED; }
    return MapStatus(hal_gpio_write(handle, high ? HAL_GPIO_HIGH : HAL_GPIO_LOW));
}

Gpio_Status Gpio_Toggle(uint16_t channel)
{
    if (channel >= BOARD_GPIO_COUNT) { return GPIO_INVALID_PARAM; }
    hal_gpio_t *handle = s_bindings[channel].handle;
    if (handle == NULL) { return GPIO_NOT_INITIALIZED; }
    return MapStatus(hal_gpio_toggle(handle));
}

static Gpio_Status SetInterrupt(uint16_t channel, bool enable)
{
    if (channel >= BOARD_GPIO_COUNT) { return GPIO_INVALID_PARAM; }
    if (xPortIsInsideInterrupt() != pdFALSE) { return GPIO_NOT_READY; }
    hal_gpio_t *handle = s_bindings[channel].handle;
    if (handle == NULL) { return GPIO_NOT_INITIALIZED; }
    return MapStatus(enable ? hal_gpio_enable_interrupt(handle) : hal_gpio_disable_interrupt(handle));
}

Gpio_Status Gpio_EnableInterrupt(uint16_t channel)
{
    return SetInterrupt(channel, true);
}

Gpio_Status Gpio_DisableInterrupt(uint16_t channel)
{
    return SetInterrupt(channel, false);
}

/** @file board_gpio_config.h  ZFEVB-SR5E1E3 独立 GPIO。仅由 gpio_hw.c 包含。 */
#ifndef BOARD_ZFEVB_SR5E1E3_GPIO_CONFIG_H
#define BOARD_ZFEVB_SR5E1E3_GPIO_CONFIG_H

#include "board_gpio.h"

static const board_gpio_config_t board_gpio_configs[] =
{
    /* 0：LAN8651 RST，PI1，默认释放。 */
    {
        .pin = { .port = 8U, .pin = 1U },
        .direction = BOARD_GPIO_OUTPUT, .pull = BOARD_GPIO_PULL_NONE,
        .type = BOARD_GPIO_PUSH_PULL, .speed = BOARD_GPIO_SPEED_VERY_HIGH,
        .initial_level = BOARD_GPIO_HIGH, .trigger = BOARD_GPIO_IRQ_NONE
    },
    /* 1：LAN8651 IRQ，PI0，低电平有效。 */
    {
        .pin = { .port = 8U, .pin = 0U },
        .direction = BOARD_GPIO_INPUT, .pull = BOARD_GPIO_PULL_UP,
        .trigger = BOARD_GPIO_IRQ_FALLING, .irq_priority = 6U
    },
    /* 2、3：原有电机保护输入，仅由 motor_exti_init 按需绑定。 */
    {
        .pin = { .port = 8U, .pin = 3U },
        .direction = BOARD_GPIO_INPUT, .pull = BOARD_GPIO_PULL_NONE,
        .trigger = BOARD_GPIO_IRQ_RISING, .irq_priority = 15U
    },
    {
        .pin = { .port = 8U, .pin = 5U },
        .direction = BOARD_GPIO_INPUT, .pull = BOARD_GPIO_PULL_NONE,
        .trigger = BOARD_GPIO_IRQ_RISING, .irq_priority = 15U
    }
};

#define BOARD_GPIO_COUNT (sizeof(board_gpio_configs) / sizeof(board_gpio_configs[0]))

#endif /* BOARD_ZFEVB_SR5E1E3_GPIO_CONFIG_H */

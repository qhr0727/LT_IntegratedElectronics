#ifndef GPIO_TEST_BOARD_H
#define GPIO_TEST_BOARD_H

#include "board_gpio.h"

/* 通道 0、1、2 共用 EXTI9_5，刻意使第三路优先级不兼容。 */
static const board_gpio_config_t board_gpio_configs[] = {
    { .pin = {8, 5}, .trigger = BOARD_GPIO_IRQ_FALLING, .irq_priority = 6,
      .pull = BOARD_GPIO_PULL_UP, .allow_direction_change = true },
    { .pin = {8, 6}, .trigger = BOARD_GPIO_IRQ_RISING, .irq_priority = 6 },
    { .pin = {8, 7}, .trigger = BOARD_GPIO_IRQ_BOTH, .irq_priority = 7 },
    { .pin = {8, 1}, .direction = BOARD_GPIO_OUTPUT, .initial_level = BOARD_GPIO_HIGH },
    { .pin = {8, 2}, .allow_direction_change = true },
    { .pin = {8, 8}, .trigger = BOARD_GPIO_IRQ_RISING, .irq_priority = 3 },
    { .pin = {6, 8}, .direction = BOARD_GPIO_OUTPUT }
};

#define BOARD_GPIO_COUNT (sizeof(board_gpio_configs) / sizeof(board_gpio_configs[0]))
#endif

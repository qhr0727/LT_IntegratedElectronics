/** @file board_gpio_config.h  S32K396 176LQFP，LAN8651 独立控制引脚。 */
#ifndef BOARD_S32K396_EMPTY_GPIO_CONFIG_H
#define BOARD_S32K396_EMPTY_GPIO_CONFIG_H

#include "board_gpio.h"

static const board_gpio_config_t board_gpio_configs[] =
{
    /* 0：PTA22 RESET_N，默认释放，由应用产生低脉冲。 */
    [0] = {
        .pin = { .port = 0U, .pin = 22U },
        .direction = BOARD_GPIO_OUTPUT, .pull = BOARD_GPIO_PULL_NONE,
        .type = BOARD_GPIO_PUSH_PULL, .speed = BOARD_GPIO_SPEED_HIGH,
        .initial_level = BOARD_GPIO_HIGH, .trigger = BOARD_GPIO_IRQ_NONE
    },
    /* 1：PTB15 IRQ_N，EIRQ29。保留 PTB16 给 User_SW1。 */
    [1] = {
        .pin = { .port = 1U, .pin = 15U },
        .direction = BOARD_GPIO_INPUT, .pull = BOARD_GPIO_PULL_UP,
        .trigger = BOARD_GPIO_IRQ_FALLING, .irq_priority = 6U
    }
};

#define BOARD_GPIO_COUNT (sizeof(board_gpio_configs) / sizeof(board_gpio_configs[0]))

#endif /* BOARD_S32K396_EMPTY_GPIO_CONFIG_H */

/**
 * @file board_gpio.h
 * @brief 每个逻辑通道绑定一个独立 GPIO，板表只描述资源和上电默认参数。
 */
#ifndef BSP_BOARD_GPIO_H
#define BSP_BOARD_GPIO_H

#include <stdbool.h>
#include "board.h"

typedef enum
{
    BOARD_GPIO_INPUT = 0,
    BOARD_GPIO_OUTPUT
} board_gpio_direction_t;

typedef enum
{
    BOARD_GPIO_PULL_NONE = 0,
    BOARD_GPIO_PULL_UP,
    BOARD_GPIO_PULL_DOWN
} board_gpio_pull_t;

typedef enum
{
    BOARD_GPIO_PUSH_PULL = 0,
    BOARD_GPIO_OPEN_DRAIN
} board_gpio_output_type_t;

typedef enum
{
    BOARD_GPIO_SPEED_LOW = 0,
    BOARD_GPIO_SPEED_MEDIUM,
    BOARD_GPIO_SPEED_HIGH,
    BOARD_GPIO_SPEED_VERY_HIGH
} board_gpio_speed_t;

typedef enum
{
    BOARD_GPIO_LOW = 0,
    BOARD_GPIO_HIGH
} board_gpio_level_t;

typedef enum
{
    BOARD_GPIO_IRQ_NONE = 0,
    BOARD_GPIO_IRQ_RISING,
    BOARD_GPIO_IRQ_FALLING,
    BOARD_GPIO_IRQ_BOTH
} board_gpio_trigger_t;

typedef struct
{
    board_pin_t pin;
    board_gpio_direction_t direction;
    board_gpio_pull_t pull;
    board_gpio_output_type_t type;
    board_gpio_speed_t speed;
    board_gpio_level_t initial_level;
    board_gpio_trigger_t trigger;  /**< 仅输入支持中断，未配置时按普通 GPIO 使用。 */
    uint8_t irq_priority;          /**< 未移位，未启用中断时忽略。 */
    bool allow_direction_change;   /**< 只为可双向驱动的普通引脚置位。中断输入始终固定方向。 */
} board_gpio_config_t;

#endif /* BSP_BOARD_GPIO_H */

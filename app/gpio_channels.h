/** @file gpio_channels.h  APP 使用逻辑通道，物理引脚由所选 Board 决定。 */
#ifndef APP_GPIO_CHANNELS_H
#define APP_GPIO_CHANNELS_H

#include "gpio_driver.h"

enum
{
    APP_GPIO_LAN8651_RST = 0U,
    APP_GPIO_LAN8651_IRQ = 1U,
    APP_GPIO_USER_SW1    = 2U
};

#endif /* APP_GPIO_CHANNELS_H */

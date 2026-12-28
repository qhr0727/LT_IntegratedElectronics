/**
 * @file spi_channels.h
 * @brief 应用使用逻辑通道号，控制器、片选及收发资源由 Drivers 按板表绑定。
 */
#ifndef APP_SPI_CHANNELS_H
#define APP_SPI_CHANNELS_H

#include "spi.h"

enum
{
    APP_SPI_LAN8651 = 0U  /**< 网络接口。 */
};

#endif /* APP_SPI_CHANNELS_H */

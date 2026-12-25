/**
 * @file uart_hw.h
 * @brief UART 模块内部共享的板级硬件配置和实例查询接口。
 * @note 若需要修改 CT 的 RX DMA路由，需要同步更新硬件表中的 rxMux
 */
#ifndef UART_HW_H
#define UART_HW_H

#include <stdbool.h>
#include <stdint.h>

#include "Dma_Mux_Ip.h"
#include "Lpuart_Uart_Ip.h"
#include "Lpuart_Uart_Ip_HwAccess.h"

/** @brief 每路 UART 的只读硬件配置。 */
typedef struct UartHardware
{
    LPUART_Type *base;                           /**< LPUART 寄存器基地址。 */
    const Lpuart_Uart_Ip_UserConfigType *config; /**< CT 生成的 UART 驱动配置。 */
    uint8_t uartInstance;                        /**< UART 硬件实例号。 */
    //若需要修改 CT 的 RX DMA路由，需要同步更新硬件表中的 rxMux
    Dma_Mux_Ip_ChannelConfigType rxMux;          /**< 接收启停和 IDLE 重启使用的 DMAMUX 路由对象。 */   
    uint8_t idleCfg;                             /**< CTRL[IDLECFG] 的编码值 n，阈值为 2^n 个字符时间。 */
    //UART0、UART1 支持 REIR 寄存器，UART2、UART3 不支持
    bool hasReir;                                /**< 本串口实例是否支持 REIR 寄存器。 */       
    bool rxInverted;                             /**< RX 接收电平是否反相。 */
    void (*txDmaComplete)(void);                 /**< 本实例的 RTD 发送 DMA 完成回调，仅接收时为 NULL。 */
} UartHardware;

/**
 * @brief 按 UART 硬件实例号查找收发共用的板级配置。
 * @param[in] uartInstance UART 硬件实例号。
 * @return 匹配时返回指向只读表项UartHardware结构体的指针，未找到时返回 NULL。
 * @note 实例号可以不连续，不能直接用作硬件表下标。
 * @note 查表方式允许硬件实例号不连续，也允许自由调整数组排列顺序
 *       例如:  s_uartHardware[0] → UART1
                s_uartHardware[1] → UART7
                s_uartHardware[2] → UART12
 * @note 当前四个对象的遍历开销很小，若后续增加更多串口实例，可考虑更改查表方式。
 */
const UartHardware *UartHw_Find(uint8_t uartInstance);

#endif /* UART_HW_H */

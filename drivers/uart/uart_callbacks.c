/**
 * @file uart_callbacks.c
 * @brief 按注册的通道上下文分派 UART 中断。SDK 回调签名和物理实例映射留在 HAL。
 */
#include "uart_hw.h"
#include "rx/uart_rx_internal.h"
#include "tx/uart_tx_internal.h"

void Uart_OnRxDma(hal_dma_t *handle, hal_dma_event_t event, uint32_t errors, void *userData)
{
    UartRx_Object *rx = userData;
    if ((rx == NULL) || (handle == NULL) || (handle != rx->frontend.dma))
    {
        return;
    }
    BaseType_t woken = pdFALSE;
    const bool fault = (errors != 0U) || (event == HAL_DMA_EVENT_ERROR) ||
                       (event == HAL_DMA_EVENT_ERROR_PENDING);
    UartRx_HandleInterrupt(rx, fault ? UART_RX_EVENT_ERROR : UART_RX_EVENT_PROGRESS, &woken);
    portYIELD_FROM_ISR(woken);
}

void Uart_OnEvent(hal_uart_t *handle, const hal_uart_event_info_t *info, void *userData)
{
    UartBinding *port = userData;
    BaseType_t woken = pdFALSE;
    if ((port == NULL) || (handle != port->hardware.uart) || (info == NULL))
    {
        return;
    }

    switch (info->event)
    {
        case HAL_UART_EVENT_IRQ:
            if (port->rx != NULL)
            {
                UartRx_Object *rx = port->rx->object;
                const uint32_t flags = info->flags & rx->frontend.interrupts;
                if ((flags & HAL_UART_FLAG_RX_ERROR) != 0U)
                {
                    UartRx_HandleInterrupt(rx, UART_RX_EVENT_ERROR, &woken);
                }
                else if ((flags & HAL_UART_FLAG_RX_IDLE) != 0U)
                {
                    UartRx_HandleInterrupt(rx, UART_RX_EVENT_IDLE, &woken);
                }
                else if ((flags & HAL_UART_FLAG_RX_READY) != 0U)
                {
                    UartRx_HandleInterrupt(rx, UART_RX_EVENT_READY, &woken);
                }
            }
            break;
        case HAL_UART_EVENT_TX_COMPLETE:
        case HAL_UART_EVENT_TX_ERROR:
            if (port->tx != NULL)
            {
                UartTx_HandleInterrupt(port->tx->object, info->event == HAL_UART_EVENT_TX_COMPLETE, &woken);
            }
            break;
        default:
            /* TX_EMPTY 只表示已交给硬件，此时线路可能仍忙。 */
            break;
    }
    portYIELD_FROM_ISR(woken);
}

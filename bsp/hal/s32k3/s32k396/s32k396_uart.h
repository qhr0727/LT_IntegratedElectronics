/**
 * @file s32k396_uart.h
 * @brief LPUART 寄存器驱动的内部状态。每个方向最多一笔托管传输。
 */
#ifndef S32K396_UART_INTERNAL_H
#define S32K396_UART_INTERNAL_H

#include "hal_uart.h"
#include "s32k396_internal.h"
#include "S32K39_LPUART.h"

#define UART_RX_ERRORS (LPUART_STAT_PF_MASK | LPUART_STAT_FE_MASK | LPUART_STAT_NF_MASK | LPUART_STAT_OR_MASK)
#define UART_ERROR_IRQ (LPUART_CTRL_PEIE_MASK | LPUART_CTRL_FEIE_MASK | LPUART_CTRL_NEIE_MASK | LPUART_CTRL_ORIE_MASK)
#define UART_TX_IRQ    (LPUART_CTRL_TIE_MASK | LPUART_CTRL_TCIE_MASK)
#define UART_RX_IRQ    (LPUART_CTRL_RIE_MASK | LPUART_CTRL_ILIE_MASK | UART_ERROR_IRQ)
#define TX_FLAGS       (HAL_UART_FLAG_TX_READY | HAL_UART_FLAG_TX_COMPLETE)
#define RX_FLAGS       (HAL_UART_FLAG_RX_READY | HAL_UART_FLAG_RX_IDLE | HAL_UART_FLAG_RX_ERROR)

typedef struct
{
    hal_uart_status_t status;    /**< 受理后从 0 计数，终态保留至下一笔。 */
    size_t size;
    const uint8_t *src;
    uint8_t *dst;
    hal_uart_rx_mode_t mode;
    bool chaining;
    bool extended;
} UartTransfer;

struct hal_uart
{
    LPUART_Type *base;           /**< 非空时实例已被独占。 */
    uint16_t index;
    hal_uart_config_t config;
    uint32_t actualBaud;
    uint32_t oldTx, oldRx, oldInput;
    uint32_t manualMask;
    hal_dma_t *dmaTx;            /**< 只管理托管发送通道，手动接收通道由调用方管理。 */
    hal_dma_config_t dmaConfig;
    UartTransfer tx;
    UartTransfer rx;
    bool dmaOwnsTx;              /**< 禁止新请求与 DMA 停稳是两步，后者才归还源地址。 */
    bool dmaFault;               /**< DMA 回调只标记故障，由同优先级的 UART IRQ 完成通知。 */
    bool inCallback;
    hal_uart_callback_t callback;
    void *context;
};

bool Uart_Valid(const hal_uart_t *uart);
void Uart_Ack(hal_uart_t *uart, uint32_t flags);
uint32_t Uart_Errors(uint32_t stat);
uint32_t Uart_Flags(uint32_t stat);
void Uart_TxDma(hal_dma_t *dma, hal_dma_event_t event, uint32_t errors, void *context);
void Uart_Irq(hal_uart_t *uart);

#endif /* S32K396_UART_INTERNAL_H */

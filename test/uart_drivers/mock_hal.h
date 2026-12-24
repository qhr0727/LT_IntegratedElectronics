/**
 * @file mock_hal.h
 * @brief UART 和 DMA 的主机替身。测试可在调用边界控制中断、超时和忙状态。
 */
#ifndef TEST_UART_MOCK_HAL_H
#define TEST_UART_MOCK_HAL_H

#include "hal_uart.h"

#define MOCK_UART_COUNT 4U
#define MOCK_DMA_COUNT  8U

/* 单线程测试夹具。实例号和通道号均为 HAL 收到的编号。 */
struct hal_uart
{
    hal_uart_config_t config;
    hal_uart_callback_t callback;
    void *user_data;
    bool initialized, rx_enabled, dma_request, tx_busy;
    bool complete_once;          /**< 启动函数返回前就报告完成。 */
    bool line_complete;          /**< 线路已空闲，模拟漏掉终止中断。 */
    bool complete_at_check;      /**< 复核时原请求已被中断完成。 */
    uint16_t idle_channel;        /**< 启动时发送一个 IDLE 通知，测试仅使用非零 RX 通道号。 */
    hal_status_t reject_status;   /**< 未接管报文时模拟的状态。 */
    unsigned reject_attempts;     /**< 剩余拒绝次数。 */
    unsigned accepted, finish_calls, abort_busy;
    uint32_t interrupts, flags, send_calls, abort_calls;
    uint16_t rx_data;
    const void *tx_data;
    size_t tx_size;
    hal_uart_status_t tx_status;
};

struct hal_dma
{
    hal_dma_config_t config;
    hal_dma_transfer_t transfer;
    hal_dma_callback_t callback;
    void *user_data;
    hal_dma_status_t status;
    size_t remaining;
    uint32_t stop_calls;
    bool initialized, managed, requests_blocked;
    unsigned stop_busy;       /**< 后续多少次停止操作仍然不能归还 DMA 区。 */
    unsigned stable_busy;     /**< 后续多少次快照因 ACTIVE 失效。 */
    unsigned stable_calls;    /**< 包含返回 BUSY 的查询。 */
};

extern hal_uart_t mock_uart[MOCK_UART_COUNT];
extern hal_dma_t mock_dma[MOCK_DMA_COUNT];

void mock_hal_reset(void);
void mock_uart_irq(uint16_t instance, uint32_t flags);
void mock_uart_byte(uint16_t instance, uint8_t data);
void mock_uart_tx_event(uint16_t instance, hal_uart_event_t event);
void mock_dma_event(uint16_t channel, hal_dma_event_t event);

/* notify=false 只搬运并更新剩余量，便于单独模拟 IDLE 或延迟中断。 */
size_t mock_dma_write(uint16_t channel, const uint8_t *data, size_t count, bool notify);

#endif

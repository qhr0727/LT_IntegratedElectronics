/**
 * @file uart_hw.h
 * @brief UART 驱动内部的硬件资源与收发注册表。只有 uart_hw.c 读取板级配置表。
 */
#ifndef DRIVERS_UART_HW_H
#define DRIVERS_UART_HW_H

#include "uart.h"
#include "hal_uart.h"

#if configNUMBER_OF_CORES != 1
#error "UART RX requires a single-core FreeRTOS port"
#endif

/** @brief 逻辑通道绑定。收发任务只在调用同一 UART 的 HAL 操作时短暂互斥。 */
typedef struct UartHardware
{
    hal_uart_t *uart;                /**< 同路收发共用一个 HAL 句柄和回调。 */
    StaticSemaphore_t mutexStorage;  /**< 静态互斥量存储。 */
    SemaphoreHandle_t mutex;         /**< 不跨等待传输完成或调用解析器持有。 */
    int16_t rxDma;                   /**< Drivers 管理的接收 DMA 通道，负数表示未分配。 */
    uint8_t irqPriority;             /**< 接收 DMA 与 UART 使用相同优先级。 */
    uint32_t baudrate;               /**< 自动发送超时的计算依据。 */
    uint32_t rxIrqMask;              /**< 可使能的手动中断位。 */
    uint32_t rxClearMask;            /**< 可由移植层清除的手动标志位。 */
    bool manualDma;                  /**< 可查询外设端点并操作 DMA 请求。 */
    bool sevenBit;                   /**< 7 位格式下提交报文前检查最高位。 */
    bool fullDuplex;                 /**< 为 false 时只允许注册一个方向。 */
} UartHardware;

/** @brief 收发任务成功创建后才发布资源地址，未注册的方向不分配运行对象。 */
typedef struct
{
    UartHardware hardware;       /**< 同一串口共用的 HAL 句柄与互斥量。 */
    const UartRx_Resources *rx;  /**< 接收资源，未注册时为 NULL。 */
    const UartTx_Resources *tx;  /**< 发送资源，未注册时为 NULL。 */
} UartBinding;

/**
 * @brief 查询已初始化通道。
 * @param[in] channel 逻辑通道号。
 * @return 已绑定的对象，越界或尚未初始化时返回 NULL。
 */
UartBinding *UartHw_Find(uint16_t channel);

/** @brief 返回所选板的逻辑通道数。 */
size_t UartHw_Count(void);

/**
 * @brief 将 DMA 通知分派到注册时绑定的 RX 对象。
 * @param[in] handle 产生事件的 DMA 通道。
 * @param[in] event 半区、完成或故障事件。
 * @param[in] errors 本次硬件错误掩码。
 * @param[in,out] userData 注册时保存的 UartRx_Object 地址。
 */
void Uart_OnRxDma(hal_dma_t *handle, hal_dma_event_t event, uint32_t errors, void *userData);

/**
 * @brief 接收 UART 实例的中断回调，按事件转给对应方向。
 * @param[in] handle HAL 提供的实例句柄。
 * @param[in] info 仅在本次回调中有效的事件。
 * @param[in,out] userData 本路稳定的 UartBinding 地址。
 */
void Uart_OnEvent(hal_uart_t *handle, const hal_uart_event_info_t *info, void *userData);

#endif /* DRIVERS_UART_HW_H */

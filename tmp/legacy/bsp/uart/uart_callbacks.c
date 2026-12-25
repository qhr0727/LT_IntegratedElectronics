/**
 * @file uart_callbacks.c
 * @brief 中断回调中按 UART 硬件实例号分派串口事件和 DMA 中断。
 * @details 串口回调由 RTD 传入实例号。DMA 回调没有实例参数，各入口按 CT 中的
 *          通道绑定指定所属串口。回调名称和签名须与 CT 生成的声明一致。
 */
#include "Dma_Ip_Sa_PBcfg.h"
#include "Lpuart_Uart_Ip.h"
#include "Lpuart_Uart_Ip_Cfg.h"

#include "rx/uart_rx_frontend.h"
#include "tx/uart_tx_internal.h"

/** @brief 收发共用 ERROR 事件，通过 RTD 接收状态判断错误是否来自接收端。 */
static bool UartRx_IsReceiveError(uint8 instance)
{
    Lpuart_Uart_Ip_StatusType status = Lpuart_Uart_Ip_GetReceiveStatus(instance, NULL_PTR);

    return (LPUART_UART_IP_STATUS_RX_OVERRUN == status) ||					//接收溢出错误
           (LPUART_UART_IP_STATUS_FRAMING_ERROR == status) ||				//帧格式错误
           (LPUART_UART_IP_STATUS_PARITY_ERROR == status) ||				//奇偶校验错误
           (LPUART_UART_IP_STATUS_NOISE_ERROR == status) ||					//噪声错误
           (LPUART_UART_IP_STATUS_DMA_ERROR == status) ||					//DMA 错误
           (LPUART_UART_IP_STATUS_TIMEOUT == status) ||						//操作超时
           (LPUART_UART_IP_STATUS_ERROR == status);							//通用操作错误
}

/**
 * @brief 将接收空闲事件和已确认的接收错误交给对应串口的接收前端。
 * @param[in] HwInstance RTD 传入的 UART 硬件实例号。
 * @param[in] Event 串口驱动上报的事件。
 * @param[in] UserData CT 配置的回调参数，本模块未使用。
 * @note 接收任务调用 Lpuart_Uart_Ip_AbortReceivingData() 停收时，若 RTD 检测到 DMA 错误，
 *       会在该函数返回前直接调用本回调上报 ERROR。此时回调仍在接收任务中执行，
 *       不能调用 FreeRTOS 的 FromISR 接口。但是本回调的错误处理分支调用了 FreeRTOS 的 FromISR 接口，
 *       因此只在中断中将接收错误交给 UartRx_HandleInterrupt()。
 */
void Uart_EventCallback(const uint8 HwInstance,
                        const Lpuart_Uart_Ip_EventType Event,
                        const void *UserData)
{
    (void)UserData;

    if (LPUART_UART_IP_EVENT_IDLE_STATE == Event)
    {
        UartRx_HandleInterrupt(HwInstance, UART_RX_FRONTEND_IDLE);	//处理IDLE事件
    }
    //	如果发生了串口错误，并且当前处于中断上下文，并且接收端确实存在错误，那么执行接收错误处理
    else if (	(LPUART_UART_IP_EVENT_ERROR == Event) &&
             	(pdFALSE != xPortIsInsideInterrupt()) &&
				(UartRx_IsReceiveError(HwInstance))	)
    {
        UartRx_HandleInterrupt(HwInstance, UART_RX_FRONTEND_RX_ERROR);	//处理接收错误
    }
}

/*==================================================================================================
 *                                       UART0 收发 DMA 回调 
==================================================================================================*/

/** @brief UART0 接收 DMA 半程或整轮完成时，按当前写入位置采集新增字节。 */
void Uart0_RxDma_DmaCallback(void)
{
    UartRx_HandleInterrupt(UART_INSTANCE_0, UART_RX_FRONTEND_DMA_PROGRESS);
}

/** @brief UART0 接收 DMA 出错时，阻断本路接收并通知接收任务完成停收。 */
void Uart0_RxDma_DmaErrorCallback(void)
{
    UartRx_HandleInterrupt(UART_INSTANCE_0, UART_RX_FRONTEND_RX_ERROR);
}

/** @brief UART0 发送 DMA 完成时，通知发送任务确认最后一个停止位已发出。 */
void Uart0_TxDma_DmaCallback(void)
{
    UartTx_HandleDmaInterrupt(UART_INSTANCE_0);
}

/** @brief UART0 发送 DMA 出错时，通知发送任务检查通道状态并处理错误。 */
void Uart0_TxDma_DmaErrorCallback(void)
{
    UartTx_HandleDmaInterrupt(UART_INSTANCE_0);
}

/*==================================================================================================
 *                                       UART1 收发 DMA 回调 
==================================================================================================*/

/** @brief UART1 接收 DMA 半程或整轮完成时，按当前写入位置采集新增字节。 */
void Uart1_RxDma_DmaCallback(void)
{
    UartRx_HandleInterrupt(UART_INSTANCE_1, UART_RX_FRONTEND_DMA_PROGRESS);
}

/** @brief UART1 接收 DMA 出错时，阻断本路接收并通知接收任务完成停收。 */
void Uart1_RxDma_DmaErrorCallback(void)
{
    UartRx_HandleInterrupt(UART_INSTANCE_1, UART_RX_FRONTEND_RX_ERROR);
}

/** @brief UART1 发送 DMA 完成时，通知发送任务确认最后一个停止位已发出。 */
void Uart1_TxDma_DmaCallback(void)
{
    UartTx_HandleDmaInterrupt(UART_INSTANCE_1);
}

/** @brief UART1 发送 DMA 出错时，通知发送任务检查通道状态并处理错误。 */
void Uart1_TxDma_DmaErrorCallback(void)
{
    UartTx_HandleDmaInterrupt(UART_INSTANCE_1);
}

/*==================================================================================================
 *                                       UART2 收发 DMA 回调 
==================================================================================================*/

/** @brief UART2 接收 DMA 半程或整轮完成时，按当前写入位置采集新增字节。 */
void Uart2_RxDma_DmaCallback(void)
{
    UartRx_HandleInterrupt(UART_INSTANCE_2, UART_RX_FRONTEND_DMA_PROGRESS);
}

/** @brief UART2 接收 DMA 出错时，阻断本路接收并通知接收任务完成停收。 */
void Uart2_RxDma_DmaErrorCallback(void)
{
    UartRx_HandleInterrupt(UART_INSTANCE_2, UART_RX_FRONTEND_RX_ERROR);
}

/** @brief UART2 发送 DMA 完成时，通知发送任务确认最后一个停止位已发出。 */
void Uart2_TxDma_DmaCallback(void)
{
    UartTx_HandleDmaInterrupt(UART_INSTANCE_2);
}

/** @brief UART2 发送 DMA 出错时，通知发送任务检查通道状态并处理错误。 */
void Uart2_TxDma_DmaErrorCallback(void)
{
    UartTx_HandleDmaInterrupt(UART_INSTANCE_2);
}

/*==================================================================================================
 *                                       UART3 收发 DMA 回调 
==================================================================================================*/

/** @brief UART3 接收 DMA 半程或整轮完成时，按当前写入位置采集新增字节。 */
void Uart3_RxDma_DmaCallback(void)
{
    UartRx_HandleInterrupt(UART_INSTANCE_3, UART_RX_FRONTEND_DMA_PROGRESS);
}

/** @brief UART3 接收 DMA 出错时，阻断本路接收并通知接收任务完成停收。 */
void Uart3_RxDma_DmaErrorCallback(void)
{
    UartRx_HandleInterrupt(UART_INSTANCE_3, UART_RX_FRONTEND_RX_ERROR);
}

/** @brief UART3 发送 DMA 完成时，通知发送任务确认最后一个停止位已发出。 */
void Uart3_TxDma_DmaCallback(void)
{
    UartTx_HandleDmaInterrupt(UART_INSTANCE_3);
}

/** @brief UART3 发送 DMA 出错时，通知发送任务检查通道状态并处理错误。 */
void Uart3_TxDma_DmaErrorCallback(void)
{
    UartTx_HandleDmaInterrupt(UART_INSTANCE_3);
}


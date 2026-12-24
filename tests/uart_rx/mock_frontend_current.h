/** @file mock_frontend_current.h
 *  @brief 新前端测试所需的 RTD / 寄存器边界，不替代真实硬件验证。
 */
#ifndef UART_RX_TEST_MOCK_FRONTEND_CURRENT_H
#define UART_RX_TEST_MOCK_FRONTEND_CURRENT_H

#include "mock_instance_freertos.h"

typedef uint8_t uint8;
typedef uint32_t uint32;
typedef bool boolean;
#define FALSE false
#define TRUE true
#define NULL_PTR NULL
#define DMA_IP_STATUS_SUCCESS 0
#define DMA_IP_STATUS_ERROR 1
#define LPUART_INSTANCE_COUNT (5U)
#define LPUART_UART_IP_USING_DMA 1U
#define LPUART_UART_IP_TIMEOUT_TYPE 0U
#define LPUART_UART_IP_TIMEOUT_VALUE_US 100U
#define DMA_MUX_INSTANCE_0 0U
#define DMA_MUX_INSTANCE_1 1U
#define DMA_MUX_0_LPUART1_RECEIVE 40U
#define DMA_MUX_0_LPUART1_TRANSMIT 39U
#define DMA_MUX_0_LPUART0_RECEIVE 38U
#define DMA_MUX_0_LPUART0_TRANSMIT 37U
#define DMA_MUX_1_LPUART2_RECEIVE 39U
#define DMA_MUX_1_LPUART2_TRANSMIT 38U
#define DMA_MUX_1_LPUART3_RECEIVE 41U
#define DMA_MUX_1_LPUART3_TRANSMIT 40U
#define DMAMUX_CHCFG_COUNT 16U
#define DMAMUX_CHCFG_SOURCE_MASK 0x3FU
#define DMAMUX_CHCFG_TRIG_MASK 0x40U
#define DMAMUX_CHCFG_ENBL_MASK 0x80U
#define LPUART_CTRL_ILT_MASK 0x4U
#define LPUART_CTRL_IDLECFG_MASK 0x700U
#define LPUART_CTRL_IDLECFG(n) (((uint32_t)(n) << 8U) & LPUART_CTRL_IDLECFG_MASK)
#define LPUART_REIR_IDTIME_MASK 0x3FFFU
#define LPUART_FEATURE_STAT_REG_FLAGS_MASK 0xC01FC000U
#define LPUART_STAT_BRK13_MASK 0x04000000U
#define LPUART_STAT_RXINV_MASK 0x10000000U
#define LPUART_CTRL_RE_MASK (1UL << 18)
#define LPUART_CTRL_ILIE_MASK (1UL << 20)
#define LPUART_CTRL_RIE_MASK (1UL << 21)
#define LPUART_CTRL_PEIE_MASK (1UL << 24)
#define LPUART_CTRL_FEIE_MASK (1UL << 25)
#define LPUART_CTRL_NEIE_MASK (1UL << 26)
#define LPUART_CTRL_ORIE_MASK (1UL << 27)
#define LPUART_BAUD_RDMAE_MASK (1UL << 21)
#define MCAL_DATA_SYNC_BARRIER() Mock_Barrier()
#define portSET_INTERRUPT_MASK_FROM_ISR() Mock_SetMask()
#define portCLEAR_INTERRUPT_MASK_FROM_ISR(mask) Mock_ClearMask(mask)

typedef int Dma_Ip_ReturnType;
typedef uint32_t Dma_Ip_LogicChannelCommandType;
typedef uint32_t Dma_Ip_LogicChannelGetParamType;
typedef struct {uint32_t Param; uint32_t Value;} Dma_Ip_LogicChannelTransferListType;
typedef Dma_Ip_LogicChannelTransferListType Dma_Ip_LogicChannelGlobalListType;
typedef struct {uint32_t Errors; bool Active; bool Done; uint32_t ChStateValue;} Dma_Ip_LogicChannelStatusType;
typedef struct {uint8_t Instance; uint8_t Channel; uint8_t ConfigValue;} Dma_Mux_Ip_ChannelConfigType;
typedef struct {uint32_t ChannelConfigCnt; const Dma_Mux_Ip_ChannelConfigType *pChannelConfigArr;} Dma_Mux_Ip_ConfigType;
typedef struct
{
    uint32_t TransferType;
    uint32_t RxDMAChannel;
    uint32_t TxDMAChannel;
    uint32_t BaudRate;
} Lpuart_Uart_Ip_UserConfigType;
typedef struct {uint32_t CTRL; uint32_t BAUD; uint32_t REIR; uint32_t STAT;} LPUART_Type;
typedef enum
{
    LPUART_UART_IP_STATUS_SUCCESS,
    LPUART_UART_IP_STATUS_ERROR,
    LPUART_UART_IP_STATUS_BUSY,
    LPUART_UART_IP_STATUS_TIMEOUT,
    LPUART_UART_IP_STATUS_TX_UNDERRUN,
    LPUART_UART_IP_STATUS_RX_OVERRUN,
    LPUART_UART_IP_STATUS_ABORTED,
    LPUART_UART_IP_STATUS_FRAMING_ERROR,
    LPUART_UART_IP_STATUS_PARITY_ERROR,
    LPUART_UART_IP_STATUS_NOISE_ERROR,
    LPUART_UART_IP_STATUS_DMA_ERROR,
    LPUART_UART_IP_STATUS_RX_IDLE_STATE
} Lpuart_Uart_Ip_StatusType;
typedef enum {LPUART_UART_IP_EVENT_IDLE_STATE, LPUART_UART_IP_EVENT_RX_FULL,
              LPUART_UART_IP_EVENT_END_TRANSFER, LPUART_UART_IP_EVENT_ERROR} Lpuart_Uart_Ip_EventType;

extern LPUART_Type mock_lpuart;
extern LPUART_Type mock_lpuart0;
extern LPUART_Type mock_lpuart2;
extern LPUART_Type mock_lpuart3;
extern const Lpuart_Uart_Ip_UserConfigType Lpuart_Uart_Ip_xHwConfigPB_1;
extern const Lpuart_Uart_Ip_UserConfigType Lpuart_Uart_Ip_xHwConfigPB_0;
extern const Lpuart_Uart_Ip_UserConfigType Lpuart_Uart_Ip_xHwConfigPB_3;
#define IP_LPUART_1 (&mock_lpuart)
#define IP_LPUART_0 (&mock_lpuart0)
extern const Lpuart_Uart_Ip_UserConfigType Lpuart_Uart_Ip_xHwConfigPB_2;
#define IP_LPUART_2 (&mock_lpuart2)
#define IP_LPUART_3 (&mock_lpuart3)

enum
{
    DMA_IP_CH_SET_EN_HARDWARE_REQ,
    DMA_IP_CH_SET_SOURCE_SIGNED_LAST_ADDR_ADJ,
    DMA_IP_CH_SET_DESTINATION_SIGNED_LAST_ADDR_ADJ,
    DMA_IP_CH_SET_SOURCE_MODULO,
    DMA_IP_CH_SET_DESTINATION_MODULO,
    DMA_IP_CH_SET_MINORLOOP_EN_SRC_OFFSET,
    DMA_IP_CH_SET_MINORLOOP_EN_DST_OFFSET,
    DMA_IP_CH_SET_MINORLOOP_EN_LINK,
    DMA_IP_CH_SET_MAJORLOOP_EN_LINK,
    DMA_IP_CH_SET_CONTROL_EN_HALF_MAJOR_INTERRUPT,
    DMA_IP_CH_SET_CONTROL_EN_MAJOR_INTERRUPT,
    DMA_IP_CH_SET_CONTROL_DIS_AUTO_REQUEST,
    DMA_IP_CH_SET_HARDWARE_REQUEST,
    DMA_IP_CH_CLEAR_ERROR,
    DMA_IP_CH_CLEAR_INTERRUPT_STATUS,
    DMA_IP_CH_GET_CURRENT_ITER_COUNT
};

void Mock_Barrier(void);
BaseType_t xPortIsInsideInterrupt(void);
UBaseType_t Mock_SetMask(void);
void Mock_ClearMask(UBaseType_t mask);
void OsIf_SuspendAllInterrupts(void);
void OsIf_ResumeAllInterrupts(void);
uint32_t OsIf_GetCounter(uint32_t type);
uint32_t OsIf_GetElapsed(uint32_t *reference, uint32_t type);
uint32_t OsIf_MicrosToTicks(uint32_t microseconds, uint32_t type);
void Dma_Mux_Ip_Init(const Dma_Mux_Ip_ConfigType *config);
Dma_Ip_ReturnType Dma_Ip_SetLogicChannelGlobalList(uint32_t channel,
    const Dma_Ip_LogicChannelGlobalListType *list, uint32_t count);
Dma_Ip_ReturnType Dma_Ip_GetLogicChannelStatus(uint32_t channel,
    Dma_Ip_LogicChannelStatusType *status);
Dma_Ip_ReturnType Dma_Ip_SetLogicChannelTransferList(uint32_t channel,
    const Dma_Ip_LogicChannelTransferListType *list, uint32_t count);
Dma_Ip_ReturnType Dma_Ip_SetLogicChannelCommand(uint32_t channel,
    Dma_Ip_LogicChannelCommandType command);
Dma_Ip_ReturnType Dma_Ip_GetLogicChannelParam(uint32_t channel,
    Dma_Ip_LogicChannelGetParamType param, uint32_t *value);
void Lpuart_Uart_Ip_Init(uint8 instance, const Lpuart_Uart_Ip_UserConfigType *config);
Lpuart_Uart_Ip_StatusType Lpuart_Uart_Ip_AsyncReceive(uint8 instance,
    uint8 *buffer, uint32 size);
Lpuart_Uart_Ip_StatusType Lpuart_Uart_Ip_AbortReceivingData(uint8 instance);
Lpuart_Uart_Ip_StatusType Lpuart_Uart_Ip_GetReceiveStatus(uint8 instance, uint32 *remaining);
boolean Lpuart_Uart_Ip_GetReceiverCmd(const LPUART_Type *base);
void Lpuart_Uart_Ip_SetRxDmaCmd(LPUART_Type *base, boolean enable);
void Lpuart_Uart_Ip_SetReceiverCmd(LPUART_Type *base, boolean enable);
void Uart1_RxDma_DmaCallback(void);
void Lpuart_1_Uart_Ip_DmaTxCompleteCallback(void);
void Lpuart_0_Uart_Ip_DmaTxCompleteCallback(void);
void Lpuart_2_Uart_Ip_DmaTxCompleteCallback(void);
void Lpuart_3_Uart_Ip_DmaTxCompleteCallback(void);
void Uart1_RxDma_DmaErrorCallback(void);
void Uart0_RxDma_DmaCallback(void);
void Uart0_RxDma_DmaErrorCallback(void);
void Uart3_RxDma_DmaCallback(void);
void Uart3_RxDma_DmaErrorCallback(void);
void Uart_EventCallback(uint8 instance, Lpuart_Uart_Ip_EventType event,
                        const void *userData);

#endif /* UART_RX_TEST_MOCK_FRONTEND_CURRENT_H */

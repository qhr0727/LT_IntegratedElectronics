/**
 * @file uart_hw.c
 * @brief 板级 UART 硬件映射、初始化和实例查询。
 */
#include "uart_hw.h"

#include <stddef.h>

#include "Lpuart_Uart_Ip_Irq.h"
#include "Lpuart_Uart_Ip_Sa_PBcfg.h"

#include "uart.h"
#include "project_config.h"
#include "util.h"

/* CTRL[IDLECFG] 的编码为 n 时，接收线连续空闲 2^n 个字符时间后置位 IDLE 标志。 */
#define UART_RX_IDLECFG_1_CHAR     (0U)
#define UART_RX_IDLECFG_8_CHARS    (3U)

/**
 * @brief 每个串口的收发共用一份 RTD 配置。仅接收的串口将 txDmaComplete 留为 NULL。
 * @note rxMux.Channel 为 DMAMUX 实例内的通道号。修改 CT 接收路由时须同步更新 rxMux。
 */
static const UartHardware s_uartHardware[] =
{
    /*
     * LPUART0 采用 8N1 帧格式（1 个起始位、8 个数据位、无校验、1 个停止位）。
     * 标称波特率为 9600 Bd，按 80 MHz / (641 × 13) 计算，实际波特率约为 9600.384 Bd。
     * 每个字符占 10 个比特时间，单字符时间为 1041.625 µs。
     * 从停止位结束起，RX 线连续空闲 1 个字符时间（1 × 1041.625 µs = 1041.625 µs）后置位 IDLE 标志。
     */
    {
        .base = IP_LPUART_0,
        .config = &Lpuart_Uart_Ip_xHwConfigPB_0,
        .uartInstance = UART_INSTANCE_0,
        .rxMux =
        {
            .Instance = DMA_MUX_INSTANCE_0,
            .Channel = 1U,
            .ConfigValue = DMA_MUX_0_LPUART0_RECEIVE | DMAMUX_CHCFG_ENBL_MASK
        },
        .txDmaComplete = Lpuart_0_Uart_Ip_DmaTxCompleteCallback,
        .idleCfg = UART_RX_IDLECFG_1_CHAR,
        .hasReir = true
    },

    /*
     * LPUART1 采用 8N1 帧格式（1 个起始位、8 个数据位、无校验、1 个停止位）。
     * 标称波特率为 115200 Bd，按 80 MHz / (33 × 21) 计算，实际波特率约为 115440 Bd。
     * 每个字符占 10 个比特时间，单字符时间为 86.625 µs。
     * 从停止位结束起，RX 线连续空闲 8 个字符时间（8 × 86.625 µs = 693 µs）后置位 IDLE 标志。
     */
    {
        .base = IP_LPUART_1,
        .config = &Lpuart_Uart_Ip_xHwConfigPB_1,
        .uartInstance = UART_INSTANCE_1,
        .rxMux =
        {
            .Instance = DMA_MUX_INSTANCE_0,
            .Channel = 0U,
            .ConfigValue = DMA_MUX_0_LPUART1_RECEIVE | DMAMUX_CHCFG_ENBL_MASK
        },
        .txDmaComplete = Lpuart_1_Uart_Ip_DmaTxCompleteCallback,
        .idleCfg = UART_RX_IDLECFG_8_CHARS,
        .hasReir = true
    },

    /*
     * LPUART2 采用 8N1 帧格式（1 个起始位、8 个数据位、无校验、1 个停止位）。
     * 标称波特率为 115200 Bd，按 40 MHz / (12 × 29) 计算，实际波特率约为 114942.53 Bd。
     * 每个字符占 10 个比特时间，单字符时间为 87 µs。
     * 从停止位结束起，RX 线连续空闲 8 个字符时间（8 × 87 µs = 696 µs）后置位 IDLE 标志。
     */
    {
        .base = IP_LPUART_2,
        .config = &Lpuart_Uart_Ip_xHwConfigPB_2,
        .uartInstance = UART_INSTANCE_2,
        .rxMux =
        {
            .Instance = DMA_MUX_INSTANCE_1,
            .Channel = 1U,
            .ConfigValue = DMA_MUX_1_LPUART2_RECEIVE | DMAMUX_CHCFG_ENBL_MASK
        },
        .txDmaComplete = Lpuart_2_Uart_Ip_DmaTxCompleteCallback,
        .idleCfg = UART_RX_IDLECFG_8_CHARS,
        .hasReir = false
    },

    /*
     * LPUART3 采用 8E2 帧格式（1 个起始位、8 个数据位、1 个偶校验位、2 个停止位）。
     * 标称波特率为 100000 Bd，按 40 MHz / (25 × 16) 计算，实际波特率为 100000 Bd。
     * 每个字符占 12 个比特时间，单字符时间为 120 µs。
     * 从停止位结束起，RX 线连续空闲 8 个字符时间（8 × 120 µs = 960 µs）后置位 IDLE 标志。
     */
    {
        .base = IP_LPUART_3,
        .config = &Lpuart_Uart_Ip_xHwConfigPB_3,
        .uartInstance = UART_INSTANCE_3,
        .rxMux =
        {
            .Instance = DMA_MUX_INSTANCE_1,
            .Channel = 0U,
            .ConfigValue = DMA_MUX_1_LPUART3_RECEIVE | DMAMUX_CHCFG_ENBL_MASK
        },
        .txDmaComplete = Lpuart_3_Uart_Ip_DmaTxCompleteCallback,
        .idleCfg = UART_RX_IDLECFG_8_CHARS,
        .hasReir = false,
        .rxInverted = (0 != CONFIG_UART3_RX_INVERTED)
    },
};

/**
 * @brief 初始化板级硬件表中的所有 UART，配置各路接收极性和空闲检测阈值。本函数不启动收发。
 * @pre 时钟、引脚、中断、DMA 和 DMAMUX 已就绪。系统启动时，在注册收发对象前调用一次。
 */
void Uart_InitHardware(void)
{
    size_t index;

    for (index = 0U; index < ARRAY_SIZE(s_uartHardware); ++index)
    {
        const UartHardware *hardware = &s_uartHardware[index];  //串口对象
        LPUART_Type *base = hardware->base;                     //串口寄存器基地址

        Lpuart_Uart_Ip_Init(hardware->uartInstance, hardware->config);  //RTD 初始化 UART 硬件寄存器，配置波特率、帧格式、DMA 等

        /* 自定义的RX 反相和 IDLE 阈值必须放在 RTD 初始化之后，否则可能被初始化过程覆盖 */
        //是否配置 RX 反相,该位如果串口对象UartHardware配置了 RX 反相，则在 STAT 寄存器中设置 RXINV 位，反相接收电平
        if (hardware->rxInverted)   
        {
            /* STAT 中写 1 清除的标志位须写 0，防止设置 RXINV 时误清挂起的事件。 */
            base->STAT = (base->STAT & ~LPUART_FEATURE_STAT_REG_FLAGS_MASK) |
                         LPUART_STAT_RXINV_MASK;
        }
        //本BSP写法上主动将支持 IDTIME 的实例全部清零，从而统一四路串口的空闲检测配置方式
        //本串口实例是否支持 REIR 寄存器，如果支持，则清零 REIR[IDTIME]，使 CTRL[IDLECFG] 生效
        if (hardware->hasReir)
        {
            base->REIR &= ~LPUART_REIR_IDTIME_MASK;
        }
        base->CTRL = (base->CTRL & ~LPUART_CTRL_IDLECFG_MASK) |
                     LPUART_CTRL_IDLECFG(hardware->idleCfg);    //设置 IDLECFG 空闲检测阈值
    }
}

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
const UartHardware *UartHw_Find(uint8_t uartInstance)
{
    size_t index;

    for (index = 0U; index < ARRAY_SIZE(s_uartHardware); ++index)
    {
        if (s_uartHardware[index].uartInstance == uartInstance)
        {
            return &s_uartHardware[index];
        }
    }
    return NULL;
}

/** @file lan8651_protocol.c  LAN8651 的 OPEN Alliance TC6 协议适配。 */
#include "lan8651_protocol.h"

#include "FreeRTOS.h"
#include "task.h"
#include "gpio_channels.h"
#include "spi_channels.h"
#include "oa_tc6_port.h"
#include "tc6-conf.h"

enum { SPI_TIMEOUT_MS = 20, PHY_BMSR = 0xFF01, BMSR_LINK = 0x0004, PLCA_SYNC = 0x8000 };

_Static_assert(TC6_CHUNKS_XACT * TC6_CHUNK_BUF_SIZE <= SPI_TRANSFER_CAPACITY,
               "A TC6 transaction must fit in a single SPI transfer");
_Static_assert(LAN8651_MAX_FRAME_SIZE == OA_TC6_MAX_FRAME_SIZE, "TC6 frame size mismatch");

static int Transfer(uint8_t *tx, uint8_t *rx, uint16_t length)
{
    size_t count = 0U;
    const Spi_Status status = Spi_Transfer(APP_SPI_LAN8651, tx, rx, length,
                                          pdMS_TO_TICKS(SPI_TIMEOUT_MS), &count);
    return ((status == SPI_OK) && (count == length)) ? 0 : -1;
}

static void DelayMs(uint32_t ms)
{
    const TickType_t ticks = pdMS_TO_TICKS(ms);
    if (ms != 0U) { vTaskDelay((ticks != 0U) ? ticks : 1U); }
}

static bool IrqLevel(void)
{
    /* TC6 接收原始电平。未能采样时按非有效处理，避免伪造持续低电平。 */
    bool high = true;
    (void)Gpio_Read(APP_GPIO_LAN8651_IRQ, &high);
    return high;
}

static const oa_tc6_spi_ops_t s_bus = {
    .spi_xfer = Transfer,
    .delay_ms = DelayMs,
    .irq_level = IrqLevel
};

bool Lan8651_Init(const uint8_t mac[6], uint32_t *deviceId)
{
    static bool pinsReady;
    if ((mac == NULL) || (deviceId == NULL) || (oa_tc6_port_init(&s_bus) != 0)) { return false; }
    /* 先创建中断信号量。恢复通信时复用同一个 GPIO 回调和 TC6 实例。 */
    if (!pinsReady)
    {
        if (Gpio_InitHardware(APP_GPIO_LAN8651_RST, NULL) != GPIO_OK) { return false; }
        if (Gpio_InitHardware(APP_GPIO_LAN8651_IRQ, oa_tc6_irq_notify) != GPIO_OK)
        {
            (void)Gpio_DeinitHardware(APP_GPIO_LAN8651_RST);
            return false;
        }
        pinsReady = true;
    }
    /* RST 低有效，复位时序属于 LAN8651。 */
    if (Gpio_Write(APP_GPIO_LAN8651_RST, false) != GPIO_OK) { return false; }
    DelayMs(10U);
    if (Gpio_Write(APP_GPIO_LAN8651_RST, true) != GPIO_OK) { return false; }
    DelayMs(100U);
    if (oa_tc6_regs_init(mac, LAN8651_PLCA_ENABLE, LAN8651_PLCA_NODE_ID,
                         LAN8651_PLCA_NODE_COUNT) != 0)
    {
        return false;
    }

    /* libtc6 检查 PHY 型号和修订号。再跨三个片选周期验证寄存器读回。 */
    uint32_t id = 0U;
    for (unsigned i = 0U; i < 3U; ++i)
    {
        uint32_t value;
        if (!Lan8651_ReadReg(LAN8651_MMS_MISC, LAN8651_DEVID, &value) ||
            (value == 0U) || (value == UINT32_MAX) || ((i != 0U) && (value != id)))
        {
            return false;
        }
        id = value;
    }
    *deviceId = id;
    return true;
}

void Lan8651_SetNetif(struct netif *netif)
{
    oa_tc6_set_netif(netif);
}

bool Lan8651_Transmit(const struct pbuf *frame)
{
    return oa_tc6_transmit(frame) == 0;
}

void Lan8651_Service(uint32_t timeoutMs)
{
    (void)oa_tc6_wait_event(timeoutMs);
}

bool Lan8651_LinkUp(void)
{
    uint32_t value;
    (void)oa_tc6_read_reg(PHY_BMSR, &value); /* 链路状态锁存低，第二次读取当前值。 */
    return (oa_tc6_read_reg(PHY_BMSR, &value) == 0) && ((value & BMSR_LINK) != 0U);
}

bool Lan8651_PlcaSynced(void)
{
    uint32_t value;
    return Lan8651_ReadReg(LAN8651_MMS_PHY_VENDOR, LAN8651_PLCA_STATUS, &value) &&
           ((value & PLCA_SYNC) != 0U);
}

void Lan8651_GetStats(uint32_t *txFrames, uint32_t *rxFrames, uint32_t *rxErrors, uint32_t *rxDrops)
{
    oa_tc6_get_stats(txFrames, rxFrames, rxErrors, rxDrops);
}

bool Lan8651_ReadReg(uint8_t mms, uint16_t addr, uint32_t *value)
{
    return (value != NULL) && (oa_tc6_read_reg(((uint32_t)mms << 16) | addr, value) == 0);
}

bool Lan8651_WriteReg(uint8_t mms, uint16_t addr, uint32_t value)
{
    return oa_tc6_write_reg(((uint32_t)mms << 16) | addr, value) == 0;
}

bool Lan8651_SetPlca(bool enable, uint8_t nodeId, uint8_t nodeCount)
{
    return oa_tc6_set_plca(enable, nodeId, nodeCount);
}

bool Lan8651_SetMac(const uint8_t mac[6])
{
    if (mac == NULL) { return false; }
    /* 第一组地址按退避要求旋转，第二组按正常顺序用于接收过滤。 */
    const uint32_t sab1 = mac[2] | (mac[3] << 8) | (mac[4] << 16) | ((uint32_t)mac[5] << 24);
    const uint32_t sat1 = mac[0] | (mac[1] << 8);
    const uint32_t sab2 = mac[0] | (mac[1] << 8) | (mac[2] << 16) | ((uint32_t)mac[3] << 24);
    const uint32_t sat2 = mac[4] | (mac[5] << 8);
    return Lan8651_WriteReg(1U, 0x22U, sab1) && Lan8651_WriteReg(1U, 0x23U, sat1) &&
           Lan8651_WriteReg(1U, 0x24U, sab2) && Lan8651_WriteReg(1U, 0x25U, sat2);
}

/** @file lan8651_protocol.h  LAN8651 寄存器、PLCA 和 TC6 以太网帧接口。 */
#ifndef APP_LAN8651_PROTOCOL_H
#define APP_LAN8651_PROTOCOL_H

#include <stdbool.h>
#include <stdint.h>

struct netif;
struct pbuf;

#define LAN8651_MAC_ADDR        {0x02, 0x00, 0x00, 0x00, 0x00, 0x01}
#define LAN8651_PLCA_ENABLE     0U  /* 默认 CSMA/CD，与对端保持一致。 */
#define LAN8651_PLCA_NODE_ID    1U
#define LAN8651_PLCA_NODE_COUNT 8U
#define LAN8651_MAX_FRAME_SIZE  1536U /* 不含 FCS */

#define LAN8651_MMS_PHY_VENDOR  0x04U
#define LAN8651_MMS_MISC        0x0AU
#define LAN8651_PLCA_CTRL0      0xCA01U
#define LAN8651_PLCA_CTRL1      0xCA02U
#define LAN8651_PLCA_STATUS     0xCA03U
#define LAN8651_DEVID           0x0094U

/** 在网络任务中初始化或恢复器件。调用前停止 lwIP 发送，SPI 已绑定。 */
bool Lan8651_Init(const uint8_t mac[6], uint32_t *deviceId);
/** 绑定已注册的 lwIP 接口。传入 NULL 停止投递并释放未完成帧。 */
void Lan8651_SetNetif(struct netif *netif);
/** 由 tcpip 线程串行发送。pbuf 始终由调用方持有。 */
bool Lan8651_Transmit(const struct pbuf *frame);
/** 等待中断并处理 TC6 队列和定时器，超时也要检查 IRQ 的实际电平。 */
void Lan8651_Service(uint32_t timeoutMs);
bool Lan8651_LinkUp(void);
bool Lan8651_PlcaSynced(void);
void Lan8651_GetStats(uint32_t *txFrames, uint32_t *rxFrames, uint32_t *rxErrors, uint32_t *rxDrops);
bool Lan8651_ReadReg(uint8_t mms, uint16_t addr, uint32_t *value);
bool Lan8651_WriteReg(uint8_t mms, uint16_t addr, uint32_t value);
bool Lan8651_SetPlca(bool enable, uint8_t nodeId, uint8_t nodeCount);
/** 调用方须在停用网络接口时同步更新 lwIP 的 MAC。 */
bool Lan8651_SetMac(const uint8_t mac[6]);

#endif /* APP_LAN8651_PROTOCOL_H */

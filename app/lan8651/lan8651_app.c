/** @file lan8651_app.c  LAN8651 网络任务、lwIP 网卡和 UDP 回显。 */
#include "lan8651_app.h"

#include <stdio.h>
#include <string.h>
#include "task.h"
#include "lwip/etharp.h"
#include "lwip/netif.h"
#include "lwip/pbuf.h"
#include "lwip/tcpip.h"
#include "lwip/udp.h"
#include "lan8651_cli.h"
#include "lan8651_protocol.h"
#include "spi_channels.h"
#include "uart_channels.h"

enum
{
    NETWORK_PRIORITY = 3,
    NETWORK_STACK_WORDS = 1280,
    CLI_STACK_WORDS = 1024,
    UDP_ECHO_PORT = 5000,
    RETRY_MS = 1000,
    STATUS_MS = 1000
};

static const uint8_t s_mac[6] = LAN8651_MAC_ADDR;
static Lan8651Status s_status = { .ip = {192, 168, 1, 100} };
static struct netif s_netif;

void Lan8651App_GetStatus(Lan8651Status *out)
{
    if (out == NULL) { return; }
    taskENTER_CRITICAL();
    *out = s_status;
    taskEXIT_CRITICAL();
    Lan8651_GetStats(&out->txFrames, &out->rxFrames, &out->rxErrors, &out->rxDrops);
}

static void PublishStatus(bool ready, uint32_t id)
{
    const bool link = ready && Lan8651_LinkUp();
    const bool plca = ready && Lan8651_PlcaSynced();
    taskENTER_CRITICAL();
    s_status.deviceId = id;
    s_status.ready = ready;
    s_status.linkUp = link;
    s_status.plcaSynced = plca;
    taskEXIT_CRITICAL();
}

static void Report(const char *message)
{
    (void)UartTx_Submit(APP_UART_HOST, (const uint8_t *)message, strlen(message), 0U);
}

/* 以下网卡和 UDP 回调仅在 tcpip 线程执行。SPI 服务只向该线程非阻塞投递。 */
static err_t LinkOutput(struct netif *netif, struct pbuf *frame)
{
    if (!netif_is_link_up(netif)) { return ERR_IF; }
    return Lan8651_Transmit(frame) ? ERR_OK : ERR_IF;
}

static err_t ConfigureNetif(struct netif *netif)
{
    netif->name[0] = 't';
    netif->name[1] = '1';
    netif->output = etharp_output;
    netif->linkoutput = LinkOutput;
    netif->mtu = 1500U;
    netif->flags = NETIF_FLAG_BROADCAST | NETIF_FLAG_ETHARP | NETIF_FLAG_ETHERNET;
    netif->hwaddr_len = sizeof(s_mac);
    memcpy(netif->hwaddr, s_mac, sizeof(s_mac));
    return ERR_OK;
}

static void Echo(void *arg, struct udp_pcb *pcb, struct pbuf *packet,
                 const ip_addr_t *address, u16_t port)
{
    (void)arg;
    /* 回包可能复用原 IP 头的空间，先保存对端地址。 */
    const ip_addr_t peer = *address;
    (void)udp_sendto(pcb, packet, &peer, port);
    pbuf_free(packet);
}

static void StartInterface(void *arg)
{
    bool *started = arg;
    static bool registered;
    if (!registered)
    {
        ip4_addr_t ip, mask, gateway;
        IP4_ADDR(&ip, s_status.ip[0], s_status.ip[1], s_status.ip[2], s_status.ip[3]);
        IP4_ADDR(&mask, 255, 255, 255, 0);
        IP4_ADDR(&gateway, 192, 168, 1, 1);

        struct udp_pcb *echo = udp_new();
        if (echo == NULL) { return; }
        if ((udp_bind(echo, IP4_ADDR_ANY, UDP_ECHO_PORT) != ERR_OK) ||
            (netif_add(&s_netif, &ip, &mask, &gateway, NULL, ConfigureNetif, tcpip_input) == NULL))
        {
            udp_remove(echo);
            return;
        }
        udp_recv(echo, Echo, NULL);
        netif_set_default(&s_netif);
        registered = true;
    }

    /* 先允许接收，再激活网卡。置位链路时 lwIP 可能立即发送 ARP。 */
    Lan8651_SetNetif(&s_netif);
    netif_set_up(&s_netif);
    netif_set_link_up(&s_netif);
    *started = true;
}

static void StopInterface(void *arg)
{
    (void)arg;
    /* 在同一 tcpip 线程中等待前一笔 linkoutput 结束后再解除绑定。 */
    netif_set_link_down(&s_netif);
    Lan8651_SetNetif(NULL);
}

static void NetworkTask(void *argument)
{
    (void)argument;
    bool stackStarted = false;
    bool cliStarted = false;
    for (;;)
    {
        uint32_t id;
        if (!Lan8651_Init(s_mac, &id))
        {
            Report("[LAN8651] GPIO, TC6 or DEVID check failed, retry in 1s\r\n");
            vTaskDelay(pdMS_TO_TICKS(RETRY_MS));
            continue;
        }

        if (!stackStarted)
        {
            tcpip_init(NULL, NULL);
            stackStarted = true;
        }
        bool started = false;
        while ((tcpip_callback_wait(StartInterface, &started) != ERR_OK) || !started)
        {
            Report("[LAN8651] netif or UDP init failed, retry in 1s\r\n");
            vTaskDelay(pdMS_TO_TICKS(RETRY_MS));
        }
        PublishStatus(true, id);
        char message[112];
        (void)snprintf(message, sizeof(message),
                       "[LAN8651] DEVID=0x%08lX lwIP %u.%u.%u.%u UDP %u\r\n",
                       (unsigned long)id, (unsigned)s_status.ip[0], (unsigned)s_status.ip[1],
                       (unsigned)s_status.ip[2], (unsigned)s_status.ip[3], (unsigned)UDP_ECHO_PORT);
        Report(message);

        unsigned failures = 0U;
        TickType_t lastCheck = xTaskGetTickCount();
        TickType_t lastCliAttempt = lastCheck - pdMS_TO_TICKS(RETRY_MS);
        for (;;)
        {
            if (!cliStarted && ((xTaskGetTickCount() - lastCliAttempt) >= pdMS_TO_TICKS(RETRY_MS)))
            {
                lastCliAttempt = xTaskGetTickCount();
                cliStarted = xTaskCreate(Lan8651Cli_Task, "LanCli", CLI_STACK_WORDS, NULL,
                                         NETWORK_PRIORITY, NULL) == pdPASS;
                if (!cliStarted) { Report("[LAN8651] TCP task creation failed, retry in 1s\r\n"); }
            }
            /* IRQ 唤醒，丢失边沿时 1 ms 轮询。接收帧由 TC6 回调直接投递。 */
            Lan8651_Service(1U);
            const TickType_t now = xTaskGetTickCount();
            if ((now - lastCheck) < pdMS_TO_TICKS(STATUS_MS)) { continue; }
            lastCheck = now;

            uint32_t current;
            if (!Lan8651_ReadReg(LAN8651_MMS_MISC, LAN8651_DEVID, &current) || (current != id))
            {
                if (++failures >= 3U) { break; }
                continue;
            }
            failures = 0U;
            PublishStatus(true, id);
        }

        PublishStatus(false, 0U);
        while (tcpip_callback_wait(StopInterface, NULL) != ERR_OK)
        {
            vTaskDelay(pdMS_TO_TICKS(RETRY_MS));
        }
        Report("[LAN8651] communication lost, resetting MAC-PHY\r\n");
    }
}

BaseType_t Lan8651App_Init(void)
{
    if (Spi_InitHardware(APP_SPI_LAN8651) != SPI_OK) { return pdFAIL; }
    return xTaskCreate(NetworkTask, "Lan8651", NETWORK_STACK_WORDS, NULL,
                       NETWORK_PRIORITY, NULL);
}

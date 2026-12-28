/** @file lan8651_cli.c  TCP 23 只读诊断及文本回显。 */
#include "lan8651_cli.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "FreeRTOS.h"
#include "task.h"
#include "lwip/api.h"
#include "lwip/stats.h"
#include "lan8651_app.h"

#define CLI_PROMPT "lan8651> "

enum
{
    RETRY_MS = 100,
    SEND_TIMEOUT_MS = 2000,
    IDLE_TIMEOUT_MS = 120000,
    TELNET_SE = 240,
    TELNET_EC = 247,
    TELNET_SB = 250,
    TELNET_WILL = 251,
    TELNET_DONT = 254,
    TELNET_IAC = 255
};

typedef enum
{
    DATA_BYTE,
    IAC_COMMAND,
    OPTION_BYTE,
    SUBNEGOTIATION,
    SUBNEGOTIATION_IAC
} TelnetState;

typedef struct
{
    char line[128];
    size_t length;
    TelnetState telnet;
    bool afterCr;
    bool discard;
} CliInput;

/* 本板没有开启 LWIP_SO_SNDTIMEO。对端停止读取时限制单次回复的等待时间。 */
static bool Send(struct netconn *conn, const char *text)
{
    const TickType_t start = xTaskGetTickCount();
    size_t left = strlen(text);
    while (left != 0U)
    {
        size_t sent = 0U;
        const err_t err = netconn_write_partly(conn, text, left,
                                               NETCONN_COPY | NETCONN_DONTBLOCK, &sent);
        if (err == ERR_OK)
        {
            text += sent;
            left -= sent;
            if (left == 0U) { return true; }
        }
        else if ((err != ERR_WOULDBLOCK) && (err != ERR_MEM))
        {
            return false;
        }
        if ((xTaskGetTickCount() - start) >= pdMS_TO_TICKS(SEND_TIMEOUT_MS)) { return false; }
        vTaskDelay(pdMS_TO_TICKS(10U));
    }
    return true;
}

static bool SendStatus(struct netconn *conn)
{
    Lan8651Status status = {0};
    Lan8651App_GetStatus(&status);

    /* 单核 FreeRTOS 下只在复制计数时阻止 tcpip 任务切换。 */
    taskENTER_CRITICAL();
    const struct stats_proto tcp = lwip_stats.tcp;
    const unsigned long arpTx = lwip_stats.etharp.xmit;
    const unsigned long icmpTx = lwip_stats.icmp.xmit;
    const unsigned long udpTx = lwip_stats.udp.xmit;
    const unsigned long linkDrop = lwip_stats.link.drop;
    const struct stats_mem pool = *lwip_stats.memp[MEMP_PBUF_POOL];
    taskEXIT_CRITICAL();

    char reply[384];
    const int n = snprintf(reply, sizeof(reply),
                           "\r\nip=%u.%u.%u.%u DEVID=0x%08lX ready=%u link=%u plca=%u\r\n"
                           "eth rx=%lu tx=%lu rx_errors=%lu rx_drops=%lu\r\n"
                           "pbuf used=%lu/%lu peak=%lu alloc_fail=%lu\r\n"
                           "lwip arp_tx=%lu icmp_tx=%lu udp_tx=%lu link_drop=%lu\r\n"
                           "tcp rx=%lu tx=%lu drop=%lu chkerr=%lu lenerr=%lu\r\n" CLI_PROMPT,
                           (unsigned)status.ip[0], (unsigned)status.ip[1],
                           (unsigned)status.ip[2], (unsigned)status.ip[3],
                           (unsigned long)status.deviceId, (unsigned)status.ready,
                           (unsigned)status.linkUp, (unsigned)status.plcaSynced,
                           (unsigned long)status.rxFrames, (unsigned long)status.txFrames,
                           (unsigned long)status.rxErrors, (unsigned long)status.rxDrops,
                           (unsigned long)pool.used, (unsigned long)pool.avail,
                           (unsigned long)pool.max, (unsigned long)pool.err,
                           arpTx, icmpTx, udpTx, linkDrop, (unsigned long)tcp.recv,
                           (unsigned long)tcp.xmit, (unsigned long)tcp.drop,
                           (unsigned long)tcp.chkerr, (unsigned long)tcp.lenerr);
    return (n > 0) && ((size_t)n < sizeof(reply)) && Send(conn, reply);
}

/* 仅 echo 可带参数。命令必须完整匹配，不把输入转发给板级命令行。 */
static bool Execute(struct netconn *conn, char *line)
{
    while (*line == ' ') { ++line; }
    if (*line == '\0') { return Send(conn, "\r\n" CLI_PROMPT); }
    if ((strncmp(line, "echo", 4U) == 0) && ((line[4] == '\0') || (line[4] == ' ')))
    {
        const char *text = line + 4;
        if (*text == ' ') { ++text; }
        char reply[144];
        const int n = snprintf(reply, sizeof(reply), "\r\n%s\r\n" CLI_PROMPT, text);
        return (n > 0) && ((size_t)n < sizeof(reply)) && Send(conn, reply);
    }
    size_t length = strlen(line);
    while ((length > 0U) && (line[length - 1U] == ' ')) { line[--length] = '\0'; }
    if (strcmp(line, "net") == 0) { return SendStatus(conn); }
    if (strcmp(line, "help") == 0)
    {
        return Send(conn, "\r\nnet  echo [text]  help  exit  quit\r\n" CLI_PROMPT);
    }
    if ((strcmp(line, "exit") == 0) || (strcmp(line, "quit") == 0))
    {
        (void)Send(conn, "\r\nBye\r\n");
        return false;
    }
    return Send(conn, "\r\nCommand not allowed\r\n" CLI_PROMPT);
}

/* 协商、子协商和 CR LF / CR NUL 可能跨越多个 TCP 分段。 */
static bool InputByte(struct netconn *conn, CliInput *input, uint8_t c)
{
    switch (input->telnet)
    {
        case IAC_COMMAND:
            input->telnet = DATA_BYTE;
            if (c == TELNET_EC) { c = '\b'; break; }
            if ((c >= TELNET_WILL) && (c <= TELNET_DONT)) { input->telnet = OPTION_BYTE; }
            else if (c == TELNET_SB) { input->telnet = SUBNEGOTIATION; }
            else if (c == TELNET_IAC) { input->discard = true; }
            return true;
        case OPTION_BYTE:
            input->telnet = DATA_BYTE;
            return true;
        case SUBNEGOTIATION:
            if (c == TELNET_IAC) { input->telnet = SUBNEGOTIATION_IAC; }
            return true;
        case SUBNEGOTIATION_IAC:
            input->telnet = (c == TELNET_SE) ? DATA_BYTE : SUBNEGOTIATION;
            return true;
        case DATA_BYTE:
            if (c == TELNET_IAC) { input->telnet = IAC_COMMAND; return true; }
            break;
    }
    if (input->afterCr)
    {
        input->afterCr = false;
        if ((c == '\n') || (c == '\0')) { return true; }
    }
    if ((c == '\r') || (c == '\n'))
    {
        input->afterCr = (c == '\r');
        input->line[input->length] = '\0';
        input->length = 0U;
        if (input->discard)
        {
            input->discard = false;
            return Send(conn, "\r\nInvalid or overlong line\r\n" CLI_PROMPT);
        }
        return Execute(conn, input->line);
    }
    /* 超长或含控制字符时丢弃整行，不能把截断后的前缀当作命令。 */
    if (input->discard) { return true; }
    if ((c == '\b') || (c == 0x7FU))
    {
        if (input->length > 0U) { --input->length; }
        return true;
    }
    if (c == '\t') { c = ' '; }
    if ((c < 0x20U) || (input->length >= sizeof(input->line) - 1U))
    {
        input->discard = true;
        return true;
    }
    input->line[input->length++] = (char)c;
    return true;
}

static void Session(struct netconn *conn)
{
    CliInput input = {0};
    netconn_set_recvtimeout(conn, IDLE_TIMEOUT_MS);
    bool active = Send(conn, "\r\nLAN8651 diagnostics (help)\r\n" CLI_PROMPT);
    while (active)
    {
        struct netbuf *buf = NULL;
        const err_t err = netconn_recv(conn, &buf);
        if ((err != ERR_OK) || (buf == NULL)) { break; }
        do
        {
            void *data;
            u16_t length;
            if (netbuf_data(buf, &data, &length) != ERR_OK)
            {
                active = false;
                break;
            }
            const uint8_t *bytes = data;
            for (u16_t i = 0U; active && (i < length); ++i)
            {
                active = InputByte(conn, &input, bytes[i]);
            }
        } while (active && (netbuf_next(buf) >= 0));
        netbuf_delete(buf);
    }
}

/* netconn_delete 负责关闭和释放。失败时 lwIP 仍保留对象，等待后重试。 */
static void Release(struct netconn *conn)
{
    while (netconn_delete(conn) != ERR_OK) { vTaskDelay(pdMS_TO_TICKS(RETRY_MS)); }
}

void Lan8651Cli_Task(void *argument)
{
    (void)argument;
    for (;;)
    {
        struct netconn *listener = netconn_new(NETCONN_TCP);
        if (listener != NULL)
        {
            if ((netconn_bind(listener, IP4_ADDR_ANY, LAN8651_CLI_PORT) == ERR_OK) &&
                (netconn_listen(listener) == ERR_OK))
            {
                for (;;)
                {
                    struct netconn *conn = NULL;
                    if ((netconn_accept(listener, &conn) != ERR_OK) || (conn == NULL)) { break; }
                    Session(conn);
                    Release(conn);
                    vTaskDelay(pdMS_TO_TICKS(RETRY_MS));
                }
            }
            Release(listener);
        }
        vTaskDelay(pdMS_TO_TICKS(RETRY_MS));
    }
}

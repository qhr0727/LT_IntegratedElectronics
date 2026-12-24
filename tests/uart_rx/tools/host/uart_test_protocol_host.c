/** @file uart_test_protocol_host.c
 *  @brief PC 测试入口：重放时间戳及分块数据，执行实际板端协议源码。
 *  @note 输入格式由 test_uart_rx_suite.py 生成；不包含 UART/RTOS 模拟结果。
 */
#include "uart_test_protocol.h"

#include <stdio.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

/** @brief 读取测试文件中的小端 uint32_t，避免依赖主机字节序或结构体布局。 */
static int ReadWord(FILE *input, uint32_t *value)
{
    uint8_t bytes[4];

    if (fread(bytes, 1U, sizeof(bytes), input) != sizeof(bytes))
    {
        return 0;
    }
    *value = (uint32_t)bytes[0U] | ((uint32_t)bytes[1U] << 8U) |
             ((uint32_t)bytes[2U] << 16U) | ((uint32_t)bytes[3U] << 24U);
    return 1;
}

/** @brief 分段读取一条输入记录，保持内存占用不随测试数据长度增长。 */
static int FeedRecord(FILE *input, UartTestProtocol *test, uint32_t now)
{
    uint8_t buffer[4096];
    uint32_t remaining;

    if (!ReadWord(input, &remaining))
    {
        return 0;
    }
    while (remaining > 0U)
    {
        uint32_t count = remaining < sizeof(buffer) ? remaining : (uint32_t)sizeof(buffer);

        if (fread(buffer, 1U, count, input) != count)
        {
            return 0;
        }
        UartTestProtocol_Feed(test, buffer, count, now);
        remaining -= count;
    }
    return 1;
}

int main(int argc, char **argv)
{
    FILE *input;
    int kind;
    UartTestProtocol test;

    if ((argc != 2) || ((input = fopen(argv[1], "rb")) == NULL))
    {
        return 2;
    }
    UartTestProtocol_Init(&test);
#ifdef _WIN32
    /* 与 UART 输出一致，禁止 Windows 文本模式把 CRLF 再转换为 CRCRLF。 */
    (void)_setmode(_fileno(stdout), _O_BINARY);
#endif
    while ((kind = fgetc(input)) != EOF)
    {
        uint32_t now;
        const char *reply;

        if (!ReadWord(input, &now))
        {
            (void)fclose(input);
            return 3;
        }
        if (kind == 'F')
        {
            if (!FeedRecord(input, &test, now))
            {
                (void)fclose(input);
                return 4;
            }
        }
        else if (kind == 'P')
        {
            reply = UartTestProtocol_Poll(&test, now);
            if (reply != NULL)
            {
                (void)fputs(reply, stdout);
            }
        }
        else
        {
            (void)fclose(input);
            return 5;
        }
    }
    (void)fclose(input);
    return 0;
}

/** @file lan8651_spi_test.c  用 LAN8651 的 TC6 初始化及连续读 ID 验证 SPI。 */
#include "lan8651_spi_test.h"

#include <stdio.h>
#include "task.h"
#include "spi_channels.h"
#include "uart_channels.h"
#include "devices.h"
#include "lan8651/lan8651.h"

enum { TEST_STACK_WORDS = 1024, ID_READS = 3 };
static StaticTask_t s_task;
static StackType_t s_stack[TEST_STACK_WORDS];

static void Report(const char *result, uint32_t id)
{
    char text[96];
    const int n = snprintf(text, sizeof(text), "[SPI] LAN8651 %s DEVID=0x%08lX\r\n",
                           result, (unsigned long)id);
    if ((n > 0) && ((size_t)n < sizeof(text)))
    {
        (void)UartTx_Submit(APP_UART_HOST, (const uint8_t *)text, (size_t)n, pdMS_TO_TICKS(20U));
    }
}

static void Verify(void *argument)
{
    (void)argument;
    uint32_t id = 0U;
    const char *result = "TC6 init failed";
    /* TC6 checks the LAN865x PHY identifier during initialization. The
     * additional reads exercise separate CS cycles without a link partner. */
    if (t1s_init(devices_net(), devices_net_config()) == 0)
    {
        result = "passed";
        for (unsigned i = 0U; i < ID_READS; ++i)
        {
            uint32_t value = 0U;
            if (lan8651_read_reg(LAN8651_MMS_MISC, MISC_DEVID_REG, &value) != 0)
            {
                result = "ID read failed";
                break;
            }
            if ((value == 0U) || (value == UINT32_MAX) || ((i != 0U) && (value != id)))
            {
                result = "invalid or unstable ID";
                id = value;
                break;
            }
            id = value;
        }
    }
    Report(result, id);
    vTaskDelete(NULL);
}

BaseType_t Lan8651SpiTest_Init(void)
{
    if (Spi_InitHardware(APP_SPI_LAN8651) != SPI_OK) { return pdFAIL; }
    return xTaskCreateStatic(Verify, "LanSpi", TEST_STACK_WORDS, NULL, 2U,
                             s_stack, &s_task) != NULL ? pdPASS : pdFAIL;
}

/** @file probe.c  仅供模拟器通过正式 Drivers 绑定 LAN8651 资源。 */
#include "spi_channels.h"
#include "gpio_channels.h"
#include "task.h"

_Static_assert(APP_SPI_LAN8651 == 0 && APP_GPIO_LAN8651_RST == 0 && APP_GPIO_LAN8651_IRQ == 1,
               "Update the channel IDs in run.py");
static StaticTask_t task;
static StackType_t stack[configMINIMAL_STACK_SIZE];
volatile uint32_t probe_edges;

static void Notify(void)
{
    ++probe_edges;
}

static void Owner(void *arg)
{
    (void)arg; /* 只需真实的任务控制块来持有总线互斥量，模拟器不运行调度器。 */
}

uint32_t probe_init(void)
{
    Spi_Status spi = Spi_InitHardware(APP_SPI_LAN8651);
    if (spi != SPI_OK) { return (uint32_t)spi; }
    if (!xTaskCreateStatic(Owner, "lan", configMINIMAL_STACK_SIZE, NULL, 1U, stack, &task))
    {
        return 10U;
    }
    Gpio_Status pin = Gpio_InitHardware(APP_GPIO_LAN8651_RST, NULL);
    if (pin != GPIO_OK) { return 20U + (uint32_t)pin; }
    pin = Gpio_InitHardware(APP_GPIO_LAN8651_IRQ, Notify);
    return (pin == GPIO_OK) ? 0U : 30U + (uint32_t)pin;
}

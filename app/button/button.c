/** @file button.c  使用 FreeRTOS 软件定时器对 SW1 双向消抖。 */
#include "button.h"
#include "gpio_channels.h"
#include "task.h"
#include "timers.h"

enum { SAMPLE_MS = 5U, DEBOUNCE_MS = 20U };

static StaticTimer_t s_timer;
static uint32_t s_pressCount;

/* 定时器任务独占采样状态。按下和松开均须稳定，长按期间不重复计数。 */
static void SampleButton(TimerHandle_t timer)
{
    static bool candidate;
    static bool pressed;
    static TickType_t changedAt;
    bool high;

    (void)timer;
    if (Gpio_Read(APP_GPIO_USER_SW1, &high) != GPIO_OK)
    {
        candidate = pressed;
        return;
    }

    const TickType_t now = xTaskGetTickCount();
    if (high != candidate)
    {
        candidate = high;
        changedAt = now;
    }
    else if ((candidate != pressed) && ((now - changedAt) >= pdMS_TO_TICKS(DEBOUNCE_MS)))
    {
        pressed = candidate;
        if (pressed)
        {
            taskENTER_CRITICAL();
            ++s_pressCount;
            taskEXIT_CRITICAL();
        }
    }
}

BaseType_t Button_Init(void)
{
    if (Gpio_InitHardware(APP_GPIO_USER_SW1, NULL) != GPIO_OK) { return pdFAIL; }
    const TimerHandle_t timer = xTimerCreateStatic("SW1", pdMS_TO_TICKS(SAMPLE_MS),
                                                   pdTRUE, NULL, SampleButton, &s_timer);
    return (timer != NULL) ? xTimerStart(timer, 0U) : pdFAIL;
}

uint32_t Button_GetPressCount(void)
{
    taskENTER_CRITICAL();
    const uint32_t count = s_pressCount;
    taskEXIT_CRITICAL();
    return count;
}

/* CT 生成的 ICU 配置通过外部声明引用此回调。 */
void Sw1EdgeNotification(void);

/**
 * @brief SW1 外部中断通知回调。
 * @note 在 SIUL2 ICU 中断上下文中调用，当前为空实现，预留按键处理入口。
 */
void Sw1EdgeNotification(void)
{
}

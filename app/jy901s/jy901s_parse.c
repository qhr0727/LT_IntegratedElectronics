/** @file jy901s_parse.c
 *  @brief WIT 字节流解包回调。坏帧不覆盖上一次正确结果。
 */
#include "jy901s_internal.h"

void Jy901s_ResetParser(Jy901sRxContext *rx)
{
    rx->decoder.used = 0U;
    taskENTER_CRITICAL();
    rx->latest.validMask = 0U;
    taskEXIT_CRITICAL();
    (void)xTaskNotifyGive(rx->control);
}

void Jy901s_Parse(void *context, const uint8_t *data, size_t size)
{
    Jy901sRxContext *rx = context;
    bool updated = false;
    /* 只有本任务更新净荷。继承其余帧类型，校验和浮点换算在临界区外完成。 */
    Jy901sData latest = rx->latest;
    uint32_t i;

    for (i = 0U; i < size; ++i)
    {
        if (Jy901s_Decode(&rx->decoder, data[i], &latest))
        {
            TickType_t now = xTaskGetTickCount();
            taskENTER_CRITICAL();
            rx->latest = latest;
            if (latest.lastType == JY901S_TYPE_ANGLE)
            {
                rx->angleAt = now;
                rx->angleExpired = false;
                updated = true;
            }
            else if (latest.lastType == JY901S_TYPE_GYRO)
            {
                rx->gyroAt = now;
                rx->gyroExpired = false;
                updated = true;
            }
            else if (latest.lastType == JY901S_TYPE_REGISTERS)
            {
                rx->replyAt = now;
                updated = true;
            }
            taskEXIT_CRITICAL();
        }
    }
    if (updated)
    {
        (void)xTaskNotifyGive(rx->control);
    }
}

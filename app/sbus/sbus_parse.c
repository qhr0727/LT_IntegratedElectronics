/** @file sbus_parse.c
 *  @brief SBUS 字节流解包回调。只在完整通道帧通过格式检查后发布净荷。
 */
#include "sbus_internal.h"

void Sbus_ResetParser(SbusRxContext *rx)
{
    rx->decoder.used = 0U;
    taskENTER_CRITICAL();
    rx->status = SBUS_WAITING;
    taskEXIT_CRITICAL();
    (void)xTaskNotifyGive(rx->control);
}

void Sbus_Parse(void *context, const uint8_t *data, size_t size)
{
    SbusRxContext *rx = context;
    SbusFrame frame;
    bool updated = false;
    uint32_t i;

    for (i = 0U; i < size; ++i)
    {
        if (Sbus_Decode(&rx->decoder, data[i], &frame))
        {
            TickType_t now = xTaskGetTickCount();
            taskENTER_CRITICAL();
            rx->latest = frame;
            rx->receivedAt = now;
            /* 接收机同时指示丢帧和失控时，优先报告失控。 */
            rx->status = frame.failsafe ? SBUS_FAILSAFE :
                         (frame.frameLost ? SBUS_FRAME_LOST : SBUS_READY);
            taskEXIT_CRITICAL();
            updated = true;
        }
    }
    if (updated)
    {
        (void)xTaskNotifyGive(rx->control);
    }
}

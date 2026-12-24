/**
 * @file can_bench.c
 * @brief CAN0 台架验收。D 读取所有硬件命中帧，A、B 分别按业务字节选择独立副本。
 */
#include "can_bench.h"

#include <stdio.h>
#include <string.h>
#include "can.h"
#include "task.h"

#ifndef CAN_BENCH_LOOPBACK
#define CAN_BENCH_LOOPBACK 0
#endif

#define REQUEST_ID (CAN_EFF_FLAG | 0x01021105U)
#define REPLY_ID   (CAN_EFF_FLAG | 0x0105A102U)
#define TYPE_MASK  (CAN_EFF_FLAG | CAN_RTR_FLAG)
#define COUNT_OF(a) (sizeof(a) / sizeof((a)[0]))

/* 硬件只接收发往 0x05 或广播地址 0xFF 的扩展数据帧。 */
static const Can_Filter s_hardware[] = {
    {CAN_EFF_FLAG | 0x05U, TYPE_MASK | 0xFFU},
    {CAN_EFF_FLAG | 0xFFU, TYPE_MASK | 0xFFU}
};
static const Can_Filter s_filterA[] = {
    {CAN_EFF_FLAG | 0x1000U, TYPE_MASK | 0xFF00U},
    {CAN_EFF_FLAG | 0x1100U, TYPE_MASK | 0xFF00U}
};
static const Can_Filter s_filterB[] = {
    {CAN_EFF_FLAG | 0x2000U, TYPE_MASK | 0xFF00U},
    {CAN_EFF_FLAG | 0x1100U, TYPE_MASK | 0xFF00U}
};
static const Can_Filter s_all[] = {{0U, 0U}};
CAN_SUBSCRIBER_DEFINE(s_a, 64U);
CAN_SUBSCRIBER_DEFINE(s_b, 64U);
CAN_SUBSCRIBER_DEFINE(s_d, 64U);

static StaticTask_t s_control;
static StackType_t s_stack[512U];

typedef struct
{
    uint32_t a, b, d;   /**< 已取出且通过内容检查的副本数。 */
    uint32_t fail;      /**< APP 检查不一致、初始化失败或提交失败次数。 */
    uint32_t peak;      /**< 每次受理应答后采样的最大发送占用，包含在途帧。 */
    bool ready;         /**< 外部模式可接收请求，或内部回环已完成。 */
} BenchStatus;

static BenchStatus s_status;

/** @brief 只比较帧标识、实际长度和有效载荷，不比较填充区。 */
static bool Equal(const Can_Frame *a, const Can_Frame *b)
{
    return (a->can_id == b->can_id) && (a->len == b->len) &&
           (a->len <= CAN_MAX_DLEN) && (memcmp(a->data, b->data, a->len) == 0);
}

/** @brief 分发任务优先级高于本任务。D 取到帧时，A、B 的本轮投递均已完成。 */
static bool CheckCopies(const Can_Frame *frame)
{
    Can_Frame copy;
    const uint32_t group = (frame->can_id >> 8U) & 0xFFU;
    if ((group == 0x10U) || (group == 0x11U))
    {
        if ((Can_Read(&s_a, &copy, 0U) != CAN_OK) || !Equal(frame, &copy)) { return false; }
        ++s_status.a;
    }
    if ((group == 0x20U) || (group == 0x11U))
    {
        if ((Can_Read(&s_b, &copy, 0U) != CAN_OK) || !Equal(frame, &copy)) { return false; }
        ++s_status.b;
    }
    ++s_status.d;
    return true;
}

#if CAN_BENCH_LOOPBACK
#define BENCH_MODE "LOOP"
extern bool CanLoopback_Active(void);

/** @brief 覆盖 0~8 字节、单路和双路订阅、仅 D 接收，以及一帧硬件拒收。 */
static bool Loopback(void)
{
    static const uint32_t ids[] = {0x01021005U, 0x010220FFU, 0x01021105U, 0x010230FFU};
    if (!CanLoopback_Active()) { return false; }
    Can_Frame rx;
    for (uint32_t i = 0U; i < 128U; ++i)
    {
        Can_Frame tx = {.can_id = CAN_EFF_FLAG | ids[i % COUNT_OF(ids)], .len = (uint8_t)(i % 9U)};
        for (uint8_t j = 0U; j < tx.len; ++j) { tx.data[j] = (uint8_t)(i + 17U * j); }
        if ((Can_Write(CAN_INSTANCE_0, &tx, 0U) != CAN_OK) ||
            (Can_Read(&s_d, &rx, pdMS_TO_TICKS(100U)) != CAN_OK) || !Equal(&tx, &rx) ||
            !CheckCopies(&rx)) { return false; }
    }

    const Can_Frame rejected = {.can_id = CAN_EFF_FLAG | 0x01021106U};
    if ((Can_Write(CAN_INSTANCE_0, &rejected, 0U) != CAN_OK) ||
        (Can_Read(&s_d, &rx, pdMS_TO_TICKS(20U)) != CAN_TIMEOUT) ||
        (Can_Read(&s_a, &rx, 0U) != CAN_TIMEOUT) || (Can_Read(&s_b, &rx, 0U) != CAN_TIMEOUT))
    {
        return false;
    }
    Can_Stats stats;
    return (Can_GetStats(CAN_INSTANCE_0, &stats) == CAN_OK) &&
           (stats.txCount == 129U) && (stats.rxCount == 128U) && (stats.txUsed == 0U) &&
           (stats.rxDropCount == 0U) && (stats.rxOverflows == 0U) && (stats.txFailed == 0U) &&
           (stats.errorCount == 0U) && (stats.busOffCount == 0U) &&
           (s_status.a == 64U) && (s_status.b == 64U) && (s_status.d == 128U);
}
#else
#define BENCH_MODE "EXT"

/** @brief 仅响应台架的指定扩展数据帧。前两字节保留序号，后六字节逐字节异或。 */
static bool Respond(Can_Frame *frame)
{
    if ((frame->can_id != REQUEST_ID) || (frame->len != 8U)) { return true; }
    frame->can_id = REPLY_ID;
    for (size_t i = 2U; i < frame->len; ++i) { frame->data[i] ^= 0xA5U; }
    if (Can_Write(CAN_INSTANCE_0, frame, 0U) != CAN_OK) { return false; }
    Can_Stats stats;
    if (Can_GetStats(CAN_INSTANCE_0, &stats) != CAN_OK) { return false; }
    if (stats.txUsed > s_status.peak) { s_status.peak = stats.txUsed; }
    return true;
}
#endif

/** @brief 只通过 Drivers 访问 CAN。发生核对错误时停止应答，保留 UART 故障统计。 */
static void BenchTask(void *arg)
{
    (void)arg;
#if CAN_BENCH_LOOPBACK
    s_status.ready = Loopback();
#else
    s_status.ready = (Can_SetFilters(&s_d, s_all, COUNT_OF(s_all)) == CAN_OK);
    while (s_status.ready)
    {
        Can_Frame frame;
        const Can_Status result = Can_Read(&s_d, &frame, portMAX_DELAY);
        s_status.ready = (result == CAN_OK) && CheckCopies(&frame) && Respond(&frame);
    }
#endif
    if (!s_status.ready) { ++s_status.fail; }
    for (;;) { vTaskSuspend(NULL); }
}

void CanBench_Init(void)
{
    const Can_Config config = {
        .hwFilters = s_hardware, .hwFilterCount = COUNT_OF(s_hardware), .rxTaskPriority = 7U
    };
    const Can_SubscribeConfig a = {CAN_INSTANCE_0, s_filterA, COUNT_OF(s_filterA)};
    const Can_SubscribeConfig b = {CAN_INSTANCE_0, s_filterB, COUNT_OF(s_filterB)};
    const Can_SubscribeConfig d = {CAN_INSTANCE_0, s_all, COUNT_OF(s_all)};
    if ((Can_Init(CAN_INSTANCE_0, &config) != CAN_OK) ||
        (Can_Subscribe(&s_a, &a) != CAN_OK) || (Can_Subscribe(&s_b, &b) != CAN_OK) ||
        (Can_Subscribe(&s_d, &d) != CAN_OK) ||
        (xTaskCreateStatic(BenchTask, "CanBench", COUNT_OF(s_stack), NULL, 6U,
                           s_stack, &s_control) == NULL))
    {
        ++s_status.fail;
    }
}

size_t CanBench_Format(char *text, size_t size)
{
    Can_Stats stats = {0};
    taskENTER_CRITICAL();
    const Can_Status result = Can_GetStats(CAN_INSTANCE_0, &stats);
    const BenchStatus app = s_status;
    const uint32_t drops = s_a.object->dropCount + s_b.object->dropCount + s_d.object->dropCount;
    taskEXIT_CRITICAL();
    const int len = snprintf(text, size, "CAN0 " BENCH_MODE " ready=%u rx=%lu tx=%lu a=%lu b=%lu"
                             " d=%lu drop=%lu fail=%lu err=%lu off=%lu"
                             " last=%lu used=%lu peak=%lu wm=%lu\r\n",
                             (unsigned)(app.ready && (result == CAN_OK)), (unsigned long)stats.rxCount,
                             (unsigned long)stats.txCount, (unsigned long)app.a, (unsigned long)app.b,
                             (unsigned long)app.d, (unsigned long)(stats.rxDropCount + stats.rxOverflows + drops),
                             (unsigned long)(app.fail + stats.txFailed), (unsigned long)stats.errorCount,
                             (unsigned long)stats.busOffCount, (unsigned long)stats.lastError,
                             (unsigned long)stats.txUsed, (unsigned long)app.peak,
                             (unsigned long)stats.rxWatermarks);
    return ((len > 0) && ((size_t)len < size)) ? (size_t)len : 0U;
}

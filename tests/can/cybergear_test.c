/** @file cybergear_test.c
 *  @brief 用 Windows 纤程执行真实 UART RX 和电机任务，模拟 CAN 与 UART 边界，不打开设备。
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "board_can.h"
#include "cybergear_app.h"
#include "cybergear_cli.h"
#include "uart.h"

static void *mainFiber;
static StaticTask_t rxTask;
static TaskHandle_t control;
static TickType_t now;
static const char *input;
static char output[24000];
static size_t used;
static Can_Frame sent, incoming;
static bool ready;
static int transmissions;
int critical;
static Can_Stats stats;
static Can_Filter hardware[5];
static Can_SubObject *subscriber;
static Can_SubscribeConfig subscription;
static Can_Status transmitStatus;
static const CyberGear_Device device = {CAN_INSTANCE_0, 0x7EU, 1U};

/** @brief 在任务主动释放 CPU 时保留调用栈和 UART 分行状态。 */
static VOID WINAPI Start(void *arg)
{
    TaskHandle_t task = arg;
    task->entry(task->arg);
    assert(0);
}

TaskHandle_t xTaskCreateStatic(TaskFunction_t fn, const char *name, size_t depth, void *arg,
                              UBaseType_t priority, StackType_t *stack, StaticTask_t *task)
{
    assert(name && depth && priority && stack && task && !control);
    task->entry = fn;
    task->arg = arg;
    task->fiber = CreateFiber(0, Start, task);
    assert(task->fiber);
    control = task;
    return task;
}

TickType_t xTaskGetTickCount(void) { return now; }
void vTaskDelay(TickType_t ticks) { assert(ticks == 1U); SwitchToFiber(mainFiber); }

QueueHandle_t xQueueCreateStatic(size_t count, size_t size, uint8_t *data, StaticQueue_t *q)
{
    *q = (StaticQueue_t){data, count, size, 0U, 0U};
    return q;
}

BaseType_t xQueueReset(QueueHandle_t q)
{
    q->first = q->used = 0U;
    return pdPASS;
}

BaseType_t xQueueSend(QueueHandle_t q, const void *item, TickType_t ticks)
{
    assert(!ticks);
    if (q->used == q->capacity) { return pdFAIL; }
    memcpy(q->data + ((q->first + q->used) % q->capacity) * q->size, item, q->size);
    ++q->used;
    return pdPASS;
}

BaseType_t xQueuePeek(QueueHandle_t q, void *item, TickType_t ticks)
{
    assert(!ticks);
    if (q->used == 0U) { return pdFAIL; }
    memcpy(item, q->data + q->first * q->size, q->size);
    return pdPASS;
}

BaseType_t xQueueReceive(QueueHandle_t q, void *item, TickType_t ticks)
{
    if (xQueuePeek(q, item, ticks) != pdPASS) { return pdFAIL; }
    --q->used;
    q->first = (q->first + 1U) % q->capacity;
    return pdPASS;
}

bool UartRx_Init(const UartRx_Resources *r, const UartRx_Config *cfg)
{
    assert(r && cfg->channel == 1U);
    rxTask.entry = cfg->taskEntry;
    rxTask.arg = cfg->taskArgument;
    rxTask.fiber = CreateFiber(0, Start, &rxTask);
    return rxTask.fiber != NULL;
}
bool UartTx_Init(const UartTx_Resources *r, const UartTx_Config *cfg)
{
    return r && cfg->channel == 1U;
}
bool UartRx_Start(uint16_t instance) { return instance == 1U; }
UartRx_State UartRx_GetState(uint16_t instance) { assert(instance == 1U); return UART_RX_RUNNING; }
void UartRx_Process(uint16_t instance, UartRx_ParseFn fn, void *context)
{
    assert(instance == 1U && input);
    fn(context, (const uint8_t *)input, strlen(input));
    SwitchToFiber(mainFiber);
}
bool UartTx_Submit(uint16_t instance, const uint8_t *data, size_t len, TickType_t ticks)
{
    assert(instance == 1U && !ticks && len <= UART_TX_BLOCK_CAPACITY && used + len < sizeof(output));
    memcpy(output + used, data, len);
    used += len;
    output[used] = '\0';
    return true;
}

Can_Status Can_Init(Can_Instance bus, const Can_Config *cfg)
{
    assert(bus == CAN_INSTANCE_0 && cfg->hwFilterCount == ARRAY_SIZE(hardware));
    memcpy(hardware, cfg->hwFilters, sizeof(hardware));
    return CAN_OK;
}

Can_Status Can_Subscribe(const Can_SubResources *r, const Can_SubscribeConfig *cfg)
{
    assert(r && !subscription.filters && cfg->canInstance == CAN_INSTANCE_0);
    subscription = *cfg;
    subscriber = r->object;
    return CAN_OK;
}

Can_Status Can_Read(const Can_SubResources *r, Can_Frame *frame, TickType_t wait)
{
    assert(r && !wait);
    if (!ready) { return CAN_TIMEOUT; }
    ready = false;
    *frame = incoming;
    return CAN_OK;
}

Can_Status Can_GetStats(Can_Instance bus, Can_Stats *result)
{
    assert(bus == CAN_INSTANCE_0);
    *result = stats;
    return CAN_OK;
}

Can_Status Can_Write(Can_Instance bus, const Can_Frame *frame, TickType_t wait)
{
    assert(bus == CAN_INSTANCE_0 && !wait && frame->len == 8U);
    if (transmitStatus == CAN_OK)
    {
        sent = *frame;
        ++transmissions;
    }
    return transmitStatus;
}

static bool Match(uint32_t id, const Can_Filter *rules, size_t size)
{
    for (size_t i = 0U; i < size; ++i)
    {
        if (((id ^ rules[i].can_id) & rules[i].can_mask) == 0U) { return true; }
    }
    return false;
}

static void Tick(void)
{
    SwitchToFiber(control->fiber);
}

static void Line(const char *text)
{
    input = text;
    SwitchToFiber(rxTask.fiber);
    Tick();
}

static void Reply(uint32_t id, uint32_t lo, uint32_t hi)
{
    assert(!ready);
    incoming.can_id = CAN_EFF_FLAG | id;
    incoming.len = 8U;
    memcpy(incoming.data, &lo, 4U);
    memcpy(incoming.data + 4, &hi, 4U);
    ready = Match(incoming.can_id, hardware, ARRAY_SIZE(hardware)) &&
            Match(incoming.can_id, subscription.filters, subscription.filterCount);
    Tick();
}

static void ExpectId(uint32_t raw)
{
    assert(sent.can_id == (CAN_EFF_FLAG | raw));
}

static void ExpectIndex(uint16_t index)
{
    assert(sent.data[0] == (uint8_t)index && sent.data[1] == (index >> 8U));
    assert(sent.data[2] == 0U && sent.data[3] == 0U);
}

/** @brief 覆盖 18 项字典、四种速率、边界、两种字节序和非法帧。 */
static void CheckCodec(void)
{
    CyberGear_Reply reply;
    Can_Frame f = {.can_id = CAN_EFF_FLAG | 0x0283017EU, .len = 8U,
                   .data = {0,0,0xFF,0xFF,0x80,0,1,0x2C}};
    assert(CyberGear_Decode(&device, &f, &reply));
    assert(reply.type == CG_FEEDBACK && reply.data.feedback.state == 2U);
    assert(reply.data.feedback.faults == 3U && reply.data.feedback.temperatureDeciC == 300U);
    assert(reply.data.feedback.position == -12.5F && reply.data.feedback.velocity == 30.0F);
    f.can_id |= CAN_RTR_FLAG;
    assert(!CyberGear_Decode(&device, &f, &reply));
    f.can_id = CAN_EFF_FLAG | 0x020001FDU;
    assert(!CyberGear_Decode(&device, &f, &reply));
    f.can_id = CAN_EFF_FLAG | 0x0200027EU;
    assert(!CyberGear_Decode(&device, &f, &reply));
    f.can_id = CAN_EFF_FLAG | 0x0200017EU;
    f.len = 7U;
    assert(!CyberGear_Decode(&device, &f, &reply));

    for (size_t i = 0U; i < 18U; ++i)
    {
        const CyberGear_Parameter *p = CyberGear_At(i);
        assert(p && CyberGear_Read(&device, p->index) == CAN_OK);
        ExpectId(0x11007E01U);
        ExpectIndex(p->index);
        const float value = (p->index == CG_ROTATION) ? -5.0F : 1.0F;
        assert(CyberGear_Write(&device, p->index, value) ==
               (p->writable ? CAN_OK : CAN_INVALID_PARAM));
        if (p->writable)
        {
            ExpectId(0x12007E01U);
            f = sent;
            f.can_id = CAN_EFF_FLAG | 0x1100017EU;
            assert(CyberGear_Decode(&device, &f, &reply));
            assert(reply.data.parameter.index == p->index && reply.data.parameter.value == value);
        }
    }
    assert(!CyberGear_At(18U));
    assert(CyberGear_Write(&device, 0x7015U, 1.0F) == CAN_INVALID_PARAM);
    assert(CyberGear_Write(NULL, CG_SPD_REF, 1.0F) == CAN_INVALID_PARAM);
    assert(CyberGear_Write(&device, CG_ROTATION, -1.5F) == CAN_INVALID_PARAM);
    assert(CyberGear_Write(&device, CG_IQ_REF, NAN) == CAN_INVALID_PARAM);
    assert(CyberGear_Write(&device, CG_SPD_REF, 30.01F) == CAN_INVALID_PARAM);
    assert(CyberGear_Write(&device, CG_CUR_KP, INFINITY) == CAN_INVALID_PARAM);
    assert(CyberGear_Write(&device, CG_SPD_REF, 0.5F) == CAN_OK);
    const uint8_t speed[] = {0x0A,0x70,0,0,0,0,0,0x3F};
    assert(memcmp(sent.data, speed, sizeof(speed)) == 0);
    CyberGear_Motion m = {0.0F, -30.0F, 500.0F, 5.0F, 12.0F};
    assert(CyberGear_Control(&device, &m) == CAN_OK);
    ExpectId(0x01FFFF01U);
    const uint8_t motion[] = {0x7F,0xFF,0,0,0xFF,0xFF,0xFF,0xFF};
    assert(!memcmp(sent.data, motion, 8U));
    m.kd = 5.01F;
    assert(CyberGear_Control(&device, &m) == CAN_INVALID_PARAM);
    for (uint16_t i = 0; i < 4U; ++i)
    {
        assert(CyberGear_SetBitrate(&device, (uint16_t)(1000U >> i)) == CAN_OK);
        ExpectId(0x16007E01U);
        assert(sent.data[0] == i + 1U);
    }
    assert(CyberGear_SetBitrate(&device, 800U) == CAN_INVALID_PARAM);
    assert(CyberGear_SetId(&device, 0x7EU) == CAN_INVALID_PARAM);
    assert(CyberGear_SetId(&device, 128U) == CAN_INVALID_PARAM);
    assert(CyberGear_Write(&device, CG_CUR_KI, 201.0F) == CAN_INVALID_PARAM);
    assert(CyberGear_SetId(&device, 127U) == CAN_OK);
    ExpectId(0x077F7E01U);
}

/** @brief 分开验证类型 1 发送和类型 2 接收，避免同一错误量程在往返测试时抵消。 */
static void CheckMitAngles(void)
{
    static const struct { float rad; uint16_t word; } vectors[] = {
        {-12.5F, 0x0000U}, {-10.0F, 0x1999U}, {-6.25F, 0x3FFFU}, {-5.0F, 0x4CCCU},
        {  0.0F, 0x7FFFU}, {  5.0F, 0xB332U}, { 6.25F, 0xBFFFU}, {10.0F, 0xE665U},
        { 12.5F, 0xFFFFU}
    };
    CyberGear_Motion m = {0};
    for (size_t i = 0U; i < ARRAY_SIZE(vectors); ++i)
    {
        m.position = vectors[i].rad;
        assert(CyberGear_Control(&device, &m) == CAN_OK);
        ExpectId(0x017FFF01U);
        assert(sent.data[0] == (vectors[i].word >> 8U));
        assert(sent.data[1] == (uint8_t)vectors[i].word);
    }
    const int before = transmissions;
    m.position = 12.5001F;
    assert(CyberGear_Control(&device, &m) == CAN_INVALID_PARAM);
    m.position = -12.5001F;
    assert(CyberGear_Control(&device, &m) == CAN_INVALID_PARAM);
    m.position = NAN;
    assert(CyberGear_Control(&device, &m) == CAN_INVALID_PARAM);
    assert(transmissions == before);

    /* 先回放 ZLG 记录的 49 9A，再对每个接收码用独立的双精度公式检查。 */
    CyberGear_Reply reply;
    Can_Frame f = {.can_id = CAN_EFF_FLAG | 0x0200017EU, .len = 8U,
                   .data = {0x49,0x9A,0x7F,0xF0,0x7F,0xFF,0x01,0x46}};
    assert(CyberGear_Decode(&device, &f, &reply));
    assert(fabsf(reply.data.feedback.position - (-5.3122377F)) < 0.000002F);
    for (uint32_t word = 0U; word <= UINT16_MAX; ++word)
    {
        f.data[0] = (uint8_t)(word >> 8U);
        f.data[1] = (uint8_t)word;
        assert(CyberGear_Decode(&device, &f, &reply));
        assert(reply.type == CG_FEEDBACK);
        const double expected = 25.0 * (double)word / 65535.0 - 12.5;
        assert(fabs((double)reply.data.feedback.position - expected) < 0.000002);
        if (word != UINT16_MAX)
        {
            /* 发送取每个量化区间的中点，排除浮点边界舍入，结果必须按厂家规则截断。 */
            m.position = (float)(25.0 * ((double)word + 0.5) / 65535.0 - 12.5);
            assert(CyberGear_Control(&device, &m) == CAN_OK);
            assert(sent.data[0] == (word >> 8U) && sent.data[1] == (uint8_t)word);
        }
    }
    puts("MIT angle: TX and RX independently checked over all 65536 codes");
}

static void Stopped(void)
{
    Line("stop\r\n");
    ExpectId(0x04007E01U);
    assert(sent.data[0] == 0U);
    Reply(0x0200017EU, 0U, 0U);
}

static void Prepare(const char *mode, uint8_t value)
{
    Stopped();
    Line(mode);
    ExpectId(0x12007E01U);
    ExpectIndex(CG_RUN_MODE);
    assert(sent.data[4] == value);
    Reply(0x0200017EU, 0U, 0U);
    ExpectId(0x11007E01U);
    ExpectIndex(CG_RUN_MODE);
    Reply(0x1100017EU, CG_RUN_MODE, value);
}

static void CheckModeBeforeEnable(const char *text, uint8_t mode)
{
    Line(text);
    ExpectId(0x11007E01U);
    ExpectIndex(CG_RUN_MODE);
    Reply(0x1100017EU, CG_RUN_MODE, mode);
}

/** @brief 模拟待机目标写入及读回，同时验证被拒绝时不会提交使能帧。 */
static void CheckTarget(uint16_t index, uint32_t reference, uint32_t readback, bool accept)
{
    ExpectId(0x12007E01U);
    ExpectIndex(index);
    assert(!memcmp(&sent.data[4], &reference, 4U));
    Reply(0x0200017EU, 0U, 0U);
    ExpectId(0x11007E01U);
    ExpectIndex(index);
    const int before = transmissions;
    const size_t start = used;
    Reply(0x1100017EU, index, readback);
    if (!accept)
    {
        assert(transmissions == before);
        assert(strstr(output + start, "ERR initial reference readback"));
        Line("enable\n");
        assert(transmissions == before);
        return;
    }
    assert(transmissions == before + 1);
    ExpectId(0x03007E01U);
    Reply(0x0280017EU, 0U, 0U);
}

/** @brief 按真实参数帧使用 binary32 位模式，保留手册规定的小端线序。 */
static uint32_t Bits(float value)
{
    uint32_t bits;
    memcpy(&bits, &value, sizeof(bits));
    return bits;
}

static void CheckPositionStart(uint32_t mechPos, uint32_t locRef, bool accept)
{
    Prepare("mode position\n", CG_POSITION);
    CheckModeBeforeEnable("enable\n", CG_POSITION);
    ExpectIndex(CG_MECH_POS);
    Reply(0x1100017EU, CG_MECH_POS, mechPos);
    CheckTarget(CG_LOC_REF, mechPos, locRef, accept);
}

/** @brief 位置容差只用于本次多圈目标，不得放宽速度和电流的零目标要求。 */
static void CheckInitialReferences(void)
{
    /* 上次实机记录的 EFFCA9C0 与 27FEA9C0，两个参数相差约 0.000149 rad。 */
    CheckPositionStart(0xC0A9FCEFU, 0xC0A9FE27U, true);
    CheckPositionStart(Bits(0.0F), Bits(0.001F), true);
    CheckPositionStart(Bits(0.0F), Bits(-0.001F), true);
    CheckPositionStart(Bits(0.0F), Bits(0.001001F), false);
    CheckPositionStart(Bits(0.0F), Bits(-0.001001F), false);
    CheckPositionStart(Bits(52.0F), Bits(52.0005F), true);
    CheckPositionStart(Bits(52.0F), Bits(52.002F), false);
    CheckPositionStart(Bits(52.0F), Bits(45.716815F), false);
    Prepare("mode speed\n", CG_SPEED);
    CheckModeBeforeEnable("enable\n", CG_SPEED);
    CheckTarget(CG_SPD_REF, 0U, Bits(0.0001F), false);
    Prepare("mode current\n", CG_CURRENT);
    CheckModeBeforeEnable("enable\n", CG_CURRENT);
    CheckTarget(CG_IQ_REF, 0U, Bits(-0.0001F), false);
    puts("Position start: recorded jitter, signed boundaries, multi-turn and strict zero checks passed");
}

/** @brief 从 UART 分段输入到状态反馈走完整应用路径，验证抢占、错包及停止条件。 */
static void CheckConsole(void)
{
    transmissions = 0;
    assert(BoardCan_Init() == CAN_OK && CyberGearApp_Init() == pdPASS);
    /* 穷举低八位，检查主机、UID 广播和类型 21，并限制绘图订阅范围。 */
    for (uint32_t dst = 0U; dst < 256U; ++dst)
    {
        assert(Match(CAN_EFF_FLAG | 0x11000100U | dst, hardware, ARRAY_SIZE(hardware)) ==
               ((dst == 0x7EU) || (dst == 0xFEU)));
        assert(Match(CAN_EFF_FLAG | 0x0A020100U | dst, hardware, ARRAY_SIZE(hardware)) ==
               ((dst == 0x7EU) || (dst == 0xFEU) || (dst == 0xFDU)));
        assert(Match(CAN_EFF_FLAG | 0x0A120100U | dst, subscription.filters,
                     subscription.filterCount) == (dst == 0xFDU));
        assert(Match(CAN_EFF_FLAG | 0x15007E00U | dst, hardware, ARRAY_SIZE(hardware)));
        assert(!Match(CAN_EFF_FLAG | CAN_RTR_FLAG | 0x15007E00U | dst, hardware, ARRAY_SIZE(hardware)));
    }
    Tick();
    Line("help\nparams\nstatus\n");
    Tick();
    Tick();
    Line("speed 10\n");
    Line("write spd_ref 10\n");
    Line("enable\n");
    Line("setid 2\n");
    Line("zero\n");
    Line("baud 500\n");
    Line("read NaN\n");
    Line("read VBUS                                                                                                                                   \n");
    Line("read VBUS extra\r\n");
    Line("rea");
    assert(!transmissions);
    Line("d 0x701c\r\n");
    assert(transmissions == 1);
    ExpectId(0x11007E01U);
    ExpectIndex(CG_VBUS);
    Reply(0x110001FDU, CG_VBUS, 0U);
    Reply(0x1100027EU, CG_VBUS, 0U);
    Reply(0x1100017EU, CG_MECH_POS, 0U);
    assert(!strstr(output, "RX 0x"));
    Reply(0x1100017EU, CG_VBUS, 0x41C00000U);
    assert(strstr(output, "VBUS=24.000000"));
    Line("id\n");
    ExpectId(0x00007E01U);
    Reply(0x000001FEU, 0x04030201U, 0x08070605U);
    assert(strstr(output, "UID=0102030405060708"));

    Prepare("mode speed\n", 2U);
    now = UINT32_MAX - 50U;
    CheckModeBeforeEnable("enable 250\n", CG_SPEED);
    CheckTarget(CG_SPD_REF, 0U, 0U, true);
    int before = transmissions;
    Line("current 1\n");
    Line("write loc_ref 0\n");
    Line("mode position\n");
    Line("write rotation -1\n");
    Line("write mechPos 0\n");
    assert(transmissions == before);
    Line("speed 0.5\n");
    ExpectIndex(CG_SPD_REF);
    Reply(0x0280017EU, 0U, 0U);
    now += 249U;
    Tick();
    assert(transmissions == before + 1);
    ++now;
    Tick();
    ExpectId(0x04007E01U);
    assert(strstr(output, "TIME limit"));
    Reply(0x0200017EU, 0U, 0U);

    CheckInitialReferences();
    CheckPositionStart(0xC0200000U, 0xC0200000U, true);
    Line("position -2.49\r");
    ExpectIndex(CG_LOC_REF);
    Line("speed 20\nposition 2\nposition 3\nposition 4\nposition 5\nposition 6\nposition 7\nposition 8\nposition 9\nstop\n");
    ExpectId(0x04007E01U);
    before = transmissions;
    Reply(0x0280017EU, 0U, 0U);
    Reply(0x0200017EU, 0U, 0U);
    assert(transmissions == before && strstr(output, "queue full"));

    Prepare("write run_mode current\n", 3U);
    CheckModeBeforeEnable("enable\n", CG_CURRENT);
    CheckTarget(CG_IQ_REF, 0U, 0U, true);
    Line("current -0.125\n");
    ExpectIndex(CG_IQ_REF);
    now += 101U;
    Tick();
    ExpectId(0x04007E01U);
    assert(strstr(output, "response timeout"));
    Reply(0x0200017EU, 0U, 0U);

    Prepare("mode mit\n", 0U);
    CheckModeBeforeEnable("enable\n", CG_MOTION);
    ExpectId(0x03007E01U);
    Reply(0x0280017EU, 0U, 0U);
    Line("mit 0 0 0 0.1 0\r\n");
    ExpectId(0x017FFF01U);
    Reply(0x15007E01U, 0x10002U, 1U);
    ExpectId(0x04007E01U);
    assert(strstr(output, "FAULT 0x00010002 WARN 0x00000001"));
    Reply(0x0200017EU, 0U, 0U);
    Line("clear confirm\n");
    ExpectId(0x04007E01U);
    assert(sent.data[0] == 1U);
    Reply(0x0200017EU, 0U, 0U);
    Line("zero confirm\n");
    ExpectId(0x06007E01U);
    assert(sent.data[0] == 1U);
    Reply(0x0200017EU, 0U, 0U);
    Line("watch mechPos 20\n");
    Tick();
    ExpectIndex(CG_MECH_POS);
    Reply(0x1100017EU, CG_MECH_POS, 0x3F800000U);
    before = transmissions;
    now += 20U;
    Tick();
    assert(transmissions == before + 1);
    Reply(0x1100017EU, CG_MECH_POS, 0x3F800000U);
    Line("watch off\n");
    Line("baud 500 confirm\n");
    ExpectId(0x16007E01U);
    assert(sent.data[0] == 2U);
    Reply(0x000001FEU, 1U, 2U);
    Stopped();
    Line("setid 2 confirm\n");
    ExpectId(0x07027E01U);
    Reply(0x000002FEU, 1U, 2U);
    Line("read mechVel\n");
    ExpectId(0x11007E02U);
    Reply(0x1100027EU, CG_MECH_VEL, 0U);
    Line("target 1\n");
    Stopped();
    Line("mode 2\n");
    Reply(0x0200017EU, 0U, 0U);
    Reply(0x1100017EU, CG_RUN_MODE, 3U);
    before = transmissions;
    Line("enable\n");
    assert(transmissions == before && strstr(output, "mode readback"));
    Prepare("mode current\n", 3U);
    before = transmissions;
    CheckModeBeforeEnable("enable\n", CG_POSITION);
    assert(transmissions == before + 1);
    Line("current 0.25\n");
    assert(transmissions == before + 1);
    Prepare("mode speed\n", 2U);
    CheckModeBeforeEnable("enable\n", CG_SPEED);
    Reply(0x0200017EU, 0U, 0U);
    before = transmissions;
    Reply(0x1100017EU, CG_SPD_REF, 0x3F800000U);
    assert(transmissions == before && strstr(output, "initial reference readback"));
    transmitStatus = CAN_BUS_OFF;
    Line("stop\n");
    assert(strstr(output, "STOP unsent"));
}

/* 按台架 ASC 的 0A0201FD/0A1201FD 顺序和 5 ms 分片间隔模拟 PC 绘图。 */
static void PlotPair(void)
{
    now += 5U;
    Reply(0x0A0201FDU, 0x9522D098U, 0x7E0D4385U);
    now += 5U;
    Reply(0x0A1201FDU, 0x95223D42U, 0x7E0D4385U);
}

static void StatusContains(const char *expected)
{
    const size_t start = used;
    Line("status\n");
    assert(strstr(output + start, expected));
}

static void ArmZero(bool speed)
{
    const uint16_t index = speed ? CG_SPD_REF : CG_IQ_REF;
    const uint8_t mode = speed ? CG_SPEED : CG_CURRENT;
    Prepare(speed ? "mode speed\n" : "mode current\n", mode);
    CheckModeBeforeEnable("scope on\n", mode);
    ExpectId(0x12007E01U);
    ExpectIndex(index);
    assert(!memcmp(sent.data + 4, "\0\0\0\0", 4U));
    Reply(0x0200017EU, 0U, 0U);
    ExpectId(0x11007E01U);
    ExpectIndex(index);
    const int before = transmissions;
    Reply(0x1100017EU, index, 0U);
    StatusContains("scope=ready");
    assert(transmissions == before);
}

static void StartScope(void)
{
    ArmZero(true);
    PlotPair();
    PlotPair();
    Line("enable 1000\n");
    ExpectId(0x03007E01U);
}

/** @brief 无类型 2 时零目标预检与使能分开。采样本身不得确认使能、停机或续期。 */
static void CheckScope(void)
{
    transmitStatus = CAN_OK;
    now = UINT32_MAX - 35U;
    ArmZero(true);
    int before = transmissions;
    Line("scope invalid\n");
    Line("enable 500\n");
    Reply(0x0A0202FDU, 0U, 0U);
    Reply(0x0A1202FDU, 0U, 0U);
    Reply(0x0A02FD01U, 0U, 0U);
    Reply(0x0A1201FDU, 0U, 0U);
    PlotPair();
    Reply(0x0A0201FDU, 0U, 0U);
    Reply(0x0A1201FDU, 0U, 0U); /* 同 tick 重复不能建立绘图会话。 */
    StatusContains("scope=ready");
    Line("enable 500\n");
    assert(transmissions == before);
    PlotPair();
    StatusContains("scope=live");
    Line("speed 1\n");
    assert(transmissions == before);
    Line("enable 500\n");
    ++before;
    assert(transmissions == before);
    ExpectId(0x03007E01U);
    for (unsigned i = 0U; i < 12U; ++i) { PlotPair(); }
    StatusContains("enable-unconfirmed");
    Line("enable 60000\n");
    Line("read VBUS\n");
    Line("target 3\n");
    Line("mode current\n");
    Line("write limit_cur 1\n");
    Line("watch mechVel 20\n");
    Line("clear confirm\n");
    Line("current 0.1\n");
    Line("write 0x7016 1\n");
    assert(transmissions == before);
    Line("speed 0.2\n");
    ExpectId(0x12007E01U);
    ExpectIndex(CG_SPD_REF);
    ++before;
    assert(transmissions == before);
    for (unsigned i = 0U; i < 12U; ++i) { PlotPair(); }
    Line("write spd_ref 0\n");
    ++before;
    assert(transmissions == before);
    ExpectIndex(CG_SPD_REF);
    StatusContains("enable-unconfirmed");
    Reply(0x028001FDU, 0U, 0U);
    StatusContains("enable-unconfirmed");
    Reply(0x0280017EU, 0U, 0U);
    StatusContains("running");
    for (unsigned i = 0U; i < 26U; ++i) { PlotPair(); }
    ++before;
    assert(transmissions == before);
    ExpectId(0x04007E01U);
    Reply(0x020001FDU, 0U, 0U);
    Reply(0x0280017EU, 0U, 0U);
    for (unsigned i = 0U; i < 11U; ++i) { PlotPair(); }
    StatusContains("stop-unconfirmed");
    Line("target 2\n");
    StatusContains("motor=1 stop-unconfirmed");
    Reply(0x0200017EU, 0U, 0U); /* 超时后的复位帧不能重新开放控制。 */
    Line("enable\n");
    Line("mode speed\n");
    Line("speed 0.1\n");
    assert(transmissions == before);
    assert(strstr(output, "WARN STOP unconfirmed"));
    Stopped();
    StatusContains("stopped");
    puts("Scope: guarded enable, target writes, status, timed stop and late feedback passed");
}

static void CheckScopeGuards(void)
{
    Prepare("mode current\n", CG_CURRENT);
    CheckModeBeforeEnable("scope on\n", CG_CURRENT);
    CheckTarget(CG_IQ_REF, 0U, Bits(0.01F), false);
    ArmZero(false);
    now += 30000U;
    Tick();
    int before = transmissions;
    PlotPair();
    PlotPair();
    Line("enable\n");
    assert(transmissions == before);
    ArmZero(false);
    PlotPair();
    PlotPair();
    Line("enable\n");
    ExpectId(0x03007E01U);
    Line("current 0.1\n");
    ExpectIndex(CG_IQ_REF);
    now += 99U;
    Reply(0x0A0201FDU, 0U, 0U);
    ++now;
    Reply(0x0A1201FDU, 0U, 0U);
    ExpectId(0x04007E01U);
    before = transmissions;
    PlotPair();
    PlotPair();
    Line("current 0.1\n");
    assert(transmissions == before);
    Reply(0x0200017EU, 0U, 0U);
    StatusContains("scope=off");

    StartScope();
    Reply(0x15007E01U, 1U, 0U);
    ExpectId(0x04007E01U);
    StartScope();
    Reply(0x1200FD02U, CG_SPD_REF, 0U);
    ExpectId(0x03007E01U);
    Reply(0x1200FD01U, CG_SPD_REF, 0U);
    ExpectId(0x04007E01U);
    StartScope();
    Reply(0x017FFF01U, 0U, 0U);
    ExpectId(0x04007E01U);
    StartScope();
    ++subscriber->dropCount;
    Tick();
    ExpectId(0x04007E01U);
    StartScope();
    ++stats.rxOverflows;
    Tick();
    ExpectId(0x04007E01U);
    StartScope();
    ++stats.txFailed;
    Tick();
    ExpectId(0x04007E01U);
    StartScope();
    ++stats.busOffCount;
    Tick();
    ExpectId(0x04007E01U);
    StartScope();
    stats.txUsed = 1U;
    Line("speed 0.2\n");
    ExpectId(0x03007E01U);
    for (unsigned i = 0U; i < 10U; ++i) { PlotPair(); }
    stats.txUsed = 0U;
    ExpectId(0x04007E01U);
    StartScope();
    transmitStatus = CAN_BUS_OFF;
    Line("disable\n");
    StatusContains("stop-unsent");
    Line("target 2\n");
    StatusContains("motor=1 stop-unsent");
    transmitStatus = CAN_OK;
    Stopped();
    puts("Scope: preflight, expiry, loss, fault, second controller and bus errors passed");
}

static void CheckHandover(void)
{
    Prepare("mode position\n", CG_POSITION);
    int before = transmissions;
    Line("scope on\n");
    assert(transmissions == before);
    CheckPositionStart(Bits(2.0F), Bits(2.0F), true);
    Line("scope on\n");
    PlotPair();
    PlotPair();
    Line("position 2.1\n");
    ExpectIndex(CG_LOC_REF);
    const int submitted = transmissions;
    Line("position 2.2\nposition 2.3\nscope off\n");
    assert(transmissions == submitted + 1);
    ExpectId(0x04007E01U);

    Prepare("mode mit\n", CG_MOTION);
    CheckModeBeforeEnable("enable 200\n", CG_MOTION);
    Reply(0x0280017EU, 0U, 0U);
    Line("scope on\n");
    PlotPair();
    PlotPair();
    Line("mit 0 0 0 0.1 0\n");
    ExpectId(0x017FFF01U);
    for (unsigned i = 0U; i < 17U; ++i) { PlotPair(); }
    ExpectId(0x017FFF01U);
    PlotPair();
    ExpectId(0x04007E01U);

    /* 未显式选共存时，即使有真实采样也不能放行无应答控制。 */
    Prepare("mode mit\n", CG_MOTION);
    CheckModeBeforeEnable("enable 500\n", CG_MOTION);
    for (unsigned i = 0U; i < 10U; ++i) { PlotPair(); }
    ExpectId(0x04007E01U);
    Stopped();
    Line("read VBUS\n");
    now += 100U;
    const size_t start = used;
    Reply(0x1100017EU, CG_VBUS, Bits(24.0F));
    assert(strstr(output + start, "VBUS=24.000000"));
    Prepare("mode mit\n", CG_MOTION);
    Line("enable\n");
    now += 101U;
    before = transmissions;
    Reply(0x1100017EU, CG_RUN_MODE, CG_MOTION);
    assert(transmissions == before);
    puts("Scope: position/MIT handover, strict timeout and buffered response passed");
}

int main(void)
{
    mainFiber = ConvertThreadToFiber(NULL);
    assert(mainFiber);
    CheckCodec();
    CheckMitAngles();
    CheckConsole();
    used = 0U;
    CheckScope();
    CheckScopeGuards();
    CheckHandover();
    assert(critical == 0);
    DeleteFiber(control->fiber);
    DeleteFiber(rxTask.fiber);
    assert(ConvertFiberToThread());
    puts("CyberGear: 18 parameters, codec, filters, UART, all modes, timeout, fault and stop passed");
    return 0;
}

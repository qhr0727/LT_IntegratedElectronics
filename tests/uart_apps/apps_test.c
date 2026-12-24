/** @brief 验证实际 APP 注册、任务入口、解包回调、数据快照及 TX 指令。 */
#include "uart.h"
#include "project_config.h"
#include "sbus.h"
#include "jy901s.h"
#include "lab_test.h"
#include "ring_buffer.h"

#include <setjmp.h>
#include <stdio.h>
#include <string.h>

#if defined(JY901S_PROTOCOL_H) || defined(SBUS_PROTOCOL_H)
#error Sensor public headers must not include their internal codecs.
#endif

static uint32_t s_rxMask, s_txMask, s_started;
static UartRx_Object *s_rxObjects[4];
static UartTx_Object *s_txObjects[4];
static UartRx_Config s_rxConfigs[4];
static const UartTx_Resources *s_txResources[4];
static bool s_stopping;
static uint8_t s_stopped;
static uint32_t s_delays;
static uint32_t s_restarts;
static unsigned s_tasks, s_locked;
static TaskFunction_t s_sbusRx, s_jyRx, s_jyTx;
static TaskHandle_t s_sbusCtrl, s_jyCtrl, s_running;
static TickType_t s_wait;
static uint32_t s_submits;
static TickType_t s_ticks;
static uint8_t s_sent[5];
#if APP_TEST_ENABLE
static TaskHandle_t s_labCtrl;
static char s_report[UART_TX_BLOCK_CAPACITY];
static bool s_reportReady;
#endif
static TickType_t s_timeout;
static bool s_accept;
static const uint8_t *s_replyDuringSubmit;
static jmp_buf s_taskExit;
static UartRx_ParseFn s_parse[4];
static void *s_context[4];

void Mock_EnterCritical(void) { ++s_locked; }
void Mock_ExitCritical(void) { assert(s_locked != 0U); --s_locked; }
TickType_t xTaskGetTickCount(void) { return s_ticks; }
SemaphoreHandle_t xSemaphoreCreateBinaryStatic(StaticSemaphore_t *storage) { return storage; }

QueueHandle_t xQueueCreateStatic(UBaseType_t count, UBaseType_t size, uint8_t *data, StaticQueue_t *q)
{
    assert(count && size && data && q);
    return q;
}

TaskHandle_t xTaskCreateStatic(TaskFunction_t entry, const char *name, uint32_t words,
    void *arg, UBaseType_t priority, StackType_t *stack, StaticTask_t *task)
{
    assert(s_rxMask && words && priority && stack && task);
    task->argument = arg;
    ++s_tasks;
    task->entry = entry;
    if (strcmp(name, "SbusRx") == 0) { assert(priority == 5U); s_sbusRx = entry; }
    if (strcmp(name, "JY901Rx") == 0) { assert(priority == 5U); s_jyRx = entry; }
    if (strcmp(name, "JY901Tx") == 0) { assert(priority == 3U); s_jyTx = entry; }
    if (strcmp(name, "SbusCtrl") == 0) { assert(priority == 4U); s_sbusCtrl = task; }
    if (strcmp(name, "JY901Ctrl") == 0) { assert(priority == 4U); s_jyCtrl = task; }
#if APP_TEST_ENABLE
    if (strcmp(name, "LabCtrl") == 0) { s_labCtrl = task; }
#endif
    return task;
}

BaseType_t xTaskNotifyGive(TaskHandle_t task)
{
    assert(task && !s_locked && (task == s_jyCtrl || task == s_sbusCtrl));
    ++task->notifications;
    return pdPASS;
}

uint32_t ulTaskNotifyTake(BaseType_t clear, TickType_t wait)
{
    uint32_t pending = s_running->notifications;
    assert(clear == pdTRUE && !s_locked && wait);
    if (pending)
    {
        s_running->notifications = 0U;
        return pending;
    }
    s_wait = wait;
    longjmp(s_taskExit, 1);
}

/* 执行真实控制任务，消费待处理通知，直到下一次需要阻塞等待。 */
static TickType_t RunControl(TaskHandle_t task)
{
    s_running = task;
    assert(task && task->entry);
    if (setjmp(s_taskExit) == 0) { task->entry(NULL); }
    s_running = NULL;
    return s_wait;
}

bool UartRx_Init(const UartRx_Resources *res, const UartRx_Config *cfg)
{
    unsigned i;
    const uint8_t port = cfg->uartInstance;
    const uint32_t size[] = {1024U, 2048U, 0U, 512U};
    assert(port < 4U && res && !s_rxObjects[port] && res->ringSize == size[port]);
    assert(res->stackWords == (port == 1U ? 640U : 512U));
    assert(cfg->taskArgument && cfg->taskEntry && cfg->priority == 5U);
    for (i = 0U; i < 4U; ++i)
    {
        assert(s_rxObjects[i] != res->object);
        assert(s_rxConfigs[i].taskArgument != cfg->taskArgument);
    }
    s_rxObjects[port] = res->object;
    s_rxConfigs[port] = *cfg;
    s_rxMask |= 1U << port;
    res->object->task = xTaskCreateStatic(cfg->taskEntry, cfg->taskName, res->stackWords,
                                          cfg->taskArgument, cfg->priority, res->stack, res->taskStorage);
    return true;
}

static void TxEntry(void *arg) { (void)arg; assert(false); }

bool UartTx_Init(const UartTx_Resources *res, const UartTx_Config *cfg)
{
    unsigned i;
    const uint8_t port = cfg->uartInstance;
    assert(port < 2U && res && !s_txObjects[port] && cfg->priority == 3U);
    assert(res->blockCount == (port == 1U ? 5U : 4U));
    assert(res->stackWords == (port == 1U ? 640U : 512U));
    for (i = 0U; i < 4U; ++i)
    {
        assert(s_txObjects[i] != res->object);
        assert(!s_txResources[i] || s_txResources[i]->pool != res->pool);
    }
    s_txObjects[port] = res->object;
    s_txResources[port] = res;
    s_txMask |= 1U << port;
    res->object->task = xTaskCreateStatic(TxEntry, cfg->taskName, res->stackWords,
                                          res->object, cfg->priority, res->stack, res->taskStorage);
    return true;
}

bool UartRx_Start(uint8_t port)
{
    if (s_stopping)
    {
        assert(port == s_stopped && s_delays == s_restarts + 1U);
        ++s_restarts;
        s_stopping = false;
        return true;
    }
    assert(port < 4U && s_rxObjects[port] && (s_started & (1U << port)) == 0U);
    s_started |= 1U << port;
    return true;
}

/* 在 BSP 的首次阻塞点交回测试程序，保留真实任务传入的回调和上下文。 */
void UartRx_Process(uint8_t port, UartRx_ParseFn parse, void *context)
{
    assert((port == 3U || port == 0U) && context && parse);
    assert(context == s_rxConfigs[port].taskArgument);
    if (s_stopping) { assert(port == s_stopped); return; }
    s_context[port] = context;
    s_parse[port] = parse;
    longjmp(s_taskExit, 1);
}

static void RunRx(uint8_t port, bool stopped)
{
    TaskHandle_t task = s_rxObjects[port]->task;
    s_stopping = stopped;
    s_stopped = port;
    if (setjmp(s_taskExit) == 0) { task->entry(task->argument); }
    assert(!s_stopping);
}

bool UartTx_Submit(uint8_t port, const uint8_t *data, uint32_t length, TickType_t timeout)
{
#if APP_TEST_ENABLE
    if (port == 1U)
    {
        assert(!s_locked && length < sizeof(s_report) && timeout == 0U);
        memcpy(s_report, data, length);
        s_report[length] = 0;
        s_reportReady = true;
        return true;
    }
#endif
    assert(!s_locked && port == 0U && length == sizeof(s_sent));
    ++s_submits;
    memcpy(s_sent, data, length);
    s_timeout = timeout;
    if (s_replyDuringSubmit != NULL)
    {
        ++s_ticks;
        s_parse[0](s_context[0], s_replyDuringSubmit, 11U);
        ++s_ticks;
        s_replyDuringSubmit = NULL;
    }
    return s_accept;
}

void vTaskDelay(TickType_t ticks) { assert(s_stopping && ticks == 10U && !s_locked); ++s_delays; }
UartRx_State UartRx_GetState(uint8_t id)
{
    return (s_stopping && s_stopped == id) ? UART_RX_STOPPED : UART_RX_RUNNING;
}
#if APP_TEST_ENABLE
/* LabTest 真实创建任务。本用例不执行 UART1 的主机测试协议。 */
void vTaskSuspend(TaskHandle_t t) { (void)t; assert(0); }
UBaseType_t uxTaskGetStackHighWaterMark(TaskHandle_t t) { (void)t; return 0U; }
BaseType_t xSemaphoreGive(SemaphoreHandle_t s) { (void)s; return pdFAIL; }
BaseType_t xSemaphoreTake(SemaphoreHandle_t s, TickType_t t) { (void)s; (void)t; return pdFAIL; }
BaseType_t xQueueSend(QueueHandle_t q, const void *p, TickType_t t)
{ (void)q; (void)p; (void)t; return pdFAIL; }
BaseType_t xQueueReceive(QueueHandle_t q, void *p, TickType_t t)
{
    assert(q && p && s_running == s_labCtrl);
    if (s_reportReady) { assert(t == 200U); longjmp(s_taskExit, 1); }
    assert(t == 2000U);
    return pdFAIL;
}

static void CheckReport(const char *expectSbus, const char *expectJy)
{
    s_reportReady = false;
    s_running = s_labCtrl;
    if (setjmp(s_taskExit) == 0) { s_running->entry(NULL); }
    s_running = NULL;
    assert(s_reportReady && strstr(s_report, expectSbus) && strstr(s_report, expectJy));
}
UBaseType_t uxQueueMessagesWaiting(QueueHandle_t q) { (void)q; return 0U; }
bool UartRx_Stop(uint8_t port) { (void)port; return false; }
#endif

static void CheckSbus(void)
{
    uint8_t data[25] = {0x0F, 0xAB, 0x03};
    SbusFrame copy;
    assert(RunControl(s_sbusCtrl) == portMAX_DELAY && Sbus_GetSnapshot(&copy) == SBUS_WAITING);
    assert(!Sbus_Read(&copy, 20U));
    s_ticks = UINT32_MAX - 5U;
    s_parse[3](s_context[3], data, 12U);
    assert(s_sbusCtrl->notifications == 0U);
    assert(!Sbus_Read(&copy, 20U));
    s_parse[3](s_context[3], &data[12], 13U);
    s_ticks = 4U;
    assert(s_sbusCtrl->notifications == 1U);
    assert(RunControl(s_sbusCtrl) == 41U && Sbus_GetSnapshot(&copy) == SBUS_READY);
    assert(Sbus_Read(&copy, 10U) && copy.channels[0] == 939U);
    assert(!Sbus_Read(&copy, 9U));
    s_ticks += 41U;
    assert(RunControl(s_sbusCtrl) == portMAX_DELAY && Sbus_GetSnapshot(&copy) == SBUS_TIMEOUT);
    assert(Sbus_Read(&copy, 60U) && !Sbus_Read(&copy, 50U));
    /* 超时后即使系统 tick 又接近旧帧时刻，默认快照也不能恢复 READY。 */
    s_ticks = UINT32_MAX - 4U;
    assert(Sbus_GetSnapshot(&copy) == SBUS_TIMEOUT && !Sbus_Read(&copy, 50U));
    data[23] = 0x04U;
    s_parse[3](s_context[3], data, 25U);
    assert(RunControl(s_sbusCtrl) == 51U && Sbus_GetSnapshot(&copy) == SBUS_FRAME_LOST);
    data[23] = 0x0CU;
    s_parse[3](s_context[3], data, 25U);
    assert(RunControl(s_sbusCtrl) == 51U && Sbus_GetSnapshot(&copy) == SBUS_FAILSAFE);
    assert(!Sbus_Read(&copy, 20U) && copy.failsafe && copy.frameLost);
    data[23] = 0U;
    s_parse[3](s_context[3], data, 25U);
    s_parse[3](s_context[3], data, 12U);
    RunRx(3U, true);
    s_parse[3](s_context[3], &data[12], 13U);
    assert(!Sbus_Read(&copy, 20U));
    assert(RunControl(s_sbusCtrl) == portMAX_DELAY && Sbus_GetSnapshot(&copy) == SBUS_WAITING);
}

static Jy901sSnapshot Snapshot(void)
{
    Jy901sSnapshot snapshot;
    Jy901s_GetSnapshot(&snapshot);
    return snapshot;
}

static void CheckJy901s(void)
{
    uint8_t burst[] = {0x55,0x53,0,0x20,0,0xF0,0,0x40,0,0,0xF8,
                       0x55,0x5F,0x34,0x12,0xCD,0xAB,0x55,0x55,0,0x80,0x9C};
    const uint8_t read[] = {0xFF,0xAA,0x27,0x3D,0};
    const uint8_t unlock[] = {0xFF,0xAA,0x69,0x88,0xB5};
    Jy901sData copy;
    s_accept = true;
    s_ticks = UINT32_MAX - 100U;
    assert(RunControl(s_jyCtrl) == portMAX_DELAY && !Snapshot().angleValid && !s_submits);
    assert(!Jy901s_Read(&copy));
    s_parse[0](s_context[0], burst, 8U);
    assert(!s_jyCtrl->notifications);
    assert(!Jy901s_Read(&copy));
    s_parse[0](s_context[0], &burst[8], sizeof(burst) - 8U);
    assert(Jy901s_Read(&copy) && copy.frames == 2U && copy.registerFrames == 1U);
    assert(copy.angleDeg[1] == -22.5F && copy.registers[0] == 0x1234U);
    /* 同一批内的旧 0x5F 不得当成新请求的回包。 */
    assert(s_jyCtrl->notifications == 1U && RunControl(s_jyCtrl) == 200U);
    assert(Snapshot().angleValid && Snapshot().readState == JY901S_READ_WAITING);
    assert(s_submits == 1U && !memcmp(s_sent, read, 5U));
#if APP_TEST_ENABLE
    CheckReport("SBUS WAITING", "JY901S angle=VALID roll=45.00 pitch=-22.50 yaw=90.00");
#endif
    assert(!Jy901s_ReadRegisters(0x34U, 0U));
    assert(!Jy901s_SendCommand(JY901S_REG_READ, 0x34U, 0U) && s_submits == 1U);
    burst[3] = 0x40U;
    s_parse[0](s_context[0], burst, 11U);
    assert(Snapshot().data.frames == 2U && Snapshot().data.angleDeg[0] == 45.0F);
    assert(!s_jyCtrl->notifications);
    s_ticks += 150U;
    s_parse[0](s_context[0], burst + 11U, 11U);
    assert(RunControl(s_jyCtrl) == 151U && Snapshot().readState == JY901S_READ_RECEIVED);
    s_ticks += 151U;
    assert(!Snapshot().angleValid); /* 控制任务尚未获得 CPU。 */
    assert(RunControl(s_jyCtrl) == portMAX_DELAY && !Snapshot().angleValid);
    s_ticks = UINT32_MAX - 99U;
    assert(!Snapshot().angleValid);
    burst[3] = 0x20U;
    s_parse[0](s_context[0], burst, 11U);
    assert(RunControl(s_jyCtrl) == 301U && Snapshot().angleValid && s_submits == 1U);
    assert(Jy901s_ReadRegisters(0x3DU, 0U));
    assert(RunControl(s_jyCtrl) == 200U);
    s_ticks += 200U;
    assert(RunControl(s_jyCtrl) == 101U && Snapshot().readState == JY901S_READ_TIMEOUT);
    ++s_ticks;
    s_parse[0](s_context[0], burst + 11U, 11U);
    assert(RunControl(s_jyCtrl) == 100U && Snapshot().readState == JY901S_READ_TIMEOUT);
    s_replyDuringSubmit = burst + 11U;
    assert(Jy901s_ReadRegisters(0x3DU, 0U));
    assert(RunControl(s_jyCtrl) == 98U && Snapshot().readState == JY901S_READ_RECEIVED);
    s_parse[0](s_context[0], burst, 5U);
    RunRx(0U, true);
    s_parse[0](s_context[0], burst + 5, 6U);
    assert(!Jy901s_Read(&copy));
    assert(RunControl(s_jyCtrl) == portMAX_DELAY && !Snapshot().angleValid);
    s_accept = false;
    assert(!Jy901s_ReadRegisters(0x3DU, 0U));
    assert(Snapshot().readState == JY901S_READ_REJECTED);
    assert(!memcmp(s_sent, read, 5U) && s_timeout == 0U);
    s_accept = true;
    assert(Jy901s_SendCommand(JY901S_REG_UNLOCK, JY901S_UNLOCK_KEY, 7U));
    assert(!memcmp(s_sent, unlock, 5U) && s_timeout == 7U);
}

int main(int argc, char **argv)
{
    (void)argv;
    assert(!Jy901s_ReadRegisters(0x3DU, 0U));
    assert(!Jy901s_Read(NULL) && !Sbus_Read(NULL, 1U));
    assert(Sbus_GetSnapshot(NULL) == SBUS_WAITING);
    Jy901s_GetSnapshot(NULL);
    if (argc > 1)
    {
        assert(Sbus_Init() == pdPASS);
        assert(s_tasks == 2U && s_rxMask == 8U && s_started == 8U && !s_txMask);
        assert(!s_jyRx && !s_jyTx && !s_jyCtrl);
        assert(Jy901s_Init() == pdPASS);
    }
    else
    {
        assert(Jy901s_Init() == pdPASS);
        assert(s_tasks == 3U && s_rxMask == 1U && s_started == 1U && s_txMask == 1U);
        assert(!s_sbusRx && !s_sbusCtrl);
        assert(Sbus_Init() == pdPASS);
    }
    assert(s_tasks == 5U && s_started == 9U && s_txMask == 1U);
    assert(s_sbusRx && s_sbusCtrl && s_jyRx && s_jyTx && s_jyCtrl);
#if (APP_TEST_ENABLE == 1)
    assert(LabTest_Init() == pdPASS);
#endif
    assert(s_txMask == (APP_TEST_ENABLE ? 3U : 1U));
    assert(s_started == s_rxMask && s_rxMask == (s_txMask | 8U));
    assert(s_tasks == 5U + 4U * APP_TEST_ENABLE);
    RunRx(0U, false);
    RunRx(3U, false);
    assert(s_parse[0] && s_parse[3] && s_context[0] != s_context[3]);
    assert(s_txObjects[0]->task->argument == s_txObjects[0]);
    CheckSbus();
    s_stopped = 0U;
    s_stopping = true;
    assert(!Jy901s_ReadRegisters(0x3DU, 0U) && s_submits == 0U);
    s_stopping = false;
    CheckJy901s();
    assert(s_restarts == 2U && s_delays == 2U);
#if APP_TEST_ENABLE
    CheckReport("SBUS WAITING", "JY901S angle=WAITING");
#endif
    assert(s_locked == 0U);
    printf("PASS: independent APPs, notifications and TX (LabTest=%d first=%s)\n",
           APP_TEST_ENABLE, argc > 1 ? "SBUS" : "JY901S");
    return 0;
}

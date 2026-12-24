/**
 * @file instance_test.c
 * @brief 验证真实注册入口、任务后端和 ring 的协作行为。
 * @note 前端硬件及 FreeRTOS 使用确定性替身；每个用例在独立进程执行。
 */
#include "uart.h"
#include "uart_rx_frontend.h"
#include "data_structure/ring_buffer.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct
{
    uint8_t uart;
    struct ring_buf *ring;
    uint8_t bytes[256];
    uint32_t count;
    uint32_t calls;
    bool stopInside;
    bool injectInside;
} Parser;

typedef struct
{
    UartRx_Object objects[2];
    struct ring_buf rings[2];
    uint8_t buffers[2][64];
    StaticSemaphore_t semaphores[2];
    StaticTask_t tasks[2];
    StackType_t stacks[2][128];
    UartRx_Resources resources[2];
    UartRx_Config configs[2];
    Parser parsers[2];
} Fixture;

static Fixture s_fixture;
static uint32_t s_criticalDepth;
static uint32_t s_startCalls[2];
static uint32_t s_stopCalls[2];
static uint32_t s_blockCalls[2];
static uint32_t s_ringBytesAtStop;
static bool s_failStart;
static bool s_failCreate;
static bool s_failWake;
static bool s_running;
static uint32_t s_taskCount;
static bool s_deferStop;
static const uint8_t *s_incoming;
static uint32_t s_incomingSize;
static void (*s_waitHook)(SemaphoreHandle_t semaphore);

static unsigned PortIndex(uint8_t uart)
{
    assert((uart == 1U) || (uart == 3U));
    return uart == 1U ? 0U : 1U;
}

void Mock_EnterCritical(void)
{
    ++s_criticalDepth;
}

void Mock_ExitCritical(void)
{
    assert(s_criticalDepth > 0U);
    --s_criticalDepth;
}

void vTaskDelay(TickType_t ticks)
{
    assert(s_criticalDepth == 0U && s_deferStop);
    assert(ticks == 1U);
}

BaseType_t xTaskGetSchedulerState(void)
{
    return s_running ? taskSCHEDULER_RUNNING : taskSCHEDULER_NOT_STARTED;
}

SemaphoreHandle_t xSemaphoreCreateBinaryStatic(StaticSemaphore_t *storage)
{
    memset(storage, 0, sizeof(*storage));
    return s_failWake ? NULL : storage;
}

static void RxEntry(void *argument)
{
    (void)argument;
    assert(false);
}

TaskHandle_t xTaskCreateStatic(TaskFunction_t entry, const char *name, uint32_t words,
    void *argument, UBaseType_t priority, StackType_t *stack, StaticTask_t *task)
{
    Parser *parser = argument;
    unsigned index = PortIndex(parser->uart);
    assert(entry == RxEntry && priority == 5U && words == 128U && name);
    assert(stack == s_fixture.stacks[index] && task == &s_fixture.tasks[index]);
    assert(UartRx_GetState(parser->uart) == UART_RX_UNINITIALIZED);
    if (s_failCreate) { return NULL; }
    task->entry = entry;
    task->argument = argument;
    ++s_taskCount;
    return task;
}

BaseType_t xSemaphoreGive(SemaphoreHandle_t semaphore)
{
    BaseType_t result = semaphore->token == 0U ? pdTRUE : pdFALSE;
    semaphore->token = 1U;
    ++semaphore->gives;
    return result;
}

BaseType_t xSemaphoreGiveFromISR(SemaphoreHandle_t semaphore, BaseType_t *woken)
{
    *woken = pdFALSE;
    return xSemaphoreGive(semaphore);
}

UBaseType_t uxSemaphoreGetCount(SemaphoreHandle_t semaphore)
{
    return semaphore->token;
}

BaseType_t xSemaphoreTake(SemaphoreHandle_t semaphore, TickType_t ticks)
{
    if ((semaphore->token == 0U) && (ticks != 0U))
    {
        void (*hook)(SemaphoreHandle_t) = s_waitHook;
        assert(s_criticalDepth == 0U);
        assert(hook != NULL);
        s_waitHook = NULL;
        hook(semaphore);
    }
    if (semaphore->token == 0U)
    {
        return pdFALSE;
    }
    semaphore->token = 0U;
    ++semaphore->takes;
    return pdTRUE;
}

/* 使用 UART1 和 UART3 检查非连续实例号。 */
bool UartRxFrontend_Init(UartRxFrontend *self, uint8_t uartInstance,
                         struct ring_buf *ring, SemaphoreHandle_t wake)
{
    if ((uartInstance != 1U) && (uartInstance != 3U))
    {
        return false;
    }
    self->ring = ring;
    assert(wake != NULL);
    self->wake = wake;
    self->receiveAllowed = false;
    self->lastDmaPosition = 0U;
    self->dmaLogicChannel = (uint32_t)PortIndex(uartInstance);
    return true;
}

bool UartRxFrontend_Start(UartRxFrontend *self)
{
    assert(s_criticalDepth == 0U);
    ++s_startCalls[self->dmaLogicChannel];
    self->receiveAllowed = true;
    return !s_failStart;
}

void UartRxFrontend_BlockRequests(UartRxFrontend *self)
{
    assert(s_criticalDepth != 0U);
    ++s_blockCalls[self->dmaLogicChannel];
    self->receiveAllowed = false;
}

bool UartRxFrontend_Stop(UartRxFrontend *self)
{
    assert(s_criticalDepth == 0U);
    assert(!self->receiveAllowed);
    ++s_stopCalls[self->dmaLogicChannel];
    if (s_deferStop)
    {
        return false;
    }
    s_ringBytesAtStop = ring_buf_size_get(self->ring);
    self->lastDmaPosition = 0U;
    return true;
}

UartRxFrontend_Result UartRxFrontend_HandleInterrupt(UartRxFrontend *self,
                                                     UartRxFrontend_Event event,
                                                     BaseType_t *taskWoken)
{
    (void)event;
    if (self->receiveAllowed)
    {
        assert(ring_buf_put(self->ring, s_incoming, s_incomingSize) == s_incomingSize);
        (void)xSemaphoreGiveFromISR(self->wake, taskWoken);
    }
    return UART_RX_FRONTEND_HANDLED;
}

static void Submit(uint8_t uart, const uint8_t *bytes, uint32_t size)
{
    s_incoming = bytes;
    s_incomingSize = size;
    UartRx_HandleInterrupt(uart, UART_RX_FRONTEND_DMA_PROGRESS);
}

static void Capture(void *context, const uint8_t *data, uint32_t size)
{
    Parser *parser = context;
    uint8_t *current;
    uint32_t available;
    static const uint8_t extra[] = {0xD0U, 0xD1U, 0xD2U};

    assert(s_criticalDepth == 0U);
    available = ring_buf_get_ptr(parser->ring, &current, 0U);
    assert(current == data);
    assert(available == size);
    assert(parser->count + size <= sizeof(parser->bytes));
    memcpy(&parser->bytes[parser->count], data, size);
    parser->count += size;
    ++parser->calls;
    if (parser->stopInside)
    {
        uint32_t retained = ring_buf_size_get(parser->ring);
        assert(UartRx_Stop(parser->uart));
        assert(UartRx_GetState(parser->uart) == UART_RX_STOPPING);
        Submit(parser->uart, extra, sizeof(extra));
        assert(ring_buf_size_get(parser->ring) == retained);
    }
    if (parser->injectInside)
    {
        parser->injectInside = false;
        Submit(parser->uart, extra, sizeof(extra));
        assert(memcmp(data, &parser->bytes[parser->count - size], size) == 0);
    }
}

static void Prepare(uint32_t ringSize)
{
    unsigned index;
    memset(&s_fixture, 0, sizeof(s_fixture));
    for (index = 0U; index < 2U; ++index)
    {
        UartRx_Config *config = &s_fixture.configs[index];
        s_fixture.resources[index] = (UartRx_Resources){
            &s_fixture.objects[index], &s_fixture.rings[index], s_fixture.buffers[index], ringSize,
            &s_fixture.semaphores[index], &s_fixture.tasks[index], s_fixture.stacks[index], 128U
        };
        config->uartInstance = index == 0U ? 1U : 3U;
        config->taskName = "Sensor";
        config->priority = 5U;
        config->taskEntry = RxEntry;
        config->taskArgument = &s_fixture.parsers[index];
        s_fixture.parsers[index].uart = config->uartInstance;
        s_fixture.parsers[index].ring = &s_fixture.rings[index];
    }
}

static void Register(void)
{
    assert(UartRx_Init(&s_fixture.resources[0], &s_fixture.configs[0]));
    assert(UartRx_GetState(3U) == UART_RX_UNINITIALIZED);
    assert(UartRx_Init(&s_fixture.resources[1], &s_fixture.configs[1]));
    assert(UartRx_GetState(1U) == UART_RX_STOPPED);
    assert(UartRx_GetState(3U) == UART_RX_STOPPED);
    assert(s_fixture.objects[0].frontend.wake == s_fixture.objects[0].backend.wake);
    assert(s_fixture.objects[1].frontend.wake == s_fixture.objects[1].backend.wake);
    assert(s_fixture.objects[0].frontend.wake != s_fixture.objects[1].frontend.wake);
}

static void Process(uint8_t uart)
{
    UartRx_Process(uart, Capture, &s_fixture.parsers[PortIndex(uart)]);
    assert(s_criticalDepth == 0U);
}

static void Start(uint8_t uart)
{
    assert(UartRx_Start(uart));
    assert(UartRx_GetState(uart) == UART_RX_STARTING);
    Process(uart);
    assert(UartRx_GetState(uart) == UART_RX_RUNNING);
}

static void TestUnregistered(void)
{
    assert(UartRx_GetState(1U) == UART_RX_UNINITIALIZED);
    assert(!UartRx_Start(1U));
    assert(!UartRx_Stop(1U));
    UartRx_HandleInterrupt(1U, UART_RX_FRONTEND_IDLE);
}

static void TestSparsePorts(void)
{
    static const uint8_t first[] = {1U, 3U, 5U};
    static const uint8_t second[] = {2U, 4U};
    Prepare(64U);
    Register();
    /* 初始化复制配置值，临时描述数组不参与后续查找。 */
    memset(s_fixture.configs, 0, sizeof(s_fixture.configs));
    Start(1U);
    Start(3U);
    Submit(1U, first, sizeof(first));
    Submit(3U, second, sizeof(second));
    Process(3U);
    assert(s_fixture.parsers[0].count == 0U);
    assert(ring_buf_size_get(&s_fixture.rings[0]) == sizeof(first));
    Process(1U);
    assert(memcmp(s_fixture.parsers[0].bytes, first, sizeof(first)) == 0);
    assert(memcmp(s_fixture.parsers[1].bytes, second, sizeof(second)) == 0);
    assert(UartRx_GetState(2U) == UART_RX_UNINITIALIZED);
    assert(!UartRx_Start(2U));
}

static void TestDuplicateUart(void)
{
    Prepare(64U);
    assert(UartRx_Init(&s_fixture.resources[0], &s_fixture.configs[0]));
    s_fixture.configs[1].uartInstance = 1U;
    assert(!UartRx_Init(&s_fixture.resources[1], &s_fixture.configs[1]));
    Start(1U);
    assert(s_fixture.objects[0].frontend.receiveAllowed);
}

static void TestDuplicateObject(void)
{
    static const uint8_t bytes[] = {9U, 8U};
    Prepare(64U);
    assert(UartRx_Init(&s_fixture.resources[0], &s_fixture.configs[0]));
    assert(UartRx_Start(1U));
    assert(!UartRx_Init(&s_fixture.resources[0], &s_fixture.configs[1]));
    assert(UartRx_GetState(3U) == UART_RX_UNINITIALIZED);
    assert(UartRx_Init(&s_fixture.resources[1], &s_fixture.configs[1]));
    assert(UartRx_GetState(1U) == UART_RX_STARTING);
    Process(1U);
    Submit(1U, bytes, sizeof(bytes));
    Process(1U);
    assert(s_fixture.parsers[0].count == sizeof(bytes));
    assert(memcmp(s_fixture.parsers[0].bytes, bytes, sizeof(bytes)) == 0);
    assert(UartRx_GetState(3U) == UART_RX_STOPPED);
}

static void TestDuplicateRing(void)
{
    Prepare(64U);
    assert(UartRx_Init(&s_fixture.resources[0], &s_fixture.configs[0]));
    s_fixture.resources[1].ring = s_fixture.resources[0].ring;
    assert(!UartRx_Init(&s_fixture.resources[1], &s_fixture.configs[1]));
    assert(UartRx_GetState(3U) == UART_RX_UNINITIALIZED);
    Start(1U);
}

static void TestDuplicateWake(void)
{
    Prepare(64U);
    assert(UartRx_Init(&s_fixture.resources[0], &s_fixture.configs[0]));
    s_fixture.resources[1].wake = s_fixture.resources[0].wake;
    assert(!UartRx_Init(&s_fixture.resources[1], &s_fixture.configs[1]));
    assert(UartRx_GetState(3U) == UART_RX_UNINITIALIZED);
    Start(1U);
}

static void TestUnsupportedPort(void)
{
    Prepare(64U);
    assert(UartRx_Init(&s_fixture.resources[0], &s_fixture.configs[0]));
    s_fixture.configs[1].uartInstance = 2U;
    assert(!UartRx_Init(&s_fixture.resources[1], &s_fixture.configs[1]));
    assert(UartRx_GetState(2U) == UART_RX_UNINITIALIZED);
    s_fixture.configs[1].uartInstance = 5U;
    assert(!UartRx_Init(&s_fixture.resources[1], &s_fixture.configs[1]));
    assert(UartRx_GetState(5U) == UART_RX_UNINITIALIZED);
    assert(!UartRx_Start(UINT8_MAX));
    UartRx_HandleInterrupt(UINT8_MAX, UART_RX_FRONTEND_IDLE);
    Start(1U);
}

static void TestCreationFailures(void)
{
    UartRx_Config *cfg = &s_fixture.configs[0];
    UartRx_Resources *res = &s_fixture.resources[0];
    Prepare(64U);
    assert(!UartRx_Init(NULL, cfg) && !UartRx_Init(res, NULL));
    s_running = true;
    assert(!UartRx_Init(res, cfg));
    s_running = false;
    cfg->taskEntry = NULL;
    assert(!UartRx_Init(res, cfg));
    cfg->taskEntry = RxEntry;
    cfg->priority = configMAX_PRIORITIES;
    assert(!UartRx_Init(res, cfg));
    cfg->priority = 5U;
    s_failWake = true;
    assert(!UartRx_Init(res, cfg));
    assert(UartRx_GetState(1U) == UART_RX_UNINITIALIZED && s_taskCount == 0U);
    s_failWake = false;
    s_failCreate = true;
    assert(!UartRx_Init(res, cfg));
    assert(!UartRx_Start(1U) && s_taskCount == 0U);
    s_failCreate = false;
    assert(UartRx_Init(res, cfg));
    assert(res->object->task->argument == cfg->taskArgument);
    s_fixture.resources[1].stack = res->stack;
    assert(!UartRx_Init(&s_fixture.resources[1], &s_fixture.configs[1]));
    assert(s_taskCount == 1U);
    Start(1U);
}

static void TestAsyncControl(void)
{
    static const uint8_t bytes[] = {1U, 2U};
    Prepare(64U);
    Register();
    assert(UartRx_Start(1U));
    assert(s_startCalls[0] == 0U);
    assert(!UartRx_Start(1U));
    Process(1U);
    assert(s_startCalls[0] == 1U);
    Submit(1U, bytes, sizeof(bytes));
    assert(UartRx_Stop(1U));
    assert(s_blockCalls[0] == 1U);
    assert(s_stopCalls[0] == 0U);
    assert(!UartRx_Stop(1U));
    Process(1U);
    assert(UartRx_GetState(1U) == UART_RX_STOPPED);
    assert(s_stopCalls[0] == 1U);
    assert(s_fixture.parsers[0].count == 0U);
    assert(ring_buf_is_empty(&s_fixture.rings[0]));
    Start(1U);
    assert(s_startCalls[0] == 2U);
    assert(s_fixture.objects[0].frontend.wake == &s_fixture.semaphores[0]);
}

static void TestCoalescedWake(void)
{
    static const uint8_t first[] = {1U, 2U};
    static const uint8_t second[] = {3U, 4U, 5U};
    static const uint8_t expected[] = {1U, 2U, 3U, 4U, 5U};
    Prepare(64U);
    Register();
    Start(1U);
    Submit(1U, first, sizeof(first));
    Submit(1U, second, sizeof(second));
    assert(s_fixture.semaphores[0].token == 1U);
    Process(1U);
    assert(s_fixture.parsers[0].count == sizeof(expected));
    assert(memcmp(s_fixture.parsers[0].bytes, expected, sizeof(expected)) == 0);
    assert(ring_buf_is_empty(&s_fixture.rings[0]));
}

static void TestRingWrap(void)
{
    static const uint8_t bytes[] = {10U, 11U, 12U, 13U, 14U, 15U};
    Prepare(8U);
    Register();
    Start(1U);
    Submit(1U, bytes, sizeof(bytes));
    Process(1U);
    s_fixture.parsers[0].count = 0U;
    s_fixture.parsers[0].calls = 0U;
    Submit(1U, bytes, sizeof(bytes));
    Process(1U);
    assert(s_fixture.parsers[0].count == 2U);
    Process(1U);
    assert(s_fixture.parsers[0].count == sizeof(bytes));
    assert(s_fixture.parsers[0].calls == 2U);
    assert(memcmp(s_fixture.parsers[0].bytes, bytes, sizeof(bytes)) == 0);
    assert(ring_buf_is_empty(&s_fixture.rings[0]));
}

static void TestStopInsideParser(void)
{
    static const uint8_t bytes[] = {10U, 11U, 12U, 13U, 14U, 15U};
    Prepare(8U);
    Register();
    Start(1U);
    Submit(1U, bytes, sizeof(bytes));
    Process(1U);
    s_fixture.parsers[0].count = 0U;
    s_fixture.parsers[0].calls = 0U;
    s_fixture.parsers[0].stopInside = true;
    Submit(1U, bytes, sizeof(bytes));
    Process(1U);
    assert(s_fixture.parsers[0].count == 2U);
    assert(s_fixture.parsers[0].calls == 1U);
    assert(s_ringBytesAtStop == 4U);
    assert(UartRx_GetState(1U) == UART_RX_STOPPED);
    assert(ring_buf_is_empty(&s_fixture.rings[0]));
    assert(s_startCalls[0] == 1U);
}

static void TestProducerDuringParser(void)
{
    static const uint8_t bytes[] = {1U, 2U, 3U};
    static const uint8_t expected[] = {1U, 2U, 3U, 0xD0U, 0xD1U, 0xD2U};
    Prepare(64U);
    Register();
    Start(1U);
    s_fixture.parsers[0].injectInside = true;
    Submit(1U, bytes, sizeof(bytes));
    Process(1U);
    assert(ring_buf_size_get(&s_fixture.rings[0]) == 3U);
    Process(1U);
    assert(s_fixture.parsers[0].count == sizeof(expected));
    assert(memcmp(s_fixture.parsers[0].bytes, expected, sizeof(expected)) == 0);
}

static void InjectAtWait(SemaphoreHandle_t semaphore)
{
    static const uint8_t bytes[] = {31U, 32U};
    assert(semaphore == &s_fixture.semaphores[0]);
    Submit(1U, bytes, sizeof(bytes));
}

static void StopAtWait(SemaphoreHandle_t semaphore)
{
    assert(semaphore == &s_fixture.semaphores[0]);
    assert(UartRx_Stop(1U));
}

static void TestWakeAfterWait(void)
{
    Prepare(64U);
    Register();
    Start(1U);
    s_waitHook = InjectAtWait;
    Process(1U);
    assert(s_waitHook == NULL);
    assert(s_fixture.parsers[0].count == 2U);
    assert(s_fixture.parsers[0].bytes[0] == 31U);
    s_waitHook = StopAtWait;
    Process(1U);
    assert(s_waitHook == NULL);
    assert(UartRx_GetState(1U) == UART_RX_STOPPED);
}

typedef struct
{
    const char *name;
    void (*run)(void);
} TestCase;

/** 启动未完成不等于硬件已停稳，公共状态须等实际收尾完成。 */
static void TestStartRequiresCleanup(void)
{
    Prepare(64U);
    Register();
    s_failStart = true;
    s_deferStop = true;
    assert(UartRx_Start(1U));
    Process(1U);
    assert(UartRx_GetState(1U) == UART_RX_STOPPING);
    assert(!s_fixture.objects[0].frontend.receiveAllowed);
    assert(!UartRx_Start(1U));
    Process(1U);
    assert(UartRx_GetState(1U) == UART_RX_STOPPING);
    s_deferStop = false;
    Process(1U);
    assert(UartRx_GetState(1U) == UART_RX_STOPPED);
    s_failStart = false;
    Start(1U);
}

int main(int argc, char **argv)
{
    static const TestCase cases[] =
    {
        {"unregistered", TestUnregistered},
        {"sparse-ports-independent", TestSparsePorts},
        {"duplicate-uart-rejected", TestDuplicateUart},
        {"duplicate-object-rejected-and-retry", TestDuplicateObject},
        {"duplicate-ring-rejected", TestDuplicateRing},
        {"duplicate-wake-rejected", TestDuplicateWake},
        {"unsupported-port-not-registered", TestUnsupportedPort},
        {"creation-failure-and-retry", TestCreationFailures},
        {"async-start-stop-restart", TestAsyncControl},
        {"start-requires-confirmed-cleanup", TestStartRequiresCleanup},
        {"coalesced-binary-wake", TestCoalescedWake},
        {"ring-wrap-without-new-wake", TestRingWrap},
        {"stop-inside-parser", TestStopInsideParser},
        {"producer-during-parser", TestProducerDuringParser},
        {"data-and-stop-wake-blocked-task", TestWakeAfterWait}
    };
    size_t index;
    assert(argc == 2);
    for (index = 0U; index < sizeof(cases) / sizeof(cases[0]); ++index)
    {
        if (strcmp(argv[1], "--list") == 0)
        {
            puts(cases[index].name);
        }
        else if (strcmp(argv[1], cases[index].name) == 0)
        {
            cases[index].run();
            printf("PASS: %s\n", cases[index].name);
            return 0;
        }
    }
    return strcmp(argv[1], "--list") == 0 ? 0 : 1;
}

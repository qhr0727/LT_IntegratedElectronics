/**
 * @file lab_test.c
 * @brief UART1 空闲时输出 SBUS 和 JY901S 状态，收到实验命令后执行双向验收。
 * @details RX 独占接收解析，TX 独占发送收尾。控制任务和第二个生产者并发提交，
 *          仅控制任务发送就绪、结果和状态报文。执行实验期间暂停周期上报。
 */
#include "lab_test.h"

#if (APP_TEST_ENABLE == 1)
#include <string.h>

#include "can_bench.h"
#include "sensor_report.h"
#include "task.h"
#include "uart_channels.h"
#include "uart_lab_protocol.h"

#if defined(CONFIG_CAN_LAB_ENABLE) && (CONFIG_CAN_LAB_ENABLE == 1)
#include "can_stress.h"
BUILD_ASSERT(sizeof(CanStressReport) <= UART_TX_BLOCK_CAPACITY, "CAN report exceeds UART block");
BUILD_ASSERT(sizeof(CanStressDiag) <= UART_TX_BLOCK_CAPACITY, "CAN diag exceeds UART block");
BUILD_ASSERT(sizeof(CanStressFifoReport) <= UART_TX_BLOCK_CAPACITY, "CTF1 exceeds UART block");
#endif

#define LAB_UART_CHANNEL APP_UART_HOST
#define LAB_INVALID_UART  UINT8_MAX

#define BLOCKS           (5U)
#define RING_SIZE        (2048U)
#define STACK_WORDS      (640U)
#define COMMAND_DEPTH    (4U)
#define PRODUCER_BYTES   (64U)
#define TX_STALL_MS      (500U)
#define RX_STALL_MS      (1000U)
#define RX_QUIET_MS      (25U)
#define STATUS_PERIOD_MS (200U)
#define LAB_QUIET_MS     (2000U)
#define FLAG_TX          (1U << 0U)
#define FLAG_RX          (1U << 1U)
#define FLAG_POOL        (1U << 2U)
#define FLAG_STATE       (1U << 3U)
#define FLAG_CAPACITY    (1U << 4U)
#define FLAG_WORKER      (1U << 5U)
#define FLAG_API         (1U << 6U)
#define FLAG_COMMAND     (1U << 7U)

typedef struct
{
    uint32_t submitted;
    bool failed;
} Producer;

typedef struct
{
    StaticTask_t storage;
    StackType_t stack[STACK_WORDS];
    TaskHandle_t handle;
} LabTask;

enum { CONTROL_TASK, OTHER_TASK, TASK_COUNT };
enum { LAB_SOURCE_CONTROL = 1, LAB_SOURCE_PEER = 2 };

UART_RX_DEFINE(s_labRx, RING_SIZE, STACK_WORDS);
UART_TX_DEFINE(s_labTx, BLOCKS, STACK_WORDS);

static LabTask s_tasks[TASK_COUNT];
static StaticSemaphore_t s_startWorker, s_endWorker, s_releaseRx;
static StaticQueue_t s_commandQueue;
static uint8_t s_commandData[COMMAND_DEPTH * sizeof(LabCommand)];
static QueueHandle_t s_commands;
static SemaphoreHandle_t s_begin, s_finished, s_resume;

/* 控制任务通过信号量移交命令。生产者完成后才允许更新下一条命令。 */
static LabCommand s_job;
static Producer s_other;
static LabDecoder s_decoder;
static LabStream s_stream;
static volatile bool s_raw;
static volatile uint32_t s_overlap;
static volatile TickType_t s_lastRx;
static bool s_hold;
static volatile uint32_t s_lostCommands;
static volatile LabReply s_lastReply;

/* 仅在 UART1 实验中读取资源占用量。RX 中断可能同时提交数据。 */
static uint32_t BufferedBytes(void)
{
    uint32_t bytes;

    taskENTER_CRITICAL();
    bytes = ring_buf_size_get(&s_labRx.object->ring);
    taskEXIT_CRITICAL();
    return bytes;
}

static uint32_t FreeBlocks(void)
{
    return uxQueueMessagesWaiting(s_labTx.object->freeQueue);
}

static uint32_t QueuedBlocks(void)
{
    return uxQueueMessagesWaiting(s_labTx.object->readyQueue);
}

/** @brief RX 任务只负责消费。原始数据模式下，即使内容等于命令也不执行。 */
static void Parse(void *context, const uint8_t *data, size_t size)
{
    LabDecoder *decoder = context;
    LabCommand command;
    uint32_t i;

    if (s_raw)
    {
        if (FreeBlocks() < BLOCKS)
        {
            s_overlap += size;
        }
        Lab_Check(&s_stream, data, size);
        s_lastRx = xTaskGetTickCount();
        return;
    }
    for (i = 0U; i < size; ++i)
    {
        if (Lab_Decode(decoder, data[i], &command))
        {
            if (xQueueSend(s_commands, &command, 0U) != pdPASS)
            {
                ++s_lostCommands;
            }
            else if (command.mode == LAB_HOLD)
            {
                s_hold = true;
            }
            else if (command.mode == LAB_PARSER_STOP)
            {
                (void)UartRx_Stop(LAB_UART_CHANNEL);
            }
        }
    }
}

static void RxTask(void *argument)
{
    for (;;)
    {
        UartRx_Process(LAB_UART_CHANNEL, Parse, argument);
        if (s_hold)
        {
            /* 解析返回后才暂停消费，预留完整 ring 给 ISR，测试饱和及恢复。 */
            s_hold = false;
            (void)xSemaphoreTake(s_resume, pdMS_TO_TICKS(3000U));
        }
    }
}

/** @brief 一笔载荷只提交一次，空闲块由 TX 任务归还，等待超时则终止本生产者。 */
static bool Submit(Producer *producer, uint8_t *data, uint32_t size)
{
    if (!UartTx_Submit(LAB_UART_CHANNEL, data, size, pdMS_TO_TICKS(TX_STALL_MS)))
    {
        producer->failed = true;
        return false;
    }
    producer->submitted += size;
    /* 主动覆写源数组，线上数据必须来自池中副本。 */
    (void)memset(data, 0xCC, size);
    return true;
}

/** @brief 同一路的两个生产者各自编号。主机允许跨任务交错，逐包检查归属和顺序。 */
static void Produce(const LabCommand *cmd, Producer *result, uint8_t source)
{
    uint8_t data[PRODUCER_BYTES];
    uint32_t seq;
    uint32_t i;

    for (seq = 0U; seq < cmd->param; ++seq)
    {
        data[0] = source;
        data[1] = (uint8_t)seq;
        data[2] = (uint8_t)(seq >> 8U);
        for (i = 3U; i < sizeof(data); ++i)
        {
            data[i] = Lab_Byte(cmd->seed ^ source, LAB_PATTERN_PSEUDORANDOM,
                               seq * PRODUCER_BYTES + i);
        }
        if (!Submit(result, data, sizeof(data)))
        {
            return;
        }
        taskYIELD();
    }
}

static void OtherTask(void *argument)
{
    (void)argument;
    for (;;)
    {
        (void)xSemaphoreTake(s_begin, portMAX_DELAY);
#if defined(CONFIG_CAN_LAB_ENABLE) && (CONFIG_CAN_LAB_ENABLE == 1)
        if (s_job.mode == LAB_CAN)
        {
            CanStress_Peer();
            (void)xSemaphoreGive(s_finished);
            continue;
        }
#endif
        Produce(&s_job, &s_other, LAB_SOURCE_PEER);
        (void)xSemaphoreGive(s_finished);
    }
}

static void SendStream(const LabCommand *cmd, Producer *result)
{
    static const uint16_t lengths[] = {1U, 3U, 127U, 128U, 129U, 255U, 256U, 17U};
    uint8_t data[UART_TX_BLOCK_CAPACITY];
    uint32_t index = 0U;
    uint32_t i;

    while (result->submitted < cmd->size)
    {
        uint32_t size = cmd->param;
        uint32_t remaining = cmd->size - result->submitted;

        if (size == 0U)
        {
            size = lengths[index++ % (sizeof(lengths) / sizeof(lengths[0]))];
        }
        if (size > remaining)
        {
            size = remaining;
        }
        for (i = 0U; i < size; ++i)
        {
            data[i] = Lab_Byte(cmd->seed ^ LAB_TX_SEED_XOR, cmd->pattern,
                               result->submitted + i);
        }
        if (!Submit(result, data, size))
        {
            break;
        }
    }
}

/** @brief 控制任务优先级高于 TX，连续五次提交期间 TX 不会取走队首。 */
static void CheckCapacity(LabReply *reply)
{
    static const uint16_t sizes[BLOCKS] = {1U, 3U, 127U, 128U, 256U};
    uint8_t data[UART_TX_BLOCK_CAPACITY];
    uint32_t n;
    uint32_t i;

    for (n = 0U; n < BLOCKS; ++n)
    {
        for (i = 0U; i < sizes[n]; ++i)
        {
            data[i] = (uint8_t)(sizes[n] + i);
        }
        if (!UartTx_Submit(LAB_UART_CHANNEL, data, sizes[n], 0U))
        {
            reply->flags |= FLAG_CAPACITY;
            return;
        }
        reply->submitted += sizes[n];
    }
    (void)memset(data, 0xCC, sizeof(data));
    reply->detail = QueuedBlocks();
    if ((reply->detail != BLOCKS) || (FreeBlocks() != 0U) ||
        UartTx_Submit(LAB_UART_CHANNEL, data, 1U, 0U))
    {
        reply->flags |= FLAG_CAPACITY;
    }
}

/**
 * @brief 验证发送池耗尽时的限时等待和归还唤醒。
 * @details 115440 bit/s、8N1 下，首块 256 B 约需 22.2 ms 才能发完。
 *          第六笔先等待 5 ms，预期超时。再次提交时等待首块归还。
 */
static void CheckSubmitWait(LabReply *reply, uint8_t *data)
{
    const TickType_t wait = pdMS_TO_TICKS(5U);
    TickType_t start;
    uint32_t i;

    for (i = 0U; i < BLOCKS; ++i)
    {
        (void)memset(data, (int)(0x10U + i), UART_TX_BLOCK_CAPACITY);
        if (!UartTx_Submit(LAB_UART_CHANNEL, data, UART_TX_BLOCK_CAPACITY, 0U))
        {
            reply->flags |= FLAG_CAPACITY;
            return;
        }
        reply->submitted += UART_TX_BLOCK_CAPACITY;
    }

    data[0] = 0xA5U;
    start = xTaskGetTickCount();
    if (UartTx_Submit(LAB_UART_CHANNEL, data, 1U, wait))
    {
        ++reply->submitted;
        reply->flags |= FLAG_CAPACITY;
        return;
    }
    reply->detail = xTaskGetTickCount() - start;
    if (reply->detail < wait)
    {
        reply->flags |= FLAG_CAPACITY;
    }
    ++reply->retries;
    if (UartTx_Submit(LAB_UART_CHANNEL, data, 1U, pdMS_TO_TICKS(TX_STALL_MS)))
    {
        ++reply->submitted;
    }
    else
    {
        reply->flags |= FLAG_TX;
    }
}

static bool WaitPool(void)
{
    TickType_t start = xTaskGetTickCount();

    while (FreeBlocks() != BLOCKS)
    {
        if (xTaskGetTickCount() - start >= pdMS_TO_TICKS(TX_STALL_MS))
        {
            return false;
        }
        vTaskDelay(1U);
    }
    return QueuedBlocks() == 0U;
}

static bool WaitState(UartRx_State expected, uint32_t timeoutMs)
{
    TickType_t start = xTaskGetTickCount();

    while (UartRx_GetState(LAB_UART_CHANNEL) != expected)
    {
        if (xTaskGetTickCount() - start >= pdMS_TO_TICKS(timeoutMs))
        {
            return false;
        }
        vTaskDelay(1U);
    }
    return true;
}

static bool Restart(void)
{
    return WaitState(UART_RX_STOPPED, 500U) && UartRx_Start(LAB_UART_CHANNEL) &&
           WaitState(UART_RX_RUNNING, 500U);
}

static void ControlCase(const LabCommand *cmd, LabReply *reply)
{
    uint8_t scratch[UART_TX_BLOCK_CAPACITY + 1U] = {0U};
    uint32_t i;

    switch (cmd->mode)
    {
        case LAB_PING:
            if (UartTx_Submit(LAB_UART_CHANNEL, NULL, 1U, 0U) ||
                UartTx_Submit(LAB_UART_CHANNEL, scratch, 0U, 0U) ||
                UartTx_Submit(LAB_UART_CHANNEL, scratch, sizeof(scratch), 0U) ||
                UartTx_Submit(LAB_INVALID_UART, scratch, 1U, 0U) ||
                UartRx_Start(LAB_UART_CHANNEL) ||
                UartRx_Stop(LAB_INVALID_UART) ||
                (UartRx_GetState(LAB_INVALID_UART) != UART_RX_UNINITIALIZED))
            {
                reply->flags |= FLAG_API;
            }
            break;
        case LAB_CAPACITY:
            CheckCapacity(reply);
            break;
        case LAB_TX_WAIT:
            CheckSubmitWait(reply, scratch);
            break;
        case LAB_RESTART:
            for (i = 0U; i < cmd->size; ++i)
            {
                if (!UartRx_Stop(LAB_UART_CHANNEL) || UartRx_Stop(LAB_UART_CHANNEL) ||
                    !Restart())
                {
                    reply->flags |= FLAG_STATE;
                    break;
                }
                ++reply->detail;
            }
            break;
        case LAB_PARSER_STOP:
            if (!Restart())
            {
                reply->flags |= FLAG_STATE;
            }
            break;
        case LAB_BREAK:
            /* 仅在主机明确请求物理 BREAK 实验后等待错误停收。 */
            if (!WaitState(UART_RX_STOPPED, 1500U))
            {
                reply->flags |= FLAG_STATE;
            }
            else
            {
                reply->detail = 1U;
                vTaskDelay(pdMS_TO_TICKS(150U));
                if (!Restart())
                {
                    reply->flags |= FLAG_STATE;
                }
            }
            break;
        default:
            break;
    }
}

/** @brief 等待载荷结束，额外留出静默窗口以检测重复尾字节。 */
static void FinishReceive(const LabCommand *cmd, LabReply *reply)
{
    TickType_t start = xTaskGetTickCount();

    if (cmd->mode == LAB_HOLD)
    {
        /* 满后继续保持 60 ms，使超容量的尾部确实在暂停消费期间到达。 */
        while ((BufferedBytes() < RING_SIZE) &&
               (xTaskGetTickCount() - start < pdMS_TO_TICKS(1000U)))
        {
            vTaskDelay(1U);
        }
        vTaskDelay(pdMS_TO_TICKS(60U));
        reply->detail = BufferedBytes();
        (void)xSemaphoreGive(s_resume);
    }

    for (;;)
    {
        TickType_t quiet;
        bool complete;

        taskENTER_CRITICAL();
        quiet = xTaskGetTickCount() - s_lastRx;
        complete = s_stream.count >= cmd->size;
        taskEXIT_CRITICAL();
        if ((complete && (quiet >= pdMS_TO_TICKS(RX_QUIET_MS))) ||
            (quiet >= pdMS_TO_TICKS(RX_STALL_MS)) ||
            (UartRx_GetState(LAB_UART_CHANNEL) != UART_RX_RUNNING))
        {
            break;
        }
        vTaskDelay(1U);
    }
    /* RX 任务优先级更高。切回命令模式后，已收数据统计不再被更新。 */
    taskENTER_CRITICAL();
    s_raw = false;
    taskEXIT_CRITICAL();
    reply->received = s_stream.count;
    reply->crc = s_stream.crc;
    reply->mismatches = s_stream.mismatches;
    reply->firstMismatch = s_stream.first;
    reply->calls = s_stream.calls;
    reply->maxChunk = s_stream.maxChunk;
    reply->overlap = s_overlap;
    if ((s_stream.count != cmd->size) || (s_stream.mismatches != 0U))
    {
        reply->flags |= FLAG_RX;
    }
}

static bool SendReply(LabReply *reply)
{
    reply->freeBlocks = FreeBlocks();
    reply->queued = QueuedBlocks();
    reply->rejected = s_decoder.rejected;
    reply->checksum = Lab_Crc(0U, (const uint8_t *)reply, sizeof(*reply) - 4U);
    s_lastReply = *reply;
    return UartTx_Submit(LAB_UART_CHANNEL, (const uint8_t *)reply, sizeof(*reply),
                         pdMS_TO_TICKS(TX_STALL_MS)) && WaitPool();
}

/** @brief 两个生产者共用发送池，只有控制任务在两者结束后发送结果。 */
static void SendPayload(const LabCommand *cmd, LabReply *reply)
{
    Producer producer = {0};

    if (cmd->mode == LAB_MULTI)
    {
        s_job = *cmd;
        s_other = (Producer){0};
        (void)xSemaphoreGive(s_begin);
        Produce(cmd, &producer, LAB_SOURCE_CONTROL);
        if (xSemaphoreTake(s_finished, pdMS_TO_TICKS(2000U + cmd->param * 80U)) != pdPASS)
        {
            /* 不再复用尚未交回的命令与统计区，主机将以响应超时报错。 */
            s_lastReply.flags = FLAG_WORKER;
            vTaskSuspend(NULL);
            return;
        }
        reply->submitted = s_other.submitted;
        if (s_other.failed)
        {
            reply->flags |= FLAG_WORKER;
        }
    }
    else
    {
        SendStream(cmd, &producer);
    }
    reply->submitted += producer.submitted;
    if (producer.failed)
    {
        reply->flags |= FLAG_TX;
    }
}

static uint32_t MinStackWords(void)
{
    const UBaseType_t rxWords = uxTaskGetStackHighWaterMark(s_labRx.object->task);
    const UBaseType_t txWords = uxTaskGetStackHighWaterMark(s_labTx.object->task);
    uint32_t minimum = (rxWords < txWords) ? rxWords : txWords;
    uint32_t i;

    for (i = 0U; i < TASK_COUNT; ++i)
    {
        uint32_t words = uxTaskGetStackHighWaterMark(s_tasks[i].handle);
        if (words < minimum)
        {
            minimum = words;
        }
    }
    return minimum;
}

#if defined(CONFIG_CAN_LAB_ENABLE) && (CONFIG_CAN_LAB_ENABLE == 1)
/**
 * @brief 外部测试额外握手，避免真实总线的第一帧早于 MCU 的观察点安装。
 * @param[in] id 本批命令编号。
 * @return UART1 已交付完整的 ARM3 应答时返回 true。
 */
static bool NotifyWireArmed(uint32_t id)
{
    LabReply reply = {.magic = CAN_ARMED_MAGIC, .id = id, .mode = LAB_CAN};
    /* 主机核对新协议，避免以旧多邮箱语义启动外部发送器。 */
    if (s_job.param == LAB_CAN_FIFO) { reply.detail = CAN_FIFO_MAGIC; }
    return SendReply(&reply);
}

/** @brief 单独回复 CDG1。原 STATUS 和 WIRE 命令仍只发送原有长度的 CAR3。 */
static void SendCanDiag(uint32_t id)
{
    CanStressDiag diag;
    CanStress_GetDiag(id, &diag);
    diag.checksum = Lab_Crc(0U, (const uint8_t *)&diag, sizeof(diag) - sizeof(diag.checksum));
    if (!UartTx_Submit(LAB_UART_CHANNEL, (const uint8_t *)&diag, sizeof(diag),
                       pdMS_TO_TICKS(TX_STALL_MS)) || !WaitPool())
    {
        s_lastReply.flags |= FLAG_TX;
    }
}

/**
 * @brief 复用 UART1 的发送池。只有 FIFO 测时实验在 CAR3 后发送独立的 CTF1。
 * @param[in] cmd 已发送 RDY2 的实验命令。串口接收任务始终保持命令解析模式。
 */
static void RunCanCase(const LabCommand *cmd)
{
    CanStressReport report;
    CanStressFifoReport timing;
    s_job = *cmd;
    if (cmd->param == LAB_CAN_DIAG)
    {
        SendCanDiag(cmd->id);
        return;
    }
    if ((cmd->param == LAB_CAN_WIRE) || (cmd->param == LAB_CAN_FIFO))
    {
        CanStress_Wire(cmd, NotifyWireArmed, &report, &timing);
    }
    else
    {
        CanStress_Run(cmd, s_begin, s_finished, &report);
    }
    const uint32_t words = MinStackWords();
    if (words < report.minStack)
    {
        report.minStack = words;
    }
    report.checksum = Lab_Crc(0U, (const uint8_t *)&report, sizeof(report) - 4U);
    if (!UartTx_Submit(LAB_UART_CHANNEL, (const uint8_t *)&report, sizeof(report),
                       pdMS_TO_TICKS(TX_STALL_MS)) || !WaitPool())
    {
        s_lastReply.flags |= FLAG_TX;
        return;
    }
    if (cmd->param == LAB_CAN_FIFO)
    {
        timing.checksum = Lab_Crc(0U, (const uint8_t *)&timing, sizeof(timing) - sizeof(timing.checksum));
        if (!UartTx_Submit(LAB_UART_CHANNEL, (const uint8_t *)&timing, sizeof(timing),
                           pdMS_TO_TICKS(TX_STALL_MS)) || !WaitPool())
        {
            s_lastReply.flags |= FLAG_TX;
        }
    }
}
#endif

static void RunCase(const LabCommand *cmd)
{
    LabReply reply = {.magic = LAB_READY_MAGIC, .id = cmd->id, .mode = cmd->mode};
    bool receive = (cmd->mode == LAB_RX) || (cmd->mode == LAB_DUPLEX) ||
                   (cmd->mode == LAB_MULTI) || (cmd->mode == LAB_HOLD);
    TickType_t start;

#if defined(CONFIG_CAN_LAB_ENABLE) && (CONFIG_CAN_LAB_ENABLE == 1)
    /* 旧上位机忽略 READY 的 detail。新上位机仅在固件声明支持后才查询诊断。 */
    if ((cmd->mode == LAB_CAN) && (cmd->param == LAB_CAN_STATUS))
    {
        reply.detail = CAN_DIAG_MAGIC;
    }
    if ((cmd->mode == LAB_CAN) && (cmd->param == LAB_CAN_FIFO))
    {
        reply.detail = CAN_FIFO_MAGIC;
    }
#endif
    if (receive)
    {
        s_stream = (LabStream){.seed = cmd->seed, .pattern = cmd->pattern, .first = UINT32_MAX};
        s_overlap = 0U;
        s_lastRx = xTaskGetTickCount();
        s_raw = true;
    }
    if (!SendReply(&reply))
    {
        s_raw = false;
        if (cmd->mode == LAB_HOLD)
        {
            (void)xSemaphoreGive(s_resume);
        }
        s_lastReply.flags = FLAG_TX;
        return;
    }

#if defined(CONFIG_CAN_LAB_ENABLE) && (CONFIG_CAN_LAB_ENABLE == 1)
    if (cmd->mode == LAB_CAN)
    {
        RunCanCase(cmd);
        return;
    }
#endif
    start = xTaskGetTickCount();
    if ((cmd->mode == LAB_TX) || (cmd->mode == LAB_DUPLEX) || (cmd->mode == LAB_MULTI))
    {
        SendPayload(cmd, &reply);
    }
    else
    {
        ControlCase(cmd, &reply);
    }
    if (receive)
    {
        FinishReceive(cmd, &reply);
    }
    if (!WaitPool())
    {
        reply.flags |= FLAG_POOL;
    }
    if (UartRx_GetState(LAB_UART_CHANNEL) != UART_RX_RUNNING)
    {
        reply.flags |= FLAG_STATE;
    }
    if (s_lostCommands != 0U)
    {
        reply.flags |= FLAG_COMMAND;
    }
    reply.elapsedMs = (xTaskGetTickCount() - start) * portTICK_PERIOD_MS;
    reply.minStackWords = MinStackWords();
    reply.magic = LAB_DONE_MAGIC;
    if (!SendReply(&reply))
    {
        s_lastReply.flags |= FLAG_TX;
    }
}

/** @brief CAN 单独发送，SBUS 和 JY901S 仍共用一个块，保持串口测试同步顺序。 */
static void ReportStatus(void)
{
    char text[UART_TX_BLOCK_CAPACITY];
    const size_t canLen = CanBench_Format(text, sizeof(text));
    if (canLen != 0U)
    {
        (void)UartTx_Submit(LAB_UART_CHANNEL, (const uint8_t *)text, (uint32_t)canLen, 0U);
    }

    const size_t length = SensorReport_Format(text, sizeof(text));
    if (length != 0U)
    {
        (void)UartTx_Submit(LAB_UART_CHANNEL, (const uint8_t *)text, length, 0U);
    }
}

/** @brief 上电和每条实验命令结束后，先给二进制主机留出静默窗口。 */
static void ControlTask(void *argument)
{
    LabCommand command;
    TickType_t wait = pdMS_TO_TICKS(LAB_QUIET_MS);

    (void)argument;
    for (;;)
    {
        if (xQueueReceive(s_commands, &command, wait) == pdPASS)
        {
            RunCase(&command);
            wait = pdMS_TO_TICKS(LAB_QUIET_MS);
        }
        else
        {
            ReportStatus();
            wait = pdMS_TO_TICKS(STATUS_PERIOD_MS);
        }
    }
}

static bool CreateTask(uint32_t index, TaskFunction_t entry, const char *name,
                       UBaseType_t priority)
{
    LabTask *task = &s_tasks[index];

    task->handle = xTaskCreateStatic(entry, name, STACK_WORDS, NULL, priority,
                                     task->stack, &task->storage);
    return task->handle != NULL;
}

/** @brief 注册 UART1 的收发资源并创建实验任务。 */
BaseType_t LabTest_Init(void)
{
#if defined(CONFIG_CAN_LAB_ENABLE) && (CONFIG_CAN_LAB_ENABLE == 1)
    CanStress_CaptureBoot();
#endif
    const UartRx_Config rx = {
        .channel = LAB_UART_CHANNEL, .taskName = "RX1", .priority = 5U,
        .taskEntry = RxTask, .taskArgument = &s_decoder
    };
    const UartTx_Config tx = {
        .channel = LAB_UART_CHANNEL, .taskName = "TX1", .priority = 3U
    };

    s_commands = xQueueCreateStatic(COMMAND_DEPTH, sizeof(LabCommand), s_commandData, &s_commandQueue);
    s_begin = xSemaphoreCreateBinaryStatic(&s_startWorker);
    s_finished = xSemaphoreCreateBinaryStatic(&s_endWorker);
    s_resume = xSemaphoreCreateBinaryStatic(&s_releaseRx);
    if ((s_commands == NULL) || (s_begin == NULL) || (s_finished == NULL) ||
        (s_resume == NULL) || !UartRx_Init(&s_labRx, &rx) || !UartTx_Init(&s_labTx, &tx) ||
        !CreateTask(CONTROL_TASK, ControlTask, "LabCtrl", 4U) ||
        !CreateTask(OTHER_TASK, OtherTask, "LabPeer", 4U) ||
        !UartRx_Start(LAB_UART_CHANNEL))
    {
        return pdFAIL;
    }
    return pdPASS;
}

#endif /* APP_TEST_ENABLE == 1 */

/**
 * @file cybergear_app.c
 * @brief UART1 调试台。RX 只解析入队，控制任务独占电机和事务，TX 由 UART Drivers 发送。
 * @details 所有事务均为非阻塞状态转移。类型 2 不含请求序号，故每次仅保留一个请求。
 */
#include "cybergear_app.h"

#if (CONFIG_CYBERGEAR_ENABLE == 1)
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "cybergear_cli.h"
#include "task.h"
#include "uart_channels.h"

#define PORT_ID          APP_UART_HOST
#define REPLY_TICKS      pdMS_TO_TICKS(100U)
#define START_POSITION_TOL_RAD (0.001F)  /* 待机时 loc_ref 会随机械角微动，台架曾测得约 0.00025 rad。 */
#define COMMAND_DEPTH    8U
#define FRAME_DEPTH      16U
#define FRAME_TYPE_MASK (CAN_EFF_FLAG | CAN_RTR_FLAG | 0x1F000000U)

BUILD_ASSERT(CYBERGEAR_HOST_ID <= CYBERGEAR_MAX_ID && CYBERGEAR_MOTOR_ID <= CYBERGEAR_MAX_ID &&
             CYBERGEAR_HOST_ID != CYBERGEAR_MOTOR_ID, "Invalid CyberGear node IDs");

UART_RX_DEFINE(s_uartRx, 2048U, 640U);
UART_TX_DEFINE(s_uartTx, 8U, 640U);
CAN_SUBSCRIBER_DEFINE(s_canRx, FRAME_DEPTH);

static StaticQueue_t s_queue;
static uint8_t s_items[COMMAND_DEPTH * sizeof(CyberGear_Command)];
static QueueHandle_t s_commands;
static StaticTask_t s_task;
static StackType_t s_stack[1280U];

/** @brief 只有收到复位状态、模式读回一致、使能反馈为运行后才依次开放后续命令。 */
typedef enum { UNKNOWN, STOPPED, PREPARED, RUNNING } MotorState;
typedef enum
{
    IDLE, WAIT_STOP, WAIT_ID, WAIT_NEW_ID, WAIT_BAUD, WAIT_READ, WAIT_MODE,
    VERIFY_MODE, CHECK_BEFORE_ENABLE, READ_POSITION, PRIME_TARGET, VERIFY_TARGET,
    WAIT_ENABLE, WAIT_FEEDBACK
} Pending;

typedef struct
{
    CyberGear_Device device;
    MotorState state;
    Pending pending;
    TickType_t sentAt;
    uint16_t index;                /**< 类型 17 必须匹配的参数。 */
    uint8_t nextId;                /**< 改地址后，先用新地址验收类型 0。 */
    CyberGear_Mode mode;
    float initial;                 /**< 使能前核对的初始目标。 */
    TickType_t enableAt;
    TickType_t duration;
    uint16_t watch;
    TickType_t interval;
    TickType_t sampledAt;
    uint32_t fault;
    uint32_t warning;
    uint32_t lostText;
} Console;

static Console s = {.device = {CAN_INSTANCE_0, CYBERGEAR_HOST_ID, CYBERGEAR_MOTOR_ID}};

/** @brief 只用整数格式，兼容 newlib-nano。控制路径不得等待 UART 空闲块。 */
static void Print(const char *format, ...)
{
    char text[UART_TX_BLOCK_CAPACITY];
    va_list args;
    va_start(args, format);
    const int n = vsnprintf(text, sizeof(text), format, args);
    va_end(args);
    if ((n <= 0) || ((size_t)n >= sizeof(text)) ||
        !UartTx_Submit(PORT_ID, (const uint8_t *)text, (uint32_t)n, 0U))
    {
        ++s.lostText;
    }
}

/** @brief 显示六位小数。异常大值不强转整数，避免越界。 */
static const char *Fixed(char buffer[24], float value)
{
    const float magnitude = (value < 0.0F) ? -value : value;
    if (!(magnitude < 10000000.0F))
    {
        return "out-of-display-range";
    }
    unsigned long whole = (unsigned long)magnitude;
    unsigned long fraction = (unsigned long)((magnitude - (float)whole) * 1000000.0F + 0.5F);
    if (fraction >= 1000000UL)
    {
        ++whole;
        fraction = 0UL;
    }
    (void)snprintf(buffer, 24U, "%s%lu.%06lu", (value < 0.0F) ? "-" : "", whole, fraction);
    return buffer;
}

static void PrintFeedback(const CyberGear_Feedback *f)
{
    char p[24], v[24], t[24];
    Print("FB state=%u faults=0x%02X rad=%s rad/s=%s Nm=%s C=%u.%u\r\n",
          (unsigned)f->state, (unsigned)f->faults, Fixed(p, f->position),
          Fixed(v, f->velocity), Fixed(t, f->torque),
          (unsigned)f->temperatureDeciC / 10U, (unsigned)f->temperatureDeciC % 10U);
}

/** @brief 展示字典里的真实名字。每条回复不超过一个 UART DMA 发送块。 */
static void PrintParameters(void)
{
    char line[160];
    size_t length = 0U;
    const CyberGear_Parameter *p;
    for (size_t i = 0U; (p = CyberGear_At(i)) != NULL; ++i)
    {
        const int n = snprintf(&line[length], sizeof(line) - length, "0x%04X %s %s\r\n",
                               (unsigned)p->index, p->name, p->writable ? "RW" : "R");
        if ((n <= 0) || ((size_t)n >= sizeof(line) - length))
        {
            return;
        }
        length += (size_t)n;
        if (length >= 120U)
        {
            Print("%s", line);
            length = 0U;
        }
    }
    if (length != 0U)
    {
        Print("%s", line);
    }
}

/** @brief stop 优先于积压命令。UART 回调不等待队列、CAN 回包或串口发送。 */
static void QueueCommand(const CyberGear_Command *cmd)
{
    if (cmd->op == CG_CMD_STOP)
    {
        (void)xQueueReset(s_commands);
    }
    if (xQueueSend(s_commands, cmd, 0U) != pdPASS)
    {
        static const uint8_t busy[] = "ERR queue full\r\n";
        (void)UartTx_Submit(PORT_ID, busy, sizeof(busy) - 1U, 0U);
    }
}

static void Parse(void *context, const uint8_t *bytes, size_t count)
{
    CyberGear_Command cmd;
    for (uint32_t i = 0U; i < count; ++i)
    {
        const CyberGear_ParseResult result = CyberGear_ParseByte(context, bytes[i], &cmd);
        if (result == CG_COMPLETE)
        {
            QueueCommand(&cmd);
        }
        else if (result == CG_INVALID)
        {
            static const uint8_t error[] = "ERR syntax, use help\r\n";
            (void)UartTx_Submit(PORT_ID, error, sizeof(error) - 1U, 0U);
        }
    }
}

/** @brief RX 异常停收时请求停机，重启后丢弃残行，防止拼接成有效控制命令。 */
static void ReceiveTask(void *argument)
{
    CyberGear_Line line = {0};
    (void)argument;
    for (;;)
    {
        UartRx_Process(PORT_ID, Parse, &line);
        if (UartRx_GetState(PORT_ID) == UART_RX_STOPPED)
        {
            const CyberGear_Command stop = {.op = CG_CMD_STOP};
            QueueCommand(&stop);
            line = (CyberGear_Line){.discard = true};
            (void)UartRx_Start(PORT_ID);
        }
    }
}

/** @brief 收回本地控制权限并取消周期查询，等待真实停机回包。已交给 BSP 的帧无法撤回。 */
static void Stop(bool clear)
{
    s.state = UNKNOWN;
    s.watch = 0U;
    s.pending = IDLE;
    const Can_Status result = CyberGear_Stop(&s.device, clear);
    if (result == CAN_OK)
    {
        s.pending = WAIT_STOP;
        s.sentAt = xTaskGetTickCount();
    }
    else
    {
        Print("ERR STOP unsent CAN=%u, check power!\r\n", (unsigned)result);
    }
}

/** @brief 控制失败后清掉未执行的命令。运行或已提交使能时尽力发送一次停机。 */
static void AbortCommand(const char *reason)
{
    const bool active = (s.state == RUNNING) || (s.pending == WAIT_ENABLE);
    const bool stopping = (s.pending == WAIT_STOP);
    (void)xQueueReset(s_commands);
    s.state = UNKNOWN;
    s.watch = 0U;
    s.pending = IDLE;
    if (active)
    {
        Stop(false);
    }
    Print("ERR %s%s\r\n", reason, stopping ? ", STOP unconfirmed!" : "");
}

/** @brief 受理只代表驱动入队成功，尚需等待相应的协议反馈。 */
static void Expect(Can_Status result, Pending next)
{
    if (result == CAN_OK)
    {
        s.pending = next;
        s.sentAt = xTaskGetTickCount();
    }
    else
    {
        Print("ERR CAN=%u\r\n", (unsigned)result);
        AbortCommand((result == CAN_INVALID_PARAM) ? "range/access" : "send failed");
    }
}

static void Request(uint16_t index, Pending next)
{
    s.index = index;
    Expect(CyberGear_Read(&s.device, index), next);
}

/** @brief 使能前速度、电流目标归零。位置使用本次读取的多圈机械角，避免直接回零。 */
static void Prime(uint16_t index, float value)
{
    s.index = index;
    s.initial = value;
    Expect(CyberGear_Write(&s.device, index, value), PRIME_TARGET);
}

/** @brief 限时从提交使能时开始，查询和运控指令不延长运行时间。 */
static void Enable(void)
{
    s.enableAt = xTaskGetTickCount();
    Expect(CyberGear_Enable(&s.device), WAIT_ENABLE);
}

/** @brief 通过模式复核后才允许设置初始目标，各模式只使用自身的目标量。 */
static void BeginEnable(void)
{
    switch (s.mode)
    {
        case CG_POSITION: Request(CG_MECH_POS, READ_POSITION); break;
        case CG_CURRENT:  Prime(CG_IQ_REF, 0.0F); break;
        case CG_SPEED:    Prime(CG_SPD_REF, 0.0F); break;
        case CG_MOTION:   Enable(); break;
        default:          AbortCommand("invalid mode"); break;
    }
}

/** @brief 通用 write 与快捷指令共用一道检查，禁止绕过模式、使能或停机条件。 */
static void WriteParameter(uint16_t index, float value)
{
    const CyberGear_Parameter *p = CyberGear_Describe(index);
    if ((p == NULL) || !p->writable)
    {
        Print("ERR read-only or unknown\r\n");
        return;
    }
    if (index == CG_RUN_MODE)
    {
        if ((s.state != STOPPED) && (s.state != PREPARED))
        {
            Print("ERR stop first\r\n");
            return;
        }
        s.mode = (CyberGear_Mode)(uint8_t)value;
        s.state = STOPPED;
        Expect(CyberGear_Write(&s.device, index, value), WAIT_MODE);
        return;
    }
    if ((index == CG_IQ_REF) || (index == CG_SPD_REF) || (index == CG_LOC_REF))
    {
        const uint16_t permitted[] = {0U, CG_LOC_REF, CG_SPD_REF, CG_IQ_REF};
        if ((s.state != RUNNING) || (permitted[s.mode] != index))
        {
            Print("ERR enable matching mode first\r\n");
            return;
        }
    }
    else if ((s.state == UNKNOWN) || ((s.state == RUNNING) &&
             (index != CG_LIMIT_CUR) && (index != CG_LIMIT_SPD) && (index != CG_LIMIT_TORQUE)))
    {
        Print("ERR stop before tuning\r\n");
        return;
    }
    Expect(CyberGear_Write(&s.device, index, value), WAIT_FEEDBACK);
}

/** @brief 本地命令只改变台架状态。setid 与 target 分别修改电机和选择本机访问的地址。 */
static void Execute(const CyberGear_Command *cmd)
{
    const uint32_t arg = cmd->argument;
    switch (cmd->op)
    {
        case CG_CMD_HELP:
            Print("id | status | params | read NAME | write NAME VALUE | watch NAME MS | watch off\r\n"
                  "stop | mode mit/position/speed/current | enable [100..60000 ms] | speed V | current A | position P\r\n");
            Print("mit P V KP KD Nm | target ID | zero confirm | clear confirm | setid ID confirm | baud KBPS confirm\r\n");
            break;
        case CG_CMD_PARAMS:
            PrintParameters();
            break;
        case CG_CMD_STATUS:
        {
            static const char *const names[] = {"unknown", "stopped", "prepared", "running"};
            Print("LOCAL host=0x%02X motor=%u %s mode=%d lastFault21=0x%08lX lastWarn21=0x%08lX lostText=%lu\r\n",
                  (unsigned)s.device.hostId, (unsigned)s.device.motorId, names[s.state],
                  ((s.state == PREPARED) || (s.state == RUNNING)) ? (int)s.mode : -1,
                  (unsigned long)s.fault, (unsigned long)s.warning, (unsigned long)s.lostText);
            break;
        }
        case CG_CMD_TARGET:
            if ((s.state == RUNNING) || (arg == s.device.hostId))
            {
                Print("ERR active or reserved address\r\n");
                break;
            }
            s.device.motorId = (uint8_t)arg;
            s.state = UNKNOWN;
            s.fault = s.warning = 0U;
            s.watch = 0U;
            Print("LOCAL target=%u, use id then stop\r\n", (unsigned)arg);
            break;
        case CG_CMD_ID:
            Expect(CyberGear_Identify(&s.device), WAIT_ID);
            break;
        case CG_CMD_STOP:
            Stop(false);
            break;
        case CG_CMD_CLEAR:
            Stop(true);
            break;
        case CG_CMD_ZERO:
        case CG_CMD_SET_ID:
        case CG_CMD_BAUD:
            if ((s.state != STOPPED) && (s.state != PREPARED))
            {
                Print("ERR stop first\r\n");
                break;
            }
            s.watch = 0U;
            s.state = STOPPED;
            if (cmd->op == CG_CMD_ZERO)
            {
                Expect(CyberGear_SetZero(&s.device), WAIT_FEEDBACK);
            }
            else if (cmd->op == CG_CMD_SET_ID)
            {
                s.nextId = (uint8_t)arg;
                Expect(CyberGear_SetId(&s.device, s.nextId), WAIT_NEW_ID);
            }
            else
            {
                Expect(CyberGear_SetBitrate(&s.device, (uint16_t)arg), WAIT_BAUD);
            }
            break;
        case CG_CMD_READ:
            Request(cmd->index, WAIT_READ);
            break;
        case CG_CMD_WRITE:
            WriteParameter(cmd->index, cmd->value);
            break;
        case CG_CMD_ENABLE:
            if (s.state == PREPARED)
            {
                /* 在 mode 和 enable 之间电机可能复位，不能只信任上一次的运行模式。 */
                s.duration = pdMS_TO_TICKS(arg);
                Request(CG_RUN_MODE, CHECK_BEFORE_ENABLE);
            }
            else
            {
                Print("ERR need stop and verified mode\r\n");
            }
            break;
        case CG_CMD_MIT:
            if ((s.state == RUNNING) && (s.mode == CG_MOTION))
            {
                Expect(CyberGear_Control(&s.device, &cmd->motion), WAIT_FEEDBACK);
            }
            else
            {
                Print("ERR enable mit first\r\n");
            }
            break;
        case CG_CMD_WATCH:
            s.watch = cmd->index;
            s.interval = pdMS_TO_TICKS(arg);
            s.sampledAt = xTaskGetTickCount() - s.interval;
            Print("OK watch=0x%04X period=%lu ms\r\n", (unsigned)s.watch, (unsigned long)arg);
            break;
        default:
            Print("ERR unknown command\r\n");
            break;
    }
}

/**
 * @brief 使能前核对目标。多圈位置用绝对误差，不按整圈折返，也不随圈数放宽。
 * @param[in] index 本次读回且已与待处理事务匹配的参数索引。
 * @param[in] value 通过协议层有限值检查的读回值。
 * @return 位置在容差内，或速度、电流模式各自的目标严格为零，才允许使能。
 */
static bool InitialTargetMatches(uint16_t index, float value)
{
    if ((s.mode == CG_POSITION) && (index == CG_LOC_REF))
    {
        return fabsf(value - s.initial) <= START_POSITION_TOL_RAD;
    }
    return (((s.mode == CG_SPEED) && (index == CG_SPD_REF)) ||
            ((s.mode == CG_CURRENT) && (index == CG_IQ_REF))) && (value == 0.0F);
}

/** @brief 只推进等待同一索引的读事务，不用上位机采集包替代读回确认。 */
static void OnParameter(uint16_t index, float value)
{
    char text[24];
    if (index != s.index)
    {
        return;
    }
    switch (s.pending)
    {
        case WAIT_READ:
            s.pending = IDLE;
            Print("RX 0x%04X %s=%s\r\n", (unsigned)index,
                  CyberGear_Describe(index)->name, Fixed(text, value));
            break;
        case VERIFY_MODE:
        case CHECK_BEFORE_ENABLE:
            if (value != (float)s.mode)
            {
                AbortCommand("mode readback");
                break;
            }
            if (s.pending == CHECK_BEFORE_ENABLE)
            {
                BeginEnable();
                break;
            }
            s.pending = IDLE;
            s.state = PREPARED;
            Print("OK mode=%u verified\r\n", (unsigned)s.mode);
            break;
        case READ_POSITION:
            Prime(CG_LOC_REF, value);
            break;
        case VERIFY_TARGET:
            if (InitialTargetMatches(index, value))
            {
                Enable();
            }
            else
            {
                AbortCommand("initial reference readback");
            }
            break;
        default:
            break;
    }
}

/** @brief 状态帧只能证明电机返回了状态。模式和初始参考需要单独读回确认。 */
static void OnFeedback(const CyberGear_Feedback *f)
{
    const Pending previous = s.pending;
    /* stop 抢占上一事务后，旧的运行状态可能才到达，仍需等到复位或停机超时。 */
    if ((previous == WAIT_STOP) && (f->state != 0U))
    {
        return;
    }
    if ((f->faults != 0U) || (f->state == 1U) || (f->state == 3U) ||
        (((s.state == RUNNING) || (previous == WAIT_ENABLE)) && (f->state != 2U)) ||
        ((s.state != RUNNING) && (previous != WAIT_ENABLE) && (f->state != 0U)))
    {
        PrintFeedback(f);
        AbortCommand("motor fault or unexpected state");
        return;
    }

    switch (previous)
    {
        case WAIT_STOP:
            s.state = STOPPED;
            s.pending = IDLE;
            Print("OK stopped\r\n");
            break;
        case WAIT_MODE:
            Request(CG_RUN_MODE, VERIFY_MODE);
            return;
        case PRIME_TARGET:
            Request(s.index, VERIFY_TARGET);
            return;
        case WAIT_ENABLE:
            s.state = RUNNING;
            s.pending = IDLE;
            Print("OK enabled, timed stop active\r\n");
            break;
        case WAIT_FEEDBACK:
            s.pending = IDLE;
            break;
        default:
            return;
    }
    PrintFeedback(f);
}

/** @brief 分地址、类型处理回复。只有目标新地址的 UID 回包才能切换本地寻址。 */
static void HandleFrame(const Can_Frame *frame)
{
    CyberGear_Device source = s.device;
    CyberGear_Reply reply;
    if ((s.pending == WAIT_NEW_ID) && ((frame->can_id & 0x1F000000U) == 0U))
    {
        source.motorId = s.nextId;
    }
    if (!CyberGear_Decode(&source, frame, &reply))
    {
        return;
    }
    switch (reply.type)
    {
        case CG_ID:
            if ((s.pending == WAIT_NEW_ID) || (s.pending == WAIT_ID) || (s.pending == WAIT_BAUD))
            {
                const uint8_t *u = reply.data.uid;
                if (s.pending != WAIT_ID)
                {
                    s.state = UNKNOWN;
                }
                if (s.pending == WAIT_BAUD)
                {
                    Print("BAUD reply, change bus settings before restart\r\n");
                }
                s.device = source;
                s.pending = IDLE;
                Print("ID %u UID=%02X%02X%02X%02X%02X%02X%02X%02X\r\n",
                      (unsigned)source.motorId, (unsigned)u[0], (unsigned)u[1],
                      (unsigned)u[2], (unsigned)u[3], (unsigned)u[4], (unsigned)u[5],
                      (unsigned)u[6], (unsigned)u[7]);
            }
            break;
        case CG_PARAMETER:
            OnParameter(reply.data.parameter.index, reply.data.parameter.value);
            break;
        case CG_FEEDBACK:
            OnFeedback(&reply.data.feedback);
            break;
        case CG_FAULT:
            s.fault = reply.data.diagnostic.fault;
            s.warning = reply.data.diagnostic.warning;
            Print("FAULT 0x%08lX WARN 0x%08lX\r\n", (unsigned long)s.fault,
                  (unsigned long)s.warning);
            if ((s.fault != 0U) && (s.pending != WAIT_STOP))
            {
                AbortCommand("fault frame");
            }
            break;
        default:
            break;
    }
}

/** @brief 每轮先处理停机和期限，再分批消费接收队列，防止连续反馈阻塞串口命令。 */
static void Service(void)
{
    CyberGear_Command cmd;
    Can_Frame frame;
    TickType_t now = xTaskGetTickCount();
    if ((xQueuePeek(s_commands, &cmd, 0U) == pdPASS) && (cmd.op == CG_CMD_STOP))
    {
        (void)xQueueReceive(s_commands, &cmd, 0U);
        Stop(false);
    }
    else if (((s.state == RUNNING) || (s.pending == WAIT_ENABLE)) &&
             ((TickType_t)(now - s.enableAt) >= s.duration))
    {
        (void)xQueueReset(s_commands);
        Stop(false);
        Print("TIME limit, stop requested\r\n");
    }
    else if ((s.pending != IDLE) && ((TickType_t)(now - s.sentAt) >= REPLY_TICKS))
    {
        AbortCommand("response timeout");
    }

    for (size_t i = 0U; i < FRAME_DEPTH; ++i)
    {
        if (Can_Read(&s_canRx, &frame, 0U) != CAN_OK)
        {
            break;
        }
        HandleFrame(&frame);
    }
    if (s.pending != IDLE)
    {
        return;
    }
    if (xQueueReceive(s_commands, &cmd, 0U) == pdPASS)
    {
        Execute(&cmd);
    }
    else if (s.watch != 0U)
    {
        now = xTaskGetTickCount();
        if ((TickType_t)(now - s.sampledAt) >= s.interval)
        {
            s.sampledAt = now;
            Request(s.watch, WAIT_READ);
        }
    }
}

/** @brief 台架控制按一个 RTOS tick 检查一次。当前工程为 1 ms，等待时释放 CPU。 */
static void ControlTask(void *argument)
{
    (void)argument;
    Print("CyberGear ready. Type help. No automatic enable.\r\n");
    for (;;)
    {
        Service();
        vTaskDelay(1U);
    }
}

BaseType_t CyberGearApp_Init(void)
{
    /* 硬件已按地址和故障类型筛选。此处进一步排除其它协议，库内再核对源和目标。 */
    static const Can_Filter filters[] = {
        {CAN_EFF_FLAG | 0x000000FEU, FRAME_TYPE_MASK | 0xFFU},
        {CAN_EFF_FLAG | 0x02000000U | CYBERGEAR_HOST_ID, FRAME_TYPE_MASK | 0xFFU},
        {CAN_EFF_FLAG | 0x11000000U | CYBERGEAR_HOST_ID, FRAME_TYPE_MASK | 0xFFU},
        {CAN_EFF_FLAG | 0x15000000U, FRAME_TYPE_MASK}
    };
    const Can_SubscribeConfig sub = {CAN_INSTANCE_0, filters, ARRAY_SIZE(filters)};
    const UartRx_Config rx = {
        .channel = PORT_ID, .taskName = "RX1", .priority = 4U,
        .taskEntry = ReceiveTask, .taskArgument = NULL
    };
    const UartTx_Config tx = {.channel = PORT_ID, .taskName = "TX1", .priority = 3U};

    s_commands = xQueueCreateStatic(COMMAND_DEPTH, sizeof(CyberGear_Command), s_items, &s_queue);
    if ((s_commands == NULL) || (CAN_OK != Can_Subscribe(&s_canRx, &sub)) ||
        !UartRx_Init(&s_uartRx, &rx) || !UartTx_Init(&s_uartTx, &tx) ||
        (xTaskCreateStatic(ControlTask, "CyberGear", ARRAY_SIZE(s_stack), NULL,
                           4U, s_stack, &s_task) == NULL) || !UartRx_Start(PORT_ID))
    {
        return pdFAIL;
    }
    return pdPASS;
}
#endif /* CONFIG_CYBERGEAR_ENABLE */

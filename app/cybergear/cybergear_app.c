/**
 * @file cybergear_app.c
 * @brief 主机串口调试台。RX 只解析入队，控制任务独占电机和事务，TX 由 UART Drivers 发送。
 * @details 所有事务均为非阻塞状态转移。类型 2 不含请求序号，故每次仅保留一个请求。
 */
#include "cybergear_app.h"

#if (CONFIG_CYBERGEAR_ENABLE == 1)
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "cybergear_cli.h"
#include "cybergear_scope.h"
#include "task.h"
#include "uart_channels.h"

#define PORT_ID          APP_UART_HOST
#define REPLY_TICKS      pdMS_TO_TICKS(100U)
#define SCOPE_GAP_TICKS  pdMS_TO_TICKS(100U)   /* 实测约 10 ms 一对采样。 */
#define SCOPE_ARM_TICKS  pdMS_TO_TICKS(30000U) /* 模式和零目标校验仅限本次使用。 */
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

/* STOP 独立于普通命令队列。清除积压命令不能同时丢掉一个新到的停机请求。 */
static bool s_stopRequested;

/** @brief 本地控制状态。只有本机收到有效类型 2 才进入 STOPPED 或 RUNNING。 */
typedef enum
{
    UNKNOWN, STOP_UNSENT, STOP_UNCONFIRMED, STOPPED, PREPARED, ENABLE_REQUESTED, RUNNING
} MotorState;

typedef enum { SCOPE_OFF, SCOPE_CHECKING, SCOPE_READY, SCOPE_LIVE } ScopePhase;
typedef struct
{
    ScopePhase phase;
    TickType_t armedAt;
    TickType_t firstAt;
    TickType_t pairAt;
    bool first;
    bool havePair;
    uint32_t busOffCount;
    uint32_t txFailed;
    uint32_t rxDrops;
    uint32_t overflows;
    uint32_t subDrops;
} ScopeSession;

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
    bool requireStop;             /**< 使能入队后锁定当前地址，直到收到本机停机确认。 */
    ScopeSession scope;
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
        taskENTER_CRITICAL();
        s_stopRequested = true;
        taskEXIT_CRITICAL();
        return;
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

static bool Active(void)
{
    return (s.state == RUNNING) || (s.state == ENABLE_REQUESTED);
}

static void Revoke(void)
{
    (void)xQueueReset(s_commands);
    s.state = UNKNOWN;
    s.watch = 0U;
    s.pending = IDLE;
    s.scope = (ScopeSession){0};
}

/** @brief 立即收回本地权限。已提交的 STOP 不重发，驱动受理与电机复位分开报告。 */
static void Stop(bool clear)
{
    Revoke();
    const Can_Status result = CyberGear_Stop(&s.device, clear);
    if (result == CAN_OK)
    {
        s.state = STOP_UNCONFIRMED;
        s.pending = WAIT_STOP;
        s.sentAt = xTaskGetTickCount();
        Print("TX STOP queued%s, awaiting state=0\r\n", clear ? " (clear)" : "");
    }
    else
    {
        s.state = STOP_UNSENT;
        Print("ERR STOP unsent CAN=%u, check power!\r\n", (unsigned)result);
    }
}

/** @brief 任何已提交使能的会话发生异常，都要尝试一次停机，包括尚无状态回包的会话。 */
static void AbortCommand(const char *reason)
{
    if (Active())
    {
        Stop(false);
    }
    else if ((s.state == STOP_UNCONFIRMED) || (s.state == STOP_UNSENT))
    {
        /* 查询超时等后续错误也不能抹掉未确认的停机状态。 */
        s.pending = IDLE;
        s.watch = 0U;
        (void)xQueueReset(s_commands);
    }
    else
    {
        Revoke();
    }
    Print("ERR %s\r\n", reason);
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

/** @brief 公共统计不包括本订阅的队满计数，仅取计数快照，不操作驱动队列。 */
static uint32_t SubscriptionDrops(void)
{
    taskENTER_CRITICAL();
    const uint32_t drops = s_canRx.object->dropCount;
    taskEXIT_CRITICAL();
    return drops;
}

/** @brief 共存期间无法依赖每条命令的回包，额外检查总线异常、接收丢帧与发送积压。 */
static bool ScopeBusOK(bool sending)
{
    Can_Stats stats;
    if ((Can_GetStats(s.device.bus, &stats) != CAN_OK) || stats.busOff ||
        (stats.busOffCount != s.scope.busOffCount) || (stats.txFailed != s.scope.txFailed) ||
        (stats.rxDropCount != s.scope.rxDrops) || (stats.rxOverflows != s.scope.overflows) ||
        (SubscriptionDrops() != s.scope.subDrops))
    {
        AbortCommand("scope CAN error");
        return false;
    }
    if ((stats.txUsed != 0U) && ((TickType_t)(xTaskGetTickCount() - s.sentAt) >= REPLY_TICKS))
    {
        AbortCommand("scope TX stalled");
        return false;
    }
    if (sending && (stats.txUsed != 0U))
    {
        Print("ERR CAN busy, command rejected\r\n");
        return false;
    }
    return true;
}

/** @brief 仅在普通应答仍可用时准备。进入共存不改变原运行期限，也不会自动使能。 */
static void ArmScope(void)
{
    Can_Stats stats;
    if ((Can_GetStats(s.device.bus, &stats) != CAN_OK) || stats.busOff)
    {
        AbortCommand("scope CAN unavailable");
        return;
    }
    s.pending = IDLE;
    s.scope = (ScopeSession){
        .phase = SCOPE_READY, .armedAt = xTaskGetTickCount(),
        .busOffCount = stats.busOffCount, .txFailed = stats.txFailed, .rxDrops = stats.rxDropCount,
        .overflows = stats.rxOverflows, .subDrops = SubscriptionDrops()
    };
    Print("SCOPE ready, start PC plot only, wait for SCOPE live\r\n");
}

/** @brief 限时从提交使能时开始。绘图只允许发出请求，收到运行态之前一直标为未确认。 */
static void Enable(void)
{
    s.enableAt = xTaskGetTickCount();
    const Can_Status result = CyberGear_Enable(&s.device);
    const bool scoped = s.scope.phase == SCOPE_LIVE;
    Expect(result, scoped ? IDLE : WAIT_ENABLE);
    if (result == CAN_OK)
    {
        s.requireStop = true;
        s.state = ENABLE_REQUESTED;
        Print("TX ENABLE queued, %s\r\n", scoped ? "unconfirmed (scope)" : "awaiting state=2");
    }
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

/** @brief 仅匹配当前模式的运动目标可以不等待状态帧，调参和限值不能走这条路径。 */
static bool CanSetTarget(void)
{
    if (s.scope.phase == SCOPE_OFF)
    {
        return s.state == RUNNING;
    }
    return (s.scope.phase == SCOPE_LIVE) && Active();
}

static void TargetSent(Can_Status result)
{
    const bool scoped = s.scope.phase == SCOPE_LIVE;
    Expect(result, scoped ? IDLE : WAIT_FEEDBACK);
    if (scoped && (result == CAN_OK))
    {
        Print("TX target queued, unconfirmed (scope)\r\n");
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
    if ((index == CG_IQ_REF) || (index == CG_SPD_REF) || (index == CG_LOC_REF))
    {
        const uint16_t permitted[] = {0U, CG_LOC_REF, CG_SPD_REF, CG_IQ_REF};
        if ((permitted[s.mode] != index) || !CanSetTarget())
        {
            Print("ERR target rejected, check status\r\n");
            return;
        }
        if ((s.scope.phase == SCOPE_OFF) || ScopeBusOK(true))
        {
            TargetSent(CyberGear_Write(&s.device, index, value));
        }
        return;
    }
    if (s.scope.phase != SCOPE_OFF)
    {
        Print("ERR scope accepts motion targets only\r\n");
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
    if (((s.state != STOPPED) && (s.state != PREPARED)) &&
        ((s.state != RUNNING) || ((index != CG_LIMIT_CUR) && (index != CG_LIMIT_SPD) &&
                                  (index != CG_LIMIT_TORQUE))))
    {
        Print("ERR stop before tuning\r\n");
        return;
    }
    Expect(CyberGear_Write(&s.device, index, value), WAIT_FEEDBACK);
}

/** @brief 运行中可交接所有模式。未使能时只允许预先校验可安全归零的目标。 */
static void StartScope(void)
{
    if (s.scope.phase != SCOPE_OFF)
    {
        Print("ERR scope already selected, check status\r\n");
    }
    else if (s.state == RUNNING)
    {
        s.watch = 0U;
        ArmScope();
    }
    else if ((s.state == PREPARED) && ((s.mode == CG_SPEED) || (s.mode == CG_CURRENT)))
    {
        s.watch = 0U;
        s.scope.phase = SCOPE_CHECKING;
        Request(CG_RUN_MODE, CHECK_BEFORE_ENABLE);
    }
    else
    {
        Print("ERR verify speed/current mode or enable normally before scope on\r\n");
    }
}

static void Status(void)
{
    static const char *const states[] = {
        "unknown", "stop-unsent", "stop-unconfirmed", "stopped", "prepared",
        "enable-unconfirmed", "running"
    };
    static const char *const phases[] = {"off", "checking", "ready", "live"};
    static const char *const pending[] = {
        "idle", "stop", "id", "setid", "baud", "read", "mode", "verify-mode",
        "check-mode", "position", "prime", "verify-target", "enable", "feedback"
    };
    Print("LOCAL host=0x%02X motor=%u %s mode=%d scope=%s pending=%s "
          "lastFault21=0x%08lX lastWarn21=0x%08lX lostText=%lu\r\n",
          (unsigned)s.device.hostId, (unsigned)s.device.motorId, states[s.state],
          ((s.state == PREPARED) || Active()) ? (int)s.mode : -1, phases[s.scope.phase],
          pending[s.pending], (unsigned long)s.fault, (unsigned long)s.warning,
          (unsigned long)s.lostText);
}

/** @brief 本地命令只改变台架状态。setid 与 target 分别修改电机和选择本机访问的地址。 */
static void Execute(const CyberGear_Command *cmd)
{
    const uint32_t arg = cmd->argument;
    if ((s.scope.phase != SCOPE_OFF) && (cmd->op != CG_CMD_HELP) &&
        (cmd->op != CG_CMD_PARAMS) && (cmd->op != CG_CMD_STATUS) &&
        (cmd->op != CG_CMD_SCOPE) && (cmd->op != CG_CMD_STOP) &&
        (cmd->op != CG_CMD_ENABLE) && (cmd->op != CG_CMD_WRITE) && (cmd->op != CG_CMD_MIT))
    {
        Print("ERR scope active, stop before configuration or polling\r\n");
        return;
    }
    switch (cmd->op)
    {
        case CG_CMD_HELP:
            Print("id | status | params | read NAME | write NAME VALUE | watch NAME MS | watch off\r\n"
                  "stop | mode mit/position/speed/current | enable [100..60000 ms] | speed V | current A | position P\r\n");
            Print("scope on (before plot) | scope off (stop) | disable (stop)\r\n");
            Print("mit P V KP KD Nm | target ID | zero confirm | clear confirm | setid ID confirm | baud KBPS confirm\r\n");
            break;
        case CG_CMD_PARAMS:
            PrintParameters();
            break;
        case CG_CMD_STATUS:
            Status();
            break;
        case CG_CMD_SCOPE:
            StartScope();
            break;
        case CG_CMD_TARGET:
            if (s.requireStop || (arg == s.device.hostId))
            {
                Print("ERR need confirmed stop or address reserved\r\n");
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
            if (s.scope.phase != SCOPE_OFF)
            {
                if ((s.scope.phase != SCOPE_LIVE) || (s.state != PREPARED))
                {
                    Print("ERR need SCOPE live and unused preparation\r\n");
                }
                else if (ScopeBusOK(true))
                {
                    s.duration = pdMS_TO_TICKS(arg);
                    Enable();
                }
                break;
            }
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
            if ((s.mode != CG_MOTION) || !CanSetTarget())
            {
                Print("ERR enable mit first\r\n");
            }
            else if ((s.scope.phase == SCOPE_OFF) || ScopeBusOK(true))
            {
                TargetSent(CyberGear_Control(&s.device, &cmd->motion));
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
            if (!InitialTargetMatches(index, value))
            {
                AbortCommand("initial reference readback");
            }
            else if (s.scope.phase == SCOPE_CHECKING)
            {
                ArmScope();
            }
            else
            {
                Enable();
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
    /* 停机可抢占未完成的运动。旧运行回包、故障和标定状态均不得解除停机锁。 */
    if (previous == WAIT_STOP)
    {
        if ((f->state != 0U) || (f->faults != 0U))
        {
            PrintFeedback(f);
            return;
        }
    }
    else if ((f->faults != 0U) || (f->state != (Active() ? 2U : 0U)))
    {
        PrintFeedback(f);
        AbortCommand("motor fault or unexpected state");
        return;
    }
    else if (s.state == ENABLE_REQUESTED)
    {
        s.state = RUNNING;
        s.pending = IDLE;
        Print("OK enabled, timed stop active\r\n");
        PrintFeedback(f);
        return;
    }

    switch (previous)
    {
        case WAIT_STOP:
            s.requireStop = false;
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
        case WAIT_FEEDBACK:
            s.pending = IDLE;
            break;
        default:
            return;
    }
    PrintFeedback(f);
}

/** @brief 只接受本次准备之后、同一电机按顺序发送的两对分片。
 * @note 驱动无 RX 时间戳。同一轮积压的多对样本不能独自开启共存，载荷不参与状态判断。
 */
static void ObserveScope(uint32_t id, TickType_t now)
{
    const uint32_t motor = (uint32_t)s.device.motorId << 8U;
    if ((s.scope.phase != SCOPE_READY) && (s.scope.phase != SCOPE_LIVE))
    {
        return;
    }
    if (id == (CG_SCOPE_FIRST | motor))
    {
        s.scope.first = true;
        s.scope.firstAt = now;
    }
    else if ((id == (CG_SCOPE_SECOND | motor)) && s.scope.first)
    {
        s.scope.first = false;
        if ((TickType_t)(now - s.scope.firstAt) >= SCOPE_GAP_TICKS)
        {
            return;
        }
        const TickType_t gap = now - s.scope.pairAt;
        if ((s.scope.phase == SCOPE_READY) && s.scope.havePair && (gap != 0U) &&
            (gap < SCOPE_GAP_TICKS))
        {
            s.scope.phase = SCOPE_LIVE;
            Print("SCOPE live, %s\r\n", Active() ? "targets allowed" : "send enable [ms]");
        }
        s.scope.havePair = true;
        s.scope.pairAt = now;
    }
}

/** @brief PC 配置示波器不会抢占控制，PC 改动目标、模式等会使 MCU 原校验失效。 */
static bool PeerControl(uint32_t id)
{
    const uint32_t type = (id & CAN_EFF_MASK) >> 24U;
    if (type == 1U)
    {
        return (uint8_t)id == s.device.motorId;
    }
    return ((id & 0xFFFFU) == (CG_PC_SOURCE | s.device.motorId)) &&
           ((type == 3U) || (type == 4U) || (type == 6U) || (type == 7U) ||
            (type == 18U) || (type == 22U));
}

/** @brief 分地址、类型处理回复。只有目标新地址的 UID 回包才能切换本地寻址。 */
static void HandleFrame(const Can_Frame *frame, TickType_t receivedAt, bool acceptReply)
{
    if ((frame->len != 8U) || ((frame->can_id & ~CAN_EFF_MASK) != CAN_EFF_FLAG))
    {
        return;
    }
    if ((frame->can_id & 0x1F000000U) == 0x0A000000U)
    {
        ObserveScope(frame->can_id, receivedAt);
        return;
    }
    if (PeerControl(frame->can_id))
    {
        if ((s.state == PREPARED) || (s.state == STOPPED) || Active())
        {
            AbortCommand("external control detected, use one controller");
        }
        return;
    }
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
    /* 本轮刚发出的请求不能由同一批积压帧确认，故障信息仍需立即处理。 */
    if (!acceptReply && (reply.type != CG_FAULT) &&
        ((reply.type != CG_FEEDBACK) || (reply.data.feedback.faults == 0U)))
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

/** @brief 先检查不可续期的运行期限和采样连续性，再处理本轮回包。 */
static bool CheckLimits(TickType_t now)
{
    taskENTER_CRITICAL();
    const bool stop = s_stopRequested;
    s_stopRequested = false;
    taskEXIT_CRITICAL();
    if (stop)
    {
        Stop(false);
        return false;
    }
    if (Active() && ((TickType_t)(now - s.enableAt) >= s.duration))
    {
        Stop(false);
        Print("TIME limit, stop requested\r\n");
        return false;
    }
    if ((s.scope.phase == SCOPE_READY) || (s.scope.phase == SCOPE_LIVE))
    {
        if ((s.scope.phase == SCOPE_LIVE) &&
            ((TickType_t)(now - s.scope.pairAt) >= SCOPE_GAP_TICKS))
        {
            AbortCommand("scope stream lost");
            return false;
        }
        if ((!Active() || (s.scope.phase == SCOPE_READY)) &&
            ((TickType_t)(now - s.scope.armedAt) >= SCOPE_ARM_TICKS))
        {
            AbortCommand("scope preparation expired");
            return false;
        }
        return ScopeBusOK(false);
    }
    return true;
}

/** @brief 先抢占停机，再处理已收到的应答，最后处理普通超时和串口命令。 */
static void Service(void)
{
    CyberGear_Command cmd;
    /* 先固定本轮已经到达的帧。处理时发起的新事务，其快速回复留给下一轮。 */
    Can_Frame batch[FRAME_DEPTH];
    size_t count = 0U;
    Can_Status result = CAN_TIMEOUT;
    while (count < FRAME_DEPTH)
    {
        result = Can_Read(&s_canRx, &batch[count], 0U);
        if (result != CAN_OK)
        {
            break;
        }
        ++count;
    }
    const TickType_t receivedAt = xTaskGetTickCount();
    bool acceptReply = CheckLimits(receivedAt);
    if ((result != CAN_OK) && (result != CAN_TIMEOUT) && (s.pending != WAIT_STOP) &&
        (Active() || (s.state == PREPARED) || (s.pending != IDLE)))
    {
        AbortCommand("CAN receive error");
        acceptReply = false;
    }
    /* 没有硬件时间戳，过期的读回不能触发使能。恰在截止 tick 收到则先处理。 */
    if ((s.pending != IDLE) && ((TickType_t)(receivedAt - s.sentAt) > REPLY_TICKS))
    {
        acceptReply = false;
    }
    for (size_t i = 0U; i < count; ++i)
    {
        const Pending before = s.pending;
        HandleFrame(&batch[i], receivedAt, acceptReply);
        if (s.pending != before)
        {
            acceptReply = false;
        }
    }

    const TickType_t now = xTaskGetTickCount();
    if ((s.pending != IDLE) && ((TickType_t)(now - s.sentAt) >= REPLY_TICKS))
    {
        if (s.pending == WAIT_STOP)
        {
            s.pending = IDLE;
            Print("WARN STOP unconfirmed, check motor and retry stop with plot off\r\n");
        }
        else
        {
            AbortCommand("response timeout");
        }
        return;
    }
    if (s.pending != IDLE)
    {
        if ((xQueuePeek(s_commands, &cmd, 0U) == pdPASS) && (cmd.op == CG_CMD_STATUS) &&
            (xQueueReceive(s_commands, &cmd, 0U) == pdPASS))
        {
            Status();
        }
        return;
    }
    if (xQueueReceive(s_commands, &cmd, 0U) == pdPASS)
    {
        Execute(&cmd);
    }
    else if ((s.watch != 0U) && ((TickType_t)(now - s.sampledAt) >= s.interval))
    {
        s.sampledAt = now;
        Request(s.watch, WAIT_READ);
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
    /* 订阅电机协议与 PC 观察帧，控制任务再按当前电机地址核对。 */
    static const Can_Filter filters[] = {
        {CAN_EFF_FLAG | 0x000000FEU, FRAME_TYPE_MASK | 0xFFU},
        {CAN_EFF_FLAG | 0x02000000U | CYBERGEAR_HOST_ID, FRAME_TYPE_MASK | 0xFFU},
        {CAN_EFF_FLAG | 0x11000000U | CYBERGEAR_HOST_ID, FRAME_TYPE_MASK | 0xFFU},
        {CAN_EFF_FLAG | 0x15000000U, FRAME_TYPE_MASK},
        CG_SCOPE_FILTER,
        CG_PC_FILTER,
        CG_MOTION_FILTER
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

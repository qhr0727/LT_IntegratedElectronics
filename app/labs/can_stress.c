/**
 * @file can_stress.c
 * @brief 通过 UART1 触发 FlexCAN0 内部回环或独立台架上的正常模式请求应答。
 * @details 仅本实验切换工作模式并读取内部计数。发送、订阅换表、接收均走原有 BSP。
 *          回环期间 CAN0 暂停外部通信。外部应答不切换模式，只回复带本批标记的有效请求。
 */
#include "can_stress.h"

#if (APP_TEST_ENABLE == 1) && (CONFIG_CAN_LAB_ENABLE == 1)
#include <string.h>

#include "board_can.h"
#include "can_internal.h"
#include "can_monitor.h"
#include "FlexCAN_Ip.h"
#include "FlexCAN_Ip_HwAccess.h"
#include "OsIf_Timer_Custom.h"
#include "S32K39_MC_RGM.h"
#include "S32K39_PMC.h"

#define FAIL_IDLE      (1UL << 0U)   /**< 驱动、邮箱或队列未就绪。 */
#define FAIL_MODE      (1UL << 1U)   /**< 无法确认内部回环。 */
#define FAIL_FILTER    (1UL << 2U)   /**< 软件规则切换或恢复失败。 */
#define FAIL_TX        (1UL << 3U)   /**< 提交失败、超时或发送完成数不符。 */
#define FAIL_RX        (1UL << 4U)   /**< 硬件通过数或消费者计数不符。 */
#define FAIL_DATA      (1UL << 5U)   /**< 帧内容、路由或唯一性错误。 */
#define FAIL_DRIVER    (1UL << 6U)   /**< 非预期队满、FIFO 溢出或驱动异常。 */
#define FAIL_RESTORE   (1UL << 7U)   /**< 未恢复正常模式，禁止继续发送。 */
#define FAIL_PEER      (1UL << 8U)   /**< 第二生产者没有按期交回控制权。 */
#define FAIL_HOLD      (1UL << 9U)   /**< 慢读任务未按期确认暂停。 */
#define FAIL_WIRE      (1UL << 10U)  /**< 外部握手失败或超过收发期限。 */
#define FAIL_TRACE     (1UL << 11U)  /**< FIFO 次序、测时或计数异常，不使用本批时延。 */
#define WIRE_REQUEST   (CAN_EFF_FLAG | 0x01021105U)  /**< 测试主机 02 向本机 05 发送共享命令。 */
#define WIRE_REPLY     (CAN_EFF_FLAG | 0x0105A102U)  /**< 本机 05 对主机 02 的专用应答。 */
#define WIRE_LIMIT_MS  (5000U)        /**< 串口意外断开后也不得持续响应。 */
#define ID_BASE        (0x102U)      /**< 序号从 TYPE=1、SRC=2 开始，最大值仍在 13 位内。 */
#define LOOP_READY     (3U)          /**< LPB 和自接收均使能，控制器已经离开冻结状态。 */

BUILD_ASSERT(CAN_MON_COUNT == 3, "CAN lab monitor count");
BUILD_ASSERT(sizeof(CanStressReport) == (38U * 4U), "CAR3 wire size");
BUILD_ASSERT(sizeof(CanStressDiag) == (20U * 4U), "CDG1 wire size");
BUILD_ASSERT(CAN_TX_MB_COUNT == 1U, "FIFO uses MB0 only");
BUILD_ASSERT(sizeof(CanStressFifoReport) == (30U * 4U), "CTF1 wire size");

/** @brief 每个消费者独立更新一份位图，防止重复帧抵消丢失帧。FIFO 另查应答顺序。 */
typedef struct
{
    uint32_t seen[LAB_CAN_MAX_FRAMES / 32U];
    uint32_t bad, duplicate, firstBad, digest;
} Validation;

/** @brief 两个发送任务分别统计提交数和等待发送容量的次数。 */
typedef struct
{
    uint32_t submitted, retry;
    Can_Status status;
} Sender;

static Validation s_checks[CAN_MON_COUNT];
static Sender s_senders[2];
static LabCommand s_batch;             /**< 直到所有发送和校验结束才允许覆盖。 */
static TickType_t s_start;
static bool s_locked;                  /**< 硬件未恢复或生产者超时时保留现场，等待复位。 */
static volatile bool s_wireActive;      /**< 仅 ARM3 对应批次开放，达到上限或超时后关闭。 */
static CanStressDiag s_diag;            /**< 仅初始化和 LabCtrl 写入。本次启动内保留最近异常批次。 */
static volatile uint32_t s_wireSeq;     /**< Motor 写入，LabCtrl 读取；仅代表最近尝试应答的序号。 */

/** @brief 序号映射到有限的在途样本槽，计时器回绕用无符号减法处理。 */
typedef struct
{
    uint32_t rx, queued, started;
    uint16_t seq;
    uint8_t stage;                       /**< 0 为空，1～3 分别等待入队、启动和完成。 */
} TxSample;

/* 台架最多 32 笔未应答请求。超过槽位跨度时报告冲突，禁止覆盖后生成错误延迟。 */
static TxSample s_samples[64];
static CanStressFifoReport s_timing;
static uint32_t s_lastDone;              /**< 检查应答是否倒序，缺号单独由收发计数和主机检测。 */
static uint32_t s_limits[4];             /**< 在批首换算，ISR 内不做除法或串口操作。 */

/**
 * @brief 在相同测量区间内保存峰值和对应的请求序号。
 * @param[in] ticks 两个采样点的 STM0 计数差。
 * @param[in] seq 本批请求的大端序号。
 * @param[in,out] peak 当前最大耗时。
 * @param[in,out] index 峰值所属序号。
 */
static void Peak(uint32_t ticks, uint32_t seq, uint32_t *peak, uint32_t *index)
{
    if ((*index == UINT32_MAX) || (ticks > *peak))
    {
        *peak = ticks;
        *index = seq;
    }
}

/**
 * @brief 对同一序号依次记录 RX、软件入队、硬件装载与 TX 完成。
 * @param[in] event 驱动实际执行到的阶段，任务临界区与 CAN 中断串行访问记录。
 * @param[in] frame 仅在本次调用中读取。请求和应答都用前两字节携带同一序号。
 * @note 完整延迟按同一帧相减，不能将不同帧的分段最大值相加。
 */
static void TraceFifo(Can_TraceEvent event, const Can_Frame *frame)
{
    const uint32_t now = OsIf_Timer_Custom_GetCounter();
    const uint32_t id = (event == CAN_TRACE_RX) ? WIRE_REQUEST : WIRE_REPLY;
    if ((frame->can_id != id) || (frame->len != 8U))
    {
        ++s_timing.faults;
        return;
    }
    const uint32_t seq = ((uint32_t)frame->data[0] << 8U) | frame->data[1];
    TxSample *sample = &s_samples[seq % ARRAY_SIZE(s_samples)];
    if ((seq >= s_batch.size) || (sample->stage != (uint8_t)event) ||
        ((event != CAN_TRACE_RX) && (sample->seq != seq)))
    {
        ++s_timing.faults;
        return;
    }
    switch (event)
    {
        case CAN_TRACE_RX:
            sample->rx = now;
            sample->seq = (uint16_t)seq;
            ++s_timing.received;
            break;
        case CAN_TRACE_QUEUED:
            sample->queued = now;
            ++s_timing.queued;
            if (g_can0.txUsed > s_timing.peakUsed) { s_timing.peakUsed = g_can0.txUsed; }
            Peak(now - sample->rx, seq, &s_timing.maxRx, &s_timing.rxSeq);
            break;
        case CAN_TRACE_STARTED:
            sample->started = now;
            ++s_timing.started;
            Peak(now - sample->queued, seq, &s_timing.maxWait, &s_timing.waitSeq);
            break;
        case CAN_TRACE_DONE:
        {
            const uint32_t total = now - sample->rx;
            if ((s_timing.completed != 0U) && (seq <= s_lastDone)) { ++s_timing.orderErrors; }
            s_lastDone = seq;
            ++s_timing.completed;
            Peak(now - sample->started, seq, &s_timing.maxMb, &s_timing.mbSeq);
            Peak(total, seq, &s_timing.maxTotal, &s_timing.totalSeq);
            if (total >= s_limits[0]) { ++s_timing.over1; }
            if (total >= s_limits[1]) { ++s_timing.over5; }
            if (total >= s_limits[2]) { ++s_timing.over10; }
            if (total >= s_limits[3]) { ++s_timing.over139; }
            sample->stage = 0U;
            return;
        }
        default:
            ++s_timing.faults;
            return;
    }
    ++sample->stage;
}

/**
 * @brief 在控制任务中准备本批统计，待开始应答时才安装观察函数。
 * @param[in] id 对应 ARM3 和 CAR3 的批号。
 */
static void PrepareTiming(uint32_t id)
{
    (void)memset(s_samples, 0, sizeof(s_samples));
    s_timing = (CanStressFifoReport){
        .magic = CAN_FIFO_MAGIC, .id = id, .capacity = CAN_TX_DEPTH,
        .timerHz = OsIf_Timer_Custom_MicrosToTicks(1000000U),
        .writeSeq = UINT32_MAX, .rxSeq = UINT32_MAX, .waitSeq = UINT32_MAX,
        .mbSeq = UINT32_MAX, .totalSeq = UINT32_MAX
    };
    s_limits[0] = OsIf_Timer_Custom_MicrosToTicks(1000U);
    s_limits[1] = OsIf_Timer_Custom_MicrosToTicks(5000U);
    s_limits[2] = OsIf_Timer_Custom_MicrosToTicks(10000U);
    s_limits[3] = OsIf_Timer_Custom_MicrosToTicks(139300U);
}

/**
 * @brief Motor 只零等待提交应答。队满或其他错误按实际原因计数，不在接收任务里等待补发。
 * @param[in] reply 已校验并变换载荷的应答。
 * @return 发送接口的原始结果。
 */
static Can_Status TimedWrite(const Can_Frame *reply)
{
    const Can_SubObject *motor = g_canMonitors[CAN_MON_MOTOR]->subscription->object;
    const uint32_t drops = motor->dropCount;
    const uint32_t start = OsIf_Timer_Custom_GetCounter();
    const Can_Status status = Can_Write(CAN_INSTANCE_0, reply, 0U);
    const uint32_t elapsed = OsIf_Timer_Custom_GetCounter() - start;
    s_timing.dropsDuringWrite += motor->dropCount - drops;
    Peak(elapsed, s_wireSeq, &s_timing.maxWrite, &s_timing.writeSeq);
    const uint32_t depth = uxQueueMessagesWaiting(motor->queue);
    if (depth > s_timing.queueHigh) { s_timing.queueHigh = depth; }
    if (status == CAN_TIMEOUT) { ++s_timing.full; }
    else if (status != CAN_OK) { ++s_timing.failures; }
    return status;
}

void CanStress_CaptureBoot(void)
{
    /* 这里已执行启动代码及板级初始化。只记录此时仍能读到的锁存值。 */
    s_diag.des = IP_MC_RGM->DES;
    s_diag.fes = IP_MC_RGM->FES;
    s_diag.frec = IP_MC_RGM->FREC;
    s_diag.lvsc = IP_PMC->LVSC;
    s_diag.sequence = UINT32_MAX;
    s_diag.observedMs = UINT32_MAX;
}

void CanStress_GetDiag(uint32_t id, CanStressDiag *diag)
{
    *diag = s_diag;
    diag->magic = CAN_DIAG_MAGIC;
    diag->id = id;
    diag->uptimeMs = xTaskGetTickCount() * portTICK_PERIOD_MS;
    taskENTER_CRITICAL();
    diag->ecr = IP_CAN_0->ECR;
    diag->errors = g_can0.errorCount;
    diag->lastError = g_can0.lastError;
    taskEXIT_CRITICAL();
}

/**
 * @brief 在 LabCtrl 首次发现本批驱动错误增量时保存上下文，后续正常批次不覆盖。
 * @param[in] baseline 尚未换算成增量的批首计数。
 * @return 本批是否已经采样。驱动计数也包含非总线错误，最近 ESR1 可能来自历史中断。
 * @note 任务采样时硬件可能已重发成功，序号只能用于缩小抓包范围，不能认作故障帧。
 */
static bool ObserveWireError(const CanStressReport *baseline)
{
    if (g_can0.errorCount == baseline->errors) { return false; }
    s_diag.batch = s_batch.id;
    s_diag.seed = s_batch.seed;
    s_diag.observedMs = (xTaskGetTickCount() - s_start) * portTICK_PERIOD_MS;
    taskENTER_CRITICAL();
    s_diag.sequence = s_wireSeq;
    s_diag.tx = g_can0.txCount - baseline->tx;
    s_diag.rx = g_can0.rxCount - baseline->rx;
    s_diag.pending = g_can0.txPending;
    s_diag.observedEcr = IP_CAN_0->ECR;
    s_diag.observedError = g_can0.lastError;
    taskEXIT_CRITICAL();
    return true;
}

/**
 * @brief 查看实际寄存器，防止误在普通总线上压测。
 * @return 位 0～4 分别表示回环、自接收、冻结、未就绪、只听。正常值为 0。
 */
static uint32_t Mode(void)
{
    const uint32_t ctrl = IP_CAN_0->CTRL1;
    const uint32_t mcr = IP_CAN_0->MCR;
    return ((ctrl & FLEXCAN_CTRL1_LPB_MASK) ? 1U : 0U) |
           ((mcr & FLEXCAN_MCR_SRXDIS_MASK) ? 0U : 2U) |
           ((mcr & FLEXCAN_MCR_FRZACK_MASK) ? 4U : 0U) |
           ((mcr & FLEXCAN_MCR_NOTRDY_MASK) ? 8U : 0U) |
           ((ctrl & FLEXCAN_CTRL1_LOM_MASK) ? 16U : 0U);
}

/**
 * @brief 仅在无在途帧时进入 Freeze，切换工作模式，保留 FIFO 和中断配置。
 * @param[in] loop true 进入内部回环，false 恢复原工程的正常模式和禁止自接收。
 * @return RTD 调用成功且寄存器回读符合要求时返回 true。
 */
static bool SwitchMode(bool loop)
{
    if ((g_can0.txPending != 0U) || (g_can0.txUsed != 0U) ||
        (uxSemaphoreGetCount(g_can0.txSlots) != CAN_TX_DEPTH))
    {
        return false;
    }
    if (FLEXCAN_STATUS_SUCCESS != FlexCAN_Ip_EnterFreezeMode(0U))
    {
        /* 超时后 HALT 请求仍可能有效，撤销请求，不允许本批提交报文。 */
        (void)FlexCAN_Ip_ExitFreezeMode(0U);
        return false;
    }
    FlexCAN_SetOperationMode(IP_CAN_0, loop ? FLEXCAN_LOOPBACK_MODE : FLEXCAN_NORMAL_MODE);
    if (!loop)
    {
        /* RTD 的 NORMAL 分支只清 LPB、LOM，需另外恢复 SRXDIS。 */
        FlexCAN_SetSelfReception(IP_CAN_0, FALSE);
    }
    if (FLEXCAN_STATUS_SUCCESS != FlexCAN_Ip_ExitFreezeMode(0U))
    {
        return false;
    }
    for (uint32_t i = 0U; i < 10U; ++i)
    {
        if (Mode() == (loop ? LOOP_READY : 0U))
        {
            return true;
        }
        vTaskDelay(1U);
    }
    return false;
}

/**
 * @brief 构造本批第 seq 帧。序号在扩展 ID 中，零字节报文也能逐帧查重。
 * @param[in] seq 从 0 开始的批内序号。DLC 场景每十帧有一帧标准帧，应被硬件拒收。
 * @param[out] frame 生成完整经典 CAN 数据帧。非有效数据和保留区均为 0。
 */
static void BuildFrame(uint32_t seq, Can_Frame *frame)
{
    static const uint8_t commands[] = {0x10U, 0x20U, 0x11U, 0x11U, 0x30U, 0x10U};
    uint32_t cmd = 0x11U;
    uint32_t dst = BOARD_ADDR_SELF;
    *frame = (Can_Frame){.len = 8U};
    if ((s_batch.param == LAB_CAN_WIRE) || (s_batch.param == LAB_CAN_FIFO))
    {
        /* 真实总线上使用固定地址，前两字节为大端序号，余下六字节按批次种子重建。 */
        frame->can_id = WIRE_REQUEST;
        frame->data[0] = (uint8_t)(seq >> 8U);
        frame->data[1] = (uint8_t)seq;
        for (uint32_t i = 2U; i < 8U; ++i)
        {
            frame->data[i] = Lab_Byte(s_batch.seed, LAB_PATTERN_PSEUDORANDOM, seq * 8U + i);
        }
        return;
    }
    if (s_batch.param == LAB_CAN_ROUTE)
    {
        const uint32_t slot = seq % 6U;
        cmd = commands[slot];
        if (slot == 3U) { dst = BOARD_ADDR_BROADCAST; }
        if (slot == 5U) { dst = BOARD_ADDR_SELF ^ 1U; }
    }
    if ((s_batch.param == LAB_CAN_DLC) && (seq % 10U == 9U))
    {
        frame->can_id = 0x123U;
    }
    else
    {
        frame->can_id = CAN_EFF_FLAG | ((ID_BASE + seq) << 16U) | BOARD_CMD_ID(cmd) | dst;
        if (s_batch.param == LAB_CAN_DLC)
        {
            frame->len = (uint8_t)(seq % 10U);
        }
    }
    for (uint32_t i = 0U; i < frame->len; ++i)
    {
        frame->data[i] = Lab_Byte(s_batch.seed, s_batch.pattern, seq * 8U + i);
    }
}

/**
 * @brief 根据协议要求独立判断本订阅者是否应当收到该序号。
 * @param[in] id 消费者身份。
 * @param[in] seq 已确认范围的序号。
 * @return 该消费者应收到时返回 true。慢读场景还会独立检查队满丢弃数。
 */
static bool Routed(CanMonitorId id, uint32_t seq)
{
    if (s_batch.param == LAB_CAN_ROUTE)
    {
        const uint32_t slot = seq % 6U;
        return (slot < 5U) && ((id == CAN_MON_DEBUG) || (slot == 2U) ||
                               (slot == 3U) || (slot == (uint32_t)id));
    }
    if (s_batch.param == LAB_CAN_DLC) { return seq % 10U != 9U; }
    return (id != CAN_MON_DEBUG) || (s_batch.param != LAB_CAN_PAUSE);
}

/**
 * @brief 由 Motor 任务走公共 Can_Write 接口应答，禁止自动循环发帧。
 * @param[in] request 本批首次出现且 ID、DLC、序号和载荷均验证通过的请求。
 * @note 保留序号，变换另外六个字节，便于主机排除串口回显。满队列显式计错并继续读帧。
 */
static void ReplyOnWire(const Can_Frame *request)
{
    Sender *sender = &s_senders[0];
    if (!s_wireActive || ((sender->status != CAN_OK) && (sender->status != CAN_TIMEOUT)) ||
        (Mode() != 0U) ||
        ((xTaskGetTickCount() - s_start) >= pdMS_TO_TICKS(WIRE_LIMIT_MS)))
    {
        return;
    }
    Can_Frame reply = *request;
    reply.can_id = WIRE_REPLY;
    for (size_t i = 2U; i < 8U; ++i) { reply.data[i] ^= 0xA5U; }
    s_wireSeq = ((uint32_t)request->data[0] << 8U) | request->data[1];
    const Can_Status status = (s_batch.param == LAB_CAN_FIFO) ? TimedWrite(&reply) :
                              Can_Write(CAN_INSTANCE_0, &reply, 0U);
    if (status == CAN_OK) { ++sender->submitted; }
    else
    {
        sender->status = status;
        if (status == CAN_TIMEOUT) { ++sender->retry; }
    }
}

/**
 * @brief 在三个真实的 APP 任务内检查 ID、DLC、载荷、填充、重复和错误投递。
 * @param[in] id 当前任务的实验身份，每个任务只写自己的统计区。
 * @param[in] frame Can_Read 返回的整帧副本。摘要由上位机独立生成并交叉核验。
 */
static void CheckFrame(CanMonitorId id, const Can_Frame *frame)
{
    Validation *check = &s_checks[id];
    const bool wire = (s_batch.param == LAB_CAN_WIRE) || (s_batch.param == LAB_CAN_FIFO);
    const uint32_t seq = wire ? ((frame->len == 8U) ?
                         (((uint32_t)frame->data[0] << 8U) | frame->data[1]) : UINT32_MAX) :
                         (((frame->can_id & CAN_EFF_MASK) >> 16U) - ID_BASE);
    bool bad = (seq >= s_batch.size);
    if (!bad)
    {
        Can_Frame expected;
        BuildFrame(seq, &expected);
        bad = !Routed(id, seq) || (memcmp(&expected, frame, sizeof(expected)) != 0);
        const uint32_t bit = 1UL << (seq % 32U);
        if ((check->seen[seq / 32U] & bit) != 0U)
        {
            ++check->duplicate;
            bad = true;
        }
        if (!bad)
        {
            check->seen[seq / 32U] |= bit;
            if (wire && (id == CAN_MON_MOTOR)) { ReplyOnWire(frame); }
        }
    }
    if (bad && (++check->bad == 1U))
    {
        check->firstBad = frame->can_id;
    }
    /* FNV-1a 覆盖 16 字节的实际结构体。逐帧异或核对内容，时序由 TraceFifo 单独检查。 */
    const uint8_t *bytes = (const uint8_t *)frame;
    uint32_t hash = 2166136261U;
    for (size_t i = 0U; i < sizeof(*frame); ++i)
    {
        hash = (hash ^ bytes[i]) * 16777619U;
    }
    check->digest ^= hash;
}

/**
 * @brief 连续提交完整报文。先尝试零等待，遇到 FIFO 满再限时等待容量。
 * @param[in] source 0 为 LabCtrl，1 为 LabPeer。并发时两个任务分别负责偶数和奇数。
 */
static void ProduceFrames(uint32_t source)
{
    Sender *sender = &s_senders[source];
    const uint32_t step = (s_batch.param == LAB_CAN_DUAL) ? 2U : 1U;
    for (uint32_t i = source; i < s_batch.size; i += step)
    {
        Can_Frame frame;
        BuildFrame(i, &frame);
        if ((Mode() != LOOP_READY) || ((xTaskGetTickCount() - s_start) >= pdMS_TO_TICKS(2500U)))
        {
            sender->status = CAN_NOT_READY;
            break;
        }
        sender->status = Can_Write(CAN_INSTANCE_0, &frame, 0U);
        if (sender->status == CAN_TIMEOUT)
        {
            ++sender->retry;
            sender->status = Can_Write(CAN_INSTANCE_0, &frame, pdMS_TO_TICKS(20U));
        }
        if (sender->status != CAN_OK) { break; }
        ++sender->submitted;
        if (step == 2U) { taskYIELD(); }
    }
}

/** @brief 第二个生产者仅在 LabCtrl 已经设置好模式和本批序号范围后运行。 */
void CanStress_Peer(void)
{
    ProduceFrames(1U);
}

/**
 * @brief 等待发送 FIFO 和公共队列排空和消费者提交读计数，连续两个采样点均空闲才通过。
 * @param[in] skipDebug 慢读阶段允许 Debug 队列保持满载。
 * @return 最多等待 200 ms。仅在驱动已运行、三个实验任务均已创建后调用。
 */
static bool WaitIdle(bool skipDebug)
{
    const TickType_t start = xTaskGetTickCount();
    bool previous = false;
    do
    {
        bool idle = (g_can0.txPending == 0U) && !g_can0.rearmPending &&
                    ((IP_CAN_0->ERFSR & FLEXCAN_ERFSR_ERFEL_MASK) == 0U) &&
                    (g_can0.txUsed == 0U) && (uxSemaphoreGetCount(g_can0.txSlots) == CAN_TX_DEPTH) &&
                    (uxQueueMessagesWaiting(g_can0.rxQueue) == 0U);
        for (size_t i = 0U; i < CAN_MON_COUNT; ++i)
        {
            const CanMonitor *m = g_canMonitors[i];
            if (!(skipDebug && (i == CAN_MON_DEBUG)) &&
                (m->count != m->subscription->object->rxCount))
            {
                idle = false;
            }
        }
        if (idle && previous) { return true; }
        previous = idle;
        vTaskDelay(1U);
    } while ((xTaskGetTickCount() - start) < pdMS_TO_TICKS(200U));
    return false;
}

/**
 * @brief 记录累计值或相对于开始时刻的增量。无符号减法允许 32 位计数器自然回绕。
 * @param[in,out] r 初次调用时统计字段须清零，第二次调用时保留第一次的基线。
 */
static void Snapshot(CanStressReport *r)
{
    taskENTER_CRITICAL();
    r->tx = g_can0.txCount - r->tx;
    r->rx = g_can0.rxCount - r->rx;
    r->lost = g_can0.rxDropCount - r->lost;
    r->overflow = g_can0.rxOverflows - r->overflow;
    r->water = g_can0.rxWatermarks - r->water;
    r->errors = g_can0.errorCount - r->errors;
    for (size_t i = 0U; i < CAN_MON_COUNT; ++i)
    {
        const CanMonitor *m = g_canMonitors[i];
        r->read[i] = m->count - r->read[i];
        r->drops[i] = m->subscription->object->dropCount - r->drops[i];
    }
    taskEXIT_CRITICAL();
}

/**
 * @brief 汇总最终硬件状态和栈余量。只查询不切换模式，故障时同样可读取。
 * @param[out] r 当前批次报告。
 */
static void Diagnostics(CanStressReport *r)
{
    r->state = (uint32_t)g_can0.state;
    r->mode = Mode();
    r->pending = g_can0.txPending;
    r->lastError = g_can0.lastError;
    r->esr = IP_CAN_0->ESR1;
    r->erfsr = IP_CAN_0->ERFSR;
    if ((r->mode != 0U) || s_locked) { r->flags |= FAIL_RESTORE; }
    if ((g_can0.state != CAN_RUNNING) || (NULL == g_can0.rxTask))
    {
        r->flags |= FAIL_IDLE;
        return;
    }
    r->freeMb = (g_can0.txPending == 0U) ? 1U : 0U;
    r->minStack = uxTaskGetStackHighWaterMark(g_can0.rxTask);
    for (size_t i = 0U; i < CAN_MON_COUNT; ++i)
    {
        const CanMonitor *m = g_canMonitors[i];
        if ((NULL == m) || (NULL == m->handle))
        {
            r->flags |= FAIL_IDLE;
            return;
        }
        const uint32_t words = uxTaskGetStackHighWaterMark(m->handle);
        if (words < r->minStack) { r->minStack = words; }
    }
}

/**
 * @brief 安排 Debug 暂停投递、重叠过滤或暂停消费，其余两个 APP 不改变。
 * @param[in] debug Debug 的实验监视对象。
 * @return 返回失败位，0 表示可以开始发送。
 */
static uint32_t ConfigureDebug(CanMonitor *debug)
{
    static const Can_Filter overlap[] = {{0U, 0U}, {CAN_EFF_FLAG, CAN_EFF_FLAG}};
    if (s_batch.param == LAB_CAN_PAUSE)
    {
        return (Can_SetFilters(debug->subscription, NULL, 0U) == CAN_OK) ? 0U : FAIL_FILTER;
    }
    if (s_batch.param == LAB_CAN_OVERLAP)
    {
        return (Can_SetFilters(debug->subscription, overlap, ARRAY_SIZE(overlap)) == CAN_OK)
               ? 0U : FAIL_FILTER;
    }
    if (s_batch.param == LAB_CAN_SLOW)
    {
        const TickType_t start = xTaskGetTickCount();
        debug->hold = true;
        while (!debug->held)
        {
            if ((xTaskGetTickCount() - start) >= pdMS_TO_TICKS(180U)) { return FAIL_HOLD; }
            vTaskDelay(1U);
        }
    }
    return 0U;
}

/**
 * @brief 对比硬件通过数、三个队列的读数与丢弃量，独立核对校验结果。
 * @param[in,out] r 已经更新为批次增量的报告。
 */
static void Evaluate(CanStressReport *r)
{
    uint32_t expected = r->requested;
    if (r->test == LAB_CAN_ROUTE) { expected -= r->requested / 6U; }
    if (r->test == LAB_CAN_DLC) { expected -= r->requested / 10U; }
    if (r->rx != expected) { r->flags |= FAIL_RX; }
    if ((r->submitted != r->requested) || (r->tx != r->requested) ||
        (r->pending != 0U) || (r->freeMb != CAN_TX_MB_COUNT) || (g_can0.txUsed != 0U))
    {
        r->flags |= FAIL_TX;
    }
    if ((r->lost | r->overflow | r->errors) != 0U) { r->flags |= FAIL_DRIVER; }
    for (size_t i = 0U; i < CAN_MON_COUNT; ++i)
    {
        uint32_t read = expected;
        uint32_t drop = 0U;
        if (i == CAN_MON_DEBUG)
        {
            if (r->test == LAB_CAN_PAUSE) { read = 0U; }
            if (r->test == LAB_CAN_SLOW)
            {
                read = g_canMonitors[i]->subscription->queueDepth;
                drop = expected - read;
            }
        }
        else if (r->test == LAB_CAN_ROUTE)
        {
            read = r->requested / 2U;
        }
        if (r->read[i] != read) { r->flags |= FAIL_RX; }
        if (r->drops[i] != drop) { r->flags |= FAIL_DRIVER; }
        const Validation *check = &s_checks[i];
        if ((r->bad == 0U) && (check->bad != 0U)) { r->firstBad = check->firstBad; }
        r->bad += check->bad;
        r->duplicate += check->duplicate;
        r->digest[i] = check->digest;
    }
    if (r->bad != 0U) { r->flags |= FAIL_DATA; }
}

/**
 * @brief 启动生产者，等待 FIFO 排空和 MB0 完成。超时后禁止覆盖仍在使用的批次状态。
 * @param[in] begin LabPeer 启动信号量。
 * @param[in] finished LabPeer 已完成当前批次的信号量。
 * @param[in,out] r 记录发送和回环接收阶段耗时，不计串口、切换模式和慢读准备时间。
 */
static void Transfer(SemaphoreHandle_t begin, SemaphoreHandle_t finished, CanStressReport *r)
{
    s_start = xTaskGetTickCount();
    const bool dual = s_batch.param == LAB_CAN_DUAL;
    if (dual) { (void)xSemaphoreGive(begin); }
    ProduceFrames(0U);
    if (dual && (xSemaphoreTake(finished, pdMS_TO_TICKS(3000U)) != pdPASS))
    {
        r->flags |= FAIL_PEER;
        s_locked = true;
        return;
    }
    r->peer = s_senders[1].submitted;
    r->submitted = s_senders[0].submitted + r->peer;
    r->retry = s_senders[0].retry + s_senders[1].retry;
    r->txStatus = (uint32_t)s_senders[0].status;
    r->peerStatus = (uint32_t)s_senders[1].status;
    if (!WaitIdle(s_batch.param == LAB_CAN_SLOW)) { r->flags |= FAIL_IDLE; }
    r->elapsedMs = (xTaskGetTickCount() - s_start) * portTICK_PERIOD_MS;
}

/**
 * @brief 在 Normal 模式等待外部请求，完成后排空发送 FIFO 并撤销观察点。
 * @param[in] cmd WIRE 和 FIFO 均走 MB0，只有 FIFO 记录分段耗时。
 * @param[in] armed 观察点安装完毕后发送 ARM3 的通知函数。
 * @param[out] report 用真实发送完成数和三个任务的校验结果验收，不能只检查提交返回值。
 * @param[out] timing 仅在 FIFO 实验时输出分段统计，批次未就绪时返回空统计。
 */
void CanStress_Wire(const LabCommand *cmd, bool (*armed)(uint32_t), CanStressReport *report,
                    CanStressFifoReport *timing)
{
    const bool study = cmd->param == LAB_CAN_FIFO;
    *report = (CanStressReport){.magic = CAN_REPORT_MAGIC, .id = cmd->id,
                                .test = cmd->param, .requested = cmd->size};
    if (study)
    {
        PrepareTiming(cmd->id);
        *timing = s_timing;
    }
    Diagnostics(report);
    if ((report->flags != 0U) || !WaitIdle(false) || (g_can0.trace != NULL))
    {
        report->flags |= FAIL_IDLE;
        return;
    }
    s_batch = *cmd;
    (void)memset(s_checks, 0, sizeof(s_checks));
    (void)memset(s_senders, 0, sizeof(s_senders));
    bool observed = false;
    s_wireSeq = UINT32_MAX;
    Snapshot(report);
    s_start = xTaskGetTickCount();
    taskENTER_CRITICAL();
    for (size_t i = 0U; i < CAN_MON_COUNT; ++i) { g_canMonitors[i]->check = CheckFrame; }
    if (study) { g_can0.trace = TraceFifo; }
    s_wireActive = true;
    taskEXIT_CRITICAL();
    if (!armed(cmd->id)) { report->flags |= FAIL_WIRE; }
    while ((report->flags == 0U) && ((g_can0.txCount - report->tx) < cmd->size))
    {
        if (!observed) { observed = ObserveWireError(report); }
        if ((xTaskGetTickCount() - s_start) >= pdMS_TO_TICKS(WIRE_LIMIT_MS))
        {
            report->flags |= FAIL_WIRE;
            break;
        }
        vTaskDelay(1U);
    }
    s_wireActive = false;
    /* 受理最后一帧后，BMS 和 Debug 可能还在消费。先确认队列排空再读取摘要。 */
    if (!WaitIdle(false))
    {
        report->flags |= FAIL_IDLE;
        s_locked = true;
    }
    for (size_t i = 0U; i < CAN_MON_COUNT; ++i) { g_canMonitors[i]->check = NULL; }
    if (study)
    {
        taskENTER_CRITICAL();
        g_can0.trace = NULL;
        taskEXIT_CRITICAL();
        *timing = s_timing;
    }
    report->elapsedMs = (xTaskGetTickCount() - s_start) * portTICK_PERIOD_MS;
    /* 最后一帧完成或排空期间也可能出现错误，使用批首计数再检查一次。 */
    if (!observed) { (void)ObserveWireError(report); }
    Snapshot(report);
    Diagnostics(report);
    if (study)
    {
        if ((timing->received != report->rx) || (timing->queued != report->tx) ||
            (timing->started != report->tx) || (timing->completed != report->tx) ||
            (timing->faults != 0U) || (timing->orderErrors != 0U))
        {
            report->flags |= FAIL_TRACE;
        }
    }
    if (!s_locked)
    {
        report->submitted = s_senders[0].submitted;
        report->retry = s_senders[0].retry;
        report->txStatus = (uint32_t)s_senders[0].status;
        Evaluate(report);
    }
}

/**
 * @brief 串行执行单批实验，清理临时过滤器和观察点，并检查硬件恢复结果。
 * @param[in] cmd 已通过长度、场景和 CRC 校验的命令。
 * @param[in] begin 和 finished 仅用于复用 UART 实验的第二个生产任务。
 * @param[in] finished 第二个任务的完成信号量。
 * @param[out] report 每次从空报告开始，防止上批状态掩盖新故障。
 */
void CanStress_Run(const LabCommand *cmd, SemaphoreHandle_t begin,
                   SemaphoreHandle_t finished, CanStressReport *report)
{
    *report = (CanStressReport){.magic = CAN_REPORT_MAGIC, .id = cmd->id,
                                .test = cmd->param, .requested = cmd->size};
    Diagnostics(report);
    if ((report->flags & FAIL_IDLE) != 0U) { return; }
    if (cmd->param == LAB_CAN_STATUS)
    {
        Snapshot(report);
        return;
    }
    if ((report->flags != 0U) || !WaitIdle(false))
    {
        report->flags |= FAIL_IDLE;
        return;
    }
    if (!SwitchMode(true))
    {
        report->flags |= FAIL_MODE;
        if (Mode() != 0U) { s_locked = !SwitchMode(false); }
        Diagnostics(report);
        return;
    }

    CanMonitor *debug = g_canMonitors[CAN_MON_DEBUG];
    const Can_Filter *saved = debug->subscription->object->filters;
    const size_t count = debug->subscription->object->filterCount;
    s_batch = *cmd;
    (void)memset(s_checks, 0, sizeof(s_checks));
    (void)memset(s_senders, 0, sizeof(s_senders));
    /* 模式切换前可能有最后一帧进入 FIFO，等它完全分发后再取基线。 */
    if (!WaitIdle(false)) { report->flags |= FAIL_IDLE; }
    if (report->flags == 0U) { report->flags |= ConfigureDebug(debug); }
    Snapshot(report);
    if (report->flags == 0U)
    {
        for (size_t i = 0U; i < CAN_MON_COUNT; ++i) { g_canMonitors[i]->check = CheckFrame; }
        Transfer(begin, finished, report);
    }

    /* 慢读测试在全部报文已分发后才放行。停留在 MB 中的帧绝不能带回普通总线。 */
    debug->hold = false;
    if (!WaitIdle(false))
    {
        report->flags |= FAIL_IDLE;
        s_locked = true;
    }
    for (size_t i = 0U; i < CAN_MON_COUNT; ++i) { g_canMonitors[i]->check = NULL; }
    if (((cmd->param == LAB_CAN_PAUSE) || (cmd->param == LAB_CAN_OVERLAP)) &&
        (Can_SetFilters(debug->subscription, saved, count) != CAN_OK))
    {
        report->flags |= FAIL_FILTER;
        s_locked = true;
    }
    Snapshot(report);
    if (!s_locked) { s_locked = !SwitchMode(false); }
    Diagnostics(report);
    if ((report->flags & (FAIL_PEER | FAIL_IDLE)) == 0U) { Evaluate(report); }
}
#endif /* APP_TEST_ENABLE && CONFIG_CAN_LAB_ENABLE */

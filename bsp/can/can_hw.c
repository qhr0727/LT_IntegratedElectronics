/** @file can_hw.c
 *  @brief CAN0 的 CT 配置校验、增强 FIFO 和普通发送 MB。
 */
#include "can_hw.h"

#include <string.h>
#include "can_callbacks.h"
#include "can_internal.h"
#include "FlexCAN_Ip_HwAccess.h"
#include "FlexCAN_Ip_Sa_PBcfg.h"
#include "IntCtrl_Ip.h"

#define CAN_HW_FILTER_COUNT (2U)    /**< 与 CT 的扩展 ID 过滤元素数量一致。 */

/* RTD 保存该地址直到 FIFO 接收完成。连续接收复用同一缓冲，不能传入任务栈上的临时对象。 */
static Flexcan_Ip_MsgBuffType s_rxBuffer;

/**
 * @brief 检查 CT 生成配置能否满足本驱动的邮箱、过滤、回调和自动恢复要求。
 * @return 仅当配置适用于经典 CAN0、增强 FIFO 中断接收及当前发送池时返回 true。
 * @note RTD 根据寄存器中的元素数遍历过滤表。CT 数量与本地数组不一致会导致越界或漏配。
 */
static bool ConfigurationMatches(void)
{
    const Flexcan_Ip_ConfigType *cfg = &FlexCAN_Config0;

    return ((CAN_TX_MB_COUNT <= cfg->max_num_mb) && !cfg->fd_enable &&
            !cfg->is_rx_fifo_needed && cfg->is_enhanced_rx_fifo_needed &&
            (0U == cfg->num_enhanced_std_id_filters) &&
            (CAN_HW_FILTER_COUNT == cfg->num_enhanced_ext_id_filters) &&
            (FLEXCAN_RXFIFO_USING_INTERRUPTS == cfg->transfer_type) &&
            (FLEXCAN_NORMAL_MODE == cfg->flexcanMode) &&
            (0U != (cfg->ctrlOptions & FLEXCAN_IP_BUSOFF_RECOVERY_U32)) &&
            (Can_EventCallback == cfg->Callback) && (Can_ErrorCallback == cfg->ErrorCallback));
}

/**
 * @brief 把一条带软件标志的过滤规则转换为 RTD 增强 FIFO 的单 ID 加掩码规则。
 * @param[in] filter 要求 EFF 置位、RTR 清零，并在掩码中明确比较这两个标志。
 * @param[out] entry 写入 RTD 表项。规则不受支持时保持原值。
 * @return 能用扩展数据帧硬件规则准确表达时返回 true。
 */
static bool MakeFilter(const Can_Filter *filter, Flexcan_Ip_EnhancedIdTableType *entry)
{
    const uint32_t flags = CAN_EFF_FLAG | CAN_RTR_FLAG;

    if ((CAN_EFF_FLAG != (filter->can_id & ~CAN_EFF_MASK)) ||
        (flags != (filter->can_mask & flags)))
    {
        return false;
    }

    /* RTD 7.0.1 的 ONE_ID_FILTER 将 id2 写入比较值，id1 写入掩码。 */
    entry->filterType = FLEXCAN_IP_ENHANCED_RX_FIFO_ONE_ID_FILTER;
    entry->isExtendedFrame = TRUE;
    /* RTR 也有独立的掩码和比较值。rtr1 选中该位，rtr2 要求为 0，从硬件上拒收远程帧。 */
    entry->rtr1 = TRUE;
    entry->rtr2 = FALSE;
    /* 仅向 ID 寄存器写低 29 位。若掩码为 0xFF，硬件只检查目的地址，命令由 APP 筛选。 */
    entry->id1 = filter->can_mask & CAN_EFF_MASK;
    entry->id2 = filter->can_id & entry->id1;
    return true;
}

/**
 * @brief 校验板级配置，在 Freeze 模式写入硬件过滤表并开启错误事件源。
 * @param[in] config 已由 Can_Init 检查过的配置。硬件表的条数必须与 CT 一致。
 * @retval CAN_OK 配置已写入，NVIC 中断仍关闭，等待 CanHw_Start。
 * @retval CAN_INVALID_PARAM 过滤表为空、数量错误或包含不支持的帧格式。
 * @retval CAN_ERROR CT 配置不匹配或 RTD 初始化、过滤、中断配置失败。
 */
Can_Status CanHw_Init(const Can_Config *config)
{
    /* ConfigEnhancedRxFifo 在返回前把表项写入 ERFFEL，局部表不会被后续中断引用。 */
    Flexcan_Ip_EnhancedIdTableType table[CAN_HW_FILTER_COUNT];

    if ((NULL == config->hwFilters) || (CAN_HW_FILTER_COUNT != config->hwFilterCount))
    {
        return CAN_INVALID_PARAM;
    }
    for (size_t i = 0U; i < CAN_HW_FILTER_COUNT; ++i)
    {
        if (!MakeFilter(&config->hwFilters[i], &table[i]))
        {
            return CAN_INVALID_PARAM;
        }
    }
    if (!ConfigurationMatches())
    {
        return CAN_ERROR;
    }

    /* 在调度器运行、挂接第一帧之前，禁止回调接触 FreeRTOS 队列。 */
    IntCtrl_Ip_DisableIrq(FlexCAN0_1_IRQn);
    IntCtrl_Ip_DisableIrq(FlexCAN0_0_IRQn);
    if (FLEXCAN_STATUS_SUCCESS != FlexCAN_Ip_Init(0U, &FlexCAN_State0, &FlexCAN_Config0))
    {
        return CAN_ERROR;
    }

    /* Init 后仍在 Freeze，过滤表被同步写入硬件，警告中断也须在此阶段设置。 */
    if ((FLEXCAN_STATUS_SUCCESS != FlexCAN_Ip_ConfigEnhancedRxFifo(0U, table)) ||
        (FLEXCAN_STATUS_SUCCESS != FlexCAN_Ip_SetErrorInt(0U, FLEXCAN_IP_INT_BUSOFF, TRUE)) ||
        (FLEXCAN_STATUS_SUCCESS != FlexCAN_Ip_SetErrorInt(0U, FLEXCAN_IP_INT_ERR, TRUE)) ||
        (FLEXCAN_STATUS_SUCCESS != FlexCAN_Ip_SetErrorInt(0U, FLEXCAN_IP_INT_RX_WARNING, TRUE)) ||
        (FLEXCAN_STATUS_SUCCESS != FlexCAN_Ip_SetErrorInt(0U, FLEXCAN_IP_INT_TX_WARNING, TRUE)))
    {
        (void)CanHw_Deinit();
        return CAN_ERROR;
    }
    return CAN_OK;
}

/**
 * @brief 在 Can0Rx 首次运行时挂接接收缓冲、退出 Freeze 并开放两条 IRQ。
 * @pre 订阅已注册完毕，公共队列可用，控制器状态已进入 CAN_STARTING。
 * @return 首次挂接和启动均成功时返回 true。失败时两条 NVIC 中断保持关闭。
 */
bool CanHw_Start(void)
{
    /* 先清除旧挂起位，再让控制器工作。启动后再清除可能抹掉首帧产生的挂起请求。 */
    IntCtrl_Ip_ClearPending(FlexCAN0_0_IRQn);
    IntCtrl_Ip_ClearPending(FlexCAN0_1_IRQn);
    if (!CanHw_ArmRx() || (FLEXCAN_STATUS_SUCCESS != FlexCAN_Ip_SetStartMode(0U)))
    {
        return false;
    }
    /* _0 处理错误和 Bus Off，_1 由 FIFO 接收和 MB0～31 的收发完成事件共用。 */
    IntCtrl_Ip_EnableIrq(FlexCAN0_0_IRQn);
    IntCtrl_Ip_EnableIrq(FlexCAN0_1_IRQn);
    return true;
}

/**
 * @brief 先屏蔽 CAN0 在 NVIC 中的两个入口，再关闭外设中断并复位控制器。
 * @pre 无活动发送邮箱，分发任务已停止或尚未创建。
 * @return FlexCAN_Ip_Deinit 成功返回 true。失败时由上层保留资源并决定是否重试。
 */
bool CanHw_Deinit(void)
{
    IntCtrl_Ip_DisableIrq(FlexCAN0_1_IRQn);
    IntCtrl_Ip_DisableIrq(FlexCAN0_0_IRQn);
    (void)FlexCAN_Ip_DisableInterrupts(0U);
    return (FLEXCAN_STATUS_SUCCESS == FlexCAN_Ip_Deinit(0U));
}

/**
 * @brief 把静态 s_rxBuffer 交给增强 FIFO，接收下一帧。
 * @return 新请求成功，或 RTD 已经用同一个缓冲进行非轮询接收时返回 true。
 * @note 首次启动时中断尚未开放。之后由接收完成 ISR 调用，任务重试时须屏蔽同一中断。
 */
bool CanHw_ArmRx(void)
{
    const Flexcan_Ip_StatusType status = FlexCAN_Ip_RxFifo(0U, &s_rxBuffer);
    /* 确认同一缓冲已在中断接收中，避免恢复任务一直重试已生效的请求。 */
    return ((FLEXCAN_STATUS_SUCCESS == status) ||
            ((FLEXCAN_STATUS_BUSY == status) &&
             (&s_rxBuffer == FlexCAN_State0.enhancedFifoOutput.pMBmessage) &&
             !FlexCAN_State0.enhancedFifoOutput.isPolling));
}

/**
 * @brief 把刚完成的 RTD 接收缓冲转换为 APP 可持有的 Can_Frame 副本。
 * @param[out] frame 成功时写入 ID、类型标志、有效长度和数据，保留区及未用数据字节清零。
 * @return 经典数据帧返回 true。远程帧、FD 帧或超长数据返回 false，输出保持不变。
 * @pre 必须在下一次 CanHw_ArmRx 之前完成复制。
 */
bool CanHw_Decode(Can_Frame *frame)
{
    const uint32_t cs = s_rxBuffer.cs;

    if ((0U != (cs & (FLEXCAN_IP_CS_RTR_MASK | FLEXCAN_IP_MB_EDL_MASK))) ||
        (s_rxBuffer.dataLen > CAN_MAX_DLEN))
    {
        return false;
    }

    /* RTD 已处理标准 ID 右移和每个数据字的字节序。 */
    *frame = (Can_Frame){0};
    frame->can_id = (0U != (cs & FLEXCAN_IP_CS_IDE_MASK)) ?
                    (CAN_EFF_FLAG | (s_rxBuffer.msgId & CAN_EFF_MASK)) :
                    (s_rxBuffer.msgId & CAN_SFF_MASK);
    frame->len = s_rxBuffer.dataLen;
    (void)memcpy(frame->data, s_rxBuffer.data, frame->len);
    return true;
}

/**
 * @brief 读取 ESR1 的 FLTCONF 故障状态，判断硬件是否仍处于 Bus Off。
 * @return 当前已脱离总线返回 true。历史错误回调可能早于硬件自动恢复。
 */
bool CanHw_IsBusOff(void)
{
    return (0U != (FlexCAN_Ip_GetErrorStatus(0U) & FLEXCAN_IP_ESR1_FLTCONF_BUS_OFF));
}

/**
 * @brief 检查 RTD 内部记录的发送状态，核实完成事件是否允许移动 FIFO 队首。
 * @param[in] mb 已校验的发送邮箱编号。
 * @return 仅在 RTD 报告 IDLE 时返回 true，不能据此判定对端已处理报文。
 */
bool CanHw_TxIdle(uint8_t mb)
{
    return (FLEXCAN_STATUS_SUCCESS == FlexCAN_Ip_GetTransferStatus(0U, mb));
}

/**
 * @brief 把 APP 的帧类型和纯 ID 拆开，调用 RTD 非阻塞发送。
 * @param[in] mb 当前发送 FIFO 独占的 MB0。
 * @param[in] frame 已校验的经典数据帧，RTD 在函数返回前完成有效数据的写入。
 * @param[out] owned 为 true 时不得覆盖硬件，等待后续完成事件。
 * @return 提交成功返回 CAN_OK，RTD 忙返回 CAN_BUSY，其他失败返回 CAN_ERROR。
 * @pre 调用方在退出任务临界区或 CAN ISR 前必须根据 owned 更新 txPending。
 */
Can_Status CanHw_Send(uint8_t mb, const Can_Frame *frame, bool *owned)
{
    /* IDE 由 msg_id_type 指定，软件标志不能混入纯 ID。is_polling 为 FALSE 才启用发送完成中断。 */
    const Flexcan_Ip_DataInfoType info = {
        .msg_id_type = (0U != (frame->can_id & CAN_EFF_FLAG)) ? FLEXCAN_MSG_ID_EXT : FLEXCAN_MSG_ID_STD,
        .data_length = frame->len,
        .is_remote = FALSE,
        .is_polling = FALSE
    };
    const Flexcan_Ip_StatusType status =
        FlexCAN_Ip_Send(0U, mb, &info, frame->can_id & CAN_EFF_MASK, frame->data);

    /* 成功时 RTD 已将数据复制到 MB。失败时只有确认 IDLE 才能立即归还。 */
    if (FLEXCAN_STATUS_SUCCESS == status)
    {
        *owned = true;
        return CAN_OK;
    }
    *owned = !CanHw_TxIdle(mb);
    return (FLEXCAN_STATUS_BUSY == status) ? CAN_BUSY : CAN_ERROR;
}

/**
 * @file s32k396_can_fifo.c
 * @brief S32K396 FlexCAN 0～2 增强接收 FIFO 的过滤表、输出窗口和事件。
 * @note 增强 FIFO 独立于普通 MB。此处仅使用 CPU 读取和写 1 确认，不启用 DMA。
 */
#include "s32k396_can_fifo.h"
#include "s32k396_can_frame.h"

/** @brief RTD 7.0.1 的增强 FIFO 输出窗口偏移，S32K39 设备头将其保留为未命名区。 */
#define ERF_OUTPUT_OFFSET 0x2000U

_Static_assert((S32_CAN_FIFO_FILTER_WORDS % 2U) == 0U, "ERF filter pairs");
_Static_assert(S32_CAN_FIFO_FILTER_WORDS <= FLEXCAN_ERFFEL_COUNT, "ERF filter capacity");

hal_status_t S32_CanFifoValidate(uint16_t instance, const hal_can_fifo_config_t *config)
{
    if ((config == NULL) || (instance >= FLEXCAN_INSTANCE_COUNT) ||
        (config->depth == 0U) || (config->dma_channel < HAL_CAN_DMA_NONE))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    switch (config->payload_size)
    {
        case HAL_CAN_PAYLOAD_8:
        case HAL_CAN_PAYLOAD_12:
        case HAL_CAN_PAYLOAD_16:
        case HAL_CAN_PAYLOAD_20:
        case HAL_CAN_PAYLOAD_24:
        case HAL_CAN_PAYLOAD_32:
        case HAL_CAN_PAYLOAD_48:
        case HAL_CAN_PAYLOAD_64:
            break;
        default:
            return HAL_STATUS_INVALID_PARAM;
    }
    /* 硬件固定保留 20 个最大帧槽。较小的 payload_size 只限制交付长度。 */
    if ((instance > 2U) || (config->depth != S32_CAN_FIFO_DEPTH) ||
        (config->dma_channel != HAL_CAN_DMA_NONE))
    {
        return HAL_STATUS_NOT_SUPPORTED;
    }
    return HAL_STATUS_OK;
}

void S32_CanFifoBegin(S32CanFifo *fifo, const hal_can_fifo_config_t *config, uint16_t watermark)
{
    fifo->extendedCount = 0U;
    fifo->standardCount = 0U;
    fifo->capacity = (uint8_t)config->payload_size;
    fifo->watermark = watermark;
}

hal_status_t S32_CanFifoAdd(S32CanFifo *fifo, const hal_can_filter_t *filter)
{
    if (((filter->id_type != HAL_CAN_ID_STANDARD) && (filter->id_type != HAL_CAN_ID_EXTENDED)) ||
        ((filter->filter_type != HAL_CAN_FILTER_MASK) && (filter->filter_type != HAL_CAN_FILTER_EXACT)))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    const bool extended = filter->id_type == HAL_CAN_ID_EXTENDED;
    const uint32_t limit = extended ? HAL_CAN_EXT_ID_MAX : HAL_CAN_STD_ID_MAX;
    const uint32_t mask = (filter->filter_type == HAL_CAN_FILTER_EXACT) ? limit : filter->mask;
    if ((filter->id > limit) || (mask > limit))
    {
        return HAL_STATUS_INVALID_PARAM;
    }

    const uint32_t first = 2U * fifo->extendedCount;
    const uint32_t end = S32_CAN_FIFO_FILTER_WORDS - fifo->standardCount;
    if ((first + (extended ? 2U : 1U)) > end)
    {
        return HAL_STATUS_NOT_SUPPORTED;
    }

    /* FSCH=0 表示 ID 加掩码。公共规则只比较 ID，RTR 比较使能位必须保持为 0。 */
    const uint32_t id = filter->id & mask;
    if (extended)
    {
        fifo->words[first] = id;
        fifo->words[first + 1U] = mask;
        ++fifo->extendedCount;
    }
    else
    {
        fifo->words[end - 1U] = (id << 16) | mask;
        ++fifo->standardCount;
    }
    return HAL_STATUS_OK;
}

/** @brief 仅在冻结态且引擎已开启时清空内容并确认历史事件，避免读改写误弹帧。 */
static void ClearContents(FLEXCAN_Type *base)
{
    base->ERFSR = FLEXCAN_ERFSR_ERFCLR_MASK;
    base->ERFSR = FLEXCAN_ERFSR_ERFOVF_MASK | FLEXCAN_ERFSR_ERFUFW_MASK | FLEXCAN_ERFSR_ERFWMI_MASK;
}

void S32_CanFifoClear(FLEXCAN_Type *base)
{
    base->ERFIER = 0U;
    if ((base->ERFCR & FLEXCAN_ERFCR_ERFEN_MASK) != 0U)
    {
        ClearContents(base);
    }
    base->ERFCR = 0U;
}

void S32_CanFifoApply(FLEXCAN_Type *base, const S32CanFifo *fifo)
{
    S32_CanFifoClear(base);
    const uint32_t extWords = 2U * fifo->extendedCount;
    const uint32_t elements = fifo->extendedCount + (fifo->standardCount + 1U) / 2U;
    if (elements == 0U)
    {
        /* NFE 的 0 表示一个有效元素。空表必须关闭引擎，避免误收 ID 0。 */
        return;
    }
    base->ERFCR = FLEXCAN_ERFCR_ERFEN_MASK;
    ClearContents(base);

    /* 同一格式按原索引顺序排列。扩展元素在前，标准元素每两个字成组。 */
    for (uint32_t i = 0U; i < extWords; ++i)
    {
        base->ERFFEL[i] = fifo->words[i];
    }
    for (uint32_t i = 0U; i < fifo->standardCount; ++i)
    {
        base->ERFFEL[extWords + i] = fifo->words[S32_CAN_FIFO_FILTER_WORDS - 1U - i];
    }
    if ((fifo->standardCount & 1U) != 0U)
    {
        /* 复用最后一条，补齐为偶数而不改变任何 ID 的接收范围。 */
        base->ERFFEL[extWords + fifo->standardCount] =
            fifo->words[S32_CAN_FIFO_FILTER_WORDS - fifo->standardCount];
    }
    /* 硬件在帧数大于 ERFWM 时触发。0 禁用水位通知，由 ERFIER 屏蔽。 */
    const uint32_t threshold = (fifo->watermark == 0U) ? 0U : (fifo->watermark - 1U);
    base->ERFCR = FLEXCAN_ERFCR_ERFEN_MASK | FLEXCAN_ERFCR_NEXIF(fifo->extendedCount) |
                  FLEXCAN_ERFCR_NFE(elements - 1U) | FLEXCAN_ERFCR_ERFWM(threshold);
}

hal_status_t S32_CanFifoRead(FLEXCAN_Type *base, const S32CanFifo *fifo,
                            hal_can_frame_t *frame, bool enableTimestamp)
{
    if ((base->ERFSR & FLEXCAN_ERFSR_ERFDA_MASK) == 0U)
    {
        return HAL_STATUS_WOULD_BLOCK;
    }
    volatile const uint32_t *window = (volatile const uint32_t *)((uintptr_t)base + ERF_OUTPUT_OFFSET);
    const uint32_t cs = window[0];
    const uint32_t id = window[1];
    const hal_status_t status = S32_CanDecode(cs, id, &window[2], fifo->capacity, enableTimestamp, frame);

    /* 仅确认这一帧。解码失败也必须推进读指针，保留同时发生的水位及溢出事件。 */
    base->ERFSR = FLEXCAN_ERFSR_ERFDA_MASK;
    return status;
}

uint16_t S32_CanFifoLevel(const FLEXCAN_Type *base)
{
    return (uint16_t)((base->ERFSR & FLEXCAN_ERFSR_ERFEL_MASK) >> FLEXCAN_ERFSR_ERFEL_SHIFT);
}

void S32_CanFifoIrq(FLEXCAN_Type *base, uint32_t events)
{
    uint32_t enables = 0U;
    if ((events & HAL_CAN_EVENT_RX_AVAILABLE) != 0U) { enables |= FLEXCAN_ERFIER_ERFDAIE_MASK; }
    if ((events & HAL_CAN_EVENT_FIFO_WATERMARK) != 0U) { enables |= FLEXCAN_ERFIER_ERFWMIIE_MASK; }
    if ((events & HAL_CAN_EVENT_RX_OVERRUN) != 0U) { enables |= FLEXCAN_ERFIER_ERFOVFIE_MASK; }
    base->ERFIER = enables;
}

uint32_t S32_CanFifoFlags(const FLEXCAN_Type *base, const S32CanFifo *fifo)
{
    const uint32_t status = base->ERFSR;
    uint32_t events = 0U;
    if ((status & FLEXCAN_ERFSR_ERFDA_MASK) != 0U) { events |= HAL_CAN_EVENT_RX_AVAILABLE; }
    if (((status & FLEXCAN_ERFSR_ERFWMI_MASK) != 0U) && (fifo->watermark != 0U))
    {
        events |= HAL_CAN_EVENT_FIFO_WATERMARK;
    }
    if ((status & FLEXCAN_ERFSR_ERFOVF_MASK) != 0U) { events |= HAL_CAN_EVENT_RX_OVERRUN; }
    return events;
}

void S32_CanFifoAck(FLEXCAN_Type *base, uint32_t events)
{
    uint32_t ack = 0U;
    if ((events & HAL_CAN_EVENT_FIFO_WATERMARK) != 0U) { ack |= FLEXCAN_ERFSR_ERFWMI_MASK; }
    if ((events & HAL_CAN_EVENT_RX_OVERRUN) != 0U) { ack |= FLEXCAN_ERFSR_ERFOVF_MASK; }
    if (ack != 0U) { base->ERFSR = ack; }
}

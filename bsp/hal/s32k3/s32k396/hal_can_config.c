/**
 * @file hal_can_config.c
 * @brief S32K396 的逻辑端点、验收过滤表和消息 RAM 分配。
 * @note 停止期间只更改本实例配置。启动前在冻结态一次性编程，未命中的帧默认丢弃。
 */
#include "s32k396_can_internal.h"

hal_status_t hal_can_get_capabilities(uint16_t instance, hal_can_capabilities_t *caps)
{
    if ((caps == NULL) || (instance >= FLEXCAN_INSTANCE_COUNT)) { return HAL_STATUS_INVALID_PARAM; }
    *caps = (hal_can_capabilities_t){
        .max_protocol = HAL_CAN_FD_BRS,
        .mode_mask = (1UL << HAL_CAN_MODE_NORMAL) | (1UL << HAL_CAN_MODE_LISTEN_ONLY) |
                     (1UL << HAL_CAN_MODE_LOOPBACK),
        .rx_buffer_count = CAN_RX_COUNT, .tx_buffer_count = CAN_TX_COUNT,
        .rx_fifo_count = (instance < 3U) ? 1U : 0U,
        .filter_count = CAN_RULES, .rx_fifo_watermark = instance < 3U,
        .rx_timestamp = true, .error_counters = true
    };
    return HAL_STATUS_OK;
}

hal_status_t S32_CanSlot(const hal_can_t *can, hal_can_endpoint_t ep, uint32_t *slot)
{
    if (!S32_CanValid(can)) { return HAL_STATUS_INVALID_PARAM; }
    uint32_t value;
    switch (ep.type)
    {
        case HAL_CAN_TX_BUFFER:
            if (ep.index >= CAN_TX_COUNT) { return HAL_STATUS_INVALID_PARAM; }
            value = ep.index;
            break;
        case HAL_CAN_RX_BUFFER:
            if (ep.index >= CAN_RX_COUNT) { return HAL_STATUS_INVALID_PARAM; }
            value = CAN_TX_COUNT + ep.index;
            break;
        case HAL_CAN_CONTROLLER:
            if (ep.index != 0U) { return HAL_STATUS_INVALID_PARAM; }
            value = CAN_BUS_SLOT;
            break;
        case HAL_CAN_RX_FIFO:
            if (ep.index != 0U) { return HAL_STATUS_INVALID_PARAM; }
            if (!CanHasFifo(can)) { return HAL_STATUS_NOT_SUPPORTED; }
            value = CAN_FIFO_SLOT;
            break;
        case HAL_CAN_TX_FIFO:
            return HAL_STATUS_NOT_SUPPORTED;
        default:
            return HAL_STATUS_INVALID_PARAM;
    }
    if ((value != CAN_BUS_SLOT) && (can->slots[value].capacity == 0U))
    {
        return HAL_STATUS_NOT_READY;
    }
    *slot = value;
    return HAL_STATUS_OK;
}

/** @brief 硬件按区域统一预留 8 或 64 字节，在交付边界执行每个端点的容量上限。 */
static bool PayloadValid(hal_can_payload_size_t size)
{
    switch (size)
    {
        case HAL_CAN_PAYLOAD_8:  case HAL_CAN_PAYLOAD_12:
        case HAL_CAN_PAYLOAD_16: case HAL_CAN_PAYLOAD_20:
        case HAL_CAN_PAYLOAD_24: case HAL_CAN_PAYLOAD_32:
        case HAL_CAN_PAYLOAD_48: case HAL_CAN_PAYLOAD_64:
            return true;
        default:
            return false;
    }
}

static hal_status_t ConfigureMb(hal_can_t *can, uint32_t slot, hal_can_payload_size_t size)
{
    if (!S32_CanValid(can) || !PayloadValid(size)) { return HAL_STATUS_INVALID_PARAM; }
    if (can->phase != CAN_STOPPED) { return HAL_STATUS_BUSY; }
    if ((can->config.protocol == HAL_CAN_CLASSIC) && (size != HAL_CAN_PAYLOAD_8))
    {
        return HAL_STATUS_NOT_SUPPORTED;
    }
    can->slots[slot].capacity = (uint8_t)size;
    return HAL_STATUS_OK;
}

hal_status_t hal_can_config_rx_buffer(hal_can_t *can, uint16_t index, hal_can_payload_size_t size)
{
    if (index >= CAN_RX_COUNT) { return HAL_STATUS_INVALID_PARAM; }
    return ConfigureMb(can, CAN_TX_COUNT + index, size);
}

hal_status_t hal_can_config_tx_buffer(hal_can_t *can, uint16_t index, hal_can_payload_size_t size)
{
    if (index >= CAN_TX_COUNT) { return HAL_STATUS_INVALID_PARAM; }
    return ConfigureMb(can, index, size);
}

hal_status_t hal_can_config_rx_fifo(hal_can_t *can, uint16_t index, const hal_can_fifo_config_t *config)
{
    if (!S32_CanValid(can) || (index != 0U) || (config == NULL)) { return HAL_STATUS_INVALID_PARAM; }
    if (can->phase != CAN_STOPPED) { return HAL_STATUS_BUSY; }
    hal_status_t status = S32_CanFifoValidate(can->instance, config);
    if (status != HAL_STATUS_OK) { return status; }
    if ((can->config.protocol == HAL_CAN_CLASSIC) && (config->payload_size != HAL_CAN_PAYLOAD_8))
    {
        return HAL_STATUS_NOT_SUPPORTED;
    }
    can->fifo_config = *config;
    can->slots[CAN_FIFO_SLOT].capacity = (uint8_t)config->payload_size;
    can->watermark = 0U;
    can->slots[CAN_FIFO_SLOT].enabled &= ~(uint32_t)HAL_CAN_EVENT_FIFO_WATERMARK;
    return HAL_STATUS_OK;
}

hal_status_t hal_can_set_fifo_watermark(hal_can_t *can, uint16_t index, uint16_t frames)
{
    uint32_t slot;
    const hal_status_t status = S32_CanSlot(can, (hal_can_endpoint_t){HAL_CAN_RX_FIFO, index}, &slot);
    if (status != HAL_STATUS_OK) { return status; }
    if (can->phase != CAN_STOPPED) { return HAL_STATUS_BUSY; }
    if (frames > can->fifo_config.depth) { return HAL_STATUS_INVALID_PARAM; }
    can->watermark = frames;
    if (frames == 0U) { can->slots[slot].enabled &= ~(uint32_t)HAL_CAN_EVENT_FIFO_WATERMARK; }
    return HAL_STATUS_OK;
}

/** @brief 只接受硬件可准确表达的路由。跨端点重叠规则可能改变优先级，禁止自动放宽。 */
static hal_status_t SetRoute(hal_can_t *can, uint32_t index, hal_can_filter_t filter)
{
    if (((filter.id_type != HAL_CAN_ID_STANDARD) && (filter.id_type != HAL_CAN_ID_EXTENDED)) ||
        ((filter.filter_type != HAL_CAN_FILTER_MASK) && (filter.filter_type != HAL_CAN_FILTER_EXACT)) ||
        ((filter.destination.type != HAL_CAN_RX_BUFFER) && (filter.destination.type != HAL_CAN_RX_FIFO)))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    const uint32_t limit = (filter.id_type == HAL_CAN_ID_STANDARD) ? HAL_CAN_STD_ID_MAX : HAL_CAN_EXT_ID_MAX;
    if (filter.filter_type == HAL_CAN_FILTER_EXACT) { filter.mask = limit; }
    if ((filter.id > limit) || (filter.mask > limit)) { return HAL_STATUS_INVALID_PARAM; }
    uint32_t slot;
    const hal_status_t status = S32_CanSlot(can, filter.destination, &slot);
    if (status != HAL_STATUS_OK) { return status; }
    for (uint32_t i = 0U; i < CAN_ROUTES; ++i)
    {
        const hal_can_filter_t *other = &can->routes[i];
        if ((i == index) || (other->destination.type == HAL_CAN_CONTROLLER)) { continue; }
        /* 同一 FIFO 可以汇集多条规则；每个 RX MB 只保存一组 ID 与掩码。 */
        if ((filter.destination.type == HAL_CAN_RX_FIFO) && (other->destination.type == HAL_CAN_RX_FIFO))
        {
            continue;
        }
        if (((filter.destination.type == other->destination.type) &&
             (other->destination.index == filter.destination.index)) ||
            ((other->id_type == filter.id_type) &&
             (((other->id ^ filter.id) & other->mask & filter.mask) == 0U)))
        {
            return HAL_STATUS_NOT_SUPPORTED;
        }
    }
    can->routes[index] = filter;
    return HAL_STATUS_OK;
}

hal_status_t hal_can_config_filter(hal_can_t *can, uint16_t index, const hal_can_filter_t *filter)
{
    if (!S32_CanValid(can) || (index >= CAN_RULES) || (filter == NULL)) { return HAL_STATUS_INVALID_PARAM; }
    if (can->phase != CAN_STOPPED) { return HAL_STATUS_BUSY; }
    return SetRoute(can, index, *filter);
}

hal_status_t hal_can_config_global_filter(hal_can_t *can, hal_can_id_type_t type,
                                          const hal_can_endpoint_t *destination)
{
    if (!S32_CanValid(can) || ((type != HAL_CAN_ID_STANDARD) && (type != HAL_CAN_ID_EXTENDED)))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    if (can->phase != CAN_STOPPED) { return HAL_STATUS_BUSY; }
    const uint32_t index = CAN_RULES + (uint32_t)type;
    if (destination == NULL)
    {
        can->routes[index] = (hal_can_filter_t){0};
        return HAL_STATUS_OK;
    }
    return SetRoute(can, index, (hal_can_filter_t){.id_type = type, .destination = *destination,
                                                   .filter_type = HAL_CAN_FILTER_MASK});
}

hal_status_t hal_can_disable_filter(hal_can_t *can, uint16_t index)
{
    if (!S32_CanValid(can) || (index >= CAN_RULES)) { return HAL_STATUS_INVALID_PARAM; }
    if (can->phase != CAN_STOPPED) { return HAL_STATUS_BUSY; }
    can->routes[index] = (hal_can_filter_t){0};
    return HAL_STATUS_OK;
}

hal_status_t S32_CanApplyRoutes(hal_can_t *can)
{
    FLEXCAN_Type *base = can->base;
    for (uint32_t mb = 0U; mb < CAN_MB_COUNT; ++mb)
    {
        CanMb(can, mb)[0] = (mb < CAN_TX_COUNT) ? S32_CAN_TX_IDLE : 0U;
    }
    if (CanHasFifo(can))
    {
        S32_CanFifoBegin(&can->fifo, &can->fifo_config, can->watermark);
    }
    for (uint32_t i = 0U; i < CAN_ROUTES; ++i)
    {
        const hal_can_filter_t *f = &can->routes[i];
        if (f->destination.type == HAL_CAN_RX_FIFO)
        {
            const hal_status_t status = S32_CanFifoAdd(&can->fifo, f);
            if (status != HAL_STATUS_OK) { return status; }
        }
        else if (f->destination.type == HAL_CAN_RX_BUFFER)
        {
            const uint32_t slot = CAN_TX_COUNT + f->destination.index;
            volatile uint32_t *mb = CanMb(can, slot);
            const bool ext = f->id_type == HAL_CAN_ID_EXTENDED;
            /* EACEN=1，比较 IDE，不比较 RTR。标准 ID 位于 ID[28:18]。 */
            base->RXIMR[slot] = (1UL << 30) | (ext ? f->mask : (f->mask << 18));
            mb[1] = ext ? f->id : (f->id << 18);
            mb[0] = S32_CAN_RX_EMPTY | (ext ? S32_CAN_IDE : 0U);
        }
    }
    base->IFLAG1 = UINT32_MAX;
    if (CanHasFifo(can)) { S32_CanFifoApply(base, &can->fifo); }
    return HAL_STATUS_OK;
}

/* FlexCAN 没有独立硬件 TX FIFO。保留与其他端口一致的能力查询和错误语义。 */
hal_status_t hal_can_config_tx_fifo(hal_can_t *can, uint16_t index, const hal_can_fifo_config_t *config)
{
    if (!S32_CanValid(can) || (config == NULL) || (index != 0U) || (config->depth == 0U) ||
        !PayloadValid(config->payload_size) || (config->dma_channel != HAL_CAN_DMA_NONE))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    return HAL_STATUS_NOT_SUPPORTED;
}

hal_status_t hal_can_write_tx_fifo(hal_can_t *can, uint16_t index, const hal_can_frame_t *frame, uint32_t tag)
{
    if (!S32_CanValid(can) || (index != 0U) || (frame == NULL) || (tag == 0U))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    return HAL_STATUS_NOT_SUPPORTED;
}

hal_status_t hal_can_get_tx_fifo_free(const hal_can_t *can, uint16_t index, uint16_t *free_slots)
{
    if (!S32_CanValid(can) || (index != 0U) || (free_slots == NULL)) { return HAL_STATUS_INVALID_PARAM; }
    return HAL_STATUS_NOT_SUPPORTED;
}

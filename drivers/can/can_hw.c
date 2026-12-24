/**
 * @file can_hw.c
 * @brief 唯一读取 CAN 板表的源文件，逐项转换资源、协议和验收规则。
 */
#include "can_internal.h"
#include "board_can_config.h"

#define CAN_FIFO_WATERMARK 6U /**< 达到六帧时报告积压，单帧完成通知独立触发。 */

BUILD_ASSERT(BOARD_CAN_COUNT <= CAN_INSTANCE_COUNT, "Too many logical CAN buses");
static Can_Device s_devices[BOARD_CAN_COUNT];

Can_Device *CanHw_Find(Can_Instance instance)
{
    return ((size_t)instance < BOARD_CAN_COUNT) ? &s_devices[(size_t)instance] : NULL;
}

size_t CanHw_Count(void)
{
    return BOARD_CAN_COUNT;
}

/** @brief 初始化期间区分板表错误、不支持的资源组合和已占用的控制器。 */
static Can_Status MapStatus(hal_status_t status)
{
    switch (status)
    {
        case HAL_STATUS_OK: return CAN_OK;
        case HAL_STATUS_INVALID_PARAM: return CAN_INVALID_PARAM;
        case HAL_STATUS_NOT_SUPPORTED: return CAN_NOT_SUPPORTED;
        case HAL_STATUS_BUSY: return CAN_BUSY;
        default: return CAN_ERROR;
    }
}

/** @brief 确保中断可调用 FreeRTOS FromISR 接口，并按含义映射协议枚举。 */
static Can_Status MapBoard(const board_can_config_t *board, hal_can_config_t *hw)
{
    if ((board->irq_priority < configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY) ||
        (board->irq_priority > configLIBRARY_LOWEST_INTERRUPT_PRIORITY) ||
        (board->nominal_bitrate == 0U) ||
        ((board->protocol == BOARD_CAN_FD_BRS) != (board->data_bitrate != 0U)))
    {
        return CAN_INVALID_PARAM;
    }
    *hw = (hal_can_config_t){
        .tx_pin = { .port = board->tx_pin.port, .pin = board->tx_pin.pin },
        .rx_pin = { .port = board->rx_pin.port, .pin = board->rx_pin.pin },
        .irq_priority = board->irq_priority,
        .mode = HAL_CAN_MODE_NORMAL,
        .nominal_bitrate = board->nominal_bitrate,
        .data_bitrate = board->data_bitrate
    };
    switch (board->protocol)
    {
        case BOARD_CAN_CLASSIC: hw->protocol = HAL_CAN_CLASSIC; break;
        case BOARD_CAN_FD:      hw->protocol = HAL_CAN_FD; break;
        case BOARD_CAN_FD_BRS:  hw->protocol = HAL_CAN_FD_BRS; break;
        default: return CAN_INVALID_PARAM;
    }
#if !CAN_ENABLE_FD
    if (hw->protocol != HAL_CAN_CLASSIC) { return CAN_NOT_SUPPORTED; }
#endif
    return CAN_OK;
}

/** @brief 硬件规则必须指定 ID 格式和数据帧。远程帧由接收回调再次筛除。 */
static bool ValidRules(const Can_Config *config)
{
    const uint32_t required = CAN_EFF_FLAG | CAN_RTR_FLAG;
    for (size_t i = 0U; i < config->hwFilterCount; ++i)
    {
        const Can_Filter *rule = &config->hwFilters[i];
        if (!Can_DataId(rule->can_id) || ((rule->can_mask & required) != required))
        {
            return false;
        }
    }
    return true;
}

/** @brief FIFO 汇集所有规则。独立邮箱每条占一个，拒绝 HAL 无法精确实现的组合。 */
static hal_status_t ConfigureRx(Can_Device *dev, const Can_Config *config,
                                uint16_t depth, hal_can_payload_size_t payload, bool watermark)
{
    const bool fifo = depth != 0U;
    hal_status_t status;
    dev->rxType = fifo ? HAL_CAN_RX_FIFO : HAL_CAN_RX_BUFFER;
    dev->rxEndpointCount = fifo ? 1U : (uint16_t)config->hwFilterCount;
    if (fifo)
    {
        const hal_can_fifo_config_t setup = {
            .depth = depth, .payload_size = payload, .dma_channel = HAL_CAN_DMA_NONE
        };
        status = hal_can_config_rx_fifo(dev->hal, 0U, &setup);
        if (status != HAL_STATUS_OK) { return status; }
        uint32_t events = HAL_CAN_EVENT_RX_OVERRUN;
        if (watermark && (depth >= CAN_FIFO_WATERMARK))
        {
            status = hal_can_set_fifo_watermark(dev->hal, 0U, CAN_FIFO_WATERMARK);
            if (status != HAL_STATUS_OK) { return status; }
            events |= HAL_CAN_EVENT_FIFO_WATERMARK;
        }
        status = hal_can_enable_interrupt(dev->hal, (hal_can_endpoint_t){HAL_CAN_RX_FIFO, 0U}, events);
        if (status != HAL_STATUS_OK) { return status; }
    }
    for (uint16_t i = 0U; i < config->hwFilterCount; ++i)
    {
        if (!fifo)
        {
            status = hal_can_config_rx_buffer(dev->hal, i, payload);
            if (status != HAL_STATUS_OK) { return status; }
        }
        const Can_Filter *rule = &config->hwFilters[i];
        const bool extended = (rule->can_id & CAN_EFF_FLAG) != 0U;
        const uint32_t mask = rule->can_mask & (extended ? CAN_EFF_MASK : CAN_SFF_MASK);
        const hal_can_filter_t filter = {
            .id_type = extended ? HAL_CAN_ID_EXTENDED : HAL_CAN_ID_STANDARD,
            .id = rule->can_id & mask,
            .mask = mask,
            .filter_type = HAL_CAN_FILTER_MASK,
            .destination = { .type = dev->rxType, .index = fifo ? 0U : i }
        };
        status = hal_can_config_filter(dev->hal, i, &filter);
        if (status != HAL_STATUS_OK) { return status; }
    }
    return HAL_STATUS_OK;
}

Can_Status CanHw_Init(Can_Device *dev, Can_Instance instance, const Can_Config *config)
{
    const board_can_config_t *board = &board_can_configs[instance];
    hal_can_config_t hw;
    const Can_Status mapped = MapBoard(board, &hw);
    if (mapped != CAN_OK) { return mapped; }
    if ((config->hwFilters == NULL) || (config->hwFilterCount == 0U) ||
        (config->hwFilterCount > UINT16_MAX) ||
        (config->hwFilterCount > (UINTPTR_MAX - (uintptr_t)config->hwFilters) / sizeof(Can_Filter)))
    {
        return CAN_INVALID_PARAM;
    }

    hal_can_capabilities_t caps;
    hal_status_t status = hal_can_get_capabilities(board->instance, &caps);
    if (status != HAL_STATUS_OK) { return MapStatus(status); }
    const uint16_t depth = board->rx_fifo_depth;
    if ((caps.tx_buffer_count == 0U) || (config->hwFilterCount > caps.filter_count) ||
        (hw.protocol > caps.max_protocol) ||
        ((depth != 0U) && (caps.rx_fifo_count == 0U)) ||
        ((depth == 0U) && ((config->hwFilterCount > caps.rx_buffer_count) ||
                          (config->hwFilterCount > CAN_RX_ENDPOINTS))))
    {
        return CAN_NOT_SUPPORTED;
    }

    /* 先按硬件资源核对数量，再访问调用方的过滤表。 */
    if (!ValidRules(config)) { return CAN_INVALID_PARAM; }
    dev->protocol = hw.protocol;
    const hal_can_payload_size_t payload = (hw.protocol == HAL_CAN_CLASSIC) ?
                                            HAL_CAN_PAYLOAD_8 : HAL_CAN_PAYLOAD_64;
    status = hal_can_init(board->instance, &hw, &dev->hal);
    if (status != HAL_STATUS_OK) { return MapStatus(status); }
    status = hal_can_register_callback(dev->hal, Can_Callback, dev);
    if (status != HAL_STATUS_OK) { return MapStatus(status); }
    status = hal_can_config_tx_buffer(dev->hal, 0U, payload);
    if (status != HAL_STATUS_OK) { return MapStatus(status); }
    status = ConfigureRx(dev, config, depth, payload, caps.rx_fifo_watermark);
    if (status != HAL_STATUS_OK) { return MapStatus(status); }
    return MapStatus(hal_can_enable_interrupt(dev->hal, (hal_can_endpoint_t){HAL_CAN_CONTROLLER, 0U},
                                              HAL_CAN_EVENT_BUS_ERROR | HAL_CAN_EVENT_RECOVERED));
}

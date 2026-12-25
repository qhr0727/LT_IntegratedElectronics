/**
 * @file sr5e1_can.c
 * @brief FDCAN1 lifecycle, timing, bus state and recovery.
 *
 * This PORT intentionally exposes only the first classic-CAN FDCAN controller.
 * It does not call the StellarESDK CAN state machine or OSAL.
 */
#include "sr5e1_can_internal.h"

struct hal_can g_sr5e1_can1;

extern void Vector190(void);

static bool CanModeValid(hal_can_mode_t mode)
{
    return (mode == HAL_CAN_MODE_NORMAL) || (mode == HAL_CAN_MODE_LISTEN_ONLY) ||
           (mode == HAL_CAN_MODE_LOOPBACK);
}

static hal_status_t WaitInitFrom(hal_can_t *can, bool init, uint32_t start_us,
                                 uint32_t timeout_us)
{
    if ((timeout_us != 0U) && !SR5E1_TimeReady())
    {
        return HAL_STATUS_NOT_READY;
    }
    for (;;)
    {
        const bool actual = (can->base->CCCR & FDCAN_CCCR_INIT) != 0U;
        if (actual == init) { return HAL_STATUS_OK; }
        if (SR5E1_CanElapsed(start_us, timeout_us))
        {
            return SR5E1_CanWaitResult(timeout_us);
        }
    }
}

static hal_status_t WaitInit(hal_can_t *can, bool init, uint32_t timeout_us)
{
    return WaitInitFrom(can, init, SR5E1_CanNow(), timeout_us);
}

static hal_status_t CancelAndWaitFrom(hal_can_t *can, uint32_t start_us,
                                      uint32_t timeout_us)
{
    can->base->TXBCR = 1U;
    SR5E1_Barrier();
    if ((timeout_us != 0U) && !SR5E1_TimeReady()) { return HAL_STATUS_NOT_READY; }
    while ((can->base->TXBRP & 1U) != 0U)
    {
        if (SR5E1_CanElapsed(start_us, timeout_us))
        {
            return SR5E1_CanWaitResult(timeout_us);
        }
    }
    return HAL_STATUS_OK;
}

hal_status_t hal_can_get_capabilities(uint16_t instance, hal_can_capabilities_t *caps)
{
    if ((instance != 1U) || (caps == NULL)) { return HAL_STATUS_INVALID_PARAM; }
    *caps = (hal_can_capabilities_t){
        .max_protocol = HAL_CAN_CLASSIC,
        .mode_mask = (1UL << HAL_CAN_MODE_NORMAL) | (1UL << HAL_CAN_MODE_LISTEN_ONLY) |
                     (1UL << HAL_CAN_MODE_LOOPBACK),
        .rx_buffer_count = 0U,
        .tx_buffer_count = 1U,
        .rx_fifo_count = 1U,
        .tx_fifo_count = 0U,
        .filter_count = SR5E1_CAN_FILTERS,
        .rx_fifo_watermark = true,
        .rx_timestamp = false,
        .error_counters = true,
        .rx_fifo_dma = false,
        .tx_fifo_abort = false
    };
    return HAL_STATUS_OK;
}

hal_status_t hal_can_init(uint16_t instance, const hal_can_config_t *config, hal_can_t **handle)
{
    if ((instance != 1U) || (config == NULL) || (handle == NULL)) { return HAL_STATUS_INVALID_PARAM; }
    if ((config->tx_pin.port != 0U) || (config->tx_pin.pin != 5U) ||
        (config->rx_pin.port != 0U) || (config->rx_pin.pin != 4U) ||
        (config->nominal_bitrate == 0U) || !CanModeValid(config->mode))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    if ((config->protocol != HAL_CAN_CLASSIC) || (config->data_bitrate != 0U) ||
        config->enable_rx_timestamp)
    {
        return HAL_STATUS_NOT_SUPPORTED;
    }
    if (!SR5E1_ValidPriority(config->irq_priority)) { return HAL_STATUS_INVALID_PARAM; }
    if (!SR5E1_CanReady(instance)) { return HAL_STATUS_NOT_READY; }
    const uint32_t clock_hz = SR5E1_CanClockHz(instance);
    if (clock_hz == 0U) { return HAL_STATUS_NOT_READY; }
    uint32_t timing = 0U;
    uint32_t actual = 0U;
    hal_status_t status = SR5E1_CanCalculateTiming(clock_hz, config->nominal_bitrate,
                                                   &timing, &actual);
    if (status != HAL_STATUS_OK) { return status; }

    const uint32_t key = SR5E1_Lock();
    status = HAL_STATUS_OK;
    if (g_sr5e1_can1.phase != SR5E1_CAN_FREE)
    {
        status = HAL_STATUS_BUSY;
    }
    else if ((FDCAN1->CCCR & FDCAN_CCCR_INIT) == 0U)
    {
        status = HAL_STATUS_BUSY;
    }
    else if (!SR5E1_ConfigurePin(config->tx_pin.port, config->tx_pin.pin, 6U, true, false) ||
             !SR5E1_ConfigurePin(config->rx_pin.port, config->rx_pin.pin, 6U, false, false))
    {
        status = HAL_STATUS_NOT_READY;
    }
    else
    {
        g_sr5e1_can1 = (hal_can_t){
            .base = FDCAN1,
            .instance = 1U,
            .phase = SR5E1_CAN_STOPPED,
            .config = *config,
            .can_clock_hz = clock_hz,
            .nominal_actual = actual,
            .nominal_reg = timing,
            .rx_fifo = { .depth = 0U, .payload_size = HAL_CAN_PAYLOAD_8,
                         .dma_channel = HAL_CAN_DMA_NONE }
        };
        FDCAN1->CCCR |= FDCAN_CCCR_INIT | FDCAN_CCCR_CCE;
        FDCAN1->IE = 0U;
        FDCAN1->ILE = 0U;
        SR5E1_Barrier();
        if (SR5E1_EnableIrq(SR5E1_CAN_IRQ, Vector190, config->irq_priority))
        {
            *handle = &g_sr5e1_can1;
        }
        else
        {
            FDCAN1->IE = 0U;
            FDCAN1->CCCR |= FDCAN_CCCR_INIT;
            g_sr5e1_can1 = (hal_can_t){0};
            status = HAL_STATUS_NOT_READY;
        }
    }
    SR5E1_Unlock(key);
    return status;
}

hal_status_t hal_can_deinit(hal_can_t *handle)
{
    const uint32_t key = SR5E1_Lock();
    hal_status_t status = HAL_STATUS_INVALID_PARAM;
    if (SR5E1_CanValid(handle))
    {
        status = HAL_STATUS_BUSY;
        if ((handle->phase == SR5E1_CAN_STOPPED) && !handle->tx_active && !handle->rx_active &&
            (handle->callback_depth == 0U))
        {
            handle->base->IE = 0U;
            handle->base->ILE = 0U;
            handle->base->CCCR |= FDCAN_CCCR_INIT;
            SR5E1_Barrier();
            SR5E1_DisableIrq(SR5E1_CAN_IRQ, Vector190);
            *handle = (hal_can_t){0};
            status = HAL_STATUS_OK;
        }
    }
    SR5E1_Unlock(key);
    return status;
}

hal_status_t hal_can_reset(hal_can_t *handle, uint32_t timeout_us)
{
    if (!SR5E1_CanValid(handle)) { return HAL_STATUS_INVALID_PARAM; }
    if ((timeout_us != 0U) && !SR5E1_TimeReady()) { return HAL_STATUS_NOT_READY; }
    const uint32_t start_us = SR5E1_CanNow();
    const uint32_t key = SR5E1_Lock();
    if (handle->callback_depth != 0U)
    {
        SR5E1_Unlock(key);
        return HAL_STATUS_BUSY;
    }
    handle->phase = SR5E1_CAN_RESETTING;
    handle->base->IE = 0U;
    handle->base->ILE = 0U;
    handle->base->IR = UINT32_MAX;
    NVIC_ClearPendingIRQ(SR5E1_CAN_IRQ);
    handle->base->CCCR |= FDCAN_CCCR_INIT | FDCAN_CCCR_CCE;
    SR5E1_Barrier();
    SR5E1_Unlock(key);

    hal_status_t status = WaitInitFrom(handle, true, start_us, timeout_us);
    if (status == HAL_STATUS_OK)
    {
        status = CancelAndWaitFrom(handle, start_us, timeout_us);
    }
    if (status == HAL_STATUS_OK)
    {
        status = SR5E1_CanDiscardRxFifo(handle);
    }

    const uint32_t finish_key = SR5E1_Lock();
    if (status == HAL_STATUS_OK)
    {
        handle->tx_active = false;
        handle->tx_tag = 0U;
        handle->tx_latched = 0U;
        handle->rx_active = false;
        handle->rx_tag = 0U;
        handle->rx_target = NULL;
        handle->rx_latched = 0U;
        handle->controller_latched = 0U;
        handle->controller_event_latched = 0U;
        handle->bus_error_latched = false;
        handle->overrun_latched = false;
        handle->bus_off_seen = false;
        handle->phase = SR5E1_CAN_STOPPED;
        handle->base->IR = UINT32_MAX;
        handle->base->TXBCR = 1U;
    }
    else
    {
        handle->phase = SR5E1_CAN_RESETTING;
    }
    SR5E1_Unlock(finish_key);
    return status;
}

hal_status_t hal_can_start(hal_can_t *handle, uint32_t timeout_us)
{
    if (!SR5E1_CanValid(handle)) { return HAL_STATUS_INVALID_PARAM; }
    if (handle->phase != SR5E1_CAN_STOPPED) { return HAL_STATUS_BUSY; }
    if (!handle->tx_configured || !handle->rx_configured || (handle->rx_fifo.depth == 0U))
    {
        return HAL_STATUS_NOT_READY;
    }
    hal_status_t status = SR5E1_CanProgramLayout(handle);
    if (status != HAL_STATUS_OK) { return status; }
    const uint32_t key = SR5E1_Lock();
    handle->base->CCCR |= FDCAN_CCCR_INIT | FDCAN_CCCR_CCE;
    handle->base->NBTP = handle->nominal_reg;
    uint32_t cccr = handle->base->CCCR & ~(FDCAN_CCCR_MON | FDCAN_CCCR_TEST_EN |
                                             FDCAN_CCCR_FDOE | FDCAN_CCCR_BRSE);
    if (handle->config.mode == HAL_CAN_MODE_LISTEN_ONLY) { cccr |= FDCAN_CCCR_MON; }
    else if (handle->config.mode == HAL_CAN_MODE_LOOPBACK)
    {
        cccr |= FDCAN_CCCR_MON | FDCAN_CCCR_TEST_EN;
        handle->base->TEST |= FDCAN_TEST_LBCK;
    }
    else { handle->base->TEST &= ~FDCAN_TEST_LBCK; }
    handle->base->CCCR = cccr;
    handle->base->IR = UINT32_MAX;
    handle->base->ILE = 1U;
    handle->base->IE = FDCAN_IE_TCE | FDCAN_IE_BOE;
    if ((handle->rx_enabled & HAL_CAN_EVENT_RX_AVAILABLE) != 0U)
    {
        handle->base->IE |= FDCAN_IE_RF0NE;
    }
    if ((handle->rx_enabled & HAL_CAN_EVENT_RX_OVERRUN) != 0U)
    {
        handle->base->IE |= FDCAN_IE_RF0LE;
    }
    if ((handle->rx_enabled & HAL_CAN_EVENT_FIFO_WATERMARK) != 0U)
    {
        handle->base->IE |= FDCAN_IE_RF0WE;
    }
    if ((handle->controller_enabled & HAL_CAN_EVENT_BUS_ERROR) != 0U)
    {
        handle->base->IE |= FDCAN_IE_BECE | FDCAN_IE_BEUE | FDCAN_IE_ELOE |
                            FDCAN_IE_EPE | FDCAN_IE_EWE;
    }
    SR5E1_Barrier();
    handle->base->CCCR &= ~FDCAN_CCCR_INIT;
    SR5E1_Barrier();
    handle->phase = SR5E1_CAN_RUNNING;
    SR5E1_Unlock(key);
    status = WaitInit(handle, false, timeout_us);
    if (status != HAL_STATUS_OK)
    {
        const uint32_t fail_key = SR5E1_Lock();
        handle->base->CCCR |= FDCAN_CCCR_INIT;
        handle->phase = SR5E1_CAN_STOPPED;
        SR5E1_Unlock(fail_key);
    }
    return status;
}

hal_status_t hal_can_stop(hal_can_t *handle, uint32_t timeout_us)
{
    if (!SR5E1_CanValid(handle)) { return HAL_STATUS_INVALID_PARAM; }
    const uint32_t key = SR5E1_Lock();
    if (((handle->phase != SR5E1_CAN_RUNNING) && (handle->phase != SR5E1_CAN_STOPPING)) ||
        handle->tx_active || handle->rx_active || (handle->callback_depth != 0U))
    {
        SR5E1_Unlock(key);
        return HAL_STATUS_BUSY;
    }
    handle->phase = SR5E1_CAN_STOPPING;
    handle->base->IE = 0U;
    handle->base->ILE = 0U;
    handle->base->IR = UINT32_MAX;
    NVIC_ClearPendingIRQ(SR5E1_CAN_IRQ);
    handle->base->CCCR |= FDCAN_CCCR_INIT;
    SR5E1_Barrier();
    SR5E1_Unlock(key);
    const hal_status_t status = WaitInit(handle, true, timeout_us);
    if (status == HAL_STATUS_OK)
    {
        const hal_status_t drain_status = SR5E1_CanDiscardRxFifo(handle);
        const uint32_t stop_key = SR5E1_Lock();
        if (drain_status == HAL_STATUS_OK)
        {
            handle->base->IE = 0U;
            handle->base->ILE = 0U;
            handle->phase = SR5E1_CAN_STOPPED;
            handle->base->IR = UINT32_MAX;
        }
        SR5E1_Unlock(stop_key);
        return drain_status;
    }
    return status;
}

hal_status_t hal_can_set_mode(hal_can_t *handle, hal_can_mode_t mode)
{
    if (!SR5E1_CanValid(handle) || !CanModeValid(mode)) { return HAL_STATUS_INVALID_PARAM; }
    if (handle->phase != SR5E1_CAN_STOPPED) { return HAL_STATUS_BUSY; }
    handle->config.mode = mode;
    return HAL_STATUS_OK;
}

hal_status_t hal_can_set_bitrate(hal_can_t *handle, uint32_t nominal_bitrate,
                                 uint32_t data_bitrate)
{
    if (!SR5E1_CanValid(handle) || (nominal_bitrate == 0U) || (data_bitrate != 0U))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    if (handle->phase != SR5E1_CAN_STOPPED) { return HAL_STATUS_BUSY; }
    uint32_t reg = 0U;
    uint32_t actual = 0U;
    const hal_status_t status = SR5E1_CanCalculateTiming(handle->can_clock_hz, nominal_bitrate,
                                                         &reg, &actual);
    if (status == HAL_STATUS_OK)
    {
        handle->nominal_reg = reg;
        handle->nominal_actual = actual;
        handle->config.nominal_bitrate = nominal_bitrate;
        handle->config.data_bitrate = 0U;
    }
    return status;
}

hal_status_t hal_can_get_bitrate(const hal_can_t *handle, uint32_t *nominal_bitrate,
                                 uint32_t *data_bitrate)
{
    if (!SR5E1_CanValid(handle) || (nominal_bitrate == NULL) || (data_bitrate == NULL))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    *nominal_bitrate = handle->nominal_actual;
    *data_bitrate = 0U;
    return HAL_STATUS_OK;
}

hal_status_t hal_can_get_bus_state(const hal_can_t *handle, hal_can_bus_state_t *state)
{
    if (!SR5E1_CanValid(handle) || (state == NULL)) { return HAL_STATUS_INVALID_PARAM; }
    if (handle->phase == SR5E1_CAN_STOPPED) { return HAL_STATUS_NOT_READY; }
    if (handle->phase == SR5E1_CAN_RECOVERING) { *state = HAL_CAN_BUS_RECOVERING; return HAL_STATUS_OK; }
    const uint32_t psr = handle->base->PSR;
    if (((psr & FDCAN_PSR_BO) != 0U) || handle->bus_off_seen) { *state = HAL_CAN_BUS_OFF; }
    else if ((psr & FDCAN_PSR_EP) != 0U) { *state = HAL_CAN_BUS_ERROR_PASSIVE; }
    else { *state = HAL_CAN_BUS_ERROR_ACTIVE; }
    return HAL_STATUS_OK;
}

hal_status_t hal_can_get_error_status(const hal_can_t *handle, uint32_t *errors)
{
    if (!SR5E1_CanValid(handle) || (errors == NULL)) { return HAL_STATUS_INVALID_PARAM; }
    *errors = handle->controller_latched;
    if (handle->overrun_latched) { *errors |= HAL_CAN_ERR_RX_OVERRUN; }
    return HAL_STATUS_OK;
}

hal_status_t hal_can_clear_error_status(hal_can_t *handle, uint32_t errors)
{
    const uint32_t valid = (HAL_CAN_ERR_DMA << 1U) - 1U;
    if (!SR5E1_CanValid(handle) || ((errors & ~valid) != 0U)) { return HAL_STATUS_INVALID_PARAM; }
    handle->controller_latched &= ~errors;
    if ((errors & HAL_CAN_ERR_RX_OVERRUN) != 0U) { handle->overrun_latched = false; }
    return HAL_STATUS_OK;
}

hal_status_t hal_can_get_error_counters(const hal_can_t *handle, uint16_t *tx_errors,
                                        uint16_t *rx_errors)
{
    if (!SR5E1_CanValid(handle) || (tx_errors == NULL) || (rx_errors == NULL))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    const uint32_t ecr = handle->base->ECR;
    *tx_errors = (uint16_t)(ecr & FDCAN_ECR_TEC_Msk);
    *rx_errors = (uint16_t)((ecr & FDCAN_ECR_REC_Msk) >> FDCAN_ECR_REC_Pos);
    return HAL_STATUS_OK;
}

hal_status_t hal_can_busoff_recovery(hal_can_t *handle, uint32_t timeout_us)
{
    if (!SR5E1_CanValid(handle)) { return HAL_STATUS_INVALID_PARAM; }
    if ((handle->phase != SR5E1_CAN_RECOVERING) && (handle->phase != SR5E1_CAN_RUNNING))
    {
        return HAL_STATUS_NOT_READY;
    }
    bool already_recovered = false;
    if (handle->phase == SR5E1_CAN_RUNNING)
    {
        if ((handle->base->PSR & FDCAN_PSR_BO) == 0U)
        {
            if (!handle->bus_off_seen) { return HAL_STATUS_NOT_READY; }
            const uint32_t done_key = SR5E1_Lock();
            handle->bus_off_seen = false;
            handle->controller_latched &= ~HAL_CAN_ERR_CONTROLLER;
            handle->controller_event_latched |= HAL_CAN_EVENT_RECOVERED;
            SR5E1_Unlock(done_key);
            already_recovered = true;
        }
        else
        {
            handle->phase = SR5E1_CAN_RECOVERING;
            handle->base->CCCR &= ~FDCAN_CCCR_INIT;
            SR5E1_Barrier();
        }
    }
    if (already_recovered)
    {
        SR5E1_CanEmit(handle, HAL_CAN_EVENT_RECOVERED,
                      (hal_can_endpoint_t){HAL_CAN_CONTROLLER, 0U}, 0U, 0U);
        return HAL_STATUS_OK;
    }
    if ((timeout_us != 0U) && !SR5E1_TimeReady()) { return HAL_STATUS_NOT_READY; }
    const uint32_t start = SR5E1_CanNow();
    while ((handle->base->PSR & FDCAN_PSR_BO) != 0U)
    {
        if (SR5E1_CanElapsed(start, timeout_us)) { return SR5E1_CanWaitResult(timeout_us); }
    }
    const uint32_t key = SR5E1_Lock();
    handle->phase = SR5E1_CAN_RUNNING;
    handle->bus_off_seen = false;
    handle->controller_latched &= ~HAL_CAN_ERR_CONTROLLER;
    handle->controller_event_latched |= HAL_CAN_EVENT_RECOVERED;
    SR5E1_Unlock(key);
    SR5E1_CanEmit(handle, HAL_CAN_EVENT_RECOVERED,
                  (hal_can_endpoint_t){HAL_CAN_CONTROLLER, 0U}, 0U, 0U);
    return HAL_STATUS_OK;
}

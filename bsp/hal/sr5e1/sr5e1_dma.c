/**
 * @file sr5e1_dma.c
 * @brief SR5E1 DMA1/DMA2 Stream implementation of the common DMA HAL.
 *
 * This module owns a Stream from hal_dma_init() until hal_dma_deinit(). It
 * uses direct mode only. Circular and normal transfers, all three data widths,
 * and memory-to-memory transfers are supported. A stopped Stream is not
 * reusable until its enable bit reads clear.
 */
#include "hal_dma.h"
#include "sr5e1_dma.h"
#include "sr5e1_internal.h"
#include "sr5e1xx.h"

#include <limits.h>
#include <stdint.h>

#define SR5E1_DMA_CHANNEL_COUNT 16U
#define SR5E1_DMA_FLAG_MASK     0x3DU
#define SR5E1_DMA_FLAG_FE       0x01U
#define SR5E1_DMA_FLAG_DME      0x04U
#define SR5E1_DMA_FLAG_TE       0x08U
#define SR5E1_DMA_FLAG_HT       0x10U
#define SR5E1_DMA_FLAG_TC       0x20U
#define SR5E1_DMA_IRQ_ENABLES   (DMA_SxCR_DMEIE | DMA_SxCR_TEIE | \
                                 DMA_SxCR_HTIE | DMA_SxCR_TCIE)
#define SR5E1_DMA_STATUS_ERRORS (SR5E1_DMA_FLAG_FE | SR5E1_DMA_FLAG_DME | \
                                 SR5E1_DMA_FLAG_TE)

typedef struct
{
    DMA_TypeDef *controller;
    DMA_Stream_TypeDef *stream;
    DMAMUX_Channel_TypeDef *mux;
    IRQn_Type irq;
    uint8_t flag_shift;
    bool high_status;
} sr5e1_dma_hw_t;

struct hal_dma
{
    const sr5e1_dma_hw_t *hw;
    hal_dma_config_t config;
    hal_dma_status_t status;
    hal_dma_callback_t callback;
    void *user_data;
    size_t count;
    size_t error_remaining;
    bool irq_owned;
    void (*irq_handler)(void);
    bool blocked;
    bool error_pending_notified;
    bool in_callback;
};

#define SR5E1_DMA_HW(logical_, controller_, stream_, mux_, irq_, shift_, high_) \
    [logical_] = {                                                             \
        .controller = (controller_), .stream = (stream_), .mux = (mux_),       \
        .irq = (irq_), .flag_shift = (shift_), .high_status = (high_)          \
    }

static const sr5e1_dma_hw_t s_hardware[SR5E1_DMA_CHANNEL_COUNT] = {
#if !defined(SR5E1_DMA1_SDK)
    SR5E1_DMA_HW(0U, DMA1, DMA1_Stream0, DMAMUX1_Channel0, DMA1_STREAM0_IRQn, 0U, false),
    SR5E1_DMA_HW(1U, DMA1, DMA1_Stream1, DMAMUX1_Channel1, DMA1_STREAM1_IRQn, 6U, false),
    SR5E1_DMA_HW(2U, DMA1, DMA1_Stream2, DMAMUX1_Channel2, DMA1_STREAM2_IRQn, 16U, false),
    SR5E1_DMA_HW(3U, DMA1, DMA1_Stream3, DMAMUX1_Channel3, DMA1_STREAM3_IRQn, 22U, false),
    SR5E1_DMA_HW(4U, DMA1, DMA1_Stream4, DMAMUX1_Channel4, DMA1_STREAM4_IRQn, 0U, true),
    SR5E1_DMA_HW(5U, DMA1, DMA1_Stream5, DMAMUX1_Channel5, DMA1_STREAM5_IRQn, 6U, true),
    SR5E1_DMA_HW(6U, DMA1, DMA1_Stream6, DMAMUX1_Channel6, DMA1_STREAM6_IRQn, 16U, true),
    SR5E1_DMA_HW(7U, DMA1, DMA1_Stream7, DMAMUX1_Channel7, DMA1_STREAM7_IRQn, 22U, true),
#endif
    SR5E1_DMA_HW(8U, DMA2, DMA2_Stream0, DMAMUX1_Channel8, DMA2_STREAM0_IRQn, 0U, false),
    SR5E1_DMA_HW(9U, DMA2, DMA2_Stream1, DMAMUX1_Channel9, DMA2_STREAM1_IRQn, 6U, false),
    SR5E1_DMA_HW(10U, DMA2, DMA2_Stream2, DMAMUX1_Channel10, DMA2_STREAM2_IRQn, 16U, false),
    SR5E1_DMA_HW(11U, DMA2, DMA2_Stream3, DMAMUX1_Channel11, DMA2_STREAM3_IRQn, 22U, false),
    SR5E1_DMA_HW(12U, DMA2, DMA2_Stream4, DMAMUX1_Channel12, DMA2_STREAM4_IRQn, 0U, true),
    SR5E1_DMA_HW(13U, DMA2, DMA2_Stream5, DMAMUX1_Channel13, DMA2_STREAM5_IRQn, 6U, true),
    SR5E1_DMA_HW(14U, DMA2, DMA2_Stream6, DMAMUX1_Channel14, DMA2_STREAM6_IRQn, 16U, true),
    SR5E1_DMA_HW(15U, DMA2, DMA2_Stream7, DMAMUX1_Channel15, DMA2_STREAM7_IRQn, 22U, true),
};
#undef SR5E1_DMA_HW

static hal_dma_t s_channels[SR5E1_DMA_CHANNEL_COUNT];

static uint32_t ReadFlags(const sr5e1_dma_hw_t *hw)
{
    const uint32_t status = hw->high_status ? hw->controller->HISR : hw->controller->LISR;
    return (status >> hw->flag_shift) & SR5E1_DMA_FLAG_MASK;
}

static void ClearFlags(const sr5e1_dma_hw_t *hw, uint32_t flags)
{
    const uint32_t clear = (flags & SR5E1_DMA_FLAG_MASK) << hw->flag_shift;
    if (hw->high_status)
    {
        hw->controller->HIFCR = clear;
    }
    else
    {
        hw->controller->LIFCR = clear;
    }
    SR5E1_Barrier();
}

static uint32_t DecodeErrors(uint32_t flags)
{
    uint32_t errors = 0U;
    if ((flags & SR5E1_DMA_FLAG_DME) != 0U)
    {
        errors |= HAL_DMA_ERR_REQUEST;
    }
    if ((flags & (SR5E1_DMA_FLAG_FE | SR5E1_DMA_FLAG_TE)) != 0U)
    {
        errors |= HAL_DMA_ERR_TRANSFER;
    }
    return errors;
}

static void BlockHardware(hal_dma_t *dma)
{
    /* DMAMUX request source zero is the disabled request. */
    dma->hw->mux->CCR = 0U;
    dma->hw->stream->SxCR &= ~DMA_SxCR_EN;
    SR5E1_Barrier();
}

static bool StreamEnabled(const hal_dma_t *dma)
{
    return (dma->hw->stream->SxCR & DMA_SxCR_EN) != 0U;
}

static void ClearStoppedHardware(hal_dma_t *dma)
{
    DMA_Stream_TypeDef *stream = dma->hw->stream;
    if (StreamEnabled(dma))
    {
        return;
    }
    stream->SxCR &= ~SR5E1_DMA_IRQ_ENABLES;
    dma->hw->mux->CCR = 0U;
    ClearFlags(dma->hw, SR5E1_DMA_FLAG_MASK);
}

static hal_dma_t *Find(const hal_dma_t *handle)
{
    size_t index;
    for (index = 0U; index < SR5E1_DMA_CHANNEL_COUNT; ++index)
    {
        if ((handle == &s_channels[index]) && (s_channels[index].hw != NULL))
        {
            return &s_channels[index];
        }
    }
    return NULL;
}

static bool IsBusy(const hal_dma_t *dma)
{
    return dma->in_callback || (dma->status.state == HAL_DMA_STATE_RUNNING);
}

static bool IsKnownRequest(uint32_t request)
{
    /* Source IDs defined by the old SR5E1 SDK's Drivers/System/DMA/include/dmamux.h. */
    return ((request >= 1U) && (request <= 19U)) ||
           ((request >= 24U) && (request <= 29U)) ||
           ((request >= 36U) && (request <= 39U)) ||
           ((request >= 42U) && (request <= 84U)) ||
           ((request >= 91U) && (request <= 107U)) ||
           ((request >= 112U) && (request <= 113U)) ||
           ((request >= 116U) && (request <= 122U)) ||
           ((request >= 130U) && (request <= 147U)) ||
           ((request >= 150U) && (request <= 151U));
}

static hal_status_t CheckConfig(const hal_dma_config_t *config)
{
    const uint32_t width = (uint32_t)config->width;
    if (((config->direction != HAL_DMA_MEMORY_TO_MEMORY) &&
         (config->direction != HAL_DMA_MEMORY_TO_PERIPHERAL) &&
         (config->direction != HAL_DMA_PERIPHERAL_TO_MEMORY)) ||
        ((config->mode != HAL_DMA_MODE_NORMAL) && (config->mode != HAL_DMA_MODE_CIRCULAR)) ||
        ((width != HAL_DMA_WIDTH_8) && (width != HAL_DMA_WIDTH_16) &&
         (width != HAL_DMA_WIDTH_32)) || !SR5E1_ValidPriority(config->irq_priority))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    if (config->direction != HAL_DMA_MEMORY_TO_MEMORY)
    {
        if ((config->peripheral.address == 0U) ||
            ((config->peripheral.address & (uintptr_t)(width - 1U)) != 0U) ||
            (config->peripheral.request == 0U) || (config->peripheral.request > 255U))
        {
            return HAL_STATUS_INVALID_PARAM;
        }
        if (!IsKnownRequest(config->peripheral.request))
        {
            return HAL_STATUS_NOT_SUPPORTED;
        }
        /* DMAMUX1 assigns every UART TX/RX pair adjacent source IDs. The
         * UART3 pair used by this PORT is 28 (RX) and 29 (TX). */
        if (((config->peripheral.request == 28U) &&
             (config->direction != HAL_DMA_PERIPHERAL_TO_MEMORY)) ||
            ((config->peripheral.request == 29U) &&
             (config->direction != HAL_DMA_MEMORY_TO_PERIPHERAL)) ||
            (((config->peripheral.request == 24U) || (config->peripheral.request == 26U)) &&
             (config->direction != HAL_DMA_PERIPHERAL_TO_MEMORY)) ||
            (((config->peripheral.request == 25U) || (config->peripheral.request == 27U)) &&
             (config->direction != HAL_DMA_MEMORY_TO_PERIPHERAL)))
        {
            return HAL_STATUS_INVALID_PARAM;
        }
        if (((config->peripheral.request == 28U) &&
             (config->peripheral.address != (uintptr_t)&UART3->RDR)) ||
            ((config->peripheral.request == 29U) &&
             (config->peripheral.address != (uintptr_t)&UART3->TDR)))
        {
            return HAL_STATUS_INVALID_PARAM;
        }
    }
    return HAL_STATUS_OK;
}

static hal_status_t ValidateTransfer(const hal_dma_t *dma, const hal_dma_transfer_t *transfer)
{
#if defined(SR5E1_DMA_HOST_MODEL)
    const uintptr_t max_address = UINTPTR_MAX;
#else
    const uintptr_t max_address = (uintptr_t)UINT32_MAX;
#endif
    const size_t width = (size_t)dma->config.width;
    uintptr_t source;
    uintptr_t destination;
    size_t byte_count;

    if ((transfer->count == 0U) || (transfer->count > UINT16_MAX) ||
        (transfer->count > (SIZE_MAX / width)) ||
        (dma->config.notify_half && ((transfer->count & 1U) != 0U)))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    byte_count = transfer->count * width;

    if (dma->config.direction == HAL_DMA_MEMORY_TO_MEMORY)
    {
        if ((transfer->src == NULL) || (transfer->dst == NULL))
        {
            return HAL_STATUS_INVALID_PARAM;
        }
        source = (uintptr_t)transfer->src;
        destination = (uintptr_t)transfer->dst;
        if (((source & (uintptr_t)(width - 1U)) != 0U) ||
            ((destination & (uintptr_t)(width - 1U)) != 0U) ||
            (source > max_address) || (destination > max_address) ||
            ((byte_count - 1U) > (size_t)(max_address - source)) ||
            ((byte_count - 1U) > (size_t)(max_address - destination)))
        {
            return HAL_STATUS_INVALID_PARAM;
        }
        if (((source <= destination) && ((destination - source) < byte_count)) ||
            ((destination < source) && ((source - destination) < byte_count)))
        {
            return HAL_STATUS_INVALID_PARAM;
        }
        return HAL_STATUS_OK;
    }

    if (dma->config.direction == HAL_DMA_MEMORY_TO_PERIPHERAL)
    {
        if ((transfer->src == NULL) || (transfer->dst != NULL))
        {
            return HAL_STATUS_INVALID_PARAM;
        }
        source = (uintptr_t)transfer->src;
        if (((source & (uintptr_t)(width - 1U)) != 0U) || (source > max_address) ||
            ((byte_count - 1U) > (size_t)(max_address - source)))
        {
            return HAL_STATUS_INVALID_PARAM;
        }
    }
    else
    {
        if ((transfer->src != NULL) || (transfer->dst == NULL))
        {
            return HAL_STATUS_INVALID_PARAM;
        }
        destination = (uintptr_t)transfer->dst;
        if (((destination & (uintptr_t)(width - 1U)) != 0U) ||
            (destination > max_address) ||
            ((byte_count - 1U) > (size_t)(max_address - destination)))
        {
            return HAL_STATUS_INVALID_PARAM;
        }
    }
    return HAL_STATUS_OK;
}

static void Poll(hal_dma_t *dma)
{
    uint32_t flags;
    uint32_t errors;
    if ((dma->status.state != HAL_DMA_STATE_RUNNING) || (dma->callback != NULL))
    {
        return;
    }

    flags = ReadFlags(dma->hw);
    if ((flags & SR5E1_DMA_STATUS_ERRORS) != 0U)
    {
        errors = DecodeErrors(flags);
        ClearFlags(dma->hw, flags);
        BlockHardware(dma);
        dma->status.errors |= errors;
        dma->blocked = true;
        if (!StreamEnabled(dma))
        {
            dma->error_remaining = dma->hw->stream->SxNDTR;
            ClearStoppedHardware(dma);
            dma->status.state = HAL_DMA_STATE_ERROR;
        }
        return;
    }

    if ((dma->config.mode == HAL_DMA_MODE_NORMAL) && ((flags & SR5E1_DMA_FLAG_TC) != 0U))
    {
        ClearFlags(dma->hw, SR5E1_DMA_FLAG_TC);
        dma->hw->mux->CCR = 0U;
        dma->hw->stream->SxCR &= ~SR5E1_DMA_IRQ_ENABLES;
        dma->status.state = HAL_DMA_STATE_COMPLETE;
    }
    else if ((flags & SR5E1_DMA_FLAG_HT) != 0U)
    {
        ClearFlags(dma->hw, SR5E1_DMA_FLAG_HT);
    }
    if ((flags & SR5E1_DMA_FLAG_TC) != 0U)
    {
        ClearFlags(dma->hw, SR5E1_DMA_FLAG_TC);
    }
}

/* IRQ context enters with the CPU's existing interrupt mask. Do not call
 * SR5E1_Unlock(0), since the entry mask is owned by the exception machinery.
 */
static void Service(uint16_t channel)
{
    hal_dma_t *dma = &s_channels[channel];
    const uint32_t key = SR5E1_Lock();
    uint32_t flags;
    uint32_t errors;
    hal_dma_event_t event;
    bool notify = false;

    if ((dma->hw == NULL) || (dma->status.state != HAL_DMA_STATE_RUNNING))
    {
        SR5E1_Unlock(key);
        return;
    }
    flags = ReadFlags(dma->hw);
    if (flags == 0U)
    {
        SR5E1_Unlock(key);
        return;
    }

    if ((flags & SR5E1_DMA_STATUS_ERRORS) != 0U)
    {
        /* A set EN bit at fault entry is conservatively treated as possibly
         * in-flight. The write which clears EN below is asynchronous on the
         * target, so a post-write read cannot tell whether data still moves. */
        const bool was_enabled = StreamEnabled(dma);
        errors = DecodeErrors(flags);
        ClearFlags(dma->hw, flags);
        BlockHardware(dma);
        dma->status.errors |= errors;
        dma->blocked = true;
        if (was_enabled)
        {
            event = HAL_DMA_EVENT_ERROR_PENDING;
            notify = !dma->error_pending_notified;
            dma->error_pending_notified = true;
        }
        else
        {
            dma->error_remaining = dma->hw->stream->SxNDTR;
            ClearStoppedHardware(dma);
            dma->status.state = HAL_DMA_STATE_ERROR;
            event = HAL_DMA_EVENT_ERROR;
            notify = !dma->error_pending_notified;
        }
    }
    else if (((flags & SR5E1_DMA_FLAG_HT) != 0U) &&
             dma->config.notify_half && (dma->callback != NULL))
    {
        /* Clear only HALF. A simultaneous COMPLETE remains pending and will be
         * handled on the next entry, preserving both observable events. */
        ClearFlags(dma->hw, SR5E1_DMA_FLAG_HT);
        event = HAL_DMA_EVENT_HALF;
        notify = true;
    }
    else if ((flags & SR5E1_DMA_FLAG_TC) != 0U)
    {
        ClearFlags(dma->hw, SR5E1_DMA_FLAG_TC);
        if (dma->config.mode == HAL_DMA_MODE_NORMAL)
        {
            dma->hw->mux->CCR = 0U;
            dma->hw->stream->SxCR &= ~SR5E1_DMA_IRQ_ENABLES;
            dma->status.state = HAL_DMA_STATE_COMPLETE;
        }
        event = HAL_DMA_EVENT_COMPLETE;
        notify = true;
    }
    else
    {
        /* No callback is expected for an unrequested half event. Clear any
         * stale status to avoid an interrupt storm after callback replacement. */
        ClearFlags(dma->hw, flags);
    }

    if (notify)
    {
        hal_dma_callback_t callback = dma->callback;
        void *user_data = dma->user_data;
        dma->in_callback = callback != NULL;
        SR5E1_Unlock(key);
        if (callback != NULL)
        {
            callback(dma, event, dma->status.errors, user_data);
            const uint32_t exit_key = SR5E1_Lock();
            dma->in_callback = false;
            SR5E1_Unlock(exit_key);
        }
        return;
    }
    SR5E1_Unlock(key);
}

hal_status_t hal_dma_get_capabilities(uint16_t channel, hal_dma_capabilities_t *caps)
{
    if ((channel >= SR5E1_DMA_CHANNEL_COUNT) || (caps == NULL) ||
        (s_hardware[channel].stream == NULL))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    *caps = (hal_dma_capabilities_t){
        .memory_to_memory = true,
        .memory_to_peripheral = true,
        .peripheral_to_memory = true,
        .circular = true,
        .half_event = true,
        .remaining = true,
        .width_8 = true,
        .width_16 = true,
        .width_32 = true,
        .max_count = UINT16_MAX,
    };
    return HAL_STATUS_OK;
}

hal_status_t hal_dma_init(uint16_t channel, hal_dma_t **handle)
{
    hal_status_t result = HAL_STATUS_OK;
    uint32_t key;
    const sr5e1_dma_hw_t *hw;
    hal_dma_t *dma;
    if ((channel >= SR5E1_DMA_CHANNEL_COUNT) || (handle == NULL))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    if (s_hardware[channel].stream == NULL)
    {
        return HAL_STATUS_BUSY;
    }
    key = SR5E1_Lock();
    hw = &s_hardware[channel];
    dma = &s_channels[channel];
    if (dma->hw != NULL)
    {
        result = HAL_STATUS_BUSY;
    }
    else if (!SR5E1_DmaReady(channel))
    {
        result = HAL_STATUS_NOT_READY;
    }
    else if (NVIC_GetEnableIRQ(hw->irq) != 0U)
    {
        /* SDK dma_stream_take enables the vector while reserving a Stream.
         * Refuse the idle-but-owned case before touching its registers. */
        result = HAL_STATUS_BUSY;
    }
    else if (((hw->stream->SxCR & DMA_SxCR_EN) != 0U) || (hw->mux->CCR != 0U))
    {
        /* Do not adopt or overwrite state established by another DMA owner. */
        result = HAL_STATUS_BUSY;
    }
    else
    {
        *dma = (hal_dma_t){ .hw = hw, .status = { .state = HAL_DMA_STATE_IDLE } };
        *handle = dma;
    }
    SR5E1_Unlock(key);
    return result;
}

hal_status_t hal_dma_deinit(hal_dma_t *handle)
{
    hal_status_t result = HAL_STATUS_INVALID_PARAM;
    uint32_t key = SR5E1_Lock();
    hal_dma_t *dma = Find(handle);
    if (dma != NULL)
    {
        result = HAL_STATUS_BUSY;
        if (!IsBusy(dma) && !StreamEnabled(dma))
        {
            const bool irq_owned = dma->irq_owned;
            const int32_t irq = (int32_t)dma->hw->irq;
            void (*irq_handler)(void) = dma->irq_handler;
            ClearStoppedHardware(dma);
            if (irq_owned && (irq_handler != NULL))
            {
                SR5E1_DisableIrq(irq, irq_handler);
            }
            *dma = (hal_dma_t){0};
            result = HAL_STATUS_OK;
        }
    }
    SR5E1_Unlock(key);
    return result;
}

hal_status_t hal_dma_config_channel(hal_dma_t *handle, const hal_dma_config_t *config)
{
    hal_status_t result = HAL_STATUS_INVALID_PARAM;
    uint32_t key = SR5E1_Lock();
    hal_dma_t *dma = Find(handle);
    if ((dma != NULL) && (config != NULL))
    {
        result = IsBusy(dma) ? HAL_STATUS_BUSY : CheckConfig(config);
        if (result == HAL_STATUS_OK)
        {
            void (*handler)(void) = NULL;
            switch ((uint16_t)(dma - s_channels))
            {
#if !defined(SR5E1_DMA1_SDK)
            case 0U: handler = Vector6C; break;
            case 1U: handler = Vector70; break;
            case 2U: handler = Vector74; break;
            case 3U: handler = Vector78; break;
            case 4U: handler = Vector7C; break;
            case 5U: handler = Vector80; break;
            case 6U: handler = Vector84; break;
            case 7U: handler = Vector88; break;
#endif
            case 8U: handler = Vector120; break;
            case 9U: handler = Vector124; break;
            case 10U: handler = Vector128; break;
            case 11U: handler = Vector12C; break;
            case 12U: handler = Vector130; break;
            case 13U: handler = Vector134; break;
            case 14U: handler = Vector138; break;
            case 15U: handler = Vector13C; break;
            default: break;
            }
            if ((handler == NULL) || StreamEnabled(dma) ||
                !SR5E1_EnableIrq((int32_t)dma->hw->irq, handler, config->irq_priority))
            {
                result = HAL_STATUS_NOT_READY;
            }
            else
            {
                dma->config = *config;
                dma->status = (hal_dma_status_t){ .state = HAL_DMA_STATE_READY };
                dma->blocked = false;
                dma->error_pending_notified = false;
                dma->irq_owned = true;
                dma->irq_handler = handler;
                result = HAL_STATUS_OK;
            }
        }
    }
    SR5E1_Unlock(key);
    return result;
}

hal_status_t hal_dma_start(hal_dma_t *handle, const hal_dma_transfer_t *transfer)
{
    hal_status_t result = HAL_STATUS_INVALID_PARAM;
    uint32_t key = SR5E1_Lock();
    hal_dma_t *dma = Find(handle);
    if ((dma != NULL) && (transfer != NULL))
    {
        if (dma->status.state == HAL_DMA_STATE_RUNNING)
        {
            result = HAL_STATUS_BUSY;
        }
        else if ((dma->status.state != HAL_DMA_STATE_READY) &&
                 (dma->status.state != HAL_DMA_STATE_COMPLETE))
        {
            result = HAL_STATUS_NOT_READY;
        }
        else if (StreamEnabled(dma))
        {
            result = HAL_STATUS_BUSY;
        }
        else
        {
            result = ValidateTransfer(dma, transfer);
            if (result == HAL_STATUS_OK)
            {
                DMA_Stream_TypeDef *stream = dma->hw->stream;
                const bool memory_to_memory = dma->config.direction == HAL_DMA_MEMORY_TO_MEMORY;
                const bool memory_to_peripheral = dma->config.direction == HAL_DMA_MEMORY_TO_PERIPHERAL;
                const uintptr_t source = (uintptr_t)transfer->src;
                const uintptr_t destination = (uintptr_t)transfer->dst;
                const uint32_t width = (uint32_t)dma->config.width;
                uint32_t cr = DMA_SxCR_MINC;
                if (memory_to_memory)
                {
                    cr |= DMA_SxCR_DIR_1 | DMA_SxCR_PINC;
                    stream->SxPAR = (uint32_t)source;
                    stream->SxM0AR = (uint32_t)destination;
                    dma->hw->mux->CCR = 0U;
                }
                else if (memory_to_peripheral)
                {
                    cr |= DMA_SxCR_DIR_0;
                    stream->SxPAR = (uint32_t)dma->config.peripheral.address;
                    stream->SxM0AR = (uint32_t)source;
                    dma->hw->mux->CCR = dma->config.peripheral.request;
                }
                else
                {
                    stream->SxPAR = (uint32_t)dma->config.peripheral.address;
                    stream->SxM0AR = (uint32_t)destination;
                    dma->hw->mux->CCR = dma->config.peripheral.request;
                }
                if (dma->config.mode == HAL_DMA_MODE_CIRCULAR)
                {
                    cr |= DMA_SxCR_CIRC;
                }
                if ((width == HAL_DMA_WIDTH_16) || (width == HAL_DMA_WIDTH_32))
                {
                    const uint32_t size_bits = (width == HAL_DMA_WIDTH_16) ? DMA_SxCR_PSIZE_0 : DMA_SxCR_PSIZE_1;
                    cr |= size_bits;
                    cr |= size_bits << (DMA_SxCR_MSIZE_Pos - DMA_SxCR_PSIZE_Pos);
                }
                cr |= DMA_SxCR_PL_0; /* medium bus priority */
                if (dma->callback != NULL)
                {
                    cr |= DMA_SxCR_TEIE | DMA_SxCR_DMEIE | DMA_SxCR_TCIE;
                    if (dma->config.notify_half)
                    {
                        cr |= DMA_SxCR_HTIE;
                    }
                }

                ClearFlags(dma->hw, SR5E1_DMA_FLAG_MASK);
                stream->SxCR = 0U;
                stream->SxFCR = 0U; /* direct mode, single transfers */
                stream->SxNDTR = (uint32_t)transfer->count;
                stream->SxCR = cr;
                dma->count = transfer->count;
                dma->error_remaining = transfer->count;
                dma->status = (hal_dma_status_t){ .state = HAL_DMA_STATE_RUNNING };
                dma->blocked = false;
                dma->error_pending_notified = false;
                SR5E1_Barrier();
                stream->SxCR = cr | DMA_SxCR_EN;
                SR5E1_Barrier();
            }
        }
    }
    SR5E1_Unlock(key);
    return result;
}

hal_status_t hal_dma_block_requests(hal_dma_t *handle)
{
    hal_status_t result = HAL_STATUS_INVALID_PARAM;
    uint32_t key = SR5E1_Lock();
    hal_dma_t *dma = Find(handle);
    if (dma != NULL)
    {
        result = HAL_STATUS_NOT_READY;
        if (dma->status.state == HAL_DMA_STATE_RUNNING)
        {
            dma->blocked = true;
            BlockHardware(dma);
            result = HAL_STATUS_OK;
        }
    }
    SR5E1_Unlock(key);
    return result;
}

hal_status_t hal_dma_stop(hal_dma_t *handle)
{
    hal_status_t result = HAL_STATUS_INVALID_PARAM;
    uint32_t key = SR5E1_Lock();
    hal_dma_t *dma = Find(handle);
    if (dma != NULL)
    {
        result = HAL_STATUS_NOT_READY;
        if (dma->in_callback)
        {
            result = HAL_STATUS_BUSY;
        }
        else if (dma->status.state == HAL_DMA_STATE_RUNNING)
        {
            dma->blocked = true;
            BlockHardware(dma);
            if (StreamEnabled(dma))
            {
                result = HAL_STATUS_BUSY;
            }
            else
            {
                dma->error_remaining = dma->hw->stream->SxNDTR;
                ClearStoppedHardware(dma);
                dma->status.state = (dma->status.errors == 0U)
                    ? HAL_DMA_STATE_READY : HAL_DMA_STATE_ERROR;
                result = HAL_STATUS_OK;
            }
        }
    }
    SR5E1_Unlock(key);
    return result;
}

hal_status_t hal_dma_get_status(const hal_dma_t *handle, hal_dma_status_t *status)
{
    hal_status_t result = HAL_STATUS_INVALID_PARAM;
    uint32_t key = SR5E1_Lock();
    hal_dma_t *dma = Find(handle);
    if ((dma != NULL) && (status != NULL))
    {
        Poll(dma);
        *status = dma->status;
        result = HAL_STATUS_OK;
    }
    SR5E1_Unlock(key);
    return result;
}

hal_status_t hal_dma_get_remaining(const hal_dma_t *handle, size_t *remaining)
{
    hal_status_t result = HAL_STATUS_INVALID_PARAM;
    uint32_t key = SR5E1_Lock();
    hal_dma_t *dma = Find(handle);
    if ((dma != NULL) && (remaining != NULL))
    {
        Poll(dma);
        result = HAL_STATUS_NOT_READY;
        if (dma->status.state == HAL_DMA_STATE_RUNNING)
        {
            *remaining = dma->hw->stream->SxNDTR;
            SR5E1_Barrier();
            result = HAL_STATUS_OK;
        }
        else if (dma->status.state == HAL_DMA_STATE_COMPLETE)
        {
            *remaining = 0U;
            result = HAL_STATUS_OK;
        }
    }
    SR5E1_Unlock(key);
    return result;
}

hal_status_t hal_dma_get_stable_remaining(const hal_dma_t *handle, size_t *remaining)
{
    hal_status_t result = HAL_STATUS_INVALID_PARAM;
    uint32_t key = SR5E1_Lock();
    hal_dma_t *dma = Find(handle);
    if ((dma != NULL) && (remaining != NULL))
    {
        result = HAL_STATUS_NOT_READY;
        if (dma->status.state == HAL_DMA_STATE_ERROR)
        {
            result = HAL_STATUS_ERROR;
        }
        else if (dma->status.state == HAL_DMA_STATE_COMPLETE)
        {
            *remaining = 0U;
            result = HAL_STATUS_OK;
        }
        else if (dma->status.state == HAL_DMA_STATE_RUNNING)
        {
            const bool uart3_rx =
                (dma->config.direction == HAL_DMA_PERIPHERAL_TO_MEMORY) &&
                (dma->config.peripheral.request == 28U);
            const bool uart_rxne_before = uart3_rx &&
                ((UART3->ISR & UART_ISR_RXNE_RXFNE) != 0U);
            const uint32_t cr_before = dma->hw->stream->SxCR;
            const uint32_t flags_before = ReadFlags(dma->hw);
            const uint32_t first = dma->hw->stream->SxNDTR;
            SR5E1_Barrier();
            const uint32_t second = dma->hw->stream->SxNDTR;
            const uint32_t flags_after = ReadFlags(dma->hw);
            const uint32_t cr_after = dma->hw->stream->SxCR;
            const bool uart_rxne_after = uart3_rx &&
                ((UART3->ISR & UART_ISR_RXNE_RXFNE) != 0U);
            if (uart_rxne_before || uart_rxne_after)
            {
                result = HAL_STATUS_BUSY;
            }
            else if (((flags_before | flags_after) & SR5E1_DMA_STATUS_ERRORS) != 0U)
            {
                result = HAL_STATUS_ERROR;
            }
            else if (((cr_before & DMA_SxCR_EN) != (cr_after & DMA_SxCR_EN)) ||
                     (first != second) ||
                     (((flags_before ^ flags_after) & (SR5E1_DMA_FLAG_HT | SR5E1_DMA_FLAG_TC)) != 0U))
            {
                result = HAL_STATUS_BUSY;
            }
            else if ((dma->config.mode == HAL_DMA_MODE_NORMAL) &&
                     ((flags_after & SR5E1_DMA_FLAG_TC) != 0U))
            {
                *remaining = 0U;
                result = HAL_STATUS_OK;
            }
            else
            {
                SR5E1_Barrier();
                *remaining = second;
                result = HAL_STATUS_OK;
            }
        }
    }
    SR5E1_Unlock(key);
    return result;
}

static hal_status_t SetCallback(hal_dma_t *handle,
                                hal_dma_callback_t callback,
                                void *user_data)
{
    hal_status_t result = HAL_STATUS_INVALID_PARAM;
    uint32_t key = SR5E1_Lock();
    hal_dma_t *dma = Find(handle);
    if (dma != NULL)
    {
        result = HAL_STATUS_BUSY;
        if (!IsBusy(dma))
        {
            dma->callback = callback;
            dma->user_data = user_data;
            result = HAL_STATUS_OK;
        }
    }
    SR5E1_Unlock(key);
    return result;
}

hal_status_t hal_dma_register_callback(hal_dma_t *handle,
                                       hal_dma_callback_t callback,
                                       void *user_data)
{
    if (callback == NULL)
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    return SetCallback(handle, callback, user_data);
}

hal_status_t hal_dma_unregister_callback(hal_dma_t *handle)
{
    return SetCallback(handle, NULL, NULL);
}

#define SR5E1_DMA_HANDLER(name_, channel_) \
    void name_(void) { Service(channel_); }

#if !defined(SR5E1_DMA1_SDK)
SR5E1_DMA_HANDLER(SR5E1_DMA1_Stream0_IRQHandler, 0U)
SR5E1_DMA_HANDLER(SR5E1_DMA1_Stream1_IRQHandler, 1U)
SR5E1_DMA_HANDLER(SR5E1_DMA1_Stream2_IRQHandler, 2U)
SR5E1_DMA_HANDLER(SR5E1_DMA1_Stream3_IRQHandler, 3U)
SR5E1_DMA_HANDLER(SR5E1_DMA1_Stream4_IRQHandler, 4U)
SR5E1_DMA_HANDLER(SR5E1_DMA1_Stream5_IRQHandler, 5U)
SR5E1_DMA_HANDLER(SR5E1_DMA1_Stream6_IRQHandler, 6U)
SR5E1_DMA_HANDLER(SR5E1_DMA1_Stream7_IRQHandler, 7U)
#endif
SR5E1_DMA_HANDLER(SR5E1_DMA2_Stream0_IRQHandler, 8U)
SR5E1_DMA_HANDLER(SR5E1_DMA2_Stream1_IRQHandler, 9U)
SR5E1_DMA_HANDLER(SR5E1_DMA2_Stream2_IRQHandler, 10U)
SR5E1_DMA_HANDLER(SR5E1_DMA2_Stream3_IRQHandler, 11U)
SR5E1_DMA_HANDLER(SR5E1_DMA2_Stream4_IRQHandler, 12U)
SR5E1_DMA_HANDLER(SR5E1_DMA2_Stream5_IRQHandler, 13U)
SR5E1_DMA_HANDLER(SR5E1_DMA2_Stream6_IRQHandler, 14U)
SR5E1_DMA_HANDLER(SR5E1_DMA2_Stream7_IRQHandler, 15U)

/* These names are the external vector symbols used by the SDK GCC startup.
 * DMA1 starts at external IRQ 11 (0x6c byte offset in the full vector table),
 * while DMA2 starts at IRQ 56 (0x120). Keeping strong vector entries visible
 * makes a second handler for an owned stream a link-time conflict. */
#if !defined(SR5E1_DMA1_SDK)
SR5E1_DMA_HANDLER(Vector6C, 0U)
SR5E1_DMA_HANDLER(Vector70, 1U)
SR5E1_DMA_HANDLER(Vector74, 2U)
SR5E1_DMA_HANDLER(Vector78, 3U)
SR5E1_DMA_HANDLER(Vector7C, 4U)
SR5E1_DMA_HANDLER(Vector80, 5U)
SR5E1_DMA_HANDLER(Vector84, 6U)
SR5E1_DMA_HANDLER(Vector88, 7U)
#endif
SR5E1_DMA_HANDLER(Vector120, 8U)
SR5E1_DMA_HANDLER(Vector124, 9U)
SR5E1_DMA_HANDLER(Vector128, 10U)
SR5E1_DMA_HANDLER(Vector12C, 11U)
SR5E1_DMA_HANDLER(Vector130, 12U)
SR5E1_DMA_HANDLER(Vector134, 13U)
SR5E1_DMA_HANDLER(Vector138, 14U)
SR5E1_DMA_HANDLER(Vector13C, 15U)

#undef SR5E1_DMA_HANDLER

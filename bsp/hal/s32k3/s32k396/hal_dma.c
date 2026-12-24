/**
 * @file hal_dma.c
 * @brief S32K396 单核 eDMA0 外设通道。启动代码负责时钟、向量表和 DMA 可访问存储区。
 * @note 每次请求搬运一个元素。循环模式必须在下一半区完成前服务中断，
 *       否则硬件可能合并多个事件，单个中断标志无法还原实际轮数。
 */
#include "hal_dma.h"
#include "s32k396_internal.h"
#include "S32K39_DMA.h"
#include "S32K39_TCD_0.h"
#include "S32K39_DMAMUX.h"

#define DMA_COUNT_MAX   TCD_0_TCD0_CITER_ELINKNO_CITER_MASK

/** @brief eDMA0 通道地址不连续，直接引用设备头定义的寄存器和访问宽度。 */
typedef struct
{
    uint8_t physical;
    uint8_t mux;
    uint8_t irq;
    uint8_t peer;               /**< 共用向量的另一逻辑通道。 */
    volatile uint8_t *route;
    volatile uint32_t *csr, *es, *interrupt;
    volatile uint32_t *saddr, *daddr, *slast, *dlast, *nbytes;
    volatile uint16_t *soff, *doff, *attr, *citer, *biter, *control;
} Dma_Registers;

/* 每组四个 CHCFG 字节的寻址顺序与物理通道顺序相反。 */
#define DMA_CHANNEL(n, m, vector, sibling)                                           \
    {                                                                              \
        (n), (m), (vector), (sibling), &IP_DMAMUX_##m->CHCFG[((n) & 15U) ^ 3U],   \
        &IP_TCD_0->CH##n##_CSR, &IP_TCD_0->CH##n##_ES, &IP_TCD_0->CH##n##_INT,    \
        &IP_TCD_0->TCD##n##_SADDR, &IP_TCD_0->TCD##n##_DADDR,                     \
        &IP_TCD_0->TCD##n##_SLAST_SDA, &IP_TCD_0->TCD##n##_DLAST_SGA,             \
        &IP_TCD_0->NBYTES##n.TCD##n##_NBYTES_MLOFFNO,                              \
        &IP_TCD_0->TCD##n##_SOFF, &IP_TCD_0->TCD##n##_DOFF, &IP_TCD_0->TCD##n##_ATTR, \
        &IP_TCD_0->CITER##n.TCD##n##_CITER_ELINKNO,                               \
        &IP_TCD_0->BITER##n.TCD##n##_BITER_ELINKNO, &IP_TCD_0->TCD##n##_CSR       \
    }

/** @brief 逻辑号 0～7 的物理映射。请求源由外设端点提供。 */
static const Dma_Registers s_hw[] = {
    DMA_CHANNEL(1,  0, eDMA0_DMATCD_CH0_CH1_IRQn,   2),
    DMA_CHANNEL(3,  0, eDMA0_DMATCD_CH2_CH3_IRQn,   3),
    DMA_CHANNEL(0,  0, eDMA0_DMATCD_CH0_CH1_IRQn,   0),
    DMA_CHANNEL(2,  0, eDMA0_DMATCD_CH2_CH3_IRQn,   1),
    DMA_CHANNEL(17, 1, eDMA0_DMATCD_CH16_CH17_IRQn, 6),
    DMA_CHANNEL(19, 1, eDMA0_DMATCD_CH18_CH19_IRQn, 7),
    DMA_CHANNEL(16, 1, eDMA0_DMATCD_CH16_CH17_IRQn, 4),
    DMA_CHANNEL(18, 1, eDMA0_DMATCD_CH18_CH19_IRQn, 5),
};
#undef DMA_CHANNEL
#define DMA_CHANNEL_COUNT (sizeof(s_hw) / sizeof(s_hw[0]))

struct hal_dma
{
    const Dma_Registers *hw;     /**< NULL 表示通道未申请。 */
    hal_dma_config_t config;
    hal_dma_status_t status;
    hal_dma_callback_t callback;
    void *context;
    bool inCallback;
    bool blocked;               /**< 已撤销请求，保留缓冲区直至停稳。 */
    uint16_t errorRemaining;    /**< 通道故障停稳、清除描述符之前保存的 CITER。 */
};

static hal_dma_t s_channels[DMA_CHANNEL_COUNT];

/** @brief 关闭本路 ERQ、EEI 和请求路由。保留 DONE 及在途搬运的描述符。 */
static void Block(const Dma_Registers *hw)
{
    *hw->csr = 0U;
    *hw->route = 0U;
    S32_Barrier();
}

/** @brief 只在 ACTIVE 已清零时复位通道，禁止在全局临界区内轮询硬件。 */
static void Clear(const Dma_Registers *hw)
{
    *hw->control = 0U;
    *hw->interrupt = TCD_0_CH0_INT_INT_MASK;
    *hw->es = TCD_0_CH0_ES_ERR_MASK;
    *hw->csr = TCD_0_CH0_CSR_DONE_MASK;
    S32_Barrier();
}

static bool Quiesce(const Dma_Registers *hw)
{
    Block(hw);
    if ((*hw->csr & TCD_0_CH0_CSR_ACTIVE_MASK) != 0U)
    {
        return false;
    }
    Clear(hw);
    return true;
}

/** @brief 先保存错误快照，再清除通道的写一清零标志。 */
static uint32_t DecodeErrors(uint32_t es)
{
    uint32_t errors = 0U;
    if ((es & (TCD_0_CH0_ES_SBE_MASK | TCD_0_CH0_ES_SAE_MASK | TCD_0_CH0_ES_SOE_MASK)) != 0U)
    {
        errors |= HAL_DMA_ERR_READ;
    }
    if ((es & (TCD_0_CH0_ES_DBE_MASK | TCD_0_CH0_ES_DAE_MASK | TCD_0_CH0_ES_DOE_MASK)) != 0U)
    {
        errors |= HAL_DMA_ERR_WRITE;
    }
    if ((errors == 0U) || ((es & (TCD_0_CH0_ES_NCE_MASK | TCD_0_CH0_ES_SGE_MASK)) != 0U))
    {
        errors |= HAL_DMA_ERR_TRANSFER;
    }
    return errors;
}

/** @brief 普通模式必须同时见到 DONE 和空闲的总线访问状态，CH_INT 本身不足以判定完成。 */
static bool Done(uint32_t csr)
{
    return (csr & (TCD_0_CH0_CSR_ACTIVE_MASK | TCD_0_CH0_CSR_DONE_MASK)) == TCD_0_CH0_CSR_DONE_MASK;
}

/** @brief 撤销请求后再检查最后一次访问。错误可能发生在首次读取 ES 之后。 */
static bool Finish(hal_dma_t *dma, uint32_t es)
{
    const Dma_Registers *hw = dma->hw;
    Block(hw);
    const bool active = (*hw->csr & TCD_0_CH0_CSR_ACTIVE_MASK) != 0U;
    es |= *hw->es;
    if ((es & TCD_0_CH0_ES_ERR_MASK) != 0U)
    {
        dma->status.errors |= DecodeErrors(es);
    }
    if (active)
    {
        if (dma->status.errors != 0U)
        {
            /* 避免重复中断饿死执行停收的任务。此时不能清描述符和归还缓冲区。 */
            dma->blocked = true;
            *hw->interrupt = TCD_0_CH0_INT_INT_MASK;
            *hw->es = TCD_0_CH0_ES_ERR_MASK;
            S32_Barrier();
        }
        return false;
    }
    dma->errorRemaining = (uint16_t)(*hw->citer & DMA_COUNT_MAX);
    Clear(hw);
    dma->status.state = (dma->status.errors != 0U) ? HAL_DMA_STATE_ERROR : HAL_DMA_STATE_COMPLETE;
    return true;
}

/** @brief 托管发送的任务复核与错误收尾。调用方已持有移植层锁，不派发 DMA 回调。 */
hal_dma_status_t S32_DmaTxResult(hal_dma_t *dma, size_t *remaining)
{
    if (dma->status.state == HAL_DMA_STATE_RUNNING)
    {
        const uint32_t csr = *dma->hw->csr;
        const uint32_t es = *dma->hw->es;
        if ((dma->status.errors != 0U) || ((es & TCD_0_CH0_ES_ERR_MASK) != 0U) ||
            Done(csr))
        {
            (void)Finish(dma, es);
        }
    }
    if (dma->status.state == HAL_DMA_STATE_ERROR)
    {
        *remaining = dma->errorRemaining;
    }
    return dma->status;
}

/** @brief 未注册回调时不启用传输中断，查询或下次操作时同步终态。 */
static void Poll(hal_dma_t *dma)
{
    if ((dma->callback == NULL) && (dma->status.state == HAL_DMA_STATE_RUNNING) &&
        (!dma->blocked || (dma->status.errors != 0U)))
    {
        const uint32_t es = *dma->hw->es;
        if ((dma->status.errors != 0U) || ((es & TCD_0_CH0_ES_ERR_MASK) != 0U) ||
            ((dma->config.mode == HAL_DMA_MODE_NORMAL) && Done(*dma->hw->csr)))
        {
            (void)Finish(dma, es);
        }
    }
}

/** @brief 调用时已持锁。校验句柄归属，供只读查询和控制接口共用。 */
static hal_dma_t *Find(const hal_dma_t *handle)
{
    for (size_t i = 0; i < DMA_CHANNEL_COUNT; ++i)
    {
        if ((handle == &s_channels[i]) && (s_channels[i].hw != NULL))
        {
            return &s_channels[i];
        }
    }
    return NULL;
}

static hal_dma_t *Lookup(const hal_dma_t *handle)
{
    hal_dma_t *dma = Find(handle);
    if (dma != NULL)
    {
        Poll(dma);
    }
    return dma;
}

static bool Busy(const hal_dma_t *dma)
{
    return dma->inCallback || (dma->status.state == HAL_DMA_STATE_RUNNING);
}

static bool Configured(const hal_dma_t *dma)
{
    return (dma->hw != NULL) && (dma->status.state != HAL_DMA_STATE_IDLE);
}

hal_status_t hal_dma_get_capabilities(uint16_t channel, hal_dma_capabilities_t *caps)
{
    if ((channel >= DMA_CHANNEL_COUNT) || (caps == NULL))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    *caps = (hal_dma_capabilities_t){
        .memory_to_memory = false, .memory_to_peripheral = true, .peripheral_to_memory = true,
        .circular = true, .half_event = true, .remaining = true,
        .width_8 = true, .width_16 = true, .width_32 = true, .max_count = DMA_COUNT_MAX
    };
    return HAL_STATUS_OK;
}

hal_status_t hal_dma_init(uint16_t channel, hal_dma_t **handle)
{
    if ((channel >= DMA_CHANNEL_COUNT) || (handle == NULL))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    const Dma_Registers *hw = &s_hw[channel];
    hal_dma_t *dma = &s_channels[channel];
    hal_status_t result = HAL_STATUS_OK;
    const uint32_t key = S32_Lock();
    if (dma->hw != NULL)
    {
        result = HAL_STATUS_BUSY;
    }
    else if (!S32_DmaReady(hw->physical) ||
             ((IP_EDMA_0->CSR & (DMA_CSR_HAE_MASK | DMA_CSR_HALT_MASK)) != 0U))
    {
        result = HAL_STATUS_NOT_READY;
    }
    else if (((*hw->csr & (TCD_0_CH0_CSR_ACTIVE_MASK | TCD_0_CH0_CSR_ERQ_MASK)) != 0U) ||
             !Quiesce(hw))
    {
        result = HAL_STATUS_BUSY;
    }
    else
    {
        *dma = (hal_dma_t){ .hw = hw, .status = { .state = HAL_DMA_STATE_IDLE } };
        *handle = dma;
    }
    S32_Unlock(key);
    return result;
}

hal_status_t hal_dma_deinit(hal_dma_t *handle)
{
    const uint32_t key = S32_Lock();
    hal_dma_t *dma = Lookup(handle);
    hal_status_t result = HAL_STATUS_INVALID_PARAM;
    if (dma != NULL)
    {
        result = HAL_STATUS_BUSY;
        if (!Busy(dma) && Quiesce(dma->hw))
        {
            if (Configured(dma) && !Configured(&s_channels[dma->hw->peer]))
            {
                S32_DisableIrq(dma->hw->irq);
            }
            *dma = (hal_dma_t){0};
            result = HAL_STATUS_OK;
        }
    }
    S32_Unlock(key);
    return result;
}

/** @brief 请求编码为 (DMAMUX 实例号 << 8) | SOURCE。0 为关闭请求。 */
static hal_status_t CheckConfig(const Dma_Registers *hw, const hal_dma_config_t *config)
{
    if (config->direction == HAL_DMA_MEMORY_TO_MEMORY)
    {
        return HAL_STATUS_NOT_SUPPORTED;
    }
    const uint32_t request = config->peripheral.request;
    const uint32_t source = request & 0xFFU;
    const uint32_t width = (uint32_t)config->width;
    if (((config->direction != HAL_DMA_MEMORY_TO_PERIPHERAL) &&
         (config->direction != HAL_DMA_PERIPHERAL_TO_MEMORY)) ||
        ((config->mode != HAL_DMA_MODE_NORMAL) && (config->mode != HAL_DMA_MODE_CIRCULAR)) ||
        ((width != 1U) && (width != 2U) && (width != 4U)) ||
        (config->peripheral.address == 0U) || ((config->peripheral.address & (width - 1U)) != 0U) ||
        (source == 0U) || (source > DMAMUX_CHCFG_SOURCE_MASK) ||
        !S32_ValidPriority(config->irq_priority))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    if ((request >> 8U) != hw->mux)
    {
        return HAL_STATUS_NOT_SUPPORTED;
    }
    /* 0 号 MUX 的 UART 请求为 37～40，1 号为 38～41，顺序均为 TX、RX、TX、RX。 */
    const uint32_t first = 37U + hw->mux;
    if ((source >= first) && (source < first + 4U))
    {
        const bool isRx = ((source - first) & 1U) != 0U;
        if (isRx != (config->direction == HAL_DMA_PERIPHERAL_TO_MEMORY))
        {
            return HAL_STATUS_INVALID_PARAM;
        }
    }
    return HAL_STATUS_OK;
}

hal_status_t hal_dma_config_channel(hal_dma_t *handle, const hal_dma_config_t *config)
{
    const uint32_t key = S32_Lock();
    hal_dma_t *dma = Lookup(handle);
    hal_status_t result = HAL_STATUS_INVALID_PARAM;
    if ((dma != NULL) && (config != NULL))
    {
        const hal_dma_t *peer = &s_channels[dma->hw->peer];
        result = Busy(dma) ? HAL_STATUS_BUSY : CheckConfig(dma->hw, config);
        if (result == HAL_STATUS_OK)
        {
            /* 同一向量只能有一个优先级，重开会误清邻居的待处理中断。 */
            if (Configured(peer) && (peer->config.irq_priority != config->irq_priority))
            {
                result = HAL_STATUS_BUSY;
            }
            else
            {
                if (!Configured(peer))
                {
                    S32_EnableIrq(dma->hw->irq, config->irq_priority);
                }
                dma->config = *config;
                dma->status = (hal_dma_status_t){ .state = HAL_DMA_STATE_READY };
            }
        }
    }
    S32_Unlock(key);
    return result;
}

/** @brief 仅内存端递增。循环模式在主循环结束时将内存端地址回退一轮。 */
static hal_status_t Arm(hal_dma_t *dma, const hal_dma_transfer_t *transfer)
{
    const Dma_Registers *hw = dma->hw;
    const hal_dma_config_t *config = &dma->config;
    const bool rx = config->direction == HAL_DMA_PERIPHERAL_TO_MEMORY;
    const bool circular = config->mode == HAL_DMA_MODE_CIRCULAR;
    const uint32_t width = (uint32_t)config->width;
    const uint32_t count = transfer->count;
    const uintptr_t memory = rx ? (uintptr_t)transfer->dst : (uintptr_t)transfer->src;
    if ((memory == 0U) || ((memory & (width - 1U)) != 0U) ||
        (rx ? (transfer->src != NULL) : (transfer->dst != NULL)) ||
        (count == 0U) || (count > DMA_COUNT_MAX) ||
        (config->notify_half && ((count & 1U) != 0U)) ||
        ((count * width - 1U) > (UINTPTR_MAX - memory)))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    if ((IP_EDMA_0->CSR & (DMA_CSR_HAE_MASK | DMA_CSR_HALT_MASK)) != 0U)
    {
        return HAL_STATUS_NOT_READY;
    }

    const uint32_t size = (width == 1U) ? 0U : ((width == 2U) ? 1U : 2U);
    const uint32_t rewind = circular ? (0U - count * width) : 0U;
    uint16_t control = circular ? 0U : TCD_0_TCD0_CSR_DREQ_MASK;
    uint32_t channel = TCD_0_CH0_CSR_ERQ_MASK;
    if (dma->callback != NULL)
    {
        control |= TCD_0_TCD0_CSR_INTMAJOR_MASK;
        if (config->notify_half)
        {
            control |= TCD_0_TCD0_CSR_INTHALF_MASK;
        }
        channel |= TCD_0_CH0_CSR_EEI_MASK;
    }

    *hw->saddr = rx ? config->peripheral.address : memory;
    *hw->daddr = rx ? memory : config->peripheral.address;
    *hw->soff = rx ? 0U : (uint16_t)width;
    *hw->doff = rx ? (uint16_t)width : 0U;
    *hw->attr = (uint16_t)(TCD_0_TCD0_ATTR_SSIZE(size) | TCD_0_TCD0_ATTR_DSIZE(size));
    *hw->nbytes = width;
    *hw->slast = rx ? 0U : rewind;
    *hw->dlast = rx ? rewind : 0U;
    *hw->citer = (uint16_t)count;
    *hw->biter = (uint16_t)count;
    *hw->control = control;
    dma->blocked = false;
    dma->status = (hal_dma_status_t){ .state = HAL_DMA_STATE_RUNNING };
    S32_Barrier();
    *hw->route = (uint8_t)(DMAMUX_CHCFG_ENBL_MASK | DMAMUX_CHCFG_SOURCE(config->peripheral.request));
    *hw->csr = channel;
    S32_Barrier();
    return HAL_STATUS_OK;
}

hal_status_t hal_dma_start(hal_dma_t *handle, const hal_dma_transfer_t *transfer)
{
    const uint32_t key = S32_Lock();
    hal_dma_t *dma = Lookup(handle);
    hal_status_t result = HAL_STATUS_INVALID_PARAM;
    if ((dma != NULL) && (transfer != NULL))
    {
        if (Busy(dma))
        {
            result = HAL_STATUS_BUSY;
        }
        else if ((dma->status.state != HAL_DMA_STATE_READY) && (dma->status.state != HAL_DMA_STATE_COMPLETE))
        {
            result = HAL_STATUS_NOT_READY;
        }
        else
        {
            result = Arm(dma, transfer);
        }
    }
    S32_Unlock(key);
    return result;
}

hal_status_t hal_dma_block_requests(hal_dma_t *handle)
{
    const uint32_t key = S32_Lock();
    hal_dma_t *dma = Find(handle);
    hal_status_t result = HAL_STATUS_INVALID_PARAM;
    if (dma != NULL)
    {
        result = HAL_STATUS_NOT_READY;
        if (dma->status.state == HAL_DMA_STATE_RUNNING)
        {
            dma->blocked = true;
            Block(dma->hw);
            result = HAL_STATUS_OK;
        }
    }
    S32_Unlock(key);
    return result;
}

hal_status_t hal_dma_stop(hal_dma_t *handle)
{
    const uint32_t key = S32_Lock();
    hal_dma_t *dma = Lookup(handle);
    hal_status_t result = HAL_STATUS_INVALID_PARAM;
    if (dma != NULL)
    {
        result = HAL_STATUS_NOT_READY;
        if (dma->inCallback)
        {
            result = HAL_STATUS_BUSY;
        }
        else if (dma->status.state == HAL_DMA_STATE_RUNNING)
        {
            result = HAL_STATUS_BUSY;
            dma->blocked = true;
            if (Quiesce(dma->hw))
            {
                dma->status.state = HAL_DMA_STATE_READY;
                result = HAL_STATUS_OK;
            }
        }
    }
    S32_Unlock(key);
    return result;
}

hal_status_t hal_dma_get_status(const hal_dma_t *handle, hal_dma_status_t *status)
{
    const uint32_t key = S32_Lock();
    const hal_dma_t *dma = Lookup(handle);
    hal_status_t result = HAL_STATUS_INVALID_PARAM;
    if ((dma != NULL) && (status != NULL))
    {
        *status = dma->status;
        result = HAL_STATUS_OK;
    }
    S32_Unlock(key);
    return result;
}

hal_status_t hal_dma_get_remaining(const hal_dma_t *handle, size_t *remaining)
{
    const uint32_t key = S32_Lock();
    const hal_dma_t *dma = Lookup(handle);
    hal_status_t result = HAL_STATUS_INVALID_PARAM;
    if ((dma != NULL) && (remaining != NULL))
    {
        result = HAL_STATUS_NOT_READY;
        if (dma->status.state == HAL_DMA_STATE_RUNNING)
        {
            const uint16_t count = *dma->hw->citer;
            const bool done = (dma->config.mode == HAL_DMA_MODE_NORMAL) && Done(*dma->hw->csr);
            S32_Barrier();
            *remaining = done ? 0U : (count & DMA_COUNT_MAX);
            result = HAL_STATUS_OK;
        }
        else if (dma->status.state == HAL_DMA_STATE_COMPLETE)
        {
            *remaining = 0U;
            result = HAL_STATUS_OK;
        }
    }
    S32_Unlock(key);
    return result;
}

hal_status_t hal_dma_get_stable_remaining(const hal_dma_t *handle, size_t *remaining)
{
    const uint32_t key = S32_Lock();
    const hal_dma_t *dma = Find(handle);
    hal_status_t result = HAL_STATUS_INVALID_PARAM;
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
            /* 取样前后都要检查 ACTIVE，不能把正在写入的尾字节当作已完成。 */
            const Dma_Registers *hw = dma->hw;
            const uint32_t first = *hw->csr;
            const uint16_t before = *hw->citer & DMA_COUNT_MAX;
            S32_Barrier();
            const uint16_t after = *hw->citer & DMA_COUNT_MAX;
            const uint32_t last = *hw->csr;
            if ((dma->status.errors != 0U) || ((*hw->es & TCD_0_CH0_ES_ERR_MASK) != 0U))
            {
                result = HAL_STATUS_ERROR;
            }
            else if ((((first | last) & TCD_0_CH0_CSR_ACTIVE_MASK) != 0U) ||
                     (((first ^ last) & TCD_0_CH0_CSR_DONE_MASK) != 0U) || (before != after))
            {
                result = HAL_STATUS_BUSY;
            }
            else
            {
                const bool done = (dma->config.mode == HAL_DMA_MODE_NORMAL) &&
                                  ((last & TCD_0_CH0_CSR_DONE_MASK) != 0U);
                S32_Barrier();
                *remaining = done ? 0U : after;
                result = HAL_STATUS_OK;
            }
        }
    }
    S32_Unlock(key);
    return result;
}

static hal_status_t SetCallback(hal_dma_t *handle, hal_dma_callback_t callback, void *userData)
{
    const uint32_t key = S32_Lock();
    hal_dma_t *dma = Lookup(handle);
    hal_status_t result = HAL_STATUS_INVALID_PARAM;
    if (dma != NULL)
    {
        result = HAL_STATUS_BUSY;
        if (!Busy(dma))
        {
            dma->callback = callback;
            dma->context = userData;
            result = HAL_STATUS_OK;
        }
    }
    S32_Unlock(key);
    return result;
}

hal_status_t hal_dma_register_callback(hal_dma_t *handle, hal_dma_callback_t callback, void *user_data)
{
    return (callback == NULL) ? HAL_STATUS_INVALID_PARAM : SetCallback(handle, callback, user_data);
}

hal_status_t hal_dma_unregister_callback(hal_dma_t *handle)
{
    return SetCallback(handle, NULL, NULL);
}

/** @brief 每对通道共用一个向量。独立检查错误和中断，错误优先且只派发一个事件。 */
static void Service(uint8_t logical)
{
    hal_dma_t *dma = &s_channels[logical];
    const uint32_t key = S32_Lock();
    const Dma_Registers *hw = dma->hw;
    if ((hw == NULL) || (dma->status.state != HAL_DMA_STATE_RUNNING) || (dma->callback == NULL))
    {
        S32_Unlock(key);
        return;
    }

    if (dma->blocked)
    {
        /* 请求被阻断时，最后一个在途元素仍可能置位本路中断。 */
        *hw->interrupt = TCD_0_CH0_INT_INT_MASK;
        S32_Barrier();
        S32_Unlock(key);
        return;
    }

    const bool interrupt = (*hw->interrupt & TCD_0_CH0_INT_INT_MASK) != 0U;
    const uint32_t remaining = *hw->citer & DMA_COUNT_MAX;
    if (interrupt)
    {
        *hw->interrupt = TCD_0_CH0_INT_INT_MASK;
        S32_Barrier();
    }

    /* 先清本路 INT，再确认 DONE 和错误，避免清掉取样期间发生的真正完成。 */
    const uint32_t csr = *hw->csr;
    const uint32_t es = *hw->es;
    const bool error = (es & TCD_0_CH0_ES_ERR_MASK) != 0U;
    const bool normal = dma->config.mode == HAL_DMA_MODE_NORMAL;
    const bool done = normal && Done(csr);
    const bool half = dma->config.notify_half && (remaining != 0U) &&
                      (remaining <= ((uint32_t)*hw->biter / 2U));
    hal_dma_event_t event;
    if (error || done)
    {
        if (!Finish(dma, es))
        {
            if (dma->status.errors == 0U)
            {
                S32_Unlock(key);
                return;
            }
            event = HAL_DMA_EVENT_ERROR_PENDING;
        }
        else
        {
            event = (dma->status.errors != 0U) ? HAL_DMA_EVENT_ERROR : HAL_DMA_EVENT_COMPLETE;
        }
    }
    else if (interrupt && (!normal || half))
    {
        event = half ? HAL_DMA_EVENT_HALF : HAL_DMA_EVENT_COMPLETE;
    }
    else
    {
        /* 普通模式的 CH_INT 可能是迟到的旧事件，不能据此提前归还新缓冲区。 */
        S32_Unlock(key);
        return;
    }
    const hal_dma_callback_t callback = dma->callback;
    void *context = dma->context;
    const uint32_t errors = dma->status.errors;
    dma->inCallback = true;
    S32_Unlock(key);
    callback(dma, event, errors, context);
    const uint32_t exitKey = S32_Lock();
    dma->inCallback = false;
    S32_Unlock(exitKey);
}

void S32_Dma0_Ch0_Ch1_Irq(void)
{
    Service(2U);
    Service(0U);
}

void S32_Dma0_Ch2_Ch3_Irq(void)
{
    Service(3U);
    Service(1U);
}

void S32_Dma0_Ch16_Ch17_Irq(void)
{
    Service(6U);
    Service(4U);
}

void S32_Dma0_Ch18_Ch19_Irq(void)
{
    Service(7U);
    Service(5U);
}

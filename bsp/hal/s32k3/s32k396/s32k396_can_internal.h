/**
 * @file s32k396_can_internal.h
 * @brief M7_0 上 FlexCAN 的私有对象、消息 RAM 布局及中断协作接口。
 */
#ifndef S32K396_CAN_INTERNAL_H
#define S32K396_CAN_INTERNAL_H

#include "s32k396_internal.h"
#include "s32k396_can_fifo.h"
#include "s32k396_can_frame.h"
#include "s32k396_can_platform.h"

/* 所有端点均落在第一段 512 B 消息 RAM 内。FD 每个 MB 占 72 B，不能跨段。 */
#define CAN_TX_COUNT     4U
#define CAN_RX_COUNT     3U
#define CAN_MB_COUNT     (CAN_TX_COUNT + CAN_RX_COUNT)
#define CAN_FIFO_SLOT    CAN_MB_COUNT
#define CAN_BUS_SLOT     (CAN_MB_COUNT + 1U)
#define CAN_RULES        16U
#define CAN_ROUTES       (CAN_RULES + 2U)
#define CAN_ESR_OFF      FLEXCAN_ESR1_FLTCONF(2U)
#define CAN_ESR_IRQS     (FLEXCAN_ESR1_ERRINT_MASK | FLEXCAN_ESR1_ERRINT_FAST_MASK | \
                          FLEXCAN_ESR1_BOFFINT_MASK | FLEXCAN_ESR1_BOFFDONEINT_MASK)
#define CAN_ERROR_BITS   ((uint32_t)HAL_CAN_ERR_DMA * 2U - 1U)

typedef enum
{
    CAN_FREE, CAN_CONFIGURING, CAN_STOPPED, CAN_STARTING, CAN_RUNNING, CAN_STOPPING,
    CAN_RESETTING, CAN_RESET_WAIT, CAN_RESET_FREEZE
} CanPhase;

/** @brief tag 非零表示在途。中断先移除绑定，再把缓冲区交还给回调。 */
typedef struct
{
    uint32_t tag;
    hal_can_frame_t *output;
    uint32_t enabled;
    uint32_t latched;
    uint8_t capacity;
    bool notified;
    bool aborting;
} CanSlot;

struct hal_can
{
    FLEXCAN_Type *base;
    uint16_t instance;
    volatile CanPhase phase;
    hal_can_config_t config;
    hal_can_callback_t callback;
    void *context;
    bool dispatching;
    bool bus_off;
    bool recovering;
    bool overflow_sampled; /**< ERFOVF 已计入软件快照，原硬件中断仍待派发。 */
    uint32_t errors;
    uint32_t diagnostic;
    CanSlot slots[CAN_BUS_SLOT + 1U];
    hal_can_fifo_config_t fifo_config;
    uint16_t watermark;
    S32CanFifo fifo;
    /* 最后两个位置分别保存标准、扩展 ID 的未命中路由。CONTROLLER 表示禁用。 */
    hal_can_filter_t routes[CAN_ROUTES];
};

/** @brief 句柄必须是本端口已注册实例，不解引用任意外部地址。 */
bool S32_CanValid(const hal_can_t *can);

/** @brief 把 HAL 端点转换为内部槽号。未分配、无效或不支持时不写 slot。 */
hal_status_t S32_CanSlot(const hal_can_t *can, hal_can_endpoint_t endpoint, uint32_t *slot);

/** @brief 读取 ESR1 时同步保留读清的诊断信息。调用方持锁。 */
uint32_t S32_CanSample(hal_can_t *can);

/** @brief 记录已观察到的 ERF 溢出。通知已开启时由 ISR 独占 W1C。 */
void S32_CanCaptureOverflow(hal_can_t *can);

/** @brief 根据所有在途请求和可选通知重算中断掩码。调用方持锁。 */
void S32_CanMasks(hal_can_t *can);

/** @brief 在移植层锁内取走一帧，供立即读取与异步完成共用。 */
hal_status_t S32_CanTake(hal_can_t *can, uint32_t slot, hal_can_frame_t *frame);

/** @brief 两个同优先级中断入口共用的单次派发。 */
void S32_CanInterrupt(hal_can_t *can);

/** @brief 冻结态下根据已验证的配置重建全部接收路由，清理上轮残帧。 */
hal_status_t S32_CanApplyRoutes(hal_can_t *can);

static inline bool CanHasFifo(const hal_can_t *can)
{
    return can->instance < 3U;
}

static inline volatile uint32_t *CanMb(const hal_can_t *can, uint32_t index)
{
    const uint32_t stride = (can->config.protocol == HAL_CAN_CLASSIC) ? 16U : 72U;
    return (volatile uint32_t *)((uintptr_t)can->base + 0x80U + index * stride);
}

static inline bool CanModeValid(hal_can_mode_t mode)
{
    return (mode == HAL_CAN_MODE_NORMAL) || (mode == HAL_CAN_MODE_LISTEN_ONLY) ||
           (mode == HAL_CAN_MODE_LOOPBACK);
}

static inline bool CanExpired(uint32_t start, uint32_t timeout)
{
    return (timeout == 0U) || ((S32_NowUs() - start) >= timeout);
}

static inline hal_status_t CanTimeout(uint32_t timeout)
{
    return (timeout == 0U) ? HAL_STATUS_WOULD_BLOCK : HAL_STATUS_TIMEOUT;
}

static inline bool CanOnline(hal_can_t *can)
{
    return (can->phase == CAN_RUNNING) && !can->bus_off && !can->recovering &&
           ((S32_CanSample(can) & (CAN_ESR_OFF | FLEXCAN_ESR1_BOFFINT_MASK)) == 0U);
}

#endif /* S32K396_CAN_INTERNAL_H */

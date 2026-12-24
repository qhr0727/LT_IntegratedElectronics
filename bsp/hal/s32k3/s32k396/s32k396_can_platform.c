/**
 * @file s32k396_can_platform.c
 * @brief 校验 176 LQFP 信号路由，管理引脚、向量及 FlexCAN 增强位时序。
 * @note 启动代码提供 FLEXCANA、FLEXCANB 的模块时钟，不在此处切换时钟源。
 */
#include "s32k396_can_platform.h"
#include "s32k396_internal.h"
#include "S32K39_FLEXCAN.h"
#include "S32K39_MC_ME.h"
#include "S32K39_SIUL2.h"

#ifndef S32K396_FLEXCAN_HZ
#define S32K396_FLEXCAN_HZ 80000000U
#endif

#define CAN_PAD_MUX (SIUL2_MSCR_SSS_0_MASK | SIUL2_MSCR_SSS_1_MASK | \
                     SIUL2_MSCR_SSS_2_MASK | SIUL2_MSCR_SSS_3_MASK)
#define CAN_PAD_ROUTE (CAN_PAD_MUX | SIUL2_MSCR_IBE_MASK | SIUL2_MSCR_OBE_MASK | SIUL2_MSCR_INV_MASK)

typedef struct
{
    uint8_t pad; /**< SIUL2 MSCR 下标，等于 port × 32 + pin。 */
    uint8_t alt; /**< TX 对应 MSCR.SSS，RX 对应 IMCR.SSS。 */
} CanPin;

typedef struct
{
    CanPin tx[4];
    CanPin rx[5];
} CanRoute;

/* 来自 S32K396_176LQFP/signal_configuration.xml。每条输入的 IMCR 下标与实例号相同。
 * 同一实例的 TX、RX 独立选择，未列出的槽位 alt 为 0。 */
static const CanRoute s_routes[FLEXCAN_INSTANCE_COUNT] = {
    [0] = {
        .tx = { {7, 4}, {33, 5}, {67, 3}, {85, 8} },
        .rx = { {6, 2}, {28, 4}, {32, 3}, {66, 1}, {87, 6} }
    },
    [1] = {
        .tx = { {54, 1}, {72, 3}, {88, 8} },
        .rx = { {22, 3}, {55, 4}, {73, 1}, {89, 6} }
    },
    [2] = {
        .tx = { {79, 1}, {81, 3} },
        .rx = { {78, 2}, {80, 1} }
    },
    [3] = {
        .tx = { {64, 1}, {92, 1}, {137, 4} },
        .rx = { {65, 2}, {93, 3}, {111, 1} }
    },
    [4] = {
        .tx = { {35, 5}, {94, 1}, {110, 8} },
        .rx = { {61, 6}, {95, 3} }
    },
    [5] = {
        .tx = { {74, 3}, {91, 1}, {140, 2} },
        .rx = { {75, 2}, {90, 5}, {113, 1} }
    }
};

typedef struct
{
    uint8_t txPad;
    uint8_t rxPad;
    uint32_t oldTx;
    uint32_t oldRx;
    uint32_t oldInput;
    bool attached;
} CanPads;

static CanPads s_pads[FLEXCAN_INSTANCE_COUNT];
static FLEXCAN_Type *const s_bases[FLEXCAN_INSTANCE_COUNT] = IP_FLEXCAN_BASE_PTRS;

/** @brief 分别比较端口和引脚，避免无效的引脚编号折算到相邻端口。 */
static const CanPin *Match(const CanPin *pins, size_t count, hal_pin_t pin)
{
    for (size_t i = 0U; i < count; ++i)
    {
        if ((pins[i].alt != 0U) && (pin.port == pins[i].pad / 32U) && (pin.pin == pins[i].pad % 32U))
        {
            return &pins[i];
        }
    }
    return NULL;
}

static bool SharesUart0(const CanPin *tx, const CanPin *rx)
{
    return (tx->pad == 33U) || (rx->pad == 32U);
}

static bool Resolve(uint16_t instance, const hal_can_config_t *config,
                    const CanPin **tx, const CanPin **rx)
{
    const CanRoute *route = &s_routes[instance];
    *tx = Match(route->tx, sizeof(route->tx) / sizeof(route->tx[0]), config->tx_pin);
    *rx = Match(route->rx, sizeof(route->rx) / sizeof(route->rx[0]), config->rx_pin);
    return (*tx != NULL) && (*rx != NULL);
}

hal_status_t S32_CanReady(uint16_t instance, const hal_can_config_t *config)
{
    if ((instance >= FLEXCAN_INSTANCE_COUNT) || (config == NULL) || !S32_ValidPriority(config->irq_priority))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    const CanPin *tx;
    const CanPin *rx;
    if (!Resolve(instance, config, &tx, &rx))
    {
        return HAL_STATUS_NOT_SUPPORTED;
    }
    if (s_pads[instance].attached)
    {
        return HAL_STATUS_BUSY;
    }
    if (((IP_MC_ME->PRTN1_COFB1_STAT & MC_ME_PRTN1_COFB1_STAT_BLOCK42_MASK) == 0U) ||
        ((IP_MC_ME->PRTN1_COFB2_STAT & (MC_ME_PRTN1_COFB2_STAT_BLOCK65_MASK << instance)) == 0U) ||
        !S32_CanIrqsReady(instance, SharesUart0(tx, rx)))
    {
        return HAL_STATUS_NOT_READY;
    }
    /* 接受启动代码预置的相同路由，禁止抢占已启用的其他输出。 */
    const uint32_t oldTx = IP_SIUL2->MSCR[tx->pad];
    if ((((oldTx & SIUL2_MSCR_OBE_MASK) != 0U) && ((oldTx & CAN_PAD_MUX) != tx->alt)) ||
        ((IP_SIUL2->MSCR[rx->pad] & SIUL2_MSCR_OBE_MASK) != 0U))
    {
        return HAL_STATUS_BUSY;
    }
    return HAL_STATUS_OK;
}

void S32_CanAttach(uint16_t instance, const hal_can_config_t *config, void (*handler)(void))
{
    const CanPin *tx;
    const CanPin *rx;
    if (!Resolve(instance, config, &tx, &rx))
    {
        return;
    }
    CanPads *pads = &s_pads[instance];
    *pads = (CanPads){
        .txPad = tx->pad, .rxPad = rx->pad,
        .oldTx = IP_SIUL2->MSCR[tx->pad], .oldRx = IP_SIUL2->MSCR[rx->pad],
        .oldInput = IP_SIUL2->IMCR[instance], .attached = true
    };

    /* 保留焊盘特有的上拉、驱动能力和压摆率，仅切换信号方向和复用。 */
    IP_SIUL2->MSCR[rx->pad] = (pads->oldRx & ~CAN_PAD_ROUTE) | SIUL2_MSCR_IBE_MASK;
    IP_SIUL2->IMCR[instance] = (pads->oldInput & ~SIUL2_IMCR_SSS_MASK) | SIUL2_IMCR_SSS(rx->alt);
    IP_SIUL2->MSCR[tx->pad] = (pads->oldTx & ~CAN_PAD_ROUTE) | SIUL2_MSCR_OBE_MASK | tx->alt;
    S32_CanEnableIrqs(instance, config->irq_priority, handler, SharesUart0(tx, rx));
}

void S32_CanDetach(uint16_t instance)
{
    CanPads *pads = &s_pads[instance];
    if (pads->attached)
    {
        S32_CanDisableIrqs(instance);
        IP_SIUL2->MSCR[pads->txPad] = pads->oldTx;
        IP_SIUL2->IMCR[instance] = pads->oldInput;
        IP_SIUL2->MSCR[pads->rxPad] = pads->oldRx;
        pads->attached = false;
        S32_Barrier();
    }
}

typedef struct
{
    uint32_t divider;
    uint32_t seg1;
    uint32_t seg2;
} CanPhase;

/**
 * @brief 选择能精确整除的时间量子数，段长和分频值在写寄存器时才减 1。
 * @details 仲裁段优先选择 16 TQ、87.5% 采样点，与 Empty 的 1 Mbit/s 配置一致。
 *          数据段优先选择较小分频，采样点约 80%，以 40 TQ 为上限保证 DTSEG1 可表示。
 */
static bool Phase(uint32_t rate, bool data, CanPhase *phase)
{
    if ((S32K396_FLEXCAN_HZ % rate) != 0U)
    {
        return false;
    }
    const uint32_t clocks = S32K396_FLEXCAN_HZ / rate;
    uint32_t best = UINT32_MAX;
    for (uint32_t tq = 8U; tq <= 40U; ++tq)
    {
        if ((clocks % tq) != 0U)
        {
            continue;
        }
        const uint32_t divider = clocks / tq;
        const uint32_t distance = (tq > 16U) ? (tq - 16U) : (16U - tq);
        const uint32_t score = data ? (40U - tq) : distance;
        if ((divider == 0U) || (divider > 1024U) || (score >= best))
        {
            continue;
        }
        uint32_t seg2 = data ? ((tq + 2U) / 5U) : ((tq + 4U) / 8U);
        if (seg2 < 2U)
        {
            seg2 = 2U;
        }
        *phase = (CanPhase){ .divider = divider, .seg1 = tq - 1U - seg2, .seg2 = seg2 };
        best = score;
    }
    return best != UINT32_MAX;
}

hal_status_t S32_CanTiming(uint16_t instance, hal_can_protocol_t protocol,
                           uint32_t nominal, uint32_t data, bool apply)
{
    const bool brs = protocol == HAL_CAN_FD_BRS;
    if ((instance >= FLEXCAN_INSTANCE_COUNT) || ((uint32_t)protocol > HAL_CAN_FD_BRS) ||
        (nominal == 0U) || (brs != (data != 0U)))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    const bool fd = protocol != HAL_CAN_CLASSIC;
    CanPhase arbitration = {0};
    CanPhase payload = {0};
    if ((nominal > HAL_CAN_BITRATE_1M) || (data > HAL_CAN_BITRATE_8M) ||
        !Phase(nominal, false, &arbitration) || (fd && !Phase(brs ? data : nominal, true, &payload)))
    {
        return HAL_STATUS_NOT_SUPPORTED;
    }
    if (apply)
    {
        FLEXCAN_Type *base = s_bases[instance];
        if (((base->MCR & (FLEXCAN_MCR_FRZACK_MASK | FLEXCAN_MCR_MDIS_MASK)) != FLEXCAN_MCR_FRZACK_MASK) ||
            ((base->CTRL2 & FLEXCAN_CTRL2_BTE_MASK) == 0U))
        {
            return HAL_STATUS_NOT_READY;
        }
        /* 使用增强位时序，SJW 不超过第二时间段。仲裁段和数据段单独分频。 */
        base->CBT = fd ? FLEXCAN_CBT_BTF_MASK : 0U;
        base->EPRS = FLEXCAN_EPRS_ENPRESDIV(arbitration.divider - 1U) |
                     (fd ? FLEXCAN_EPRS_EDPRESDIV(payload.divider - 1U) : 0U);
        base->ENCBT = FLEXCAN_ENCBT_NTSEG1(arbitration.seg1 - 1U) |
                      FLEXCAN_ENCBT_NTSEG2(arbitration.seg2 - 1U) |
                      FLEXCAN_ENCBT_NRJW(arbitration.seg2 - 1U);
        base->EDCBT = fd ? (FLEXCAN_EDCBT_DTSEG1(payload.seg1 - 1U) |
                            FLEXCAN_EDCBT_DTSEG2(payload.seg2 - 1U) |
                            FLEXCAN_EDCBT_DRJW(payload.seg2 - 1U)) : 0U;

        /* 高速 BRS 使用实测环路延迟加数据采样点偏移，偏移量以模块时钟周期计。 */
        const uint32_t offset = payload.divider * (1U + payload.seg1);
        const bool tdc = brs && (data >= HAL_CAN_BITRATE_2M) &&
                         ((base->CTRL1 & FLEXCAN_CTRL1_LPB_MASK) == 0U);
        base->ETDC = tdc ? (FLEXCAN_ETDC_ETDCEN_MASK | FLEXCAN_ETDC_ETDCOFF(offset)) : 0U;
    }
    return HAL_STATUS_OK;
}

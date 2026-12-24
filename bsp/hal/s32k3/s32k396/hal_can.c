/**
 * @file hal_can.c
 * @brief S32K396 FlexCAN 实例管理、冻结态配置和控制器启停。
 * @note 启动工程提供时钟树、STM0 和 M7_0 RAM 向量表。所有硬件等待均在临界区外。
 */
#include "s32k396_can_internal.h"
#include <stddef.h>

#define CAN_INIT_US 10000U

static hal_can_t s_can[FLEXCAN_INSTANCE_COUNT];
static FLEXCAN_Type *const s_base[] = IP_FLEXCAN_BASE_PTRS;

static void Can0Irq(void) { S32_CanInterrupt(&s_can[0]); }
static void Can1Irq(void) { S32_CanInterrupt(&s_can[1]); }
static void Can2Irq(void) { S32_CanInterrupt(&s_can[2]); }
static void Can3Irq(void) { S32_CanInterrupt(&s_can[3]); }
static void Can4Irq(void) { S32_CanInterrupt(&s_can[4]); }
static void Can5Irq(void) { S32_CanInterrupt(&s_can[5]); }
static void (*const s_irq[])(void) = {Can0Irq, Can1Irq, Can2Irq, Can3Irq, Can4Irq, Can5Irq};

bool S32_CanValid(const hal_can_t *can)
{
    for (uint32_t i = 0U; i < FLEXCAN_INSTANCE_COUNT; ++i)
    {
        if (can == &s_can[i])
        {
            return (can->phase != CAN_FREE) && (can->phase != CAN_CONFIGURING);
        }
    }
    return false;
}

/** @brief 按同一个起点核算整个操作的等待时间，零预算只读一次。 */
static hal_status_t WaitMcr(const FLEXCAN_Type *base, uint32_t mask, uint32_t value,
                            uint32_t start, uint32_t timeout)
{
    do
    {
        if ((base->MCR & mask) == value) { return HAL_STATUS_OK; }
    } while (!CanExpired(start, timeout));
    return CanTimeout(timeout);
}

/* AN14301 表 14 指定的两段只在 WRMFRZ=1 时完整可写。区间上界均不含末地址。 */
_Static_assert(offsetof(FLEXCAN_Type, MECR) == 0xAE0U, "FlexCAN ECC register boundary");
_Static_assert(offsetof(FLEXCAN_Type, ERFSR) + sizeof(uint32_t) <= 0xC20U, "FlexCAN control boundary");
_Static_assert(offsetof(FLEXCAN_Type, ERFFEL) + FLEXCAN_ERFFEL_COUNT * sizeof(uint32_t) == 0x3200U,
               "FlexCAN enhanced filter boundary");

/** @brief 在写入报文或过滤规则前，以完整 32 位字初始化冻结控制器的 ECC RAM。 */
static hal_status_t InitRam(FLEXCAN_Type *base, uint16_t instance)
{
    const uint32_t frozen = FLEXCAN_MCR_FRZ_MASK | FLEXCAN_MCR_HALT_MASK | FLEXCAN_MCR_FRZACK_MASK;
    const uint32_t blocked = FLEXCAN_MCR_MDIS_MASK | FLEXCAN_MCR_LPMACK_MASK |
                             FLEXCAN_MCR_SOFTRST_MASK | FLEXCAN_MCR_RFEN_MASK;
    const bool enhanced = instance < 3U;
    if (((base->MCR & (frozen | blocked)) != frozen) ||
        (enhanced && ((base->ERFCR & FLEXCAN_ERFCR_ERFEN_MASK) != 0U)))
    {
        return HAL_STATUS_NOT_READY;
    }

    const uint32_t original = base->CTRL2;
    base->CTRL2 = original | FLEXCAN_CTRL2_WRMFRZ_MASK;
    if ((base->CTRL2 & FLEXCAN_CTRL2_WRMFRZ_MASK) == 0U)
    {
        base->CTRL2 = original;
        return HAL_STATUS_ERROR;
    }

    /* 全字写使硬件建立 ECC 校验位。跳过 0xAE0～0xC1F 的控制、错误和位时序寄存器。 */
    const uintptr_t address = (uintptr_t)base;
    for (uint32_t offset = 0x080U; offset < 0xAE0U; offset += 4U)
    {
        *(volatile uint32_t *)(address + offset) = 0U;
    }
    const uint32_t end = enhanced ? 0x3200U : 0x1000U;
    for (uint32_t offset = 0xC20U; offset < end; offset += 4U)
    {
        *(volatile uint32_t *)(address + offset) = 0U;
    }
    base->CTRL2 = original;
    return HAL_STATUS_OK;
}

/** @brief 清除消息存储、全局掩码及历史中断，保留实例所需的寄存器边界。 */
static hal_status_t ClearRam(hal_can_t *can)
{
    FLEXCAN_Type *base = can->base;
    if (CanHasFifo(can)) { S32_CanFifoClear(base); }
    const hal_status_t status = InitRam(base, can->instance);
    if (status != HAL_STATUS_OK) { return status; }
    base->CTRL2 |= FLEXCAN_CTRL2_WRMFRZ_MASK;
    base->RXMGMASK = UINT32_MAX;
    base->RXFGMASK = UINT32_MAX;
    base->RX14MASK = UINT32_MAX;
    base->RX15MASK = UINT32_MAX;
    base->CTRL2 &= ~FLEXCAN_CTRL2_WRMFRZ_MASK;
    base->IMASK1 = 0U;
    base->IMASK2 = 0U;
    base->IFLAG1 = UINT32_MAX;
    base->IFLAG2 = UINT32_MAX;
    if (CanHasFifo(can))
    {
        base->IMASK3 = 0U;
        base->IFLAG3 = UINT32_MAX;
    }
    base->ESR1 = CAN_ESR_IRQS | FLEXCAN_ESR1_RWRNINT_MASK | FLEXCAN_ESR1_TWRNINT_MASK;
    return HAL_STATUS_OK;
}

/** @brief 启用独立掩码、显式中止、远程帧入库及手动 Bus-Off 恢复。 */
static hal_status_t ProgramController(hal_can_t *can)
{
    FLEXCAN_Type *base = can->base;
    const hal_can_config_t *cfg = &can->config;
    const bool fd = cfg->protocol != HAL_CAN_CLASSIC;
    base->MCR = FLEXCAN_MCR_FRZ_MASK | FLEXCAN_MCR_HALT_MASK | FLEXCAN_MCR_IRMQ_MASK |
                FLEXCAN_MCR_AEN_MASK | FLEXCAN_MCR_MAXMB(CAN_MB_COUNT - 1U) |
                ((cfg->mode == HAL_CAN_MODE_LOOPBACK) ? 0U : FLEXCAN_MCR_SRXDIS_MASK) |
                (fd ? FLEXCAN_MCR_FDEN_MASK : 0U);
    base->CTRL1 = FLEXCAN_CTRL1_BOFFREC_MASK |
                  ((cfg->mode == HAL_CAN_MODE_LISTEN_ONLY) ? FLEXCAN_CTRL1_LOM_MASK : 0U) |
                  ((cfg->mode == HAL_CAN_MODE_LOOPBACK) ? FLEXCAN_CTRL1_LPB_MASK : 0U);
    base->CTRL2 = FLEXCAN_CTRL2_BTE_MASK | FLEXCAN_CTRL2_TASD(2U) |
                  FLEXCAN_CTRL2_EACEN_MASK | FLEXCAN_CTRL2_RRS_MASK |
                  (fd ? FLEXCAN_CTRL2_ISOCANFDEN_MASK : 0U);
    base->FDCTRL = (fd ? FLEXCAN_FDCTRL_MBDSR0(3U) : 0U) |
                   ((cfg->protocol == HAL_CAN_FD_BRS) ? FLEXCAN_FDCTRL_FDRATE_MASK : 0U);
    return S32_CanTiming(can->instance, cfg->protocol, cfg->nominal_bitrate, cfg->data_bitrate, true);
}

/** @brief 中途超时时保留当前阶段和请求绑定，下一次 reset 从该阶段继续。 */
static hal_status_t ResetController(hal_can_t *can, uint32_t start, uint32_t timeout)
{
    FLEXCAN_Type *base = can->base;
    hal_status_t status;
    if (can->phase == CAN_RESETTING)
    {
        base->MCR &= ~FLEXCAN_MCR_MDIS_MASK;
        status = WaitMcr(base, FLEXCAN_MCR_LPMACK_MASK, 0U, start, timeout);
        if (status != HAL_STATUS_OK) { return status; }
        base->MCR |= FLEXCAN_MCR_SOFTRST_MASK;
        can->phase = CAN_RESET_WAIT;
    }
    if (can->phase == CAN_RESET_WAIT)
    {
        status = WaitMcr(base, FLEXCAN_MCR_SOFTRST_MASK, 0U, start, timeout);
        if (status != HAL_STATUS_OK) { return status; }
        base->MCR |= FLEXCAN_MCR_FRZ_MASK | FLEXCAN_MCR_HALT_MASK;
        can->phase = CAN_RESET_FREEZE;
    }
    status = WaitMcr(base, FLEXCAN_MCR_FRZACK_MASK, FLEXCAN_MCR_FRZACK_MASK, start, timeout);
    if (status != HAL_STATUS_OK) { return status; }
    status = ClearRam(can);
    if (status != HAL_STATUS_OK) { return status; }
    status = ProgramController(can);
    if (status != HAL_STATUS_OK) { return status; }
    const uint32_t key = S32_Lock();
    for (uint32_t i = 0U; i <= CAN_BUS_SLOT; ++i)
    {
        CanSlot *slot = &can->slots[i];
        *slot = (CanSlot){.capacity = slot->capacity, .enabled = slot->enabled};
    }
    can->bus_off = false;
    can->recovering = false;
    can->overflow_sampled = false;
    can->errors = 0U;
    can->diagnostic = 0U;
    can->phase = CAN_STOPPED;
    S32_Unlock(key);
    return HAL_STATUS_OK;
}

hal_status_t hal_can_init(uint16_t instance, const hal_can_config_t *config, hal_can_t **handle)
{
    if ((instance >= FLEXCAN_INSTANCE_COUNT) || (config == NULL) || (handle == NULL) ||
        !CanModeValid(config->mode))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    hal_can_t *can = &s_can[instance];
    if (can->phase != CAN_FREE) { return HAL_STATUS_BUSY; }
    hal_status_t status = S32_CanTiming(instance, config->protocol, config->nominal_bitrate,
                                       config->data_bitrate, false);
    if (status != HAL_STATUS_OK) { return status; }
    if (!S32_TimeReady()) { return HAL_STATUS_NOT_READY; }
    const uint32_t key = S32_Lock();
    status = S32_CanReady(instance, config);
    if ((status != HAL_STATUS_OK) || (can->phase != CAN_FREE))
    {
        S32_Unlock(key);
        return (status == HAL_STATUS_OK) ? HAL_STATUS_BUSY : status;
    }
    can->phase = CAN_CONFIGURING;
    S32_Unlock(key);

    *can = (hal_can_t){.instance = instance, .base = s_base[instance], .config = *config,
                       .phase = CAN_RESETTING};
    status = ResetController(can, S32_NowUs(), CAN_INIT_US);
    if (status != HAL_STATUS_OK)
    {
        can->phase = CAN_FREE;
        return status;
    }
    /* 重查共享引脚，失败时不覆盖其他控制器的引脚和向量。 */
    const uint32_t attach_key = S32_Lock();
    status = S32_CanReady(instance, config);
    if (status == HAL_STATUS_OK)
    {
        S32_CanAttach(instance, config, s_irq[instance]);
        *handle = can;
    }
    else
    {
        can->phase = CAN_FREE;
    }
    S32_Unlock(attach_key);
    return status;
}

hal_status_t hal_can_deinit(hal_can_t *can)
{
    if (!S32_CanValid(can)) { return HAL_STATUS_INVALID_PARAM; }
    const uint32_t key = S32_Lock();
    if ((can->phase != CAN_STOPPED) || can->dispatching)
    {
        S32_Unlock(key);
        return HAL_STATUS_BUSY;
    }
    S32_CanDetach(can->instance);
    can->callback = NULL;
    can->context = NULL;
    can->phase = CAN_FREE;
    S32_Unlock(key);
    return HAL_STATUS_OK;
}

hal_status_t hal_can_reset(hal_can_t *can, uint32_t timeout_us)
{
    if (!S32_CanValid(can)) { return HAL_STATUS_INVALID_PARAM; }
    const uint32_t start = S32_NowUs();
    const uint32_t key = S32_Lock();
    if (can->dispatching)
    {
        S32_Unlock(key);
        return HAL_STATUS_BUSY;
    }
    if ((can->phase != CAN_RESET_WAIT) && (can->phase != CAN_RESET_FREEZE))
    {
        can->phase = CAN_RESETTING;
        S32_CanMasks(can);
    }
    S32_Unlock(key);
    return ResetController(can, start, timeout_us);
}

hal_status_t hal_can_start(hal_can_t *can, uint32_t timeout_us)
{
    if (!S32_CanValid(can)) { return HAL_STATUS_INVALID_PARAM; }
    const uint32_t start = S32_NowUs();
    if (can->phase == CAN_STOPPED)
    {
        if (can->bus_off) { return HAL_STATUS_NOT_READY; }
        hal_status_t result = ProgramController(can);
        if (result != HAL_STATUS_OK) { return result; }
        result = S32_CanApplyRoutes(can);
        if (result != HAL_STATUS_OK) { return result; }
        can->phase = CAN_STARTING;
        /* 与 RTD 退出冻结的顺序一致。只清 HALT 时，调试冻结请求仍可维持 FRZACK。 */
        const uint32_t key = S32_Lock();
        can->base->MCR &= ~FLEXCAN_MCR_HALT_MASK;
        can->base->MCR &= ~FLEXCAN_MCR_FRZ_MASK;
        S32_Unlock(key);
    }
    if (can->phase != CAN_STARTING) { return HAL_STATUS_BUSY; }
    const hal_status_t status = WaitMcr(can->base, FLEXCAN_MCR_FRZACK_MASK | FLEXCAN_MCR_NOTRDY_MASK,
                                        0U, start, timeout_us);
    if (status == HAL_STATUS_OK)
    {
        const uint32_t key = S32_Lock();
        can->phase = CAN_RUNNING;
        S32_CanMasks(can);
        S32_Unlock(key);
    }
    return status;
}

hal_status_t hal_can_stop(hal_can_t *can, uint32_t timeout_us)
{
    if (!S32_CanValid(can)) { return HAL_STATUS_INVALID_PARAM; }
    const uint32_t start = S32_NowUs();
    const uint32_t key = S32_Lock();
    if (can->phase == CAN_RUNNING)
    {
        if (can->recovering || can->dispatching)
        {
            S32_Unlock(key);
            return HAL_STATUS_BUSY;
        }
        for (uint32_t i = 0U; i <= CAN_FIFO_SLOT; ++i)
        {
            if (can->slots[i].tag != 0U)
            {
                S32_Unlock(key);
                return HAL_STATUS_BUSY;
            }
        }
        can->phase = CAN_STOPPING;
        S32_CanMasks(can);
        can->base->MCR |= FLEXCAN_MCR_FRZ_MASK | FLEXCAN_MCR_HALT_MASK;
    }
    S32_Unlock(key);
    if (can->phase != CAN_STOPPING) { return HAL_STATUS_BUSY; }
    const hal_status_t status = WaitMcr(can->base, FLEXCAN_MCR_FRZACK_MASK,
                                        FLEXCAN_MCR_FRZACK_MASK, start, timeout_us);
    if (status == HAL_STATUS_OK)
    {
        if (CanHasFifo(can))
        {
            S32_CanCaptureOverflow(can);
            S32_CanFifoClear(can->base);
            can->overflow_sampled = false;
        }
        for (uint32_t i = 0U; i < CAN_MB_COUNT; ++i) { CanMb(can, i)[0] = 0U; }
        can->base->IFLAG1 = UINT32_MAX;
        for (uint32_t i = 0U; i <= CAN_FIFO_SLOT; ++i) { can->slots[i].notified = false; }
        can->phase = CAN_STOPPED;
    }
    return status;
}

hal_status_t hal_can_set_mode(hal_can_t *can, hal_can_mode_t mode)
{
    if (!S32_CanValid(can) || !CanModeValid(mode)) { return HAL_STATUS_INVALID_PARAM; }
    if (can->phase != CAN_STOPPED) { return HAL_STATUS_BUSY; }
    can->config.mode = mode;
    return HAL_STATUS_OK;
}

hal_status_t hal_can_set_bitrate(hal_can_t *can, uint32_t nominal, uint32_t data)
{
    if (!S32_CanValid(can)) { return HAL_STATUS_INVALID_PARAM; }
    if (can->phase != CAN_STOPPED) { return HAL_STATUS_BUSY; }
    const hal_status_t status = S32_CanTiming(can->instance, can->config.protocol, nominal, data, false);
    if (status == HAL_STATUS_OK)
    {
        can->config.nominal_bitrate = nominal;
        can->config.data_bitrate = data;
    }
    return status;
}

hal_status_t hal_can_get_bitrate(const hal_can_t *can, uint32_t *nominal, uint32_t *data)
{
    if (!S32_CanValid(can) || (nominal == NULL) || (data == NULL)) { return HAL_STATUS_INVALID_PARAM; }
    *nominal = can->config.nominal_bitrate;
    *data = can->config.data_bitrate;
    return HAL_STATUS_OK;
}

hal_status_t hal_can_register_callback(hal_can_t *can, hal_can_callback_t callback, void *context)
{
    if (!S32_CanValid(can) || (callback == NULL)) { return HAL_STATUS_INVALID_PARAM; }
    const uint32_t key = S32_Lock();
    if ((can->phase != CAN_STOPPED) || can->dispatching)
    {
        S32_Unlock(key);
        return HAL_STATUS_BUSY;
    }
    can->callback = callback;
    can->context = context;
    S32_Unlock(key);
    return HAL_STATUS_OK;
}

hal_status_t hal_can_unregister_callback(hal_can_t *can)
{
    if (!S32_CanValid(can)) { return HAL_STATUS_INVALID_PARAM; }
    const uint32_t key = S32_Lock();
    if ((can->phase != CAN_STOPPED) || can->dispatching)
    {
        S32_Unlock(key);
        return HAL_STATUS_BUSY;
    }
    for (uint32_t i = 0U; i <= CAN_BUS_SLOT; ++i) { can->slots[i].enabled = 0U; }
    can->callback = NULL;
    can->context = NULL;
    S32_Unlock(key);
    return HAL_STATUS_OK;
}

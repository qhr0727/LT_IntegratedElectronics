/**
 * @file sr5e1_can_internal.h
 * @brief SR5E1 FDCAN1 private state and register helpers.
 */
#ifndef BSP_HAL_SR5E1_CAN_INTERNAL_H
#define BSP_HAL_SR5E1_CAN_INTERNAL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "hal_can.h"
#include "sr5e1_internal.h"

#ifndef __I
#define __I volatile const
#endif
#ifndef __O
#define __O volatile
#endif
#ifndef __IO
#define __IO volatile
#endif
#include "sr5e1xx.h"

#define SR5E1_CAN_FILTERS       32U
#define SR5E1_CAN_FIFO_MAX      64U
#define SR5E1_CAN_TX_COUNT      1U
#define SR5E1_CAN_RAM_BYTES     4096U
#define SR5E1_CAN_STD_OFFSET    0U
#define SR5E1_CAN_EXT_OFFSET    (SR5E1_CAN_STD_OFFSET + SR5E1_CAN_FILTERS * 4U)
#define SR5E1_CAN_FIFO_OFFSET   (SR5E1_CAN_EXT_OFFSET + SR5E1_CAN_FILTERS * 8U)
#define SR5E1_CAN_RX_STRIDE     16U
#define SR5E1_CAN_TX_STRIDE     16U
#define SR5E1_CAN_DEFAULT_TX    (SR5E1_CAN_FIFO_OFFSET + SR5E1_CAN_FIFO_MAX * SR5E1_CAN_RX_STRIDE)
#define SR5E1_CAN_FRAME_MASK    ((1UL << 11U) - 1UL)
#define SR5E1_CAN_IRQ            M_CAN_1_INT0_IRQn

typedef enum
{
    SR5E1_CAN_FREE = 0,
    SR5E1_CAN_STOPPED,
    SR5E1_CAN_RUNNING,
    SR5E1_CAN_RECOVERING,
    SR5E1_CAN_STOPPING,
    SR5E1_CAN_RESETTING
} sr5e1_can_phase_t;

typedef struct
{
    bool valid;
    hal_can_filter_t value;
} sr5e1_can_filter_slot_t;

struct hal_can
{
    FDCAN_TypeDef *base;
    uint16_t instance;
    sr5e1_can_phase_t phase;
    hal_can_config_t config;
    uint32_t can_clock_hz;
    uint32_t nominal_actual;
    uint32_t nominal_reg;
    hal_can_callback_t callback;
    void *context;
    uint8_t callback_depth;
    bool tx_aborting;
    bool bus_off_seen;
    bool bus_error_latched;
    bool overrun_latched;
    bool tx_configured;
    bool tx_active;
    uint32_t tx_tag;
    uint32_t tx_latched;
    bool rx_configured;
    bool rx_active;
    uint32_t rx_tag;
    hal_can_frame_t *rx_target;
    hal_can_fifo_config_t rx_fifo;
    uint16_t watermark;
    uint32_t rx_enabled;
    uint32_t rx_latched;
    uint32_t controller_enabled;
    uint32_t controller_latched;
    uint32_t controller_event_latched;
    sr5e1_can_filter_slot_t filters[SR5E1_CAN_FILTERS];
    bool global_to_fifo[2];
};

extern struct hal_can g_sr5e1_can1;

static inline bool SR5E1_CanValid(const hal_can_t *can)
{
    return (can == &g_sr5e1_can1) && (can->phase != SR5E1_CAN_FREE) &&
           (can->instance == 1U);
}

static inline uint32_t SR5E1_CanNow(void)
{
    return SR5E1_NowUs();
}

static inline bool SR5E1_CanElapsed(uint32_t start, uint32_t timeout)
{
    return (timeout == 0U) || ((uint32_t)(SR5E1_CanNow() - start) >= timeout);
}

static inline hal_status_t SR5E1_CanWaitResult(uint32_t timeout)
{
    return (timeout == 0U) ? HAL_STATUS_WOULD_BLOCK : HAL_STATUS_TIMEOUT;
}

hal_status_t SR5E1_CanCalculateTiming(uint32_t clock_hz, uint32_t bitrate,
                                      uint32_t *reg, uint32_t *actual);
hal_status_t SR5E1_CanProgramLayout(hal_can_t *can);
hal_status_t SR5E1_CanReadFrame(hal_can_t *can, hal_can_frame_t *frame);
hal_status_t SR5E1_CanDiscardRxFifo(hal_can_t *can);
hal_status_t SR5E1_CanWriteFrame(hal_can_t *can, const hal_can_frame_t *frame);
void SR5E1_CanService(void);
void SR5E1_CanEmit(hal_can_t *can, hal_can_event_t event,
                   hal_can_endpoint_t source, uint32_t tag, uint32_t errors);

#endif

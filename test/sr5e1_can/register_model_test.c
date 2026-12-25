#include <stdint.h>
#include "sr5e1_can_internal.h"

FDCAN_TypeDef g_test_fdcan;
uint32_t g_test_can_ram[4096U / sizeof(uint32_t)];

static struct
{
    hal_can_event_t events[16];
    uint32_t tags[16];
    uint32_t errors[16];
    uint32_t count;
    hal_can_frame_t last_rx;
} s_log;
static uint32_t s_lock_depth;
static bool s_time_read_locked;
static bool s_delay_next_init;
static uint32_t s_init_delay_ticks;
static bool s_waiting_init;

#define CHECK(condition) do { if (!(condition)) { return __LINE__; } } while (0)

uint32_t SR5E1_Lock(void) { return s_lock_depth++; }
void SR5E1_Unlock(uint32_t key) { (void)key; if (s_lock_depth != 0U) { --s_lock_depth; } }
void SR5E1_Barrier(void)
{
    if (s_delay_next_init && (s_lock_depth != 0U) &&
        ((g_test_fdcan.CCCR & FDCAN_CCCR_INIT) != 0U))
    {
        g_test_fdcan.CCCR &= ~FDCAN_CCCR_INIT;
        s_delay_next_init = false;
        s_waiting_init = true;
    }
}
bool SR5E1_ValidPriority(uint8_t priority) { return priority < 16U; }
bool SR5E1_TimeReady(void) { return true; }
uint32_t SR5E1_NowUs(void)
{
    static uint32_t t;
    if (s_lock_depth != 0U) { s_time_read_locked = true; }
    if (s_waiting_init && (s_init_delay_ticks != 0U))
    {
        --s_init_delay_ticks;
        if (s_init_delay_ticks == 0U)
        {
            g_test_fdcan.CCCR |= FDCAN_CCCR_INIT;
            s_waiting_init = false;
        }
    }
    return ++t;
}
uint32_t SR5E1_CanClockHz(uint16_t instance) { return (instance == 1U) ? 80000000U : 0U; }
bool SR5E1_CanReady(uint16_t instance) { return instance == 1U; }
bool SR5E1_ConfigurePin(uint16_t port, uint16_t pin, uint8_t af, bool output, bool pull_up)
{
    (void)output; (void)pull_up;
    return (port == 0U) && ((pin == 4U) || (pin == 5U)) && (af == 6U);
}
bool SR5E1_EnableIrq(int32_t irq, void (*handler)(void), uint8_t priority)
{
    (void)handler; return (irq == M_CAN_1_INT0_IRQn) && (priority < 16U);
}
void SR5E1_DisableIrq(int32_t irq, void (*handler)(void)) { (void)irq; (void)handler; }

void Vector190(void);

static void OnCan(hal_can_t *handle, const hal_can_event_info_t *info, void *context)
{
    (void)handle; (void)context;
    if (s_log.count < 16U)
    {
        const uint32_t i = s_log.count++;
        s_log.events[i] = info->event;
        s_log.tags[i] = info->tag;
        s_log.errors[i] = info->errors;
        if (info->event == HAL_CAN_EVENT_RX_COMPLETE)
        {
            /* The test supplies the output buffer in the driver-owned slot below. */
        }
    }
}

static int LastEvent(hal_can_event_t event, uint32_t tag)
{
    return (s_log.count != 0U) && (s_log.events[s_log.count - 1U] == event) &&
           (s_log.tags[s_log.count - 1U] == tag);
}

int main(void)
{
    hal_can_t *can = NULL;
    hal_can_capabilities_t caps;
    hal_can_config_t config = {
        .tx_pin = {0U, 5U}, .rx_pin = {0U, 4U}, .irq_priority = 4U,
        .mode = HAL_CAN_MODE_NORMAL, .protocol = HAL_CAN_CLASSIC,
        .nominal_bitrate = 1000000U, .data_bitrate = 0U,
        .enable_rx_timestamp = false
    };
    g_test_fdcan.CCCR = FDCAN_CCCR_INIT;
    CHECK(hal_can_get_capabilities(1U, &caps) == HAL_STATUS_OK);
    CHECK(caps.max_protocol == HAL_CAN_CLASSIC && caps.tx_buffer_count == 1U &&
          caps.rx_buffer_count == 0U && caps.rx_fifo_count == 1U);
    CHECK(hal_can_get_capabilities(2U, &caps) == HAL_STATUS_INVALID_PARAM);
    CHECK(hal_can_init(1U, &config, &can) == HAL_STATUS_OK && can != NULL);
    CHECK(hal_can_register_callback(can, OnCan, NULL) == HAL_STATUS_OK);
    CHECK(hal_can_config_tx_buffer(can, 0U, HAL_CAN_PAYLOAD_8) == HAL_STATUS_OK);
    const hal_can_fifo_config_t fifo = {20U, HAL_CAN_PAYLOAD_8, HAL_CAN_DMA_NONE};
    CHECK(hal_can_config_rx_fifo(can, 0U, &fifo) == HAL_STATUS_OK);
    CHECK(hal_can_set_fifo_watermark(can, 0U, 6U) == HAL_STATUS_OK);
    const hal_can_filter_t filter = {
        .id_type = HAL_CAN_ID_STANDARD, .id = 0U, .mask = HAL_CAN_STD_ID_MAX,
        .filter_type = HAL_CAN_FILTER_EXACT,
        .destination = {HAL_CAN_RX_FIFO, 0U}
    };
    CHECK(hal_can_config_filter(can, 0U, &filter) == HAL_STATUS_OK);
    CHECK(hal_can_enable_interrupt(can, (hal_can_endpoint_t){HAL_CAN_RX_FIFO, 0U},
                                   HAL_CAN_EVENT_FIFO_WATERMARK | HAL_CAN_EVENT_RX_OVERRUN) == HAL_STATUS_OK);
    CHECK(hal_can_start(can, 0U) == HAL_STATUS_OK);
    CHECK((g_test_can_ram[0] & (7UL << 27U)) == (1UL << 27U));
    CHECK((g_test_can_ram[0] & 0x7FFU) == HAL_CAN_STD_ID_MAX);
    CHECK(((g_test_fdcan.RXF0C >> FDCAN_RXF0C_F0S_Pos) & 0x7FU) == 20U);

    hal_can_frame_t tx = {.id = 0U, .id_type = HAL_CAN_ID_STANDARD,
                          .type = HAL_CAN_FRAME_CLASSIC_DATA, .len = 0U};
    CHECK(hal_can_send_buffer(can, 0U, &tx, 11U) == HAL_STATUS_OK);
    const uint32_t tx_offset = SR5E1_CAN_FIFO_OFFSET + 20U * SR5E1_CAN_TX_STRIDE;
    volatile uint32_t *tx_elem = (volatile uint32_t *)(uintptr_t)(SRAMCAN_BASE + tx_offset);
    CHECK(((tx_elem[1] >> 16U) & 0xFU) == 0U);
    g_test_fdcan.TXBTO = 1U; g_test_fdcan.IR = FDCAN_IR_TC;
    Vector190(); g_test_fdcan.IR = 0U; g_test_fdcan.TXBTO = 0U;
    CHECK(LastEvent(HAL_CAN_EVENT_TX_COMPLETE, 11U));

    tx.len = 8U;
    for (uint32_t i = 0U; i < 8U; ++i) { tx.data[i] = (uint8_t)i; }
    CHECK(hal_can_send_buffer(can, 0U, &tx, 12U) == HAL_STATUS_OK);
    CHECK(((tx_elem[1] >> 16U) & 0xFU) == 8U);
    CHECK(tx_elem[2] == 0x03020100U && tx_elem[3] == 0x07060504U);
    g_test_fdcan.TXBTO = 1U; g_test_fdcan.IR = FDCAN_IR_TC;
    Vector190(); g_test_fdcan.IR = 0U; g_test_fdcan.TXBTO = 0U;
    CHECK(LastEvent(HAL_CAN_EVENT_TX_COMPLETE, 12U));
    tx.len = 9U;
    CHECK(hal_can_send_buffer(can, 0U, &tx, 13U) == HAL_STATUS_INVALID_PARAM);

    hal_can_frame_t rx = {0};
    CHECK(hal_can_receive_fifo(can, 0U, &rx, 21U) == HAL_STATUS_OK);
    CHECK((g_test_fdcan.IE & FDCAN_IE_RF0NE) != 0U);
    volatile uint32_t *rx_elem = (volatile uint32_t *)(uintptr_t)(SRAMCAN_BASE + SR5E1_CAN_FIFO_OFFSET);
    rx_elem[0] = 0x123UL << 18U;
    rx_elem[1] = 8UL << 16U;
    rx_elem[2] = 0x03020100U; rx_elem[3] = 0x07060504U;
    g_test_fdcan.RXF0S = 1U;
    g_test_fdcan.IR = FDCAN_IR_RF0N;
    Vector190(); g_test_fdcan.IR = 0U; g_test_fdcan.RXF0S = 0U;
    CHECK(LastEvent(HAL_CAN_EVENT_RX_COMPLETE, 21U));
    CHECK(rx.id == 0x123U && rx.len == 8U && rx.data[0] == 0U && rx.data[7] == 7U);
    CHECK((g_test_fdcan.IE & FDCAN_IE_RF0NE) == 0U);

    CHECK(hal_can_receive_fifo(can, 0U, &rx, 22U) == HAL_STATUS_OK);
    rx_elem[0] = 0x123UL << 18U;
    rx_elem[1] = 9UL << 16U;
    g_test_fdcan.RXF0S = 1U; g_test_fdcan.IR = FDCAN_IR_RF0N;
    Vector190(); g_test_fdcan.IR = 0U; g_test_fdcan.RXF0S = 0U;
    CHECK(LastEvent(HAL_CAN_EVENT_RX_ERROR, 22U));

    CHECK(hal_can_send_buffer(can, 0U, &tx, 31U) == HAL_STATUS_INVALID_PARAM);
    tx.len = 0U;
    CHECK(hal_can_send_buffer(can, 0U, &tx, 31U) == HAL_STATUS_OK);
    g_test_fdcan.PSR = FDCAN_PSR_BO;
    g_test_fdcan.TXBTO = 1U;
    g_test_fdcan.IR = FDCAN_IR_BO | FDCAN_IR_TC;
    Vector190(); g_test_fdcan.IR = 0U;
    CHECK(LastEvent(HAL_CAN_EVENT_BUS_OFF, 0U));
    g_test_fdcan.PSR = 0U;
    CHECK(hal_can_busoff_recovery(can, 10U) == HAL_STATUS_OK);
    CHECK(LastEvent(HAL_CAN_EVENT_RECOVERED, 0U));

    const uint32_t events_before_stop = s_log.count;
    g_test_fdcan.RXF0S = 1U | (19U << FDCAN_RXF0S_F0GI_Pos);
    CHECK(hal_can_stop(can, 10U) == HAL_STATUS_OK);
    CHECK((g_test_fdcan.RXF0S & FDCAN_RXF0S_F0FL_Msk) == 0U);
    CHECK(s_log.count == events_before_stop);
    CHECK(hal_can_start(can, 0U) == HAL_STATUS_OK);

    const uint32_t events_before_reset = s_log.count;
    g_test_fdcan.RXF0S = 2U | (19U << FDCAN_RXF0S_F0GI_Pos);
    s_delay_next_init = true;
    s_init_delay_ticks = 2U;
    CHECK(hal_can_reset(can, 10U) == HAL_STATUS_OK);
    CHECK((g_test_fdcan.RXF0S & FDCAN_RXF0S_F0FL_Msk) == 0U);
    CHECK(!s_time_read_locked);
    CHECK(s_log.count == events_before_reset);
    CHECK(hal_can_start(can, 0U) == HAL_STATUS_OK);
    CHECK((g_test_fdcan.RXF0S & FDCAN_RXF0S_F0FL_Msk) == 0U);
    return 0;
}


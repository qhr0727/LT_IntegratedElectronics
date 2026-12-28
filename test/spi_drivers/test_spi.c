/** @file test_spi.c  Inspect public SPI behavior with two controllers and three devices. */
#include "spi.h"
#include "hal_spi.h"
#include "task.h"
#include "semphr.h"
#include <stdio.h>
#include <string.h>

bool in_isr;
unsigned critical_depth;
BaseType_t scheduler = taskSCHEDULER_NOT_STARTED;
TickType_t ticks;
static int tasks[2];
TaskHandle_t current_task = &tasks[0];
static void (*on_wait)(void);

BaseType_t xSemaphoreTake(SemaphoreHandle_t s, TickType_t timeout)
{
    assert(!in_isr && s);
    if (!s->available && timeout)
    {
        assert(!critical_depth);
        if (on_wait && !s->mutex)
        {
            void (*fn)(void) = on_wait;
            on_wait = NULL;
            fn();
        }
        if (!s->available) { ticks += timeout; }
    }
    if (!s->available) { return pdFALSE; }
    s->available = false;
    return pdTRUE;
}

/* The fake HAL tracks selected pins separately from the CS cycle.
 * Starting a transaction on a controller already in use is always a test failure. */
struct hal_spi
{
    bool active;
    bool cs[8];
    hal_spi_device_config_t device;
    hal_spi_callback_t callback;
    void *context;
    hal_spi_status_t status;
    unsigned starts, aborts, resets;
    const uint8_t *tx;
    uint8_t *rx;
    size_t length;
};
static hal_spi_t bus4, bus2;
static bool fail_registration, fail_selection, fail_release, fail_recovery, delay_irq;
static bool late_irq, fail_start, pin_busy, deinit_busy;
static bool observe_cleanup;
static unsigned busy_checks;
static TickType_t selection_time;
static void Complete(hal_spi_t *bus, bool notify);
static void ObserveBusy(void);

hal_status_t hal_spi_get_capabilities(uint16_t instance, hal_spi_capabilities_t *caps)
{
    assert(instance == 4 || instance == 2);
    *caps = (hal_spi_capabilities_t){
        .role_mask = 1U, .mode_mask = 15U, .data_bits_mask = 1U << 8, .bit_order_mask = 3U,
        .tx_transfer_mask = 1U, .rx_transfer_mask = 1U, .cs_active_high = true,
        .max_transfer_bytes = instance == 4 ? SPI_TRANSFER_CAPACITY : 16U
    };
    return HAL_STATUS_OK;
}

hal_status_t hal_spi_init(uint16_t instance, const hal_spi_config_t *cfg, hal_spi_t **out)
{
    hal_spi_t *bus = (instance == 4) ? &bus4 : &bus2;
    assert(!bus->active && cfg->cs_pin.port < 8 && cfg->cs_pin.pin == 8);
    *bus = (hal_spi_t){
        .active = true,
        .device = { .cs_pin = cfg->cs_pin, .mode = cfg->mode, .frame = cfg->frame,
                    .max_hz = cfg->max_hz, .dummy_data = cfg->dummy_data,
                    .cs_active_high = cfg->cs_active_high }
    };
    bus->cs[cfg->cs_pin.port] = true;
    *out = bus;
    return HAL_STATUS_OK;
}

hal_status_t hal_spi_register_callback(hal_spi_t *bus, hal_spi_callback_t fn, void *ctx)
{
    assert(bus->active && !bus->callback && fn);
    if (fail_registration) { return HAL_STATUS_ERROR; }
    bus->callback = fn;
    bus->context = ctx;
    return HAL_STATUS_OK;
}

hal_status_t hal_spi_add_device(hal_spi_t *bus, const hal_spi_device_config_t *dev)
{
    assert(bus->active && bus->status.state != HAL_SPI_STATE_BUSY);
    assert(dev->cs_pin.port < 8 && dev->cs_pin.pin == 8);
    if (bus->cs[dev->cs_pin.port] || pin_busy) { return HAL_STATUS_BUSY; }
    bus->cs[dev->cs_pin.port] = true;
    return HAL_STATUS_OK;
}

hal_status_t hal_spi_select_device(hal_spi_t *bus, const hal_spi_device_config_t *dev)
{
    assert(bus->active && bus->cs[dev->cs_pin.port] && dev->cs_pin.pin == 8);
    assert(bus->status.state != HAL_SPI_STATE_BUSY);
    if (fail_selection || dev->frame.data_bits != 8) { return HAL_STATUS_NOT_SUPPORTED; }
    bus->device = *dev;
    ticks += selection_time;
    return HAL_STATUS_OK;
}

hal_status_t hal_spi_get_baudrate(const hal_spi_t *bus, uint32_t *actual)
{
    *actual = bus->device.max_hz / 2;  /* Deliberately distinct from the request. */
    return HAL_STATUS_OK;
}

hal_status_t hal_spi_remove_device(hal_spi_t *bus, hal_pin_t pin)
{
    assert(bus->active && bus->cs[pin.port] && pin.pin == 8);
    assert(bus->device.cs_pin.port != pin.port && bus->status.state != HAL_SPI_STATE_BUSY);
    if (pin_busy) { return HAL_STATUS_BUSY; }
    bus->cs[pin.port] = false;
    return HAL_STATUS_OK;
}

hal_status_t hal_spi_deinit(hal_spi_t *bus)
{
    assert(bus->active && bus->status.state != HAL_SPI_STATE_BUSY);
    if (fail_release)
    {
        bus->status.state = HAL_SPI_STATE_ERROR;
        return deinit_busy ? HAL_STATUS_BUSY : HAL_STATUS_ERROR;
    }
    if (deinit_busy) { return HAL_STATUS_BUSY; }
    bus->active = false;
    return HAL_STATUS_OK;
}

hal_status_t hal_spi_get_status(const hal_spi_t *bus, hal_spi_status_t *status)
{
    if (observe_cleanup) { ObserveBusy(); }
    *status = bus->status;
    return HAL_STATUS_OK;
}

hal_status_t hal_spi_reset(hal_spi_t *bus)
{
    ++bus->resets;
    if (fail_recovery) { return HAL_STATUS_ERROR; }
    bus->status = (hal_spi_status_t){ .state = HAL_SPI_STATE_IDLE };
    return HAL_STATUS_OK;
}

hal_status_t hal_spi_abort(hal_spi_t *bus)
{
    if (observe_cleanup) { ObserveBusy(); }
    ++bus->aborts;
    if (late_irq)
    {
        /* Completion between the driver's timeout snapshot and hardware cancellation. */
        Complete(bus, true);
        return HAL_STATUS_NOT_READY;
    }
    if (fail_recovery) { return HAL_STATUS_ERROR; }
    bus->status.state = HAL_SPI_STATE_ABORTED;
    return HAL_STATUS_OK;
}

static void Complete(hal_spi_t *bus, bool notify)
{
    assert(bus->status.state == HAL_SPI_STATE_BUSY);
    for (size_t i = 0; bus->rx && i < bus->length; ++i)
    {
        bus->rx[i] = bus->tx ? bus->tx[i] : (uint8_t)bus->device.dummy_data;
    }
    bus->status = (hal_spi_status_t){ HAL_SPI_STATE_COMPLETE, bus->length, 0 };
    if (notify)
    {
        const hal_spi_event_info_t info = { HAL_SPI_EVENT_COMPLETE, bus->length, 0 };
        in_isr = true;
        bus->callback(bus, &info, bus->context);
        in_isr = false;
    }
}

hal_status_t hal_spi_transfer_async(hal_spi_t *bus, const void *tx, void *rx, size_t length)
{
    assert(bus->active && bus->callback && bus->status.state != HAL_SPI_STATE_BUSY);
    assert(!tx || tx != rx);
    ++bus->starts;
    bus->tx = tx;
    bus->rx = rx;
    bus->length = length;
    bus->status = (hal_spi_status_t){ .state = HAL_SPI_STATE_BUSY };
    if (fail_start)
    {
        bus->status.state = HAL_SPI_STATE_ERROR_PENDING;
        return HAL_STATUS_ERROR;
    }
    if (!delay_irq) { Complete(bus, true); }
    return HAL_STATUS_OK;
}

static Spi_State State(uint16_t ch)
{
    Spi_State state;
    assert(Spi_GetState(ch, &state) == SPI_OK);
    return state;
}

static Spi_Stats Stats(uint16_t ch)
{
    Spi_Stats stats;
    assert(Spi_GetStats(ch, &stats) == SPI_OK);
    return stats;
}

static void BindDevices(void)
{
    assert(Spi_InitHardware(UINT16_MAX) == SPI_INVALID_PARAM);
    assert(Spi_InitHardware(5) == SPI_INVALID_PARAM);
    fail_registration = true;
    assert(Spi_InitHardware(1) == SPI_ERROR && !bus4.active);
    fail_release = true;
    assert(Spi_InitHardware(1) == SPI_ERROR && bus4.active);
    fail_release = fail_registration = false;
    /* Deliberately bind the second device first. */
    assert(Spi_InitHardware(1) == SPI_OK);
    assert(Spi_InitHardware(1) == SPI_BUSY);
    pin_busy = true;
    assert(Spi_InitHardware(0) == SPI_BUSY && !bus4.cs[6] && bus4.cs[7]);
    pin_busy = false;
    assert(Spi_InitHardware(0) == SPI_OK && bus4.cs[6] && bus4.cs[7]);
    assert(Spi_InitHardware(2) == SPI_OK && bus2.active);
    assert(Spi_InitHardware(3) == SPI_BUSY);
    assert(Spi_InitHardware(4) == SPI_INVALID_PARAM);
    assert(Spi_InitHardware(6) == SPI_NOT_SUPPORTED);
    assert(Spi_Transfer(0, NULL, NULL, 1, 1, NULL) == SPI_NOT_READY);
    scheduler = taskSCHEDULER_RUNNING;
    in_isr = true;
    assert(Spi_Reset(0) == SPI_NOT_READY);
    assert(Spi_Transfer(0, NULL, NULL, 1, 1, NULL) == SPI_NOT_READY);
    assert(Spi_DeinitHardware(0) == SPI_NOT_READY);
    in_isr = false;
    assert(State(0) == SPI_STATE_IDLE && State(1) == SPI_STATE_IDLE);
}

static void Configuration(void)
{
    Spi_Config cfg;
    assert(Spi_GetConfig(1, &cfg) == SPI_OK);
    assert(cfg.maxHz == 5000000 && cfg.mode == SPI_MODE_3);
    assert(cfg.frame.bitOrder == SPI_LSB_FIRST && cfg.dummyData == 0xff);
    assert(Spi_SetBaudrate(1, 5000001) == SPI_NOT_SUPPORTED);
    assert(Spi_SetBaudrate(1, 0) == SPI_INVALID_PARAM);
    assert(Spi_SetMode(1, (Spi_Mode)4) == SPI_INVALID_PARAM);
    const Spi_Frame unsupported = { 16, SPI_MSB_FIRST };
    assert(Spi_SetFrame(1, &unsupported) == SPI_NOT_SUPPORTED);
    assert(Spi_SetMode(0, SPI_MODE_1) == SPI_OK);
    assert(Spi_SetBaudrate(0, 12000000) == SPI_OK);
    const Spi_Frame frame = { 8, SPI_LSB_FIRST };
    assert(Spi_SetFrame(0, &frame) == SPI_OK);

    cfg.maxHz = 2000000;
    cfg.mode = SPI_MODE_2;
    cfg.dummyData = 0x5a;
    fail_selection = true;
    assert(Spi_Configure(1, &cfg) == SPI_NOT_SUPPORTED);
    Spi_Config previous;
    assert(Spi_GetConfig(1, &previous) == SPI_OK);
    assert(previous.mode == SPI_MODE_3 && previous.maxHz == 5000000 && previous.dummyData == 0xff);
    assert(Spi_Transfer(1, NULL, NULL, 1, 1, NULL) == SPI_NOT_SUPPORTED);
    assert(bus4.starts == 0);
    fail_selection = false;
    assert(Spi_Configure(1, &cfg) == SPI_OK);
    uint32_t actual;
    assert(Spi_GetBaudrate(0, &actual) == SPI_OK && actual == 6000000);
    assert(Spi_GetBaudrate(1, &actual) == SPI_OK && actual == 1000000);
    assert(bus4.starts == 0);
}

static void Sync(void)
{
    uint8_t data[] = { 1, 2, 3, 4 };
    size_t count;
    assert(Spi_Transfer(0, data, data + 1, 3, 1, &count) == SPI_OK && count == 3);
    assert(data[1] == 1 && data[2] == 2 && data[3] == 3);
    assert(bus4.device.cs_pin.port == 6 && !bus4.device.cs_active_high && bus4.device.max_hz == 12000000);
    assert(bus4.device.mode == HAL_SPI_MODE_1 && bus4.device.frame.bit_order == HAL_SPI_LSB_FIRST);
    assert(Stats(0).completed == 1 && Stats(0).bytes == 3 && Stats(1).completed == 0);

    const Spi_Segment parts[] = {
        { data, NULL, 2 }, { NULL, data, 2 }, { data + 2, data + 2, 2 }
    };
    unsigned calls = bus4.starts;
    assert(Spi_TransferSegments(1, parts, 3, 10, &count) == SPI_OK && count == 6);
    assert(bus4.starts == calls + 1 && bus4.length == 6);
    assert(bus4.device.cs_pin.port == 7 && bus4.device.cs_active_high && bus4.device.mode == HAL_SPI_MODE_2);
    assert(bus4.device.dummy_data == 0x5a && bus4.device.max_hz == 2000000);
    assert(data[0] == 0x5a && data[1] == 0x5a && data[2] == 2 && data[3] == 3);
    assert(Stats(1).completed == 1 && Stats(1).bytes == 6 && Stats(0).bytes == 3);

    const Spi_Segment huge[] = { { NULL, NULL, 1 }, { NULL, NULL, SIZE_MAX } };
    assert(Spi_TransferSegments(0, huge, 2, 1, &count) == SPI_INVALID_PARAM && count == 0);
    assert(Spi_TransferSegments(1, NULL, 1, 1, NULL) == SPI_INVALID_PARAM);
    assert(Spi_Transfer(2, NULL, NULL, 17, 1, NULL) == SPI_NOT_SUPPORTED);
    assert(Spi_Transfer(2, NULL, NULL, 16, 1, NULL) == SPI_OK);
    assert(bus2.starts == 1 && bus4.starts == calls + 1);
}

static void WhileWaiting(void)
{
    current_task = &tasks[1];
    assert(State(0) == SPI_STATE_BUSY && State(1) == SPI_STATE_BUSY);
    assert(Spi_DeinitHardware(0) == SPI_BUSY);
    assert(Spi_SetMode(1, SPI_MODE_0) == SPI_BUSY);
    assert(Spi_Transfer(1, NULL, NULL, 1, 0, NULL) == SPI_TIMEOUT);
    assert(Stats(1).timeouts == 1);
    current_task = &tasks[0];
    Complete(&bus4, true);
}

static void LostInterrupt(void)
{
    Complete(&bus4, false);
}

static void PartialReceive(void)
{
    assert(bus4.rx && bus4.length == 4);
    bus4.rx[0] = 1;
    bus4.rx[1] = 2;
    bus4.rx[2] = 3;
    bus4.status = (hal_spi_status_t){ HAL_SPI_STATE_ERROR_PENDING, 3, HAL_SPI_ERR_OVERRUN };
    const hal_spi_event_info_t info = { HAL_SPI_EVENT_ERROR_PENDING, 3, HAL_SPI_ERR_OVERRUN };
    in_isr = true;
    bus4.callback(&bus4, &info, bus4.context);
    in_isr = false;
}

static void Recovery(void)
{
    delay_irq = true;
    on_wait = WhileWaiting;
    assert(Spi_Transfer(0, NULL, NULL, 1, 10, NULL) == SPI_OK && !on_wait);
    on_wait = LostInterrupt;
    assert(Spi_Transfer(0, NULL, NULL, 1, 10, NULL) == SPI_OK && !on_wait);
    assert(bus4.aborts == 0);
    size_t count;
    selection_time = 2;
    ticks = UINT32_MAX - 1;
    assert(Spi_Transfer(0, NULL, NULL, 1, 3, &count) == SPI_TIMEOUT && !count);
    assert(ticks == 1); /* One remaining tick after selection, even across counter wrap. */
    selection_time = 0;
    assert(bus4.aborts == 1 && Stats(0).timeouts == 1);

    const Spi_Stats before = Stats(0);
    uint8_t rx[4] = {0};
    const Spi_Segment parts[] = { { NULL, rx, 2 }, { NULL, rx + 2, 2 } };
    on_wait = PartialReceive;
    assert(Spi_TransferSegments(0, parts, 2, 3, &count) == SPI_ERROR && count == 3);
    assert(rx[0] == 1 && rx[1] == 2 && rx[2] == 3 && !rx[3]);
    assert(Stats(0).failed == before.failed + 1 && Stats(0).bytes == before.bytes + 3);

    fail_recovery = true;
    assert(Spi_Transfer(0, NULL, NULL, 1, 2, NULL) == SPI_ERROR);
    assert(State(0) == SPI_STATE_FAULT && State(1) == SPI_STATE_FAULT);
    unsigned calls = bus4.starts;
    assert(Spi_Transfer(1, NULL, NULL, 1, 1, NULL) == SPI_ERROR && bus4.starts == calls);
    fail_recovery = delay_irq = false;
    assert(Spi_Reset(1) == SPI_OK && State(0) == SPI_STATE_IDLE);
    assert(Spi_Transfer(0, NULL, NULL, 1, 1, NULL) == SPI_OK);
    assert(bus4.device.cs_pin.port == 6 && bus4.device.mode == HAL_SPI_MODE_1);
}

static void Async(void)
{
    uint8_t tx = 0x42, rx = 0;
    size_t count;
    delay_irq = true;
    assert(Spi_TransferAsync(0, &tx, &rx, 1) == SPI_OK);
    tx = 0;
    assert(State(0) == SPI_STATE_BUSY);
    assert(Spi_TransferAsync(1, NULL, NULL, 1) == SPI_BUSY);
    assert(Spi_Wait(1, 0, &count) == SPI_NOT_READY && !count);
    assert(Spi_Abort(1) == SPI_NOT_READY);
    assert(Spi_Reset(1) == SPI_BUSY && Spi_DeinitHardware(1) == SPI_BUSY);
    current_task = &tasks[1];
    assert(Spi_Wait(0, 1, NULL) == SPI_NOT_READY);
    assert(Spi_Abort(0) == SPI_NOT_READY);
    delay_irq = false;
    assert(Spi_Transfer(2, NULL, NULL, 1, 1, NULL) == SPI_OK);
    Complete(&bus4, true);
    current_task = &tasks[0];
    assert(State(0) == SPI_STATE_RESULT_READY && !rx);
    assert(Spi_Transfer(1, NULL, NULL, 1, 1, NULL) == SPI_BUSY);
    assert(Spi_Wait(0, 0, &count) == SPI_OK && count == 1 && rx == 0x42);
    assert(State(0) == SPI_STATE_IDLE && Spi_Wait(0, 1, NULL) == SPI_NOT_READY);

    /* A completed request still belongs to its submitter until explicitly collected. */
    assert(Spi_TransferAsync(1, NULL, &rx, 1) == SPI_OK);
    assert(State(1) == SPI_STATE_RESULT_READY);
    assert(Spi_Abort(1) == SPI_OK && rx == 0x42);
    delay_irq = true;
    assert(Spi_TransferAsync(1, NULL, &rx, 1) == SPI_OK);
    assert(Spi_Abort(1) == SPI_OK && Stats(1).aborted == 2 && rx == 0x42);
    assert(Spi_TransferAsync(1, NULL, &rx, 1) == SPI_OK);
    assert(Spi_Wait(1, 2, &count) == SPI_TIMEOUT && !count && rx == 0x42);
    assert(State(0) == SPI_STATE_IDLE);
    delay_irq = false;
}

static void ObserveBusy(void)
{
    current_task = &tasks[1];
    assert(State(0) == SPI_STATE_BUSY && State(1) == SPI_STATE_BUSY);
    ++busy_checks;
    current_task = &tasks[0];
}

static void AsyncTimeout(void)
{
    delay_irq = true;
    assert(Spi_TransferAsync(0, NULL, NULL, 1) == SPI_OK);
    on_wait = ObserveBusy;
    observe_cleanup = true;
    assert(Spi_Wait(0, 2, NULL) == SPI_TIMEOUT);
    assert(!on_wait && busy_checks >= 3 && State(0) == SPI_STATE_IDLE);
    observe_cleanup = false;

    /* A hardware timeout already reported by the ISR is not a voluntary cancellation. */
    const Spi_Stats before = Stats(0);
    assert(Spi_TransferAsync(0, NULL, NULL, 1) == SPI_OK);
    bus4.status = (hal_spi_status_t){ HAL_SPI_STATE_ERROR, 0, HAL_SPI_ERR_TIMEOUT };
    const hal_spi_event_info_t error = { HAL_SPI_EVENT_ERROR, 0, HAL_SPI_ERR_TIMEOUT };
    in_isr = true;
    bus4.callback(&bus4, &error, bus4.context);
    in_isr = false;
    assert(State(0) == SPI_STATE_RESULT_READY);
    assert(Spi_Abort(0) == SPI_TIMEOUT);
    assert(Stats(0).timeouts == before.timeouts + 1 && Stats(0).aborted == before.aborted);

    assert(Spi_TransferAsync(0, NULL, NULL, 1) == SPI_OK);
    assert(Spi_Abort(0) == SPI_OK);
    assert(Stats(0).timeouts == before.timeouts + 1 && Stats(0).aborted == before.aborted + 1);
    delay_irq = false;
}

static void AsyncFaults(void)
{
    uint8_t tx = 0xa5, rx = 0;
    size_t count;
    delay_irq = late_irq = true;
    assert(Spi_TransferAsync(0, &tx, &rx, 1) == SPI_OK);
    assert(Spi_Wait(0, 1, &count) == SPI_OK && count == 1 && rx == tx);
    late_irq = false;

    /* A terminal error must be delivered only once despite a spurious second callback. */
    const Spi_Stats before = Stats(0);
    unsigned resets = bus4.resets;
    assert(Spi_TransferAsync(0, &tx, &rx, 1) == SPI_OK);
    bus4.status = (hal_spi_status_t){ HAL_SPI_STATE_ERROR, 0, HAL_SPI_ERR_TRANSFER };
    const hal_spi_event_info_t error = { HAL_SPI_EVENT_ERROR, 0, HAL_SPI_ERR_TRANSFER };
    const hal_spi_event_info_t duplicate = { HAL_SPI_EVENT_COMPLETE, 1, 0 };
    in_isr = true;
    bus4.callback(&bus4, &error, bus4.context);
    bus4.callback(&bus4, &duplicate, bus4.context);
    in_isr = false;
    assert(Spi_Wait(0, 0, &count) == SPI_ERROR && !count);
    assert(bus4.resets == resets + 1 && State(0) == SPI_STATE_IDLE);
    assert(Stats(0).failed == before.failed + 1 && Stats(0).completed == before.completed);

    /* A failed abort must isolate staging memory until recovery, even across devices. */
    assert(Spi_TransferAsync(0, &tx, &rx, 1) == SPI_OK);
    fail_recovery = true;
    assert(Spi_Abort(0) == SPI_ERROR && State(1) == SPI_STATE_FAULT);
    assert(Spi_Wait(0, 0, &count) == SPI_NOT_READY && !count);
    assert(Spi_TransferAsync(1, (const uint8_t[]){ 0x64 }, NULL, 1) == SPI_ERROR);
    assert(*bus4.tx == tx && rx == tx && Stats(0).aborted == before.aborted);
    fail_recovery = false;
    fail_start = true;
    assert(Spi_TransferAsync(1, &tx, &rx, 1) == SPI_ERROR);
    assert(Spi_Abort(1) == SPI_NOT_READY && State(1) == SPI_STATE_IDLE);
    fail_start = delay_irq = false;
}

static void Release(void)
{
    assert(Spi_Transfer(1, NULL, NULL, 1, 1, NULL) == SPI_OK);
    pin_busy = true;
    assert(Spi_DeinitHardware(1) == SPI_BUSY && bus4.cs[6] && bus4.cs[7]);
    pin_busy = false;
    assert(Spi_Transfer(1, NULL, NULL, 1, 1, NULL) == SPI_OK && bus4.device.cs_pin.port == 7);
    assert(Spi_DeinitHardware(1) == SPI_OK && bus4.active && !bus4.cs[7]);
    assert(Spi_Transfer(1, NULL, NULL, 1, 1, NULL) == SPI_NOT_INITIALIZED);
    assert(Spi_Transfer(0, NULL, NULL, 1, 1, NULL) == SPI_OK);
    assert(Spi_InitHardware(1) == SPI_OK && Stats(1).completed == 0);
    assert(Spi_GetConfig(1, NULL) == SPI_INVALID_PARAM);
    assert(Spi_DeinitHardware(0) == SPI_OK && bus4.cs[7] && !bus4.cs[6]);
    fail_release = true;
    assert(Spi_DeinitHardware(1) == SPI_ERROR);
    assert(State(1) == SPI_STATE_FAULT);
    fail_release = false;
    assert(Spi_DeinitHardware(1) == SPI_OK && !bus4.active);
    deinit_busy = true;
    assert(Spi_DeinitHardware(2) == SPI_BUSY && State(2) == SPI_STATE_IDLE);
    assert(Spi_Reset(2) == SPI_OK);
    assert(Spi_Transfer(2, NULL, NULL, 1, 1, NULL) == SPI_OK);
    /* Partial DMA release also reports BUSY, but the HAL marks the bus unusable. */
    fail_release = true;
    assert(Spi_DeinitHardware(2) == SPI_BUSY && State(2) == SPI_STATE_FAULT);
    assert(Spi_Reset(2) == SPI_NOT_READY);
    assert(Spi_Transfer(2, NULL, NULL, 1, 1, NULL) == SPI_NOT_READY);
    deinit_busy = fail_release = false;
    assert(Spi_DeinitHardware(2) == SPI_OK && !bus2.active);
}

int main(void)
{
    BindDevices();
    Configuration();
    Sync();
    Recovery();
    Async();
    AsyncTimeout();
    AsyncFaults();
    Release();
    assert(!critical_depth);
    puts("SPI driver model passed");
    return 0;
}

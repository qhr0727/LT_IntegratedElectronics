/* Host test: cc -std=c99 -Wall -Wextra -Werror -Itest -ISOC/SR5E1E3_code/BSP
 *            test/hal_spi_test.c HAL/landtower_hal_spi.c -o hal_spi_test */
#include "../HAL/landtower_hal_spi.h"
#include "bsp_spi_port.h"
#include "semphr.h"

#include <stdio.h>
#include <string.h>

#define CHECK(expr) do { if (!(expr)) { \
    printf("FAIL line %d: %s\n", __LINE__, #expr); return 1; \
} } while (0)

static const hal_spi_config_t default_config =
{
    HAL_SPI_MODE_0, HAL_SPI_ROLE_MASTER, 8U, false, false, 1000000U,
    HAL_SPI_BACKEND_POLLING, 0U, true
};

static struct
{
    uint32_t now_ms;
    uint32_t lock_advance_ms;
    uint32_t transfer_advance_ms;
    uint32_t last_timeout_ms;
    uint32_t dma_min_length;
    uint32_t poll_budget_us;
    uint32_t actual_hz;
    bool dma_supported[BSP_SPI_PORT_DEVICE_COUNT];
    bsp_spi_port_backend_t last_backend;
    unsigned prepare_count;
    unsigned arm_count;
    bsp_spi_port_result_t prepare_result;
    bsp_spi_port_config_t config;
    bsp_spi_port_result_t configure_result;
    bsp_spi_port_result_t transfer_result;
    bsp_spi_port_result_t cs_assert_result;
    bsp_spi_port_result_t cs_release_result;
    unsigned cs_release_count;
    bool cs_asserted;
    bool saw_dummy;
    bool saw_discard;
    char events[128];
    size_t event_count;
} fake;

static hal_spi_t *first, *second;
static int tasks[2];
static TaskHandle_t current_task = &tasks[0];
static BaseType_t scheduler = taskSCHEDULER_RUNNING;
static BaseType_t inside_isr;
static void (*before_lock)(void);

static void fake_event(char event)
{
    if (fake.event_count + 1U < sizeof(fake.events))
    {
        fake.events[fake.event_count++] = event;
        fake.events[fake.event_count] = '\0';
    }
}

static void clear_events(void)
{
    fake.event_count = 0U;
    fake.events[0] = '\0';
}

BaseType_t xPortIsInsideInterrupt(void) { return inside_isr; }
BaseType_t xTaskGetSchedulerState(void) { return scheduler; }
TaskHandle_t xTaskGetCurrentTaskHandle(void) { return current_task; }

SemaphoreHandle_t xSemaphoreCreateRecursiveMutexStatic(StaticSemaphore_t *storage)
{
    memset(storage, 0, sizeof(*storage));
    return storage;
}

BaseType_t xSemaphoreTakeRecursive(SemaphoreHandle_t mutex, TickType_t ticks)
{
    if (before_lock != NULL)
    {
        void (*hook)(void) = before_lock;
        before_lock = NULL;
        hook();
    }
    if ((mutex->owner != NULL) && (mutex->owner != current_task))
    {
        fake.now_ms += ticks;
        return pdFALSE;
    }
    mutex->owner = current_task;
    ++mutex->depth;
    fake_event('L');
    fake.now_ms += fake.lock_advance_ms;
    return pdTRUE;
}

BaseType_t xSemaphoreGiveRecursive(SemaphoreHandle_t mutex)
{
    if ((mutex->owner != current_task) || (mutex->depth == 0U)) { return pdFALSE; }
    if (--mutex->depth == 0U) { mutex->owner = NULL; }
    fake_event('U');
    return pdTRUE;
}

TaskHandle_t xSemaphoreGetMutexHolder(SemaphoreHandle_t mutex)
{
    return mutex->owner;
}

/* Deliberately share one controller to exercise locking and configuration switching. */
bsp_spi_port_result_t bsp_spi_port_device_info(uint32_t device,
                                               bsp_spi_port_device_info_t *info)
{
    if (device >= BSP_SPI_PORT_DEVICE_COUNT) { return BSP_SPI_PORT_ERROR_INVALID; }
    info->controller = 0U;
    return BSP_SPI_PORT_OK;
}

bsp_spi_port_result_t bsp_spi_port_configure(uint32_t device,
                                             const bsp_spi_port_config_t *config)
{
    (void)device;
    fake_event('C');
    if (fake.configure_result == BSP_SPI_PORT_OK) { fake.config = *config; }
    return fake.configure_result;
}

bsp_spi_port_result_t bsp_spi_port_get_capabilities(
    uint32_t device, bsp_spi_port_capabilities_t *capabilities)
{
    if ((device >= BSP_SPI_PORT_DEVICE_COUNT) || (capabilities == NULL))
    {
        return BSP_SPI_PORT_ERROR_INVALID;
    }
    capabilities->actual_hz = (fake.actual_hz != 0U) ? fake.actual_hz : fake.config.max_hz;
    capabilities->dma_min_length = (fake.dma_min_length != 0U) ? fake.dma_min_length : 32U;
    capabilities->poll_budget_us = (fake.poll_budget_us != 0U) ? fake.poll_budget_us : 20U;
    capabilities->dma_max_length = 544U;
    capabilities->polling_supported = true;
    capabilities->dma_supported = fake.dma_supported[device];
    return BSP_SPI_PORT_OK;
}

bsp_spi_port_result_t bsp_spi_port_prepare_transfer(
    uint32_t device, bsp_spi_port_backend_t backend, size_t length)
{
    if ((device >= BSP_SPI_PORT_DEVICE_COUNT) || (length == 0U))
    {
        return BSP_SPI_PORT_ERROR_INVALID;
    }
    if ((backend == BSP_SPI_PORT_BACKEND_DMA) && !fake.dma_supported[device])
    {
        return BSP_SPI_PORT_ERROR_NOT_SUPPORTED;
    }
    ++fake.prepare_count;
    return fake.prepare_result;
}

bsp_spi_port_result_t bsp_spi_port_arm_transfer(
    uint32_t device, bsp_spi_port_backend_t backend, const void *send_buf,
    void *recv_buf, size_t length, uint16_t dummy_data)
{
    (void)send_buf; (void)recv_buf; (void)length; (void)dummy_data;
    if ((device >= BSP_SPI_PORT_DEVICE_COUNT) ||
        (backend != BSP_SPI_PORT_BACKEND_DMA)) { return BSP_SPI_PORT_ERROR_INVALID; }
    ++fake.arm_count;
    return BSP_SPI_PORT_OK;
}

void bsp_spi_port_disarm_transfer(uint32_t device) { (void)device; }

bsp_spi_port_result_t bsp_spi_port_transfer(uint32_t device,
                                            bsp_spi_port_backend_t backend,
                                            const void *send_buf,
                                            void *recv_buf,
                                            size_t length,
                                            uint16_t dummy_data,
                                            uint32_t timeout_ms,
                                            size_t *transferred)
{
    size_t i;
    (void)device;
    fake.last_backend = backend;
    (void)dummy_data;
    fake_event('T');
    fake.last_timeout_ms = timeout_ms;
    fake.saw_dummy = (send_buf == NULL);
    fake.saw_discard = (recv_buf == NULL);
    fake.now_ms += fake.transfer_advance_ms;
    *transferred = 0U;
    if (fake.transfer_advance_ms >= timeout_ms) { return BSP_SPI_PORT_ERROR_TIMEOUT; }
    if (fake.transfer_result != BSP_SPI_PORT_OK)
    {
        *transferred = length / 2U;
        return fake.transfer_result;
    }
    if (recv_buf != NULL)
    {
        for (i = 0U; i < length; ++i)
        {
            ((uint8_t *)recv_buf)[i] = (send_buf == NULL) ? 0x5aU :
                (uint8_t)(((const uint8_t *)send_buf)[i] ^ 0xffU);
        }
    }
    *transferred = length;
    return BSP_SPI_PORT_OK;
}

bsp_spi_port_result_t bsp_spi_port_set_cs(uint32_t device, bool asserted)
{
    (void)device;
    fake.cs_asserted = asserted;
    fake_event(asserted ? 'A' : 'D');
    if (asserted) { return fake.cs_assert_result; }
    ++fake.cs_release_count;
    return fake.cs_release_result;
}

bsp_spi_port_result_t bsp_spi_port_deinit(uint32_t device)
{
    (void)device;
    fake_event('X');
    return BSP_SPI_PORT_OK;
}

uint32_t bsp_spi_port_time_ms(void) { return fake.now_ms; }

static int test_device_switch_and_cs(void)
{
    hal_spi_config_t config = default_config;
    uint8_t tx[2] = { 0x12U, 0x34U }, rx[2];
    size_t n;

    config.mode = HAL_SPI_MODE_3;
    config.cs_active_high = true;
    config.max_hz = 2000000U;
    CHECK(hal_spi_open(HAL_SPI_INSTANCE_0, &first) == HAL_SPI_OK);
    CHECK(hal_spi_open(HAL_SPI_INSTANCE_1, &second) == HAL_SPI_OK);
    CHECK(hal_spi_init(first, &default_config) == HAL_SPI_OK);
    CHECK(hal_spi_init(second, &config) == HAL_SPI_OK);
    CHECK(hal_spi_transfer(first, tx, rx, sizeof(tx), 100U, &n) == HAL_SPI_OK);
    CHECK(n == sizeof(tx) && rx[0] == 0xedU && rx[1] == 0xcbU);
    clear_events();
    CHECK(hal_spi_transfer(second, tx, rx, sizeof(tx), 100U, &n) == HAL_SPI_OK);
    CHECK(strcmp(fake.events, "LCATDU") == 0);
    CHECK(fake.config.mode == HAL_SPI_MODE_3 && fake.config.cs_active_high);
    CHECK(fake.config.max_hz == config.max_hz);
    return 0;
}

static int test_compound_and_null_buffers(void)
{
    const uint8_t command[] = { 0x9fU, 0U };
    uint8_t received[3];
    size_t n;

    CHECK(hal_spi_configure(first, &default_config) == HAL_SPI_OK);
    clear_events();
    CHECK(hal_spi_send_then_recv(first, command, sizeof(command),
                                 received, sizeof(received), 100U) == HAL_SPI_OK);
    CHECK(strcmp(fake.events, "LATTDU") == 0);
    CHECK(received[0] == 0x5aU && fake.saw_dummy);
    clear_events();
    CHECK(hal_spi_send_then_send(first, command, 1U, command + 1, 1U, 100U) == HAL_SPI_OK);
    CHECK(strcmp(fake.events, "LATTDU") == 0);
    CHECK(hal_spi_send(first, command, sizeof(command), 100U, &n) == HAL_SPI_OK);
    CHECK(n == sizeof(command) && fake.saw_discard);
    CHECK(hal_spi_recv(first, NULL, 1U, 100U, &n) == HAL_SPI_ERROR_INVALID);
    CHECK(hal_spi_transfer(first, NULL, NULL, 3U, 100U, &n) == HAL_SPI_OK);
    CHECK(n == 3U && fake.saw_dummy && fake.saw_discard);
    return 0;
}

static int test_16_bit_rules(void)
{
    hal_spi_config_t config = default_config;
    uint16_t words[2] = { 0x1234U, 0xabcdU };
    uint8_t *misaligned = (uint8_t *)words + 1;
    uint8_t byte;
    uint16_t word;
    size_t n;

    config.data_width = 16U;
    CHECK(hal_spi_configure(first, &config) == HAL_SPI_OK);
    CHECK(hal_spi_transfer(first, words, words, sizeof(words), 100U, &n) == HAL_SPI_OK);
    CHECK(n == sizeof(words) && words[0] == 0xedcbU);
    CHECK(hal_spi_sendrecv16(first, 0x1234U, &word, 100U) == HAL_SPI_OK);
    CHECK(word == 0xedcbU);
    CHECK(hal_spi_sendrecv8(first, 0U, &byte, 100U) == HAL_SPI_ERROR_STATE);
    clear_events();
    CHECK(hal_spi_transfer(first, words, words, 3U, 100U, &n) == HAL_SPI_ERROR_INVALID);
    CHECK(hal_spi_send(first, misaligned, 2U, 100U, &n) == HAL_SPI_ERROR_INVALID);
    CHECK(hal_spi_recv(first, misaligned, 2U, 100U, &n) == HAL_SPI_ERROR_INVALID);
    CHECK(strchr(fake.events, 'A') == NULL && strchr(fake.events, 'T') == NULL);
    CHECK(hal_spi_configure(first, &default_config) == HAL_SPI_OK);
    CHECK(hal_spi_sendrecv8(first, 0x12U, &byte, 100U) == HAL_SPI_OK);
    CHECK(byte == 0xedU);
    return 0;
}

static int test_invalid_and_cycle_messages(void)
{
    hal_spi_message_t a = { .length = 1U, .cs_release = true };
    hal_spi_message_t b = { .length = 1U };
    hal_spi_message_t *failed;

    clear_events();
    CHECK(hal_spi_transfer_message(first, NULL, 100U, &failed) == HAL_SPI_ERROR_INVALID);
    CHECK(hal_spi_transfer_message(first, &a, 100U, &failed) == HAL_SPI_ERROR_INVALID);
    a.cs_take = true;
    a.cs_release = false;
    hal_spi_message_append(&a, &b);
    CHECK(hal_spi_transfer_message(first, &a, 100U, &failed) == HAL_SPI_ERROR_INVALID);
    b.cs_take = true;
    b.cs_release = true;
    CHECK(hal_spi_transfer_message(first, &a, 100U, &failed) == HAL_SPI_ERROR_INVALID);
    b.cs_take = false;
    b.length = 0U;
    CHECK(hal_spi_transfer_message(first, &a, 100U, &failed) == HAL_SPI_ERROR_INVALID);
    CHECK(failed == &b);
    b.length = 1U;
    b.next = &a;
    CHECK(hal_spi_transfer_message(first, &a, 100U, &failed) == HAL_SPI_ERROR_INVALID);
    CHECK(strchr(fake.events, 'A') == NULL && strchr(fake.events, 'T') == NULL);
    return 0;
}

static int test_lock_timeout_and_recovery(void)
{
    hal_spi_message_t b = { .length = 2U, .cs_release = true };
    hal_spi_message_t a = { .length = 2U, .cs_take = true, .next = &b };
    hal_spi_message_t *failed;

    CHECK(hal_spi_transfer_message(first, &a, 100U, &failed) == HAL_SPI_OK);
    CHECK(failed == NULL && a.transferred == 2U && b.transferred == 2U);
    CHECK(hal_spi_take_bus(first, 100U) == HAL_SPI_OK);
    current_task = &tasks[1];
    clear_events();
    CHECK(hal_spi_transfer_message(first, &a, 0U, &failed) == HAL_SPI_ERROR_BUSY);
    CHECK(failed == &a && a.transferred == 0U && b.transferred == 0U);
    CHECK(hal_spi_transfer_message(first, &a, 100U, &failed) == HAL_SPI_ERROR_TIMEOUT);
    CHECK(hal_spi_release_bus(first) == HAL_SPI_ERROR_STATE);
    CHECK(fake.event_count == 0U);
    current_task = &tasks[0];
    CHECK(hal_spi_release_bus(first) == HAL_SPI_OK);

    fake.now_ms = UINT32_MAX - 10U;
    fake.lock_advance_ms = 60U;
    fake.transfer_advance_ms = 40U;
    clear_events();
    CHECK(hal_spi_transfer_message(first, &a, 100U, &failed) == HAL_SPI_ERROR_TIMEOUT);
    CHECK(failed == &a && fake.last_timeout_ms == 40U);
    CHECK(!fake.cs_asserted && strcmp(fake.events, "LATDU") == 0);

    fake.transfer_advance_ms = 5U;
    CHECK(hal_spi_transfer_message(first, &a, portMAX_DELAY, &failed) == HAL_SPI_OK);
    CHECK(fake.last_timeout_ms == UINT32_MAX);
    fake.lock_advance_ms = 0U;
    fake.transfer_advance_ms = 55U;
    CHECK(hal_spi_transfer_message(first, &a, 100U, &failed) == HAL_SPI_ERROR_TIMEOUT);
    CHECK(failed == &b && fake.last_timeout_ms == 45U);
    CHECK(a.transferred == 2U && b.transferred == 0U && !fake.cs_asserted);

    fake.transfer_advance_ms = 0U;
    fake.transfer_result = BSP_SPI_PORT_ERROR_IO;
    CHECK(hal_spi_transfer_message(first, &a, 100U, &failed) == HAL_SPI_ERROR_IO);
    CHECK(failed == &a && a.transferred == 1U && b.transferred == 0U);
    CHECK(!fake.cs_asserted);
    fake.transfer_result = BSP_SPI_PORT_OK;
    clear_events();
    CHECK(hal_spi_transfer_message(first, &a, 100U, &failed) == HAL_SPI_OK);
    CHECK(strcmp(fake.events, "LCATTDU") == 0);

    fake.cs_assert_result = BSP_SPI_PORT_ERROR_IO;
    fake.cs_release_count = 0U;
    CHECK(hal_spi_transfer_message(first, &a, 100U, &failed) == HAL_SPI_ERROR_IO);
    CHECK(failed == &a && !fake.cs_asserted && fake.cs_release_count > 0U);
    fake.cs_assert_result = BSP_SPI_PORT_OK;
    fake.cs_release_result = BSP_SPI_PORT_ERROR_IO;
    fake.cs_release_count = 0U;
    CHECK(hal_spi_transfer_message(first, &a, 100U, &failed) == HAL_SPI_ERROR_IO);
    CHECK(failed == &b && !fake.cs_asserted && fake.cs_release_count >= 2U);
    fake.cs_release_result = BSP_SPI_PORT_OK;
    return 0;
}

static int test_configure_failure_preserves_device_config(void)
{
    hal_spi_config_t config = default_config;
    uint8_t byte;

    CHECK(hal_spi_configure(first, &default_config) == HAL_SPI_OK);
    config.mode = HAL_SPI_MODE_2;
    config.data_width = 16U;
    config.max_hz = 2000000U;
    fake.configure_result = BSP_SPI_PORT_ERROR_IO;
    CHECK(hal_spi_configure(first, &config) == HAL_SPI_ERROR_IO);
    fake.configure_result = BSP_SPI_PORT_OK;
    clear_events();
    CHECK(hal_spi_sendrecv8(first, 0U, &byte, 100U) == HAL_SPI_OK);
    CHECK(strcmp(fake.events, "LCATDU") == 0);
    CHECK(fake.config.mode == default_config.mode && fake.config.data_width == 8U);
    CHECK(fake.config.max_hz == default_config.max_hz);
    return 0;
}

static int test_manual_cs_and_ownership(void)
{
    hal_spi_message_t segment = { .length = 2U };
    size_t n;

    CHECK(hal_spi_take(first) == HAL_SPI_ERROR_STATE);
    CHECK(hal_spi_take_bus(first, 100U) == HAL_SPI_OK);
    CHECK(hal_spi_take_bus(first, 100U) == HAL_SPI_OK);
    CHECK(hal_spi_release(first) == HAL_SPI_ERROR_STATE);
    CHECK(hal_spi_take(first) == HAL_SPI_OK);
    CHECK(hal_spi_take(first) == HAL_SPI_ERROR_STATE);
    CHECK(hal_spi_take(second) == HAL_SPI_ERROR_STATE);
    CHECK(hal_spi_release(second) == HAL_SPI_ERROR_STATE);
    CHECK(hal_spi_release_bus(second) == HAL_SPI_ERROR_STATE);
    CHECK(hal_spi_transfer(second, NULL, NULL, 1U, 100U, &n) == HAL_SPI_ERROR_STATE);
    CHECK(hal_spi_transfer_message(first, &segment, 100U, NULL) == HAL_SPI_OK);
    CHECK(hal_spi_release_bus(first) == HAL_SPI_OK);
    CHECK(fake.cs_asserted);
    CHECK(hal_spi_release_bus(first) == HAL_SPI_OK);
    CHECK(!fake.cs_asserted);
    CHECK(hal_spi_release_bus(first) == HAL_SPI_ERROR_STATE);

    CHECK(hal_spi_take_bus(first, 100U) == HAL_SPI_OK);
    CHECK(hal_spi_take(first) == HAL_SPI_OK);
    fake.transfer_result = BSP_SPI_PORT_ERROR_IO;
    CHECK(hal_spi_transfer_message(first, &segment, 100U, NULL) == HAL_SPI_ERROR_IO);
    CHECK(!fake.cs_asserted);
    fake.transfer_result = BSP_SPI_PORT_OK;
    CHECK(hal_spi_release_bus(first) == HAL_SPI_OK);
    return 0;
}

static int test_auto_backend_selection(void)
{
    hal_spi_config_t config = default_config;
    hal_spi_message_t message;
    uint8_t tx[32] = { 0U }, rx[32];
    unsigned arm_before;

    config.backend = HAL_SPI_BACKEND_AUTO;
    config.max_hz = 15000000U;
    config.allow_sck_gap = true;
    fake.dma_supported[0] = false;
    fake.dma_supported[1] = true;
    CHECK(hal_spi_configure(second, &config) == HAL_SPI_OK);
    fake.actual_hz = 9375000U;

    message = (hal_spi_message_t){ .send_buf = tx, .recv_buf = rx, .length = 23U,
                                   .cs_take = true, .cs_release = true };
    CHECK(hal_spi_transfer_message(second, &message, 100U, NULL) == HAL_SPI_OK);
    CHECK(message.backend == HAL_SPI_BACKEND_POLLING);
    CHECK(fake.last_backend == BSP_SPI_PORT_BACKEND_POLLING);

    arm_before = fake.arm_count;
    message = (hal_spi_message_t){ .send_buf = tx, .recv_buf = rx, .length = 24U,
                                   .cs_take = true, .cs_release = true };
    CHECK(hal_spi_transfer_message(second, &message, 100U, NULL) == HAL_SPI_OK);
    CHECK(message.backend == HAL_SPI_BACKEND_DMA);
    CHECK(fake.last_backend == BSP_SPI_PORT_BACKEND_DMA);
    CHECK(fake.arm_count == arm_before + 1U);

    message = (hal_spi_message_t){ .send_buf = tx, .length = 12U, .cs_take = true };
    {
        hal_spi_message_t tail = { .send_buf = tx + 12, .length = 12U,
                                   .cs_release = true };
        message.next = &tail;
        CHECK(hal_spi_transfer_message(second, &message, 100U, NULL) == HAL_SPI_OK);
        CHECK(message.backend == HAL_SPI_BACKEND_POLLING);
        CHECK(tail.backend == HAL_SPI_BACKEND_DMA);
    }

    fake.prepare_result = BSP_SPI_PORT_ERROR_BUSY;
    fake.actual_hz = 16000000U;
    message = (hal_spi_message_t){ .send_buf = tx, .recv_buf = rx, .length = 32U,
                                   .cs_take = true, .cs_release = true };
    CHECK(hal_spi_transfer_message(second, &message, 100U, NULL) == HAL_SPI_OK);
    CHECK(message.backend == HAL_SPI_BACKEND_POLLING);

    fake.actual_hz = 9375000U;
    message.length = 24U;
    CHECK(hal_spi_transfer_message(second, &message, 100U, NULL) == HAL_SPI_ERROR_BUSY);
    CHECK(!fake.cs_asserted);
    fake.prepare_result = BSP_SPI_PORT_OK;

    message = (hal_spi_message_t){ .send_buf = tx, .recv_buf = rx, .length = 24U,
                                   .cs_take = true, .cs_release = true };
    CHECK(hal_spi_transfer_message_backend(second, &message, HAL_SPI_BACKEND_POLLING,
                                           100U, NULL) == HAL_SPI_OK);
    CHECK(message.backend == HAL_SPI_BACKEND_POLLING);

    clear_events();
    CHECK(hal_spi_transfer_message_backend(second, &message, HAL_SPI_BACKEND_IRQ,
                                           100U, NULL) == HAL_SPI_ERROR_NOT_SUPPORTED);
    CHECK(strchr(fake.events, 'A') == NULL);

    /* DMA capability follows BSP configuration, not the logical device index. */
    fake.dma_supported[0] = true;
    fake.dma_supported[1] = false;
    fake.actual_hz = 9375000U;
    CHECK(hal_spi_configure(first, &config) == HAL_SPI_OK);
    message = (hal_spi_message_t){ .send_buf = tx, .recv_buf = rx, .length = 32U,
                                   .cs_take = true, .cs_release = true };
    CHECK(hal_spi_transfer_message(first, &message, 100U, NULL) == HAL_SPI_OK);
    CHECK(message.backend == HAL_SPI_BACKEND_DMA);
    CHECK(fake.last_backend == BSP_SPI_PORT_BACKEND_DMA);

    CHECK(hal_spi_transfer_message_backend(second, &message, HAL_SPI_BACKEND_DMA,
                                           100U, NULL) == HAL_SPI_ERROR_NOT_SUPPORTED);

    fake.dma_supported[0] = false;
    fake.dma_supported[1] = false;
    fake.actual_hz = 0U;
    return 0;
}

static int closed_during_wait;

static void close_from_other_task(void)
{
    current_task = &tasks[1];
    closed_during_wait = (hal_spi_deinit(first) == HAL_SPI_OK) &&
                         (hal_spi_close(first) == HAL_SPI_OK);
    current_task = &tasks[0];
}

static int test_lifecycle(void)
{
    size_t n;

    scheduler = taskSCHEDULER_NOT_STARTED;
    clear_events();
    CHECK(hal_spi_take_bus(first, 100U) == HAL_SPI_OK);
    CHECK(hal_spi_transfer(first, NULL, NULL, 1U, 100U, &n) == HAL_SPI_OK);
    CHECK(hal_spi_release_bus(first) == HAL_SPI_OK);
    CHECK(strchr(fake.events, 'L') == NULL && strchr(fake.events, 'U') == NULL);
    scheduler = taskSCHEDULER_RUNNING;

    inside_isr = pdTRUE;
    CHECK(hal_spi_take_bus(first, 100U) == HAL_SPI_ERROR_STATE);
    inside_isr = pdFALSE;
    scheduler = taskSCHEDULER_SUSPENDED;
    CHECK(hal_spi_transfer(first, NULL, NULL, 1U, 100U, &n) == HAL_SPI_ERROR_STATE);
    scheduler = taskSCHEDULER_RUNNING;

    CHECK(hal_spi_close(first) == HAL_SPI_ERROR_STATE);
    CHECK(hal_spi_take_bus(first, 100U) == HAL_SPI_OK);
    CHECK(hal_spi_deinit(first) == HAL_SPI_ERROR_STATE);
    CHECK(hal_spi_release_bus(first) == HAL_SPI_OK);
    clear_events();
    before_lock = close_from_other_task;
    CHECK(hal_spi_take_bus(first, 100U) == HAL_SPI_ERROR_STATE);
    CHECK(closed_during_wait && strchr(fake.events, 'X') == NULL);
    current_task = &tasks[1];
    CHECK(hal_spi_take_bus(second, 100U) == HAL_SPI_OK);
    CHECK(hal_spi_release_bus(second) == HAL_SPI_OK);
    CHECK(hal_spi_deinit(second) == HAL_SPI_OK);
    CHECK(strchr(fake.events, 'X') != NULL);
    CHECK(hal_spi_close(second) == HAL_SPI_OK);
    return 0;
}

int main(void)
{
    if (test_device_switch_and_cs() ||
        test_compound_and_null_buffers() ||
        test_16_bit_rules() ||
        test_invalid_and_cycle_messages() ||
        test_lock_timeout_and_recovery() ||
        test_configure_failure_preserves_device_config() ||
        test_manual_cs_and_ownership() ||
        test_auto_backend_selection() ||
        test_lifecycle())
    {
        return 1;
    }
    puts("hal_spi_test: PASS");
    return 0;
}

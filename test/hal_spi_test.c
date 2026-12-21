#include "../HAL/landtower_hal_spi.h"

#include <stdio.h>
#include <string.h>

typedef struct
{
    uint32_t now_ms;
    uint32_t lock_advance_ms;
    uint32_t configure_advance_ms;
    uint32_t transfer_advance_ms;
    int lock_result;
    int configure_result;
    int transfer_result;
    int cs_assert_result;
    int cs_release_result;
    unsigned lock_calls;
    unsigned unlock_calls;
    unsigned configure_calls;
    unsigned transfer_calls;
    unsigned cs_calls;
    unsigned cs_assert_count;
    unsigned cs_release_count;
    bool cs_asserted;
    bool saw_dummy;
    bool saw_discard;
    bool saw_aligned_16;
    size_t last_length;
    uint32_t last_timeout_ms;
    hal_spi_config_t last_config;
    char events[128];
    size_t event_count;
} fake_spi_t;

static fake_spi_t *fake_from_bus(hal_spi_bus_t *bus)
{
    return (fake_spi_t *)bus->user_data;
}

static void fake_event(fake_spi_t *fake, char event)
{
    if (fake->event_count + 1U < sizeof(fake->events))
    {
        fake->events[fake->event_count++] = event;
        fake->events[fake->event_count] = '\0';
    }
}

static int fake_configure(hal_spi_bus_t *bus, const hal_spi_config_t *config,
                          uint32_t timeout_ms)
{
    fake_spi_t *fake = fake_from_bus(bus);

    ++fake->configure_calls;
    fake->last_config = *config;
    fake->last_timeout_ms = timeout_ms;
    fake_event(fake, 'C');
    fake->now_ms += fake->configure_advance_ms;
    return fake->configure_result;
}

static int fake_transfer(hal_spi_bus_t *bus, const void *send_buf,
                         void *recv_buf, size_t length, uint32_t timeout_ms)
{
    fake_spi_t *fake = fake_from_bus(bus);
    size_t i;

    ++fake->transfer_calls;
    fake->last_length = length;
    fake->last_timeout_ms = timeout_ms;
    fake->saw_dummy = (send_buf == NULL);
    fake->saw_discard = (recv_buf == NULL);
    if ((send_buf == NULL) && (recv_buf != NULL))
    {
        memset(recv_buf, 0x5a, length);
    }
    else if ((send_buf != NULL) && (recv_buf != NULL))
    {
        const unsigned char *send = (const unsigned char *)send_buf;
        unsigned char *recv = (unsigned char *)recv_buf;
        for (i = 0U; i < length; ++i)
        {
            recv[i] = (unsigned char)(send[i] ^ 0xffU);
        }
    }
    fake_event(fake, 'T');
    fake->now_ms += fake->transfer_advance_ms;
    return fake->transfer_result;
}

static int fake_set_cs(hal_spi_device_t *device, bool asserted)
{
    fake_spi_t *fake = fake_from_bus(device->bus);

    ++fake->cs_calls;
    fake->cs_asserted = asserted;
    if (asserted)
    {
        ++fake->cs_assert_count;
        fake_event(fake, 'A');
        return fake->cs_assert_result;
    }

    ++fake->cs_release_count;
    fake_event(fake, 'D');
    return fake->cs_release_result;
}

static int fake_lock(hal_spi_bus_t *bus, uint32_t timeout_ms)
{
    fake_spi_t *fake = fake_from_bus(bus);

    ++fake->lock_calls;
    fake->last_timeout_ms = timeout_ms;
    fake_event(fake, 'L');
    fake->now_ms += fake->lock_advance_ms;
    return fake->lock_result;
}

static void fake_unlock(hal_spi_bus_t *bus)
{
    fake_spi_t *fake = fake_from_bus(bus);

    ++fake->unlock_calls;
    fake_event(fake, 'U');
}

static uint32_t fake_get_time_ms(hal_spi_bus_t *bus)
{
    return fake_from_bus(bus)->now_ms;
}

static const hal_spi_ops_t fake_ops =
{
    .configure = fake_configure,
    .transfer = fake_transfer,
    .set_cs = fake_set_cs,
    .lock = fake_lock,
    .unlock = fake_unlock,
    .get_time_ms = fake_get_time_ms
};

static void fake_init(fake_spi_t *fake, hal_spi_bus_t *bus,
                      hal_spi_device_t *device)
{
    hal_spi_config_t config =
    {
        .mode = HAL_SPI_MODE_0,
        .role = HAL_SPI_ROLE_MASTER,
        .data_width = 8U,
        .lsb_first = false,
        .cs_active_high = false,
        .max_hz = 1000000U
    };

    memset(fake, 0, sizeof(*fake));
    memset(bus, 0, sizeof(*bus));
    memset(device, 0, sizeof(*device));
    fake->lock_result = HAL_SPI_OK;
    fake->configure_result = HAL_SPI_OK;
    fake->transfer_result = HAL_SPI_OK;
    fake->cs_assert_result = HAL_SPI_OK;
    fake->cs_release_result = HAL_SPI_OK;
    (void)hal_spi_bus_register(bus, "mock", &fake_ops, fake);
    (void)hal_spi_device_attach(device, "mock-device", bus, NULL);
    (void)hal_spi_configure(device, &config, 100U);
    fake->events[0] = '\0';
    fake->event_count = 0U;
    fake->configure_calls = 0U;
    fake->cs_calls = 0U;
    fake->lock_calls = 0U;
    fake->unlock_calls = 0U;
}

static int check(int condition, const char *name)
{
    if (!condition)
    {
        printf("FAIL: %s\n", name);
        return 1;
    }
    return 0;
}

static int test_device_switch_and_cs(void)
{
    fake_spi_t fake;
    hal_spi_bus_t bus;
    hal_spi_device_t first;
    hal_spi_device_t second;
    hal_spi_config_t first_config =
    {
        HAL_SPI_MODE_0, HAL_SPI_ROLE_MASTER, 8U, false, false, 1000000U
    };
    hal_spi_config_t second_config =
    {
        HAL_SPI_MODE_3, HAL_SPI_ROLE_MASTER, 8U, false, true, 2000000U
    };
    unsigned char tx[2] = { 0x12U, 0x34U };
    unsigned char rx[2] = { 0U, 0U };
    int failures = 0;

    fake_init(&fake, &bus, &first);
    (void)hal_spi_device_attach(&second, "second", &bus, NULL);
    failures += check(hal_spi_configure(&first, &first_config, 100U) == 0,
                      "first device configure");
    failures += check(hal_spi_transfer(&first, tx, rx, sizeof(tx), 100U) == 0,
                      "first device transfer");
    failures += check(hal_spi_configure(&second, &second_config, 100U) == 0,
                      "second device configure");
    failures += check(hal_spi_configure(&first, &first_config, 100U) == 0,
                      "switch back to first device");
    fake.configure_calls = 0U;
    fake.events[0] = '\0';
    fake.event_count = 0U;
    failures += check(hal_spi_transfer(&second, tx, rx, sizeof(tx), 100U) == 0,
                      "second device transfer");
    failures += check(fake.configure_calls == 1U, "device switch applies config");
    failures += check(strcmp(fake.events, "LCATDU") == 0,
                      "single transaction CS and lock order");
    failures += check(fake.last_config.mode == HAL_SPI_MODE_3 &&
                      fake.last_config.cs_active_high,
                      "second device config reached callback");
    return failures;
}

static int test_compound_and_null_buffers(void)
{
    fake_spi_t fake;
    hal_spi_bus_t bus;
    hal_spi_device_t device;
    unsigned char command[2] = { 0x9fU, 0U };
    unsigned char received[3] = { 0U, 0U, 0U };
    unsigned char sent[2] = { 1U, 2U };
    int failures = 0;

    fake_init(&fake, &bus, &device);
    fake.events[0] = '\0';
    fake.event_count = 0U;
    failures += check(hal_spi_send_then_recv(&device, command, sizeof(command),
                                             received, sizeof(received), 100U) == 0,
                      "compound send then receive");
    failures += check(strcmp(fake.events, "LATTDU") == 0,
                      "compound transfer holds CS");
    failures += check(received[0] == 0x5aU && fake.saw_dummy,
                      "NULL send uses dummy transfer");
    failures += check(hal_spi_send(&device, sent, sizeof(sent), 100U) == 0,
                      "send discards receive data");
    failures += check(fake.saw_discard, "NULL receive discards data");
    failures += check(hal_spi_recv(&device, NULL, 1U, 100U) == HAL_SPI_ERROR_INVALID,
                      "recv rejects NULL destination");
    return failures;
}

static int test_16_bit_rules(void)
{
    fake_spi_t fake;
    hal_spi_bus_t bus;
    hal_spi_device_t device;
    hal_spi_config_t config =
    {
        HAL_SPI_MODE_0, HAL_SPI_ROLE_MASTER, 16U, false, false, 1000000U
    };
    union
    {
        uint16_t words[2];
        unsigned char bytes[4];
    } aligned;
    unsigned char misaligned_storage[5] = { 0U };
    int failures = 0;

    fake_init(&fake, &bus, &device);
    failures += check(hal_spi_configure(&device, &config, 100U) == 0,
                      "16-bit configure");
    failures += check(hal_spi_transfer(&device, aligned.words, aligned.words,
                                       sizeof(aligned.words), 100U) == 0,
                      "aligned 16-bit transfer");
    failures += check(hal_spi_transfer(&device, aligned.words, aligned.words,
                                       3U, 100U) == HAL_SPI_ERROR_INVALID,
                      "odd 16-bit length rejected");
    failures += check(hal_spi_transfer(&device, &misaligned_storage[1], NULL,
                                       2U, 100U) == HAL_SPI_ERROR_INVALID,
                      "misaligned 16-bit buffer rejected");
    return failures;
}

static int test_invalid_and_cycle_messages(void)
{
    fake_spi_t fake;
    hal_spi_bus_t bus;
    hal_spi_device_t device;
    unsigned char byte = 0U;
    hal_spi_message_t invalid = { &byte, NULL, 1U, NULL, false, true };
    hal_spi_message_t first = { &byte, NULL, 1U, NULL, true, false };
    hal_spi_message_t second = { &byte, NULL, 1U, NULL, false, false };
    hal_spi_message_t take_twice = { &byte, NULL, 1U, NULL, true, false };
    hal_spi_message_t cycle = { &byte, NULL, 1U, NULL, true, true };
    int failures = 0;

    fake_init(&fake, &bus, &device);
    failures += check(hal_spi_transfer_message(&device, NULL, 100U) ==
                      HAL_SPI_ERROR_INVALID, "NULL message rejected");
    failures += check(hal_spi_transfer_message(&device, &invalid, 100U) ==
                      HAL_SPI_ERROR_INVALID, "message without CS take rejected");
    first.next = &second;
    failures += check(hal_spi_transfer_message(&device, &first, 100U) ==
                      HAL_SPI_ERROR_INVALID, "message without final CS release rejected");
    first.next = &take_twice;
    failures += check(hal_spi_transfer_message(&device, &first, 100U) ==
                      HAL_SPI_ERROR_INVALID, "double CS take rejected");
    cycle.next = &cycle;
    failures += check(hal_spi_transfer_message(&device, &cycle, 100U) ==
                      HAL_SPI_ERROR_INVALID, "cyclic message rejected");
    return failures;
}

static int test_lock_timeout_and_recovery(void)
{
    fake_spi_t fake;
    hal_spi_bus_t bus;
    hal_spi_device_t device;
    unsigned char byte = 0x33U;
    int failures = 0;

    fake_init(&fake, &bus, &device);
    fake.lock_result = HAL_SPI_ERROR_BUSY;
    failures += check(hal_spi_transfer(&device, &byte, NULL, 1U, 100U) ==
                      HAL_SPI_ERROR_BUSY, "lock failure propagated");
    failures += check(fake.unlock_calls == 0U && fake.transfer_calls == 0U,
                      "lock failure has no transfer or unlock");

    fake.lock_result = HAL_SPI_OK;
    fake.lock_advance_ms = 60U;
    fake.transfer_advance_ms = 40U;
    fake.events[0] = '\0';
    fake.event_count = 0U;
    failures += check(hal_spi_transfer(&device, &byte, NULL, 1U, 100U) ==
                      HAL_SPI_ERROR_TIMEOUT, "shared timeout budget enforced");
    failures += check(fake.last_timeout_ms <= 40U,
                      "remaining timeout passed to transfer");
    failures += check(!fake.cs_asserted && fake.cs_release_count > 0U,
                      "timeout deasserts CS");
    failures += check(fake.unlock_calls == 1U, "timeout releases bus");

    fake.transfer_advance_ms = 0U;
    fake.transfer_result = HAL_SPI_ERROR_IO;
    fake.cs_release_result = HAL_SPI_OK;
    fake.events[0] = '\0';
    fake.event_count = 0U;
    failures += check(hal_spi_transfer(&device, &byte, NULL, 1U, 100U) ==
                      HAL_SPI_ERROR_IO, "transfer failure propagated");
    failures += check(!fake.cs_asserted && fake.cs_release_count > 0U,
                      "transfer failure recovers CS");
    failures += check(!bus.current_config_valid, "transfer failure invalidates config");

    fake.transfer_result = HAL_SPI_OK;
    fake.cs_assert_result = HAL_SPI_ERROR_IO;
    fake.cs_release_result = HAL_SPI_OK;
    fake.cs_asserted = false;
    fake.cs_release_count = 0U;
    failures += check(hal_spi_transfer(&device, &byte, NULL, 1U, 100U) ==
                      HAL_SPI_ERROR_IO, "CS assert failure propagated");
    failures += check(!fake.cs_asserted && fake.cs_release_count > 0U,
                      "CS assert failure attempts deassertion");

    fake.cs_assert_result = HAL_SPI_OK;
    fake.cs_release_result = HAL_SPI_ERROR_IO;
    fake.cs_release_count = 0U;
    fake.cs_asserted = false;
    failures += check(hal_spi_transfer(&device, &byte, NULL, 1U, 100U) ==
                      HAL_SPI_ERROR_IO, "CS release failure propagated");
    failures += check(!fake.cs_asserted && fake.cs_release_count >= 2U,
                      "CS release failure retries deassertion");
    return failures;
}

static int test_configure_failure_preserves_device_config(void)
{
    fake_spi_t fake;
    hal_spi_bus_t bus;
    hal_spi_device_t device;
    hal_spi_config_t old_config =
    {
        HAL_SPI_MODE_0, HAL_SPI_ROLE_MASTER, 8U, false, false, 1000000U
    };
    hal_spi_config_t new_config =
    {
        HAL_SPI_MODE_2, HAL_SPI_ROLE_MASTER, 8U, true, true, 2000000U
    };
    int failures = 0;

    fake_init(&fake, &bus, &device);
    failures += check(hal_spi_configure(&device, &old_config, 100U) == 0,
                      "old config setup");
    fake.configure_result = HAL_SPI_ERROR_IO;
    failures += check(hal_spi_configure(&device, &new_config, 100U) ==
                      HAL_SPI_ERROR_IO, "configure failure propagated");
    failures += check(device.config.mode == old_config.mode &&
                      device.config.max_hz == old_config.max_hz &&
                      device.configured,
                      "failed configure preserves device config");
    failures += check(!bus.current_config_valid,
                      "failed configure invalidates bus cache");
    return failures;
}

int main(void)
{
    int failures = 0;

    failures += test_device_switch_and_cs();
    failures += test_compound_and_null_buffers();
    failures += test_16_bit_rules();
    failures += test_invalid_and_cycle_messages();
    failures += test_lock_timeout_and_recovery();
    failures += test_configure_failure_preserves_device_config();
    if (failures == 0)
    {
        puts("hal_spi_test: PASS");
    }
    else
    {
        printf("hal_spi_test: %d failure(s)\n", failures);
    }
    return failures != 0;
}

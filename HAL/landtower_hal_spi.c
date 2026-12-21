#include "landtower_hal_spi.h"

#include <stdint.h>

static bool hal_spi_config_is_valid(const hal_spi_config_t *config)
{
    if (config == NULL)
    {
        return false;
    }

    if (((unsigned)config->mode > (unsigned)HAL_SPI_MODE_3) ||
        ((config->role != HAL_SPI_ROLE_MASTER) &&
         (config->role != HAL_SPI_ROLE_SLAVE)) ||
        ((config->data_width != 8U) && (config->data_width != 16U)) ||
        (config->max_hz == 0U))
    {
        return false;
    }

    return true;
}

static bool hal_spi_config_equal(const hal_spi_config_t *left,
                                 const hal_spi_config_t *right)
{
    return (left->mode == right->mode) &&
           (left->role == right->role) &&
           (left->data_width == right->data_width) &&
           (left->lsb_first == right->lsb_first) &&
           (left->cs_active_high == right->cs_active_high) &&
           (left->max_hz == right->max_hz);
}

static int hal_spi_callback_result(int result)
{
    return (result <= 0) ? result : HAL_SPI_ERROR_IO;
}

static bool hal_spi_device_is_ready(const hal_spi_device_t *device)
{
    return (device != NULL) && device->attached && device->configured &&
           (device->bus != NULL) && device->bus->registered;
}

/* timeout_ms is measured from before bus lock acquisition. */
static int hal_spi_get_remaining_time(hal_spi_bus_t *bus,
                                      uint32_t start_ms,
                                      uint32_t timeout_ms,
                                      uint32_t *remaining_ms)
{
    uint32_t elapsed_ms = bus->ops->get_time_ms(bus) - start_ms;

    if (elapsed_ms >= timeout_ms)
    {
        *remaining_ms = 0U;
        return HAL_SPI_ERROR_TIMEOUT;
    }

    *remaining_ms = timeout_ms - elapsed_ms;
    return HAL_SPI_OK;
}

static int hal_spi_lock_bus(hal_spi_bus_t *bus, uint32_t start_ms,
                            uint32_t timeout_ms)
{
    uint32_t remaining_ms;
    int result = hal_spi_get_remaining_time(bus, start_ms, timeout_ms,
                                            &remaining_ms);

    if (result != HAL_SPI_OK)
    {
        return result;
    }

    return hal_spi_callback_result(bus->ops->lock(bus, remaining_ms));
}

static bool hal_spi_buffer_alignment_is_valid(const void *buffer,
                                               uint8_t data_width)
{
    if ((buffer == NULL) || (data_width == 8U))
    {
        return true;
    }

    return (((uintptr_t)buffer & (uintptr_t)1U) == 0U);
}

static int hal_spi_validate_message_list(const hal_spi_device_t *device,
                                         const hal_spi_message_t *message,
                                         uint32_t start_ms,
                                         uint32_t timeout_ms)
{
    bool cs_asserted = false;
    const hal_spi_message_t *current;
    const hal_spi_message_t *slow = message;
    const hal_spi_message_t *fast = message;
    uint32_t remaining_ms;

    if ((device == NULL) || (message == NULL))
    {
        return HAL_SPI_ERROR_INVALID;
    }

    for (current = message; current != NULL; current = current->next)
    {
        int result = hal_spi_get_remaining_time(device->bus, start_ms,
                                                 timeout_ms, &remaining_ms);
        if (result != HAL_SPI_OK)
        {
            return result;
        }

        if ((fast != NULL) && (fast->next != NULL))
        {
            slow = slow->next;
            fast = fast->next->next;
            if (slow == fast)
            {
                return HAL_SPI_ERROR_INVALID;
            }
        }
        else
        {
            fast = NULL;
        }

        if (current->length == 0U)
        {
            return HAL_SPI_ERROR_INVALID;
        }

        if (!hal_spi_buffer_alignment_is_valid(current->send_buf,
                                                device->config.data_width) ||
            !hal_spi_buffer_alignment_is_valid(current->recv_buf,
                                                device->config.data_width))
        {
            return HAL_SPI_ERROR_INVALID;
        }

        if ((device->config.data_width == 16U) &&
            ((current->length & 1U) != 0U))
        {
            return HAL_SPI_ERROR_INVALID;
        }

        if (current->cs_take)
        {
            if (cs_asserted)
            {
                return HAL_SPI_ERROR_INVALID;
            }
            cs_asserted = true;
        }
        else if (!cs_asserted)
        {
            return HAL_SPI_ERROR_INVALID;
        }

        if (current->cs_release)
        {
            if (!cs_asserted)
            {
                return HAL_SPI_ERROR_INVALID;
            }
            cs_asserted = false;
        }
    }

    return cs_asserted ? HAL_SPI_ERROR_INVALID : HAL_SPI_OK;
}

int hal_spi_bus_register(hal_spi_bus_t *bus, const char *name,
                         const hal_spi_ops_t *ops, void *user_data)
{
    if ((bus == NULL) || (name == NULL) || (ops == NULL) ||
        (ops->configure == NULL) || (ops->transfer == NULL) ||
        (ops->set_cs == NULL) || (ops->lock == NULL) ||
        (ops->unlock == NULL) || (ops->get_time_ms == NULL))
    {
        return HAL_SPI_ERROR_INVALID;
    }

    bus->name = name;
    bus->ops = ops;
    bus->user_data = user_data;
    bus->current_config_valid = false;
    bus->registered = true;
    return HAL_SPI_OK;
}

int hal_spi_device_attach(hal_spi_device_t *device, const char *name,
                          hal_spi_bus_t *bus, void *cs_user_data)
{
    if ((device == NULL) || (name == NULL) || (bus == NULL) || !bus->registered)
    {
        return HAL_SPI_ERROR_INVALID;
    }

    device->name = name;
    device->bus = bus;
    device->cs_user_data = cs_user_data;
    device->attached = true;
    device->configured = false;
    return HAL_SPI_OK;
}

int hal_spi_configure(hal_spi_device_t *device,
                      const hal_spi_config_t *config, uint32_t timeout_ms)
{
    hal_spi_bus_t *bus;
    uint32_t start_ms;
    uint32_t remaining_ms;
    hal_spi_config_t previous_config;
    bool previously_configured;
    int result;

    if ((device == NULL) || !device->attached || (device->bus == NULL) ||
        !device->bus->registered)
    {
        return HAL_SPI_ERROR_STATE;
    }
    if (!hal_spi_config_is_valid(config) || (timeout_ms == 0U))
    {
        return HAL_SPI_ERROR_INVALID;
    }

    bus = device->bus;
    start_ms = bus->ops->get_time_ms(bus);
    result = hal_spi_lock_bus(bus, start_ms, timeout_ms);
    if (result != HAL_SPI_OK)
    {
        return result;
    }

    result = hal_spi_get_remaining_time(bus, start_ms, timeout_ms,
                                        &remaining_ms);
    if (result != HAL_SPI_OK)
    {
        goto cleanup;
    }

    /* A failed hardware configure may have partially changed the controller. */
    bus->current_config_valid = false;
    result = hal_spi_callback_result(
        bus->ops->configure(bus, config, remaining_ms));
    if (result != HAL_SPI_OK)
    {
        goto cleanup;
    }
    result = hal_spi_get_remaining_time(bus, start_ms, timeout_ms,
                                        &remaining_ms);
    if (result != HAL_SPI_OK)
    {
        goto cleanup;
    }

    previously_configured = device->configured;
    if (previously_configured)
    {
        previous_config = device->config;
    }
    device->config = *config;
    result = hal_spi_callback_result(bus->ops->set_cs(device, false));
    if (result == HAL_SPI_OK)
    {
        result = hal_spi_get_remaining_time(bus, start_ms, timeout_ms,
                                            &remaining_ms);
    }
    if (result != HAL_SPI_OK)
    {
        if (previously_configured)
        {
            device->config = previous_config;
            /* Restore the previous idle polarity when configuration fails. */
            (void)bus->ops->set_cs(device, false);
        }
        goto cleanup;
    }

    device->configured = true;
    bus->current_config = *config;
    bus->current_config_valid = true;

cleanup:
    bus->ops->unlock(bus);
    return result;
}

int hal_spi_transfer_message(hal_spi_device_t *device,
                             const hal_spi_message_t *message,
                             uint32_t timeout_ms)
{
    hal_spi_bus_t *bus;
    const hal_spi_message_t *current;
    uint32_t start_ms;
    uint32_t remaining_ms;
    bool cs_may_be_asserted = false;
    int result;

    if (!hal_spi_device_is_ready(device) || (message == NULL) ||
        (timeout_ms == 0U))
    {
        return HAL_SPI_ERROR_INVALID;
    }

    bus = device->bus;
    start_ms = bus->ops->get_time_ms(bus);
    result = hal_spi_lock_bus(bus, start_ms, timeout_ms);
    if (result != HAL_SPI_OK)
    {
        return result;
    }

    result = hal_spi_validate_message_list(device, message, start_ms, timeout_ms);
    if (result != HAL_SPI_OK)
    {
        goto cleanup;
    }

    result = hal_spi_get_remaining_time(bus, start_ms, timeout_ms,
                                        &remaining_ms);
    if (result != HAL_SPI_OK)
    {
        goto cleanup;
    }

    if (!bus->current_config_valid ||
        !hal_spi_config_equal(&bus->current_config, &device->config))
    {
        result = hal_spi_callback_result(
            bus->ops->configure(bus, &device->config, remaining_ms));
        if (result != HAL_SPI_OK)
        {
            bus->current_config_valid = false;
            goto cleanup;
        }
        bus->current_config = device->config;
        bus->current_config_valid = true;

        result = hal_spi_get_remaining_time(bus, start_ms, timeout_ms,
                                            &remaining_ms);
        if (result != HAL_SPI_OK)
        {
            goto cleanup;
        }
    }

    for (current = message; current != NULL; current = current->next)
    {
        if (current->cs_take)
        {
            result = hal_spi_get_remaining_time(bus, start_ms, timeout_ms,
                                                &remaining_ms);
            if (result != HAL_SPI_OK)
            {
                goto cleanup;
            }

            cs_may_be_asserted = true;
            result = hal_spi_callback_result(bus->ops->set_cs(device, true));
            if (result != HAL_SPI_OK)
            {
                goto cleanup;
            }

            result = hal_spi_get_remaining_time(bus, start_ms, timeout_ms,
                                                &remaining_ms);
            if (result != HAL_SPI_OK)
            {
                goto cleanup;
            }
        }

        result = hal_spi_get_remaining_time(bus, start_ms, timeout_ms,
                                            &remaining_ms);
        if (result != HAL_SPI_OK)
        {
            goto cleanup;
        }

        result = hal_spi_callback_result(
            bus->ops->transfer(bus, current->send_buf, current->recv_buf,
                               current->length, remaining_ms));
        if (result != HAL_SPI_OK)
        {
            bus->current_config_valid = false;
            goto cleanup;
        }

        result = hal_spi_get_remaining_time(bus, start_ms, timeout_ms,
                                            &remaining_ms);
        if (result != HAL_SPI_OK)
        {
            goto cleanup;
        }

        if (current->cs_release)
        {
            result = hal_spi_callback_result(bus->ops->set_cs(device, false));
            if (result != HAL_SPI_OK)
            {
                goto cleanup;
            }
            cs_may_be_asserted = false;
        }
    }

    result = hal_spi_get_remaining_time(bus, start_ms, timeout_ms,
                                        &remaining_ms);

cleanup:
    if (cs_may_be_asserted)
    {
        int cleanup_result = hal_spi_callback_result(bus->ops->set_cs(device, false));
        if ((result == HAL_SPI_OK) && (cleanup_result != HAL_SPI_OK))
        {
            result = cleanup_result;
        }
    }
    bus->ops->unlock(bus);

    return result;
}

int hal_spi_transfer(hal_spi_device_t *device, const void *send_buf,
                     void *recv_buf, size_t length, uint32_t timeout_ms)
{
    hal_spi_message_t message;

    message.send_buf = send_buf;
    message.recv_buf = recv_buf;
    message.length = length;
    message.next = NULL;
    message.cs_take = true;
    message.cs_release = true;

    return hal_spi_transfer_message(device, &message, timeout_ms);
}

int hal_spi_send(hal_spi_device_t *device, const void *buf,
                 size_t length, uint32_t timeout_ms)
{
    return hal_spi_transfer(device, buf, NULL, length, timeout_ms);
}

int hal_spi_recv(hal_spi_device_t *device, void *buf,
                 size_t length, uint32_t timeout_ms)
{
    if (buf == NULL)
    {
        return HAL_SPI_ERROR_INVALID;
    }

    return hal_spi_transfer(device, NULL, buf, length, timeout_ms);
}

int hal_spi_send_then_recv(hal_spi_device_t *device,
                           const void *send_buf, size_t send_length,
                           void *recv_buf, size_t recv_length,
                           uint32_t timeout_ms)
{
    hal_spi_message_t receive_message = {
        .send_buf = NULL,
        .recv_buf = recv_buf,
        .length = recv_length,
        .next = NULL,
        .cs_take = false,
        .cs_release = true
    };
    hal_spi_message_t send_message = {
        .send_buf = send_buf,
        .recv_buf = NULL,
        .length = send_length,
        .next = &receive_message,
        .cs_take = true,
        .cs_release = false
    };

    if ((send_buf == NULL) || (recv_buf == NULL))
    {
        return HAL_SPI_ERROR_INVALID;
    }

    return hal_spi_transfer_message(device, &send_message, timeout_ms);
}

int hal_spi_send_then_send(hal_spi_device_t *device,
                           const void *first_buf, size_t first_length,
                           const void *second_buf, size_t second_length,
                           uint32_t timeout_ms)
{
    hal_spi_message_t second_message = {
        .send_buf = second_buf,
        .recv_buf = NULL,
        .length = second_length,
        .next = NULL,
        .cs_take = false,
        .cs_release = true
    };
    hal_spi_message_t first_message = {
        .send_buf = first_buf,
        .recv_buf = NULL,
        .length = first_length,
        .next = &second_message,
        .cs_take = true,
        .cs_release = false
    };

    if ((first_buf == NULL) || (second_buf == NULL))
    {
        return HAL_SPI_ERROR_INVALID;
    }

    return hal_spi_transfer_message(device, &first_message, timeout_ms);
}

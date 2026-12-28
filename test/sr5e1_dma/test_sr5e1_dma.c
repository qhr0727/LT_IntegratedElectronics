#include "hal_dma.h"
#include "sr5e1_dma.h"
#include "sr5e1_internal.h"
#include "sr5e1xx.h"

#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

DMA_TypeDef test_dma1;
DMA_TypeDef test_dma2;
DMA_Stream_TypeDef test_streams[16];
DMAMUX_Channel_TypeDef test_muxes[16];
UART_TypeDef test_uart3;

static struct
{
    int32_t irq;
    void (*handler)(void);
    bool active;
} test_irq_owners[16];

static hal_dma_event_t test_last_event;
static uint32_t test_last_errors;
static unsigned test_callback_count;

uint32_t SR5E1_Lock(void)
{
    return 0U;
}

void SR5E1_Unlock(uint32_t key)
{
    (void)key;
}

void SR5E1_Barrier(void)
{
}

bool SR5E1_ValidPriority(uint8_t priority)
{
    return priority < 16U;
}

bool SR5E1_DmaReady(uint16_t logical_channel)
{
    return logical_channel < 16U;
}

bool SR5E1_EnableIrq(int32_t irq, void (*handler)(void), uint8_t priority)
{
    size_t i;
    (void)priority;
    for (i = 0U; i < sizeof(test_irq_owners) / sizeof(test_irq_owners[0]); ++i)
    {
        if (test_irq_owners[i].active && (test_irq_owners[i].irq == irq))
        {
            return test_irq_owners[i].handler == handler;
        }
    }
    for (i = 0U; i < sizeof(test_irq_owners) / sizeof(test_irq_owners[0]); ++i)
    {
        if (!test_irq_owners[i].active)
        {
            test_irq_owners[i].irq = irq;
            test_irq_owners[i].handler = handler;
            test_irq_owners[i].active = true;
            return true;
        }
    }
    return false;
}

void SR5E1_DisableIrq(int32_t irq, void (*handler)(void))
{
    size_t i;
    for (i = 0U; i < sizeof(test_irq_owners) / sizeof(test_irq_owners[0]); ++i)
    {
        if (test_irq_owners[i].active && (test_irq_owners[i].irq == irq) &&
            (test_irq_owners[i].handler == handler))
        {
            test_irq_owners[i].active = false;
        }
    }
}

static void OnDmaEvent(hal_dma_t *handle,
                       hal_dma_event_t event,
                       uint32_t errors,
                       void *user_data)
{
    (void)handle;
    assert(user_data == (void *)(uintptr_t)0x1234U);
    test_last_event = event;
    test_last_errors = errors;
    ++test_callback_count;
}

static void ClearModel(void)
{
    test_dma1 = (DMA_TypeDef){0};
    test_dma2 = (DMA_TypeDef){0};
    test_uart3 = (UART_TypeDef){0};
    for (size_t i = 0U; i < 16U; ++i)
    {
        test_streams[i] = (DMA_Stream_TypeDef){0};
        test_muxes[i] = (DMAMUX_Channel_TypeDef){0};
    }
    memset(test_irq_owners, 0, sizeof(test_irq_owners));
    test_callback_count = 0U;
    test_last_errors = 0U;
}

#if defined(SR5E1_DMA1_SDK)
static void TestSdkDma1Reservation(void)
{
    hal_dma_capabilities_t caps;
    hal_dma_t *dma = NULL;
    for (uint16_t channel = 0U; channel < 8U; ++channel)
    {
        assert(hal_dma_get_capabilities(channel, &caps) == HAL_STATUS_INVALID_PARAM);
        assert(hal_dma_init(channel, &dma) == HAL_STATUS_BUSY);
        assert(dma == NULL);
    }
    for (uint16_t channel = 8U; channel < 16U; ++channel)
    {
        assert(hal_dma_get_capabilities(channel, &caps) == HAL_STATUS_OK);
        assert(hal_dma_init(channel, &dma) == HAL_STATUS_OK);
        assert(hal_dma_deinit(dma) == HAL_STATUS_OK);
    }
}
#else
static void TestCircularReceiveAndStop(void)
{
    hal_dma_t *dma = NULL;
    hal_dma_t *duplicate = NULL;
    hal_dma_capabilities_t caps;
    hal_dma_config_t config = {
        .direction = HAL_DMA_PERIPHERAL_TO_MEMORY,
        .mode = HAL_DMA_MODE_CIRCULAR,
        .width = HAL_DMA_WIDTH_8,
        .peripheral = { .address = 0x40004424U, .request = 28U },
        .irq_priority = 4U,
        .notify_half = true,
    };
    uint8_t receive[8];
    hal_dma_transfer_t transfer = { .src = NULL, .dst = receive, .count = sizeof(receive) };
    size_t remaining = 99U;
    hal_dma_status_t status;

    config.peripheral.address = (uintptr_t)&test_uart3.RDR;
    assert(hal_dma_get_capabilities(0U, &caps) == HAL_STATUS_OK);
    assert(caps.memory_to_memory && caps.peripheral_to_memory && caps.memory_to_peripheral);
    assert(caps.circular && caps.half_event && caps.remaining && (caps.max_count == UINT16_MAX));
    assert(hal_dma_get_capabilities(16U, &caps) == HAL_STATUS_INVALID_PARAM);
    assert(hal_dma_init(16U, &dma) == HAL_STATUS_INVALID_PARAM);
    assert(hal_dma_init(0U, &dma) == HAL_STATUS_OK);
    assert(hal_dma_init(0U, &duplicate) == HAL_STATUS_BUSY);
    assert(hal_dma_register_callback(dma, OnDmaEvent, (void *)(uintptr_t)0x1234U) == HAL_STATUS_OK);
    assert(hal_dma_config_channel(dma, &config) == HAL_STATUS_OK);
    assert(hal_dma_start(dma, &transfer) == HAL_STATUS_OK);
    assert(test_streams[0].SxNDTR == 8U);
    assert(test_streams[0].SxPAR == (uint32_t)(uintptr_t)&test_uart3.RDR);
    assert(test_streams[0].SxM0AR == (uint32_t)(uintptr_t)receive);
    assert((test_streams[0].SxCR & (DMA_SxCR_EN | DMA_SxCR_CIRC | DMA_SxCR_HTIE)) ==
           (DMA_SxCR_EN | DMA_SxCR_CIRC | DMA_SxCR_HTIE));
    assert(test_muxes[0].CCR == 28U);
    test_uart3.ISR = UART_ISR_RXNE_RXFNE;
    assert(hal_dma_get_stable_remaining(dma, &remaining) == HAL_STATUS_BUSY);
    test_uart3.ISR = 0U;
    assert(hal_dma_get_stable_remaining(dma, &remaining) == HAL_STATUS_OK);
    assert(remaining == 8U);

    test_dma1.LISR = 1UL << 4U;
    Vector6C();
    assert(test_callback_count == 1U);
    assert(test_last_event == HAL_DMA_EVENT_HALF);
    test_dma1.LISR = 0U; /* model W1C completion after handler writes LIFCR */
    test_streams[0].SxNDTR = 8U;
    test_dma1.LISR = 1UL << 5U;
    Vector6C();
    assert(test_callback_count == 2U);
    assert(test_last_event == HAL_DMA_EVENT_COMPLETE);
    assert(test_streams[0].SxCR & DMA_SxCR_EN); /* circular transfer stays owned */
    assert(hal_dma_get_status(dma, &status) == HAL_STATUS_OK);
    assert(status.state == HAL_DMA_STATE_RUNNING);

    assert(hal_dma_block_requests(dma) == HAL_STATUS_OK);
    assert(test_muxes[0].CCR == 0U);
    assert((test_streams[0].SxCR & DMA_SxCR_EN) == 0U);
    assert(hal_dma_stop(dma) == HAL_STATUS_OK);
    assert(hal_dma_get_status(dma, &status) == HAL_STATUS_OK);
    assert(status.state == HAL_DMA_STATE_READY);
    transfer.count = 7U;
    assert(hal_dma_start(dma, &transfer) == HAL_STATUS_INVALID_PARAM);
    assert(hal_dma_unregister_callback(dma) == HAL_STATUS_OK);
    assert(hal_dma_deinit(dma) == HAL_STATUS_OK);
}
#endif

static void TestErrorAndDma2Mapping(void)
{
    hal_dma_t *dma = NULL;
    hal_dma_config_t config = {
        .direction = HAL_DMA_MEMORY_TO_PERIPHERAL,
        .mode = HAL_DMA_MODE_NORMAL,
        .width = HAL_DMA_WIDTH_8,
        .peripheral = { .address = 0x40004428U, .request = 29U },
        .irq_priority = 5U,
        .notify_half = false,
    };
    const uint8_t transmit[4] = { 1U, 2U, 3U, 4U };
    hal_dma_transfer_t transfer = { .src = transmit, .dst = NULL, .count = sizeof(transmit) };
    hal_dma_status_t status;
    size_t remaining = 0U;

    config.peripheral.address = (uintptr_t)&test_uart3.TDR;
    assert(hal_dma_init(8U, &dma) == HAL_STATUS_OK);
    assert(hal_dma_register_callback(dma, OnDmaEvent, (void *)(uintptr_t)0x1234U) == HAL_STATUS_OK);
    assert(hal_dma_config_channel(dma, &config) == HAL_STATUS_OK);
    assert(hal_dma_start(dma, &transfer) == HAL_STATUS_OK);
    assert(test_muxes[8].CCR == 29U);
    assert(test_streams[8].SxPAR == (uint32_t)(uintptr_t)&test_uart3.TDR);
    assert(test_streams[8].SxM0AR == (uint32_t)(uintptr_t)transmit);
    assert(test_streams[8].SxNDTR == 4U);

    test_dma2.LISR = 1UL << 3U;
    Vector120();
    assert(test_callback_count == 1U);
    assert(test_last_event == HAL_DMA_EVENT_ERROR_PENDING);
    assert(test_last_errors == HAL_DMA_ERR_TRANSFER);
    assert(hal_dma_get_status(dma, &status) == HAL_STATUS_OK);
    assert(status.state == HAL_DMA_STATE_RUNNING);
    assert(status.errors == HAL_DMA_ERR_TRANSFER);
    test_streams[8].SxCR &= ~DMA_SxCR_EN; /* delayed hardware quiescence */
    assert(hal_dma_stop(dma) == HAL_STATUS_OK);
    assert(test_callback_count == 1U); /* no second error callback after pending */
    assert(hal_dma_get_status(dma, &status) == HAL_STATUS_OK);
    assert(status.state == HAL_DMA_STATE_ERROR);
    assert(hal_dma_get_stable_remaining(dma, &remaining) == HAL_STATUS_ERROR);
    assert(hal_dma_deinit(dma) == HAL_STATUS_OK);

    config.irq_priority = 6U;
    assert(hal_dma_init(9U, &dma) == HAL_STATUS_OK);
    assert(hal_dma_register_callback(dma, OnDmaEvent, (void *)(uintptr_t)0x1234U) == HAL_STATUS_OK);
    assert(hal_dma_config_channel(dma, &config) == HAL_STATUS_OK);
    assert(hal_dma_start(dma, &transfer) == HAL_STATUS_OK);
    test_streams[9].SxCR &= ~DMA_SxCR_EN; /* hardware stopped before IRQ */
    test_dma2.LISR = 1UL << 9U; /* DMA2 Stream1 TE flag */
    Vector124();
    assert(test_callback_count == 2U);
    assert(test_last_event == HAL_DMA_EVENT_ERROR);
    assert(hal_dma_get_status(dma, &status) == HAL_STATUS_OK);
    assert(status.state == HAL_DMA_STATE_ERROR);
    assert(hal_dma_deinit(dma) == HAL_STATUS_OK);
}

static void TestRequestDirectionValidation(void)
{
    hal_dma_t *dma = NULL;
    const hal_dma_config_t mismatched_uart_rx = {
        .direction = HAL_DMA_MEMORY_TO_PERIPHERAL,
        .mode = HAL_DMA_MODE_NORMAL,
        .width = HAL_DMA_WIDTH_8,
        .peripheral = { .address = 0x40004424U, .request = 28U },
        .irq_priority = 4U,
        .notify_half = false,
    };

    assert(hal_dma_init(9U, &dma) == HAL_STATUS_OK);
    assert(hal_dma_config_channel(dma, &mismatched_uart_rx) == HAL_STATUS_INVALID_PARAM);
    assert(hal_dma_deinit(dma) == HAL_STATUS_OK);

    hal_dma_config_t unknown_request = mismatched_uart_rx;
    unknown_request.direction = HAL_DMA_PERIPHERAL_TO_MEMORY;
    unknown_request.peripheral.request = 30U;
    unknown_request.peripheral.address = (uintptr_t)&test_uart3.RDR;
    assert(hal_dma_init(9U, &dma) == HAL_STATUS_OK);
    assert(hal_dma_config_channel(dma, &unknown_request) == HAL_STATUS_NOT_SUPPORTED);
    assert(hal_dma_deinit(dma) == HAL_STATUS_OK);
}

int main(void)
{
    ClearModel();
#if defined(SR5E1_DMA1_SDK)
    TestSdkDma1Reservation();
#else
    TestCircularReceiveAndStop();
#endif
    ClearModel();
    TestErrorAndDma2Mapping();
    ClearModel();
    TestRequestDirectionValidation();
    puts("SR5E1 DMA register-model tests passed");
    return 0;
}

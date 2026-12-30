/**
 * @file sr5e1_internal.h
 * @brief SR5E1 PORT private platform contract. This header is not a public HAL API.
 */
#ifndef BSP_HAL_SR5E1_INTERNAL_H
#define BSP_HAL_SR5E1_INTERNAL_H

#include <stdbool.h>
#include <stdint.h>

/**
 * @brief Bind clocks provided by the boot platform and start the PORT microsecond timer.
 *
 * Call after the system clock tree is stable and before any timed HAL operation.
 * `timer2_clock_hz` is the effective TIM2 input clock, including APB timer doubling.
 * The PORT owns TIM2 after success.
 */
bool SR5E1_PortInit(uint32_t uart_clock_hz,
                    uint32_t can_clock_hz,
                    uint32_t timer2_clock_hz);

/** Bind the SPI4 kernel clock at startup, before initializing the controller. */
bool SR5E1_SpiBindClock(uint32_t spi4_clock_hz);
uint32_t SR5E1_SpiClockHz(uint16_t instance);
bool SR5E1_SpiReady(uint16_t instance);
bool SR5E1_SpiReset(uint16_t instance);
/** SPI4 uses PG5/PG6/PG7 AF5 and active-low GPIO CS on PG8. */
bool SR5E1_SpiConfigurePins(uint16_t instance);
void SR5E1_SpiChipSelect(bool asserted);

uint32_t SR5E1_Lock(void);
void SR5E1_Unlock(uint32_t key);
void SR5E1_Barrier(void);
bool SR5E1_ValidPriority(uint8_t priority);
bool SR5E1_TimeReady(void);
uint32_t SR5E1_NowUs(void);
uint32_t SR5E1_UartClockHz(uint16_t instance);
uint32_t SR5E1_CanClockHz(uint16_t instance);
bool SR5E1_UartReady(uint16_t instance);
bool SR5E1_UartOwnsPin(uint16_t port, uint16_t pin);
bool SR5E1_DmaReady(uint16_t logical_channel);
bool SR5E1_CanReady(uint16_t instance);
/** Fixed bus routes owned by this port, including the GPIO-driven SPI4 CS. */
bool SR5E1_IsBusPin(uint16_t port, uint16_t pin);
bool SR5E1_ConfigurePin(uint16_t port,
                        uint16_t pin,
                        uint8_t af,
                        bool output,
                        bool pull_up);
bool SR5E1_EnableIrq(int32_t irq,
                     void (*handler)(void),
                     uint8_t priority);
void SR5E1_DisableIrq(int32_t irq, void (*handler)(void));

#endif /* BSP_HAL_SR5E1_INTERNAL_H */

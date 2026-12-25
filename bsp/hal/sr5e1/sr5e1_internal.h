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

uint32_t SR5E1_Lock(void);
void SR5E1_Unlock(uint32_t key);
void SR5E1_Barrier(void);
bool SR5E1_ValidPriority(uint8_t priority);
bool SR5E1_TimeReady(void);
uint32_t SR5E1_NowUs(void);
uint32_t SR5E1_UartClockHz(uint16_t instance);
uint32_t SR5E1_CanClockHz(uint16_t instance);
bool SR5E1_UartReady(uint16_t instance);
bool SR5E1_DmaReady(uint16_t logical_channel);
bool SR5E1_CanReady(uint16_t instance);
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

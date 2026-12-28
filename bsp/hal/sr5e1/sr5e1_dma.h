/**
 * @file sr5e1_dma.h
 * @brief SR5E1 DMA interrupt entry points.
 *
 * This is a PORT-private header. The startup/vector integration installs these
 * handlers through sr5e1_port.c. Logical channels 0..7 map to DMA1 streams
 * 0..7, and 8..15 map to DMA2 streams 0..7. Where SR5E1_DMA1_SDK is
 * defined, the SDK owns DMA1 streams and their interrupt vectors.
 *
 * SR5E1 peripheral ports may call hal_dma_start() from their IRQ or the
 * channel's normal-mode COMPLETE callback to chain an exclusively owned,
 * stopped stream. The DMA service commits COMPLETE before invoking the
 * callback and does not change the stream state on return.
 */
#ifndef BSP_HAL_SR5E1_DMA_H
#define BSP_HAL_SR5E1_DMA_H

#ifdef __cplusplus
extern "C" {
#endif

#if !defined(SR5E1_DMA1_SDK)
void SR5E1_DMA1_Stream0_IRQHandler(void);
void SR5E1_DMA1_Stream1_IRQHandler(void);
void SR5E1_DMA1_Stream2_IRQHandler(void);
void SR5E1_DMA1_Stream3_IRQHandler(void);
void SR5E1_DMA1_Stream4_IRQHandler(void);
void SR5E1_DMA1_Stream5_IRQHandler(void);
void SR5E1_DMA1_Stream6_IRQHandler(void);
void SR5E1_DMA1_Stream7_IRQHandler(void);
#endif
void SR5E1_DMA2_Stream0_IRQHandler(void);
void SR5E1_DMA2_Stream1_IRQHandler(void);
void SR5E1_DMA2_Stream2_IRQHandler(void);
void SR5E1_DMA2_Stream3_IRQHandler(void);
void SR5E1_DMA2_Stream4_IRQHandler(void);
void SR5E1_DMA2_Stream5_IRQHandler(void);
void SR5E1_DMA2_Stream6_IRQHandler(void);
void SR5E1_DMA2_Stream7_IRQHandler(void);

/* The legacy GCC startup table names these slots by vector-table offset.
 * Strong definitions intentionally displace the weak startup defaults. */
#if !defined(SR5E1_DMA1_SDK)
void Vector6C(void);
void Vector70(void);
void Vector74(void);
void Vector78(void);
void Vector7C(void);
void Vector80(void);
void Vector84(void);
void Vector88(void);
#endif
void Vector120(void);
void Vector124(void);
void Vector128(void);
void Vector12C(void);
void Vector130(void);
void Vector134(void);
void Vector138(void);
void Vector13C(void);

#ifdef __cplusplus
}
#endif

#endif /* BSP_HAL_SR5E1_DMA_H */

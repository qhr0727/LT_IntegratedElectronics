#ifndef GPIO_TEST_SR5E1XX_H
#define GPIO_TEST_SR5E1XX_H

#include <stdint.h>

typedef int32_t IRQn_Type;
enum {
    EXTI0_IRQn = 6, EXTI1_IRQn, EXTI2_IRQn, EXTI3_IRQn, EXTI4_IRQn,
    EXTI9_5_IRQn = 40, EXTI15_10_IRQn
};

typedef struct
{
    uint32_t MODER, OTYPER, OSPEEDR, PUPDR, IHYSTR, TRIGENR;
    uint32_t ODR, IDR, BSRR, LCKR, SAFESELR;
} GPIO_TypeDef;
typedef struct { uint32_t AHB2LENR, APB2LENR; } RCC_TypeDef;
typedef struct { uint32_t EXTICR[4]; } SYSCFG_TypeDef;
typedef struct { uint32_t C1PR1, C1IMR1, C1EMR1, C2IMR1, C2EMR1, RTSR1, FTSR1; } EXTI_TypeDef;

extern GPIO_TypeDef ports[9];
extern RCC_TypeDef rcc;
extern SYSCFG_TypeDef syscfg;
extern EXTI_TypeDef exti;
#define GPIOA (&ports[0])
#define GPIOB (&ports[1])
#define GPIOC (&ports[2])
#define GPIOD (&ports[3])
#define GPIOE (&ports[4])
#define GPIOF (&ports[5])
#define GPIOG (&ports[6])
#define GPIOH (&ports[7])
#define GPIOI (&ports[8])
#define RCC (&rcc)
#define SYSCFG (&syscfg)
#define EXTI (&exti)
#define GPIO_BSRR_BR0_Pos 16U
#define GPIO_LCKR_LCKK (1U << 16)
#define RCC_AHB2LENR_GPIOA 1U
#define RCC_APB2LENR_SYSCFG 1U

uint32_t NVIC_GetPriority(IRQn_Type irq);
#endif

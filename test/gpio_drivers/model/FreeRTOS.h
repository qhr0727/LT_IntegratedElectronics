#ifndef GPIO_TEST_FREERTOS_H
#define GPIO_TEST_FREERTOS_H

#define pdFALSE 0
#define configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY 4U
#define configLIBRARY_LOWEST_INTERRUPT_PRIORITY 15U
int xPortIsInsideInterrupt(void);

#endif

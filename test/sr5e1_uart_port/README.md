# SR5E1 UART PORT host model

The four logical slots match S32K396. JY901S, HOST and REPORT use slots 0, 1 and 3. Slot 2 is reserved for SBUS and has a zero baud rate, so the UART driver rejects initialization.

This test checks the ZFEVB-SR5E1E3 board table and runs UART1, UART2 and UART3 concurrently in a register model. It verifies pin selection, baud divisors, independent IRQs, DMAMUX endpoints, duplicate initialization and releasing one UART while the others are active. It also exercises UART3 manual RX, IDLE callbacks, interrupt TX and DMA half/full events. DMA TX must wait for line completion even when RX interrupts change.

Run from the repository root with a host C compiler such as GCC or Clang.

```sh
cc -std=c11 -Wall -Wextra -Werror \
  -Itest/sr5e1_uart_port/model -Ibsp/hal/sr5e1 -Ibsp/hal/include \
  -Ibsp/board/include -Ibsp/board/zfevb_sr5e1e3 \
  test/sr5e1_uart_port/test_uart_port.c \
  bsp/hal/sr5e1/sr5e1_uart_config.c bsp/hal/sr5e1/sr5e1_uart_manual.c \
  bsp/hal/sr5e1/sr5e1_uart_poll.c bsp/hal/sr5e1/sr5e1_uart_transfer.c \
  -o /tmp/sr5e1_uart_port_test
/tmp/sr5e1_uart_port_test
```

The DMA model drives the UART callbacks and channel state but does not emulate actual DMA memory writes or bus timing. The test does not cover physical UART timing, analog pin levels, clock startup, real NVIC vector ownership, or D-cache effects. Hardware validation remains required for baud accuracy, memory visibility, and full-rate RX/TX.

To build and run all SR5E1 register models from the repository root, use
`test/run_sr5e1_models.ps1` with a host C compiler.

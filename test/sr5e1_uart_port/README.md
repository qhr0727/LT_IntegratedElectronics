# SR5E1 UART PORT host model

This isolated test links the UART PORT against a small register model and a controllable DMA contract model. It exercises the UART3 capability/configuration path, PE9/PE10 pin selection, manual RX-ready and IDLE callbacks, and interrupt TX progression through TX-empty and line-complete events. DMA cases verify the UART3 RX/TX endpoint addresses and DMAMUX request IDs, ownership of manual RX while the DMA request is enabled, DMA half/full receive notifications, and that DMA TX completion waits for UART line TC before reporting TX complete.

Run from the repository root with a host C compiler such as GCC or Clang.

```sh
cc -std=c11 -Wall -Wextra -Werror \
  -Itest/sr5e1_uart_port/model -Ibsp/hal/sr5e1 -Ibsp/hal/include \
  test/sr5e1_uart_port/test_uart_port.c \
  bsp/hal/sr5e1/sr5e1_uart_config.c bsp/hal/sr5e1/sr5e1_uart_manual.c \
  bsp/hal/sr5e1/sr5e1_uart_poll.c bsp/hal/sr5e1/sr5e1_uart_transfer.c \
  -o /tmp/sr5e1_uart_port_test
/tmp/sr5e1_uart_port_test
```

The DMA model drives the UART callbacks and channel state but does not emulate actual DMA memory writes or bus timing. The test does not cover physical UART timing, analog pin levels, clock startup, real NVIC vector ownership, or D-cache effects. Hardware validation remains required for baud accuracy, memory visibility, and full-rate RX/TX.

To build and run all three SR5E1 register models from the repository root, use
`test/run_sr5e1_models.ps1` with a host C compiler.

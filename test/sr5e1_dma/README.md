# SR5E1 DMA register-model tests

The test compiles the production `bsp/hal/sr5e1/sr5e1_dma.c` against a small host
register model. It exercises logical channel mapping, duplicate ownership,
UART3 RX/TX DMAMUX requests, circular half/full notifications, safe stop,
error reporting, and DMA2 vector routing.

Build with a host C11 compiler from the repository root.

```sh
cc -std=c11 -Wall -Wextra -Werror -DSR5E1_DMA_HOST_MODEL=1 \
  -Itest/sr5e1_dma/mock -Ibsp/hal/sr5e1 -Ibsp/hal/include \
  bsp/hal/sr5e1/sr5e1_dma.c test/sr5e1_dma/test_sr5e1_dma.c \
  -o test/sr5e1_dma/test_sr5e1_dma
test/sr5e1_dma/test_sr5e1_dma
```

The model applies write-one-to-clear behavior explicitly between callbacks.
It does not model bus arbitration, cache behavior, DMA in-flight writes, or
real NVIC timing. For UART3 RX, the implementation checks `ISR.RXNE` before
and after the NDTR sample, alongside counter and status-flag stability. The
DMA register block exposes no active-bus-write bit. The remaining assumption
is that SR5E1 updates NDTR only after the element's memory write completes and
that the receive buffer resides in non-cacheable or coherent memory. Confirm
that ordering against the applicable reference manual and on hardware before
using stable snapshots to retire a DMA-written tail.

To build and run all three SR5E1 register models from the repository root, use
`test/run_sr5e1_models.ps1` with a host C compiler.

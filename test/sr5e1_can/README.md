# SR5E1 CAN register-model test

`register_model_test.c` exercises the FDCAN1 HAL against a lightweight register
and message-RAM model. It checks exact standard-filter encoding, classic DLC 0
and 8, rejection of DLC 9, FIFO0 asynchronous delivery, the mandatory receive
interrupt, and bus-off racing a completed TX buffer. It also verifies that stop
and reset discard queued FIFO0 entries without delivering them, and that reset
polling across a delayed INIT transition does not keep the interrupt lock held.

The model supplies the `RXF0A` write-to-advance side effect through
`SR5E1_CAN_REGISTER_MODEL`. Define that symbol for the test build only.

Run from the repository root with a native GCC or Clang compiler.

```sh
cc -std=c11 -Wall -Wextra -Werror -DSR5E1_CAN_REGISTER_MODEL=1 \
  -Itest/sr5e1_can/mock -Ibsp/hal/sr5e1 -Ibsp/hal/include \
  bsp/hal/sr5e1/sr5e1_can.c bsp/hal/sr5e1/sr5e1_can_config.c \
  bsp/hal/sr5e1/sr5e1_can_events.c bsp/hal/sr5e1/sr5e1_can_frame.c \
  bsp/hal/sr5e1/sr5e1_can_irq.c bsp/hal/sr5e1/sr5e1_can_transfer.c \
  test/sr5e1_can/register_model_test.c -o /tmp/sr5e1_can_model_test
/tmp/sr5e1_can_model_test
```

The Arm GCC cross compiler can also build and link this target test as an ELF,
but an ARM ELF is not executable on the host without an ARM simulator. The
register-model assertions are run with a native host C compiler. To build and
run all three PORT models together, use `test/run_sr5e1_models.ps1` from the
repository root.

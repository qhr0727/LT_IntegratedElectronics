"""Exercise real FreeRTOS objects and selected RX/TX tasks without starting a scheduler."""
from unicorn import UC_HOOK_CODE
from unicorn.arm_const import UC_ARM_REG_PC, UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2

from emu import call, r8, r16, r32, symbols, uc, w8, w16, w32
from smoke import IRQ, RDMA, RX, RXMUX, TC, TDMA, TDRE, TX, U, fire

if not __debug__:
    raise RuntimeError("Assertions must be enabled")

result = call("check_init")
assert result == 8, f"Unexpected task count or initialization error: {result}"
for n in (4, 5, 12, 13, 141, 142, 143, 144):
    assert r32(0x20000000 + 4 * (n + 16)) & 1
    assert r8(0xE000E400 + n) == 0x60
print("PASS: FreeRTOS 8 tasks, 4 UARTs, RX/TX storage isolation, DMA sections and 8 IRQ vectors")

# Select the real statically registered RX task. No scheduler or context switch is simulated.
w32(symbols["pxCurrentTCB"], symbols["rx0_task"])
STOPPED, STARTING, RUNNING, STOPPING = 1, 2, 3, 4
ACTIVE, IDLE, RE = 1 << 31, 1 << 20, 1 << 18
dma, uart = RX[0], U[0]
received = bytearray()


def record_parse(cpu, _address, _size, _context):
    """Inspect the bytes passed to the parser while the ring span is still owned."""
    address = cpu.reg_read(UC_ARM_REG_R1)
    length = cpu.reg_read(UC_ARM_REG_R2)
    assert 0 < length <= 512
    received.extend(cpu.mem_read(address, length))


def expire_probe(cpu, _address, _size, _context):
    """Advance simulated time only. FreeRTOS performs its own semaphore timeout check."""
    ticks = r32(cpu.reg_read(UC_ARM_REG_R1))
    assert ticks == 1, f"IDLE tail check must remain scheduled, got wait={ticks}"
    w32(symbols["xTickCount"], r32(symbols["xTickCount"]) + ticks)


def process():
    call("UartRx_Process", 0, symbols["Parse"] | 1, 0)


def state():
    return call("UartRx_GetState", 0)


def assert_blocked():
    assert state() == STOPPING
    assert not (r32(uart + 0x10) & RDMA), "RDMAE still enabled"
    assert not (r32(uart + 0x18) & RE), "receiver still enabled"
    assert not (r32(dma) & 1), "ERQ still enabled"
    assert not (r8(RXMUX[0]) & 0x80), "DMAMUX still enabled"


parser = symbols["Parse"]
uc.hook_add(UC_HOOK_CODE, record_parse, begin=parser, end=parser)
assert state() == STARTING
process()
assert state() == RUNNING
buffer = r32(dma + 0x30)
assert buffer == symbols["rx0_dma"] and r16(dma + 0x36) == 256

# IDLE and the already pending HALF report the same 128 bytes. A final write lands
# afterwards without generating another IRQ. The task must deliver it exactly once.
uc.mem_write(buffer, bytes(range(128)))
w32(dma + 0x30, buffer + 128)
w16(dma + 0x36, 128)
w32(dma + 8, 1)
w32(uart + 0x14, r32(uart + 0x14) | IDLE)
fire(IRQ[0])
fire(4)
process()
assert received == bytes(range(128))
w8(buffer + 128, 128)
w32(dma + 0x30, buffer + 129)
w16(dma + 0x36, 127)
check_timeout = symbols["xTaskCheckForTimeOut"]
hook = uc.hook_add(UC_HOOK_CODE, expire_probe, begin=check_timeout, end=check_timeout)
try:
    process()
finally:
    uc.hook_del(hook)
assert received == bytes(range(129)), "late byte lost or duplicated"
print("PASS: RX task consumed 128 bytes and the late 129th byte after IDLE + HALF")

# Stop must cut off the request path before the RX task runs again. An in-flight
# transfer may still own the buffer until ACTIVE falls and the task completes cleanup.
w32(dma, r32(dma) | ACTIVE)
assert call("UartRx_Stop", 0)
assert_blocked()
w32(dma, r32(dma) & ~ACTIVE)
process()
assert state() == STOPPED
assert call("UartRx_Start", 0)
process()
assert state() == RUNNING and r32(dma) & 1 and r32(uart + 0x10) & RDMA

# Repeat the shutdown from the error ISR. No new data may escape to the parser.
w32(dma, r32(dma) | ACTIVE)
w32(dma + 4, 0x80000001)
w32(dma + 8, 1)
fire(4)
assert_blocked()
w32(dma, r32(dma) & ~ACTIVE)
process()
assert state() == STOPPED and received == bytes(range(129))
print("PASS: immediate stop, task cleanup, restart and ACTIVE DMA fault shutdown")


# Run two iterations of the real TX task. Pause at the kernel timeout check to
# inject a finished DMA transfer and a complete wire frame, without either IRQ.
def run_until(start, end):
    # A previous queue call may already have translated the stop address.
    uc.ctl_flush_tb()
    uc.emu_start(symbols[start] | 1, symbols[end], count=1_000_000)
    assert uc.reg_read(UC_ARM_REG_PC) == symbols[end], f"{start} did not reach {end}"


w32(symbols["pxCurrentTCB"], symbols["tx0_task"])
message, stats = 0x2046C000, 0x2046C010
w32(message, 0xD4C3B2A1)
assert call("UartTx_Submit", 0, message, 4, 0)
w32(message, 0x11223344)
assert call("UartTx_Submit", 0, message, 4, 0)
w32(message, 0)
uc.reg_write(UC_ARM_REG_R0, symbols["tx0_object"])
run_until("TxTask", "xTaskCheckForTimeOut")
wait = r32(uc.reg_read(UC_ARM_REG_R1))
assert 0 < wait < 0xFFFFFFFF and r32(uart + 0x10) & TDMA
source = r32(TX[0] + 0x20)
assert r32(source) == 0xD4C3B2A1 and r16(TX[0] + 0x36) == 4
w32(TX[0] + 0x20, source + 4)
w32(TX[0], (r32(TX[0]) & ~1) | (1 << 30))
w32(TX[0] + 8, 1)
w32(uart + 0x14, r32(uart + 0x14) | TC | TDRE)
w32(symbols["xTickCount"], r32(symbols["xTickCount"]) + wait)

# Stop at the next dequeue, after ownership and accounting have been updated.
run_until("xTaskCheckForTimeOut", "xQueueReceive")

# Second message: DMA faults while still ACTIVE. Timeout and the initial abort
# must keep its block owned. Only the retry after ACTIVE falls may return it.
run_until("xQueueReceive", "xTaskCheckForTimeOut")
source = r32(TX[0] + 0x20)
assert r32(source) == 0x11223344 and r32(uart + 0x10) & TDMA
w32(TX[0], r32(TX[0]) | ACTIVE)
w32(TX[0] + 4, 0x80000002)
w32(symbols["xTickCount"], r32(symbols["xTickCount"]) + wait)
run_until("xTaskCheckForTimeOut", "hal_uart_abort_tx")
run_until("hal_uart_abort_tx", "xTaskCheckForTimeOut")
assert r32(uc.reg_read(UC_ARM_REG_R1)) == 1, "in-flight block must be held until retry"
assert not (r32(uart + 0x10) & TDMA) and not (r32(TX[0]) & 1)
w32(TX[0], r32(TX[0]) & ~ACTIVE)
w32(symbols["xTickCount"], r32(symbols["xTickCount"]) + 1)
run_until("xTaskCheckForTimeOut", "xQueueReceive")
assert call("Uart_GetStats", 0, stats)
assert r32(stats + 8) == 1 and r32(stats + 12) == 1, "wrong TX success or failure count"
assert not (r32(uart + 0x10) & TDMA)
for _ in range(4):
    assert call("UartTx_Submit", 0, message, 4, 0), "TX block was not returned"
assert not call("UartTx_Submit", 0, message, 4, 0), "TX pool overallocated"
print("PASS: TX task recovered a lost IRQ, retried a busy abort and returned both blocks")

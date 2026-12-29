"""Run the S32K396 SPI and GPIO drivers on a Thumb image with explicit IRQ injection."""
from collections import deque
from pathlib import Path
import subprocess
import sys

from unicorn import UC_HOOK_MEM_READ, UC_HOOK_MEM_WRITE, UC_MEM_READ

if not __debug__:
    raise RuntimeError("Assertions must be enabled")

objcopy, nm, elf = sys.argv[1:]
binary, syms = elf + ".bin", elf + ".nm"
subprocess.run([objcopy, "-O", "binary", elf, binary], check=True)
with open(syms, "wb") as out:
    subprocess.run([nm, "-n", elf], stdout=out, check=True)
sys.argv[1:] = [binary, syms]
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "s32k396_uart"))
from emu import call, r8, r32, run_irq, symbols, uc, w8, w16, w32

# Independent addresses from S32K39_LPSPI.h and S32K39_SIUL2.h.
SPI, SIUL = 0x40358000, 0x40290000
STM_CR, STM_CNT = 0x40274000, 0x40274004
CR, SR, IER = SPI + 0x10, SPI + 0x14, SPI + 0x18
CFGR1, CCR, CCR1 = SPI + 0x24, SPI + 0x40, SPI + 0x44
FSR, TCR, TDR, RDR = SPI + 0x5C, SPI + 0x60, SPI + 0x64, SPI + 0x74
DISR, DIRER, RISE, FALL = SIUL + 0x10, SIUL + 0x18, SIUL + 0x28, SIUL + 0x30
CS, RESET, INT = SIUL + 0x1316, SIUL + 0x1315, SIUL + 0x152C
MSCR, IMCR = SIUL + 0x240, SIUL + 0xA40
SIN, SCK, SOUT = (MSCR + 4 * pad for pad in (106, 107, 108))
SCK_IN, SIN_IN = IMCR + 4 * 229, IMCR + 4 * 230
MBF, TCF, REF, TEF, RDF = 1 << 24, 0x400, 0x1000, 0x800, 2
SPI_IRQ, GPIO_IRQ = 165, 56
OK, ERROR, BUSY, TIMEOUT, INVALID, NOT_READY, UNSUPPORTED = 0, 1, 2, 3, 4, 6, 7
TX, RX, OUT = 0x20470000, 0x20471000, 0x20472000  # simulator scratch


def enabled(irq):
    return bool(r32(0xE000E100 + 4 * (irq // 32)) & (1 << (irq % 32)))


def vector(irq):
    return 0x20000000 + 4 * (irq + 16)


def reject_old_bus(cpu, access, addr, size, value, data):
    raise AssertionError(f"Unexpected write to LPSPI1 or its routing at {addr:#010x}")


def check_spi():
    assert r32(CR) & 1 and r32(CFGR1) == 3  # Master, delayed SCK input sample
    assert r32(TCR) == 7  # Mode 0, 8-bit MSB first, prescaler 1
    assert r32(CCR) == 0x03030000 and r32(CCR1) == 0x02010101
    assert (r32(SIN), r32(SCK), r32(SOUT)) == (0x00080000, 0x00280106, 0x00200106)
    assert (r32(SCK_IN), r32(SIN_IN)) == (5, 4)
    assert enabled(SPI_IRQ) and not enabled(166)


class Peripherals:
    """The host advances the serial bus between interrupts, never during a CPU call."""
    def __init__(self):
        self.pending = 0
        self.cs = []
        self.cs_start = None
        self.tx = deque()
        self.rx = deque()
        self.flags = 0

    def mmio(self, cpu, access, addr, size, value, _):
        if access == UC_MEM_READ:
            # W1C flags live outside Unicorn RAM. MMIO reads expose current hardware state.
            if addr == DISR:
                w32(addr, self.pending)
            elif addr == SR:
                w32(addr, self.flags | (RDF if self.rx else 0) | int(not self.tx))
            elif addr == FSR:
                w32(addr, (len(self.rx) << 16) | len(self.tx))
            elif addr == RDR:
                assert self.rx, "RDR underflow"
                w32(addr, self.rx.popleft())
            return
        if addr == DISR:
            self.pending &= ~value
        elif addr == SR:
            self.flags &= ~(value & 0x3F00)
        elif addr == CS:
            assert size == 1
            self.cs.append(value)
            self.cs_start = r32(STM_CNT) if not value else None
        elif addr == CR and value & 2:
            self.tx.clear()
            self.rx.clear()
            self.flags = 0
            cpu.mem_write(IER, bytes(0x78 - 0x18))
        elif addr == TDR:
            assert r32(CR) & 1 and r8(CS) == 0 and len(self.tx) < 4
            if self.cs_start is not None:
                # The STM model increments once per read. Start sample + two ticks.
                assert ((r32(STM_CNT) - self.cs_start) & 0xFFFFFFFF) >= 3
                self.cs_start = None
            self.tx.append(value & 255)
            self.flags |= MBF

    def fire(self):
        assert enabled(SPI_IRQ)
        assert r32(IER) & (self.flags | (RDF if self.rx else 0)), "no enabled LPSPI request"
        run_irq(SPI_IRQ)

    def shift(self, outgoing, incoming, hold=False):
        assert len(incoming) == len(outgoing)
        for sent, received in zip(outgoing, incoming):
            assert self.tx and self.tx.popleft() == sent
            assert len(self.rx) < 4
            self.rx.append(received)
        if not self.tx and not hold:
            self.flags = (self.flags & ~MBF) | TCF
        self.fire()


dev = Peripherals()
for base, end in ((0x4035C000, 0x4035FFFF), (MSCR + 4 * 18, MSCR + 4 * 21 - 1),
                  (IMCR + 4 * 238, IMCR + 4 * 240 - 1), (vector(166), vector(166) + 3),
                  (0xE000E400 + 166, 0xE000E400 + 166)):
    uc.hook_add(UC_HOOK_MEM_WRITE, reject_old_bus, begin=base, end=end)
for base, end in ((SPI, SPI + 0x77), (DISR, DISR + 3), (CS, CS)):
    uc.hook_add(UC_HOOK_MEM_READ | UC_HOOK_MEM_WRITE, dev.mmio, begin=base, end=end)

# Only observe the requested mode/key sequence. The model never resets the host or a board.
rgm, mc_me = 0x4028C000, 0x402DC000
w32(rgm, 0x105)
w32(rgm + 8, 0x200)
assert call("hal_platform_get_reset_flags", 0) != OK
assert call("hal_platform_get_reset_flags", OUT) == OK
assert (r32(OUT), r32(OUT + 4)) == (0x200, 0x105)
assert (r32(rgm), r32(rgm + 8)) == (0x105, 0x200)
writes = []
hook = uc.hook_add(UC_HOOK_MEM_WRITE,
                   lambda cpu, access, addr, size, val, ctx: writes.append((addr - mc_me, val)),
                   begin=mc_me, end=mc_me + 11)
assert call("hal_platform_reset") == OK
uc.hook_del(hook)
assert writes == [(4, 2), (8, 1), (0, 0x5AF0), (0, 0xA50F)]
print("PASS: raw reset flags and MC_ME functional reset request")

# Missing gate, unrouted interrupt and an occupied pad must leave a retryable bus.
gate = 0x402DC318
w32(MSCR + 22 * 4, 9)  # PTA22 reset mux on the 176-pin package
saved = {SIN: 0x4000, SCK: 0x0800, SOUT: 0x2000, SCK_IN: 3, SIN_IN: 1}
for addr, value in saved.items():
    w32(addr, value)
w32(gate, r32(gate) & ~(1 << 22))
assert call("probe_init") == NOT_READY
# The former LPSPI1 clock and interrupt route remain unavailable.
w32(gate, (r32(gate) | (1 << 22)) & ~(1 << 23))
w16(0x40260880 + 2 * 166, 0)
w16(0x40260880 + 2 * SPI_IRQ, 0)
assert call("probe_init") == NOT_READY
w16(0x40260880 + 2 * SPI_IRQ, 1)
for pad in (SCK, SIN, SOUT):
    w32(pad, 0x200005)
    assert call("probe_init") == BUSY and r32(pad) == 0x200005
    w32(pad, saved[pad])
    assert all(r32(addr) == value for addr, value in saved.items())
assert not enabled(SPI_IRQ) and not dev.cs
for irq in (SPI_IRQ, GPIO_IRQ):
    w32(vector(irq), 0x401001)
    w8(0xE000E400 + irq, 0x80)
rc = call("probe_init")
assert rc == OK, f"probe_init failed: {rc}"
# A real static TCB owns the mutex. No scheduling, context switch or PHY is modeled.
assert r32(symbols["pxCurrentTCB"])
w32(symbols["xSchedulerRunning"], 1)
for irq in (SPI_IRQ, GPIO_IRQ):
    assert enabled(irq) and r8(0xE000E400 + irq) == 0x60
    assert r32(vector(irq)) & 1 and r32(vector(irq)) != 0x401001

check_spi()
assert all(r32(MSCR + 4 * pad) & 0x20000F == 0x200000 for pad in (21, 22))
assert r8(CS) == r8(RESET) == 1
assert call("Spi_GetBaudrate", 0, OUT) == OK
ccr1 = r32(CCR1)
divider = ((ccr1 & 255) + ((ccr1 >> 8) & 255) + 2) << ((r32(TCR) >> 27) & 7)
assert divider == 4 and r32(OUT) == 80_000_000 // divider == 20_000_000
assert call("Spi_SetBaudrate", 0, 20_000_001) == UNSUPPORTED
for limit, actual, expected_ccr1 in ((5_000_000, 5_000_000, 0x0E070707),
                                     (15_000_000, 13_333_333, 0x04020202),
                                     (20_000_000, 20_000_000, 0x02010101)):
    assert call("Spi_SetBaudrate", 0, limit) == OK
    assert call("Spi_GetBaudrate", 0, OUT) == OK and r32(OUT) == actual
    assert r32(CFGR1) == 3 and r32(CCR1) == expected_ccr1
    print(f"PASS: LPSPI0 limit {limit} Hz, actual {actual} Hz")
check_spi()
print("PASS: LPSPI0, clock/IRQ/pad conflicts, delayed SCK sample, mode 0, 8-bit MSB-first,", r32(OUT), "Hz")

assert r32(MSCR + 4 * 47) & 0x282800 == 0x82800 and r32(IMCR + 4 * 45) == 1
assert r32(FALL) == r32(DIRER) == 1 << 29 and not r32(RISE)
for level in (0, 1):
    assert call("Gpio_Write", 0, level) == OK and r8(RESET) == level
    w8(INT, level)
    assert call("Gpio_Read", 1, OUT) == OK and r8(OUT) == level
dev.pending = (1 << 29) | (1 << 30)
run_irq(GPIO_IRQ)
run_irq(GPIO_IRQ)
assert dev.pending == 1 << 30 and r32(symbols["probe_edges"]) == 1
assert call("Gpio_DisableInterrupt", 1) == OK and not enabled(GPIO_IRQ)
dev.pending |= 1 << 29
assert call("Gpio_EnableInterrupt", 1) == OK and dev.pending == 1 << 30
assert r32(IMCR + 4 * 46) == 0 and r32(MSCR + 4 * 48) == 0
print("PASS: reset, IRQ level, falling EIRQ29, W1C isolation and re-enable")

def exchange(n, delayed_end=False):
    tx = bytes((i * 29 + n) & 255 for i in range(n))
    rx = bytes(v ^ 0xA7 for v in tx)
    uc.mem_write(TX, tx)
    uc.mem_write(RX, b"\x55" * (n + 1))
    dev.cs.clear()
    assert call("Spi_TransferAsync", 0, TX, RX, n) == OK
    assert call("Spi_GetState", 0, OUT) == OK and r8(OUT) == 1
    assert call("Spi_TransferAsync", 0, TX, RX, n) == BUSY
    assert call("Spi_DeinitHardware", 0) == BUSY
    offset = 0
    while offset < n:
        # Alternate partial FIFO drains and all currently queued bytes.
        count = min(1 if offset % 4 == 0 else len(dev.tx), n - offset)
        assert count > 0 and r8(CS) == 0
        end = offset + count
        dev.shift(tx[offset:end], rx[offset:end], hold=delayed_end and end == n)
        offset = end
    if delayed_end:
        assert r8(CS) == 0 and r32(IER) & TCF
        dev.flags = TCF
        dev.fire()
    assert dev.cs == [0, 1] and not dev.tx and not dev.rx and not r32(IER)
    assert call("Spi_GetState", 0, OUT) == OK and r8(OUT) == 2
    assert call("Spi_Wait", 0, 0, OUT) == OK and r32(OUT) == n
    assert uc.mem_read(RX, n + 1) == rx + b"\x55"


for length in (1, 12, 68, 544):
    exchange(length, delayed_end=length != 12)
assert call("Spi_TransferAsync", 0, TX, RX, 545) == INVALID
print("PASS: full-duplex 1/12/68/544 bytes, software CS, delayed TCF, capacity and ownership")

# A 0-tick wait while bytes remain in flight takes the production timeout/abort path.
assert call("Spi_Transfer", 0, TX, RX, 8, 0, OUT) == TIMEOUT and r32(OUT) == 0
assert not r32(IER) and not dev.tx and r8(CS) == 1
run_irq(SPI_IRQ)  # late IRQ after cleanup must not signal completion
assert call("Spi_TransferAsync", 0, TX, RX, 8) == OK
dev.shift(uc.mem_read(TX, 2), b"\x01\x02")
assert call("Spi_Wait", 0, 0, OUT) == TIMEOUT and r32(OUT) == 2
assert uc.mem_read(RX, 2) == b"\x01\x02" and not dev.tx and r8(CS) == 1
assert call("Spi_TransferAsync", 0, TX, RX, 8) == OK
assert call("Spi_Abort", 0) == OK and not r32(IER) and r8(CS) == 1
for fault in (REF, TEF):
    assert call("Spi_TransferAsync", 0, TX, RX, 8) == OK
    dev.flags |= fault
    dev.fire()
    assert call("Spi_Wait", 0, 0, OUT) == ERROR and r32(OUT) == 0
    assert r8(CS) == 1 and not r32(IER) and not dev.tx
exchange(12)
check_spi()
assert call("Spi_GetStats", 0, OUT) == OK
assert [r32(OUT + i * 4) for i in range(5)] == [5, 2, 2, 1, 639]
print("PASS: sync/async timeout, partial RX, abort, late IRQ, RX/TX error recovery and stats")

# Reject a disabled timer before driving CS. A stuck counter must never start SCK.
saved_cr = r32(STM_CR)
dev.cs.clear()
w32(STM_CR, 0)
assert call("Spi_TransferAsync", 0, TX, RX, 12) == NOT_READY
assert not dev.cs and not dev.tx and r8(CS) == 1
w32(STM_CR, saved_cr)
frozen = uc.hook_add(UC_HOOK_MEM_READ, lambda *args: w32(STM_CNT, 17),
                     begin=STM_CNT, end=STM_CNT + 3)
assert call("Spi_TransferAsync", 0, TX, RX, 12) == ERROR
uc.hook_del(frozen)
assert dev.cs[:2] == [0, 1] and not dev.tx and not r32(IER) and r8(CS) == 1
w32(STM_CNT, 0xFFFFFFFE)
exchange(12)
assert r32(STM_CNT) < 0x100
assert call("Spi_GetStats", 0, OUT) == OK
# One frozen-counter error and one completed 12-byte transfer. NOT_READY does not count.
assert [r32(OUT + i * 4) for i in range(5)] == [6, 3, 2, 1, 651]
print("PASS: CS setup before first TDR, disabled/frozen STM0, wraparound and recovery")

assert call("Gpio_DeinitHardware", 1) == call("Gpio_DeinitHardware", 0) == OK
assert call("Spi_DeinitHardware", 0) == OK
assert not r32(CR) and not r32(IER) and not enabled(166)
assert all(r32(addr) == value for addr, value in saved.items())
assert r32(MSCR + 4 * 22) == 9 and not r32(IMCR + 4 * 45)
assert all(not r32(MSCR + 4 * pad) for pad in (21, 47))
for irq in (SPI_IRQ, GPIO_IRQ):
    assert not enabled(irq) and r32(vector(irq)) == 0x401001 and r8(0xE000E400 + irq) == 0x80
print("PASS: release restores vectors, priorities and saved pad state")

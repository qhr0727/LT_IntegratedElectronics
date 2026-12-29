"""Exercise the linked flash image to its first TC6 transfer, without a PHY or scheduler."""
from pathlib import Path
import subprocess
import sys

from unicorn import UC_HOOK_CODE, UC_HOOK_MEM_WRITE
from unicorn.arm_const import UC_ARM_REG_LR, UC_ARM_REG_PC, UC_ARM_REG_R0

if not __debug__:
    raise RuntimeError("Assertions must be enabled")

nm, elf = sys.argv[1:]
syms = elf + ".nm"
with open(syms, "wb") as out:
    subprocess.run([nm, "-n", elf], stdout=out, check=True)
sys.argv[1:] = [str(Path(elf).with_suffix(".bin")), syms]
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "s32k396_uart"))
from emu import call, r8, r32, symbols, uc, w16, w32

# Use the production initialization tables and check the actual FreeRTOS vectors.
call("init_data_bss")
base = symbols["__RAM_INTERRUPT_START"]
assert base == 0x20000000
for slot, name in [(1, "Reset_Handler"), (11, "SVC_Handler"),
                   (14, "PendSV_Handler"), (15, "SysTick_Handler")]:
    assert r32(base + slot * 4) == (symbols[name] | 1), name
assert 0x20400000 <= symbols["ucHeap"] < 0x20460000
print("PASS: flash data, vector table and FreeRTOS handlers")

# Only LPSPI0 is available for TC6. Catch writes even if the old bus is restored later.
SPI, MSCR, IMCR = 0x40358000, 0x40290240, 0x40290A40
RESET, CS, TDR, IER = 0x40291315, 0x40291316, SPI + 0x64, SPI + 0x18


def reject_old_bus(cpu, access, addr, size, val, data):
    raise AssertionError(f"Unexpected write to LPSPI1 or its routing at {addr:#010x}")


for first, last in ((0x4035C000, 0x4035FFFF), (MSCR + 4 * 18, MSCR + 4 * 21 - 1),
                    (IMCR + 4 * 238, IMCR + 4 * 240 - 1)):
    uc.hook_add(UC_HOOK_MEM_WRITE, reject_old_bus, begin=first, end=last)
w32(0x402DC318, r32(0x402DC318) & ~(1 << 23))
w16(0x40260880 + 2 * 166, 0)
w32(MSCR + 22 * 4, 9)
assert call("Lan8651App_Init") == 1
assert r32(symbols["pxCurrentTCB"]) != 0 and r32(symbols["uxCurrentNumberOfTasks"]) == 1
w32(symbols["xSchedulerRunning"], 1)
trace = []
tx = []


def delay(cpu, addr, size, data):
    # Skip the context switch, recording the requested time and physical reset latch.
    trace.append((r8(RESET), cpu.reg_read(UC_ARM_REG_R0)))
    cpu.reg_write(UC_ARM_REG_PC, cpu.reg_read(UC_ARM_REG_LR))


def observe(cpu, access, addr, size, val, data):
    if addr == TDR:
        assert r8(CS) == 0
        tx.append(val & 255)
    elif addr == IER and val & 2:
        cpu.emu_stop()


pc = symbols["vTaskDelay"]
uc.hook_add(UC_HOOK_CODE, delay, begin=pc, end=pc)
uc.hook_add(UC_HOOK_MEM_WRITE, observe, begin=IER, end=TDR)
uc.emu_start(symbols["NetworkTask"] | 1, 0, count=500000)
assert trace == [(0, 10), (1, 100)], trace
assert r32(0x40290018) & (1 << 29)
assert r32(0xE000E114) & 0x60 == 0x20  # IRQ 165 enabled, IRQ 166 disabled
assert r32(SPI + 0x10) & 1 and r32(SPI + 0x24) == 3 and r32(SPI + 0x60) == 7
assert r32(SPI + 0x40) == 0x03030000 and r32(SPI + 0x44) == 0x02010101  # 80 MHz / 4
assert [r32(MSCR + 4 * pad) for pad in (106, 107, 108)] == [0x00080000, 0x00280106, 0x00200106]
assert (r32(IMCR + 4 * 229), r32(IMCR + 4 * 230)) == (5, 4)
# The first unprotected TC6 control transaction writes the RESET register at 0x0003.
assert r8(CS) == 0 and bytes(tx) == bytes.fromhex("20 00 03"), tx
print("PASS: LAN8651 task, reset timing, EIRQ29 and first LPSPI0 TC6 FIFO bytes", bytes(tx).hex())

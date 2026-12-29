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
from emu import call, r8, r32, symbols, uc, w32

# Use the production initialization tables and check the actual FreeRTOS vectors.
call("init_data_bss")
base = symbols["__RAM_INTERRUPT_START"]
assert base == 0x20000000
for slot, name in [(1, "Reset_Handler"), (11, "SVC_Handler"),
                   (14, "PendSV_Handler"), (15, "SysTick_Handler")]:
    assert r32(base + slot * 4) == (symbols[name] | 1), name
assert 0x20400000 <= symbols["ucHeap"] < 0x20460000
print("PASS: flash data, vector table and FreeRTOS handlers")

# The model supplies clocks, core routing and VTOR. Create the real network task.
w32(0x40290240 + 22 * 4, 9)
assert call("Lan8651App_Init") == 1
assert r32(symbols["pxCurrentTCB"]) != 0 and r32(symbols["uxCurrentNumberOfTasks"]) == 1
w32(symbols["xSchedulerRunning"], 1)
trace = []
tx = []
RESET, CS, TDR, IER = 0x40291315, 0x40291316, 0x4035C064, 0x4035C018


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
# The first unprotected TC6 control transaction writes the RESET register at 0x0003.
assert r8(CS) == 0 and bytes(tx) == bytes.fromhex("20 00 03"), tx
print("PASS: LAN8651 task, reset timing, EIRQ29 and first TC6 FIFO bytes", bytes(tx).hex())

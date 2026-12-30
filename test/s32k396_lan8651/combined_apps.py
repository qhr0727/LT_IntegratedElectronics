"""Verify task registration and selected task iterations on the linked S32K396 image.

Clock startup, CAN acknowledgements, DMA movement, button levels and RTOS time
are supplied by the host. The scheduler and electrical timing are not simulated.
"""
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

from unicorn import UC_HOOK_CODE, UC_HOOK_MEM_READ
from unicorn.arm_const import (UC_ARM_REG_LR, UC_ARM_REG_PC, UC_ARM_REG_R0,
                               UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_R3, UC_ARM_REG_SP)

if not __debug__:
    raise RuntimeError("Assertions must be enabled")

nm, elf = sys.argv[1:]
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "s32k396_uart"))
with tempfile.TemporaryDirectory() as work:
    sym = Path(work) / "image.nm"
    sym.write_bytes(subprocess.check_output([nm, "-n", elf]))
    sys.argv[1:] = [str(Path(elf).with_suffix(".bin")), str(sym)]
    from emu import call, r16, r32, symbols, uc, w8, w16, w32

from smoke import IRQ, RX, TX, U, TC, TDRE, fire

SW1 = 0x40291533  # SIUL2 GPDI48 (PTB16)
tasks = {}
timers = []


def skip_platform(cpu, address, size, data):
    # emu.py already supplies the clock gates, STM0 and interrupt routing.
    cpu.reg_write(UC_ARM_REG_R0, 0)
    cpu.reg_write(UC_ARM_REG_PC, cpu.reg_read(UC_ARM_REG_LR))


def read_mcr(cpu, access, addr, size, value, data):
    # Complete SOFTRST and model FRZACK when both FRZ and HALT are asserted.
    mcr = r32(addr) & ~0x0B100000
    w32(addr, mcr | (0x01000000 if (mcr & 0x50000000) == 0x50000000 else 0))


def timer(cpu, address, size, data):
    callback = r32(cpu.reg_read(UC_ARM_REG_SP))
    timers.append((callback, cpu.reg_read(UC_ARM_REG_R1), cpu.reg_read(UC_ARM_REG_R2)))


def register(cpu, address, size, data):
    name = bytes(cpu.mem_read(cpu.reg_read(UC_ARM_REG_R1), 24)).split(b"\0")[0].decode()
    # xTaskCreateStatic's seventh argument is its StaticTask_t storage.
    tcb = r32(cpu.reg_read(UC_ARM_REG_SP) + 8) if address == symbols["xTaskCreateStatic"] else None
    tasks[name] = (cpu.reg_read(UC_ARM_REG_R0), cpu.reg_read(UC_ARM_REG_R3), tcb)


call("init_data_bss")
w32(0x40290240 + 22 * 4, 9)  # reset mux on PTA22
w8(SW1, 0)
uc.hook_add(UC_HOOK_MEM_READ, read_mcr, begin=0x40304000, end=0x40304003)
for name, hook in (("hal_platform_init", skip_platform), ("xTaskCreateStatic", register),
                   ("xTaskCreate", register), ("xTimerCreateStatic", timer)):
    uc.hook_add(UC_HOOK_CODE, hook, begin=symbols[name], end=symbols[name])
scheduler = symbols["vTaskStartScheduler"]
uc.emu_start(symbols["main"] | 1, scheduler, count=2_000_000)
assert uc.reg_read(UC_ARM_REG_PC) == scheduler, (r32(symbols["s_bootStage"]), tasks)
expected = {"Can0Rx", "RX1", "TX1", "CyberGear", "Lan8651",
            "JY901Rx", "JY901Tx", "JY901Ctrl", "SbusRx", "SbusCtrl", "TX2", "SensorReport"}
assert expected <= tasks.keys(), expected - tasks.keys()
assert r32(symbols["uxCurrentNumberOfTasks"]) == len(tasks)
assert (symbols["SampleButton"] | 1, 5, 1) in timers  # 5 ms auto-reload
w32(symbols["xSchedulerRunning"], 1)
w32(symbols["uxCriticalNesting"], 0)
print("PASS: main reached scheduler with", sorted(tasks))


def run_task(name, stop):
    entry, arg, tcb = tasks[name]
    assert tcb
    w32(symbols["pxCurrentTCB"], tcb)
    uc.ctl_flush_tb()
    uc.reg_write(UC_ARM_REG_SP, 0x2000A000)  # Keep task locals separate from the emu.call() stack.
    uc.reg_write(UC_ARM_REG_R0, arg)
    uc.emu_start(entry | 1, symbols[stop], count=1_000_000)
    assert uc.reg_read(UC_ARM_REG_PC) == symbols[stop], name


def dma_memory(address):
    assert symbols["__non_cacheable_bss_start"] <= address < symbols["__non_cacheable_bss_end"]


def receive(channel, task, payload):
    # Use the app's actual callback and context, including the CLI's stack decoder.
    run_task(task, "UartRx_Process")
    assert uc.reg_read(UC_ARM_REG_R0) == channel
    parser, context = uc.reg_read(UC_ARM_REG_R1), uc.reg_read(UC_ARM_REG_R2)
    if call("UartRx_GetState", channel) == 2:  # STARTING
        call("UartRx_Process", channel, parser, context)
    assert call("UartRx_GetState", channel) == 3
    dma = RX[channel]
    dst, left = r32(dma + 0x30), r16(dma + 0x36)
    dma_memory(dst)
    assert r32(dma + 0x20) == U[channel] + 0x1C
    assert len(payload) < left
    uc.mem_write(dst, payload)
    w32(dma + 0x30, dst + len(payload))
    w16(dma + 0x36, left - len(payload))
    w32(U[channel] + 0x14, r32(U[channel] + 0x14) | 1 << 20)
    fire(IRQ[channel])
    call("UartRx_Process", channel, parser, context)


def transmit(channel, task):
    # Inspect the eDMA payload, then simulate completion and reclaim its pool block.
    run_task(task, "xTaskCheckForTimeOut")
    dma, uart = TX[channel], U[channel]
    src, length = r32(dma + 0x20), r16(dma + 0x36)
    dma_memory(src)
    assert r32(dma + 0x30) == uart + 0x1C and 0 < length <= 256
    data = bytes(uc.mem_read(src, length)).decode()
    w32(dma + 0x20, src + length)
    w32(dma, (r32(dma) & ~1) | (1 << 30))
    w32(dma + 8, 1)
    w32(uart + 0x14, r32(uart + 0x14) | TC | TDRE)
    wait = r32(uc.reg_read(UC_ARM_REG_R1))
    w32(symbols["xTickCount"], r32(symbols["xTickCount"]) + wait)
    uc.ctl_flush_tb()
    uc.emu_start(symbols["xTaskCheckForTimeOut"] | 1, symbols["xQueueReceive"], count=1_000_000)
    assert uc.reg_read(UC_ARM_REG_PC) == symbols["xQueueReceive"]
    return data


# ESR1 is write-one-to-clear on silicon. The RAM model retains init writes.
w32(0x40304020, 0)
run_task("Can0Rx", "xQueueReceive")  # The RX task starts the controller.
dma_memory(symbols["s_jy901sUartTx_pool"])
receive(1, "RX1", b"status\r\n")
run_task("CyberGear", "vTaskDelay")
assert "CyberGear ready" in transmit(1, "TX1")
assert "LOCAL host=0x7E motor=1" in transmit(1, "TX1")
print("PASS: LPUART1 status to CyberGear CLI via channel 1 RX/TX DMA")


def button(level, samples):
    w8(SW1, level)
    for _ in range(samples):
        w32(symbols["xTickCount"], r32(symbols["xTickCount"]) + 5)
        call("SampleButton", 0)


button(0, 6)
button(1, 2)
button(0, 2)
button(1, 4)
assert call("Button_GetPressCount") == 0
button(1, 1)
assert call("Button_GetPressCount") == 1
button(1, 50)
assert call("Button_GetPressCount") == 1
button(0, 6)
button(1, 6)
assert call("Button_GetPressCount") == 2
print("PASS: PTB16 bounce rejected, hold counted once, release rearmed SW1")


def wit(kind, x, y, z, aux=0):
    raw = struct.pack("<BBhhhh", 0x55, kind, x, y, z, aux)
    return raw + bytes([sum(raw) & 255])


def report(count=2):
    run_task("SensorReport", "xTaskDelayUntil")
    assert uc.reg_read(UC_ARM_REG_R1) == 200
    first, second = transmit(3, "TX2"), transmit(3, "TX2")
    assert first.startswith("SBUS ") and second.startswith("JY901S ")
    assert second.endswith(f"BUTTON SW1 count={count}\r\n"), second
    return first + second


def sbus(flags):
    receive(2, "SbusRx", b"\x0f" + b"\xff" * 22 + bytes([flags, 0]))


text = report()
assert "SBUS WAITING" in text and "GYRO WAITING" in text, text

# A gyro frame must be reported even before the first angle frame.
receive(0, "JY901Rx", wit(0x52, 16384, -8192, 4096))
sbus(1)
text = report()
gyro = "GYRO gx=1000.00 gy=-500.00 gz=250.00 dps"
assert "JY901S angle=WAITING" in text and gyro in text, text
assert "SBUS READY CH1-16=" + ",".join(["2047"] * 16) in text, text
print("PASS: LPUART0 gyro-only, LPUART3 SBUS and 200 ms logical UART3 report via LPUART2")

receive(0, "JY901Rx", wit(0x53, 8192, -16384, 4096))
sbus(4)
text = report()
assert "JY901S angle=VALID" in text and gyro in text and "SBUS FRAME_LOST" in text, text
sbus(12)
assert "SBUS FAILSAFE" in report()
w32(symbols["xTickCount"], r32(symbols["xTickCount"]) + 301)
receive(0, "JY901Rx", wit(0x53, 8192, 0, 0))
text = report()
assert "angle=VALID roll=45.00" in text and "gz=NA" in text and "GYRO TIMEOUT" in text, text
w32(symbols["xTickCount"], r32(symbols["xTickCount"]) + 301)
text = report()
assert "JY901S angle=TIMEOUT" in text and "GYRO TIMEOUT" in text and "SBUS TIMEOUT" in text, text
print("PASS: angle, gyro, SBUS loss/failsafe and stale sensor reports")

# Worst case: all channels at 2047, negative full scale and full-width counters.
frames = symbols["s_jy901sRx"] + 24  # Jy901sDecoder (20) + Jy901sData.validMask (4)
assert r32(frames) == 3
w32(frames, 0xFFFFFFFF - 3)
w32(symbols["s_pressCount"], 0xFFFFFFFF)
w8(symbols["s_request"], 1)  # JY901S_READ_SUBMITTING, longest read state
receive(0, "JY901Rx", b"".join(wit(t, -32768, -32768, -32768, -32768) for t in (0x51, 0x52, 0x53)))
sbus(3)
text = report(0xFFFFFFFF)
assert "temp=-327.68 frames=4294967295 read=SUBMITTING" in text, text
assert "GYRO gx=-2000.00 gy=-2000.00 gz=-2000.00 dps" in text, text
print("PASS: full-width inputs fit in two 256-byte UART DMA blocks")

# Check the actual FlexCAN0 MB0 after sensor traffic. No motor enable on boot.
mb0 = 0x40304080
assert r32(mb0) == 0x08000000  # TX inactive
receive(1, "RX1", b"id\r\n")
run_task("CyberGear", "vTaskDelay")
assert r32(mb0) == 0x0C680000  # Transmit extended data frame, SRR, IDE, DLC 8
assert r32(mb0 + 4) == 0x7E01 and uc.mem_read(mb0 + 8, 8) == bytes(8)
print("PASS: LPUART1 id command loaded the CyberGear identification frame into CAN0 MB0")

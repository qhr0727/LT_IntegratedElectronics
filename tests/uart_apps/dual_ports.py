"""使用相邻框架的 Unicorn 寄存器模型执行测试工程的 Flash ELF，不打开物理设备。

可选参数为带符号的 Flash ELF 路径。测试从 Applications_Init 开始，跳过复位和时钟初始化。
脚本手动推进任务、Tick、DMA 和外设事件，不仿真真实调度延迟、电气信号或 CAN 仲裁。
"""
import shutil
import struct
import sys
import tempfile
from pathlib import Path

from unicorn import UC_HOOK_CODE
from unicorn.arm_const import (UC_ARM_REG_PC, UC_ARM_REG_LR, UC_ARM_REG_SP, UC_ARM_REG_R0, UC_ARM_REG_R1,
                               UC_ARM_REG_R2, UC_ARM_REG_R3)

if not __debug__:
    raise RuntimeError("需要启用断言")

root = Path(__file__).resolve().parents[2]
framework = root.parent / "Embedded_Framework"
tool = root / "Toolchain/NXP/gcc-10.2-arm32-eabi-b1728/bin"
sys.path.insert(0, str(framework / "test/s32k396_can"))
with tempfile.TemporaryDirectory() as tmp:
    elf = Path(tmp) / "app.elf"
    source = Path(sys.argv[1]) if len(sys.argv) > 1 else root / "build/Empty_UART_flash.elf"
    print("Cortex-M7 offline verification:", source)
    shutil.copyfile(source, elf)
    sys.argv[1:] = [str(tool / "arm-none-eabi-objcopy.exe"), str(tool / "arm-none-eabi-nm.exe"), str(elf)]
    # registers 导入时提取 ARM 指令与符号，将模拟器输入文件留在临时目录。
    import registers as can
from emu import call, r16, r32, symbols as sym, uc, w16, w32
from smoke import U, RX, TX, IRQ, TDMA, TC, fire, deliver_tc

# 模拟启动代码复制有初值的 RAM 段，时钟、向量表和空 BSS 由寄存器模型提供。
for name, start in (("sram", "begin"), ("non_cacheable", "start")):
    rom = sym[f"__{name}_data_rom"]
    ram = sym[f"__{name}_data_{start}__"]
    size = sym[f"__{name}_data_end__"] - ram
    uc.mem_write(ram, bytes(uc.mem_read(rom, size)))
tasks = {}


def capture(cpu, addr, size, data):
    """记录实际 APP 注册的任务和栈，随后在各自的栈上分步执行。"""
    name = bytes(cpu.mem_read(cpu.reg_read(UC_ARM_REG_R1), 20)).split(b"\0")[0].decode()
    sp = cpu.reg_read(UC_ARM_REG_SP)
    top = r32(sp + 4) + 4 * cpu.reg_read(UC_ARM_REG_R2)
    assert name not in tasks
    tasks[name] = (cpu.reg_read(UC_ARM_REG_R0), cpu.reg_read(UC_ARM_REG_R3), r32(sp + 8), top & ~7)


create = sym["xTaskCreateStatic"]
hook = uc.hook_add(UC_HOOK_CODE, capture, begin=create, end=create)
assert call("Applications_Init") == 1, (r32(sym["s_bootStage"]), tasks.keys())
uc.hook_del(hook)
can.finish()
assert set(tasks) == {"Can0Rx", "RX1", "TX1", "CyberGear", "JY901Rx", "JY901Tx", "JY901Ctrl",
                      "SbusRx", "SbusCtrl", "TX2", "SensorReport"}, tasks.keys()
assert not {"CanBench_Init", "LabTest_Init", "Lpuart_Uart_Ip_Init", "FlexCAN_Ip_Init", "Dma_Ip_Init"} & sym.keys()
print("PASS: four UARTs, CAN0 and 11 registered tasks:", *tasks)
w32(sym["xSchedulerRunning"], 1)
contexts = {}


def run(task, until, resume=False):
    """手动切换任务，在指定内核入口暂停。不会模拟抢占、中断仲裁或实际线速。"""
    entry, arg, tcb, top = tasks[task]
    if resume:
        uc.context_restore(contexts[task])
        entry = uc.reg_read(UC_ARM_REG_PC)
        if entry in (sym["vTaskDelay"], sym["xTaskDelayUntil"]):
            # 测试脚本推进 Tick，跳过会真正阻塞任务的延时调用。
            entry = uc.reg_read(UC_ARM_REG_LR)
    else:
        uc.reg_write(UC_ARM_REG_SP, top)
        uc.reg_write(UC_ARM_REG_R0, arg)
    w32(sym["pxCurrentTCB"], tcb)
    if entry == sym[until]:
        uc.emu_start(entry | 1, 0, count=1)
        entry = uc.reg_read(UC_ARM_REG_PC)
    uc.ctl_flush_tb()
    uc.emu_start(entry | 1, sym[until], count=1000000)
    can.finish()
    assert uc.reg_read(UC_ARM_REG_PC) == sym[until], (task, until, hex(uc.reg_read(UC_ARM_REG_PC)))
    contexts[task] = uc.context_save()


run("Can0Rx", "xQueueReceive")
assert not can.reg(can.MCR) & can.FRZACK
assert can.words(can.BASE + can.FILTER, 4) == (0x7E, 0x7F, 0x15000000, 0x1F000000)
rx_tasks = ("JY901Rx", "RX1", "SbusRx")
for i, task in enumerate(rx_tasks):
    run(task, "UartRx_Process")
    run(task, "UartRx_Process", True)
    assert call("UartRx_GetState", i) == 3
assert call("UartRx_GetState", 3) == 0
print("PASS: UART0/1/3 receiving, UART2 TX only")


def receive(n, payload):
    """向环形 DMA 当前写指针注入字节，触发真实 IDLE 中断，再执行原 APP 的接收任务。"""
    dma = RX[n]
    left = r16(dma + 0x36)
    assert len(payload) < left and r32(dma) & 1
    dst = r32(dma + 0x30)
    uc.mem_write(dst, payload)
    w32(dma + 0x30, dst + len(payload))
    w16(dma + 0x36, left - len(payload))
    w32(U[n] + 0x14, r32(U[n] + 0x14) | (1 << 20))
    fire(IRQ[n])
    run(rx_tasks[n], "UartRx_Process", True)


def read_tx(n):
    """读取真实 eDMA 的源数据，检查目的 UART，注入 DMA 完成和线路 TC。"""
    task, queue, dma_irq = {
        0: ("JY901Tx", "s_jy901sUartTx", 5),
        1: ("TX1", "s_uartTx", 5),
        3: ("TX2", "s_reportTx", 13),
    }[n]
    data = bytearray()
    dma = TX[n]
    while call("xQueuePeek", sym[queue + "_ready"], 0x20470000, 0):
        run(task, "Finish", task in contexts)
        src, count = r32(dma + 0x20), r16(dma + 0x36)
        assert r32(U[n] + 0x10) & TDMA and r32(dma + 0x30) == U[n] + 0x1C
        assert 0x20460000 <= src < 0x2046FF00 and src % 32 == 0 and 0 < count <= 256
        data.extend(uc.mem_read(src, count))
        w32(U[n] + 0x14, r32(U[n] + 0x14) & ~TC)
        w32(dma + 0x20, src + count)
        w32(dma, (r32(dma) & ~1) | (1 << 30))
        w32(dma + 8, 1)
        fire(dma_irq)
        deliver_tc(n)
        run(task, "xQueueReceive", True)
    return bytes(data) if n == 0 else data.decode("ascii")


def console(payload=b""):
    if payload:
        receive(1, payload)
    run("CyberGear", "vTaskDelay", "CyberGear" in contexts)
    text = read_tx(1)
    assert "JY901S" not in text and "SBUS" not in text and not read_tx(3)
    return text


def report():
    run("SensorReport", "xTaskDelayUntil", "SensorReport" in contexts)
    assert uc.reg_read(UC_ARM_REG_R1) == 200
    text = read_tx(3)
    assert text.startswith("SBUS ") and "\r\nJY901S " in text and text.count("\r\n") == 2
    assert not read_tx(1)
    return text


assert "CyberGear ready." in console()
assert report() == "SBUS WAITING\r\nJY901S angle=WAITING frames=0 read=IDLE\r\n"
assert console(b"sta") == ""
assert "LOCAL host=0x7E motor=1 unknown mode=-1" in console(b"tus\r\n")
assert "enable [100..60000 ms]" in console(b"help\n")
assert "0x7019 mechPos R" in console(b"params\r")
assert "ERR syntax" in console(b"badcmd\n")
assert "ERR need stop and verified mode" in console(b"enable\n")
assert not can.reg(can.IMASK) & 1
print("PASS: CLI greeting, fragmented status, help, params, invalid input, enable interlock")


def can_exchange(command, request, response_id, response):
    """检查发送邮箱中的扩展帧，在接收 FIFO 注入模拟电机回复。"""
    assert not console(command) and can.reg(can.IMASK) & 1
    assert can.words(can.BASE + can.MB, 4) == (0x0C680000, *request)
    w32(can.BASE + can.MB, 8 << 24)
    w32(can.BASE + can.IFLAG, 1)
    fire(110)
    can.finish()
    can.write_frame(can.WINDOW, response_id, 0x00280000, response)
    w32(can.BASE + can.ERFSR, can.ERFDA | 1)
    fire(110)
    can.finish()
    run("Can0Rx", "xQueueReceive", True)
    return console()


uid = can_exchange(b"id\r\n", (0x7E01, 0, 0), 0x1FE, bytes(range(8)))
assert uid == "ID 1 UID=0001020304050607\r\n"
param = can_exchange(b"read mechPos\n", (0x11007E01, 0x19700000, 0),
                     0x1100017E, struct.pack("<If", 0x7019, -1.25))
assert param == "RX 0x7019 mechPos=-1.250000\r\n", param
print("PASS: UART1 -> CLI -> CAN0 MB0 -> simulated FIFO reply -> UART1:", uid.strip(), param.strip())


def wit(kind, x, y, z, other):
    data = struct.pack("<BBhhhh", 0x55, kind, x, y, z, other)
    return data + bytes([sum(data) & 255])


def sbus(flags):
    channels = sum((1000 + i) << (11 * i) for i in range(16))
    return b"\x0f" + channels.to_bytes(22, "little") + bytes([flags, 0])


w32(sym["xTickCount"], 200)
angles = wit(0x53, 8192, -4096, 16384, 0)
receive(0, wit(0x51, 0, 0, 0, 2512) + wit(0x52, 0, 0, -1024, 0) + angles[:3])
receive(0, angles[3:])
receive(2, sbus(3))
run("JY901Ctrl", "ulTaskGenericNotifyTake")
assert read_tx(0) == b"\xff\xaa\x27\x3d\x00"
receive(0, wit(0x5F, 8192, -4096, 16384, 2512))
run("JY901Ctrl", "ulTaskGenericNotifyTake", True)
text = report()
print(text.strip())
assert "SBUS READY CH1-16=" + ",".join(map(str, range(1000, 1016))) + " CH17=1 CH18=1" in text
assert "JY901S angle=VALID roll=45.00 pitch=-22.50 yaw=90.00 yaw_comp=90.00 deg " in text
assert "gz=-62.50 temp=25.12 frames=4 read=RECEIVED" in text
w32(sym["xTickCount"], 400)
receive(2, sbus(4))
text = report()
assert "SBUS FRAME_LOST lost=1 failsafe=0" in text and "yaw_comp=89.86" in text
w32(sym["xTickCount"], 600)
receive(2, sbus(12))
text = report()
assert "SBUS FAILSAFE lost=1 failsafe=1" in text and "angle=TIMEOUT" in text
w32(sym["xTickCount"], 800)
assert "SBUS TIMEOUT\r\nJY901S angle=TIMEOUT" in report()
w32(sym["xTickCount"], 1000)
receive(0, angles)
receive(2, sbus(0))
text = report()
assert "SBUS READY" in text and "yaw_comp=90.00" in text
# 两个输出均已入队后，先读取 UART2 再读取 UART1，检查发送队列和 DMA 去向。
w32(sym["xTickCount"], 1200)
receive(1, b"status\r")
run("CyberGear", "vTaskDelay", True)
run("SensorReport", "xTaskDelayUntil", True)
telemetry, cli = read_tx(3), read_tx(1)
assert telemetry.startswith("SBUS TIMEOUT\r\nJY901S angle=VALID") and "LOCAL" not in telemetry
assert cli.startswith("LOCAL host=0x7E motor=1") and "lostText=0" in cli
assert "SBUS" not in cli and "JY901S" not in cli
print("PASS: UART2 200 ms, JY901S angles/Gz/temperature/yaw compensation, SBUS 18 channels, "
      "frame loss, failsafe, both timeouts, recovery, no mixed output")

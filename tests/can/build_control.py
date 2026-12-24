"""构建独立 RTD 对照镜像，沿用同一启动、时钟和串口配置。仅生成 RAM ELF。"""
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import os
import subprocess
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
import build_uart as build

os.chdir(build.ROOT)
build.OUT = Path("build/rtd_control")
config = build.ET.parse(".cproject")
options = build.flags(config)
sources = [p for p in build.sources(config)
           if p.as_posix() != "app/can_bench.c" and not p.as_posix().startswith("drivers/can/")
           and not p.name.startswith(("hal_can", "s32k396_can"))]
sources += list(map(Path, ("tests/can/rtd_control.c", "generate/src/FlexCAN_Ip_Sa_PBcfg.c",
                           "RTD/src/FlexCAN_Ip.c", "RTD/src/FlexCAN_Ip_HwAccess.c",
                           "RTD/src/FlexCAN_Ip_Irq.c", "RTD/src/SchM_Can_43_FLEXCAN.c")))
with ThreadPoolExecutor(max_workers=8) as pool:
    objects = list(pool.map(lambda p: build.compile_object(p, options), sources))
build.link(objects, "ram", False)
elf = build.OUT / "Empty_UART_ram.elf"
nm = subprocess.check_output([build.TOOL / "bin/arm-none-eabi-nm.exe", elf]).decode()
if "FlexCAN_Ip_Init" not in nm or any(s in nm for s in (" Can_Init", " hal_can_", " Can_RxTask", "CyberGear")):
    raise RuntimeError("expected isolated RTD CAN image")
print("RTD CAN symbol check passed")

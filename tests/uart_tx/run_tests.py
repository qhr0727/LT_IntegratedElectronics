"""Compile the BSP TX module and CT callback entry points with host-side mocks."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
RX = HERE.parent / "uart_rx"
BSP = ROOT / "BSP/uart"
sys.dont_write_bytecode = True
sys.path.insert(0, str(RX / "tools"))
from uart_rx_stream_test import compiler_candidates, msvc_environment


def main():
    compiler = next(p for p in compiler_candidates() if p.name.lower() in ("cl", "cl.exe"))
    with tempfile.TemporaryDirectory(prefix="uart_tx_") as folder:
        temp = Path(folder)
        for name in ("FreeRTOS", "queue", "semphr", "task",
                     "Dma_Ip", "Dma_Ip_Sa_PBcfg", "Dma_Mux_Ip", "OsIf", "Mcal",
                     "Lpuart_Uart_Ip", "Lpuart_Uart_Ip_Cfg", "Lpuart_Uart_Ip_Irq",
                     "Lpuart_Uart_Ip_HwAccess", "Lpuart_Uart_Ip_Sa_PBcfg"):
            (temp / (name + ".h")).write_text('#include "mock_tx.h"\n', encoding="utf-8")
        (temp / "project_compiler.h").write_text(
            '#pragma once\n#include <intrin.h>\n#define ALWAYS_INLINE inline\n'
            '#define COMPILER_BARRIER() _ReadWriteBarrier()\n'
            '#define ALIGNED(n)\n#define SECTION(n)\n', encoding="utf-8")
        (temp / "util.h").write_text(
            '#pragma once\n#include <assert.h>\n#define ASSERT(x) assert(x)\n#define BUILD_ASSERT(x,m) _Static_assert(x,m)\n'
            '#define ASSERT_MSG(x,m) assert(x)\n#define MIN(a,b) ((a)<(b)?(a):(b))\n'
            '#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))\n', encoding="utf-8")
        exe = temp / "tx_test.exe"
        args = [str(compiler), "/nologo", "/std:c11", "/W4", "/WX", "/O2", "/utf-8",
                "/TC", "/wd4244", f"/I{ROOT / 'data_structure'}", f"/I{temp}", f"/I{HERE}", f"/I{RX}", f"/I{BSP}", f"/I{ROOT / 'common'}",
                str(BSP / "uart_hw.c"), str(BSP / "uart_callbacks.c"),
                str(BSP / "tx/uart_tx.c"), str(HERE / "tx_test.c"),
                f"/Fe{exe}", f"/Fo{folder}{os.sep}"]
        subprocess.run(args, cwd=temp, env=msvc_environment(compiler.resolve()), check=True)
        subprocess.run([str(exe)], cwd=temp, check=True, timeout=10)


if __name__ == "__main__":
    main()

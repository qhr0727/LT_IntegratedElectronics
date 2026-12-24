#!/usr/bin/env python3
"""Run the UART RX module, including the task backend, against an RTD boundary model.

This checks collection and software ordering, not MCU register semantics,
DMA visibility, UART FIFO behavior, or interrupt latency.
"""
from __future__ import annotations

import importlib.util
import os
from pathlib import Path
import subprocess
import sys
import tempfile

sys.dont_write_bytecode = True
PROJECT = Path(__file__).resolve().parents[2]
TESTS = Path(__file__).resolve().parent


def main() -> None:
    spec = importlib.util.spec_from_file_location(
        "uart_rx_stream_tools", TESTS / "tools/uart_rx_stream_test.py")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    compiler = next((path for path in module.compiler_candidates()
                     if path.name.lower() in ("cl", "cl.exe")), None)
    if compiler is None:
        raise RuntimeError("MSVC host compiler was not found")
    environment = module.msvc_environment(compiler.resolve())
    source = PROJECT / "BSP/uart/rx"

    with tempfile.TemporaryDirectory(prefix="uart_rx_frontend_current_") as directory:
        temp = Path(directory)
        for name in ("FreeRTOS.h", "task.h", "semphr.h", "queue.h", "Dma_Ip.h", "Dma_Ip_Sa_PBcfg.h", "Dma_Mux_Ip.h",
                     "Lpuart_Uart_Ip.h", "Lpuart_Uart_Ip_Cfg.h", "Lpuart_Uart_Ip_Irq.h", "Lpuart_Uart_Ip_HwAccess.h",
                     "Lpuart_Uart_Ip_Sa_PBcfg.h", "Mcal.h", "OsIf.h"):
            (temp / name).write_text(
                '#include "mock_frontend_current.h"\n', encoding="utf-8")
        (temp / "project_compiler.h").write_text(
            '#pragma once\n#include <intrin.h>\n#define ALWAYS_INLINE inline\n'
            '#define COMPILER_BARRIER() _ReadWriteBarrier()\n'
            '#define ALIGNED(n)\n#define SECTION(n)\n', encoding="utf-8")
        (temp / "util.h").write_text(
            '#pragma once\n#include <assert.h>\n#define ASSERT(x) assert(x)\n#define BUILD_ASSERT(x,m) _Static_assert(x,m)\n'
            '#define ASSERT_MSG(x,m) assert(x)\n'
            '#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))\n'
            '#define MIN(a,b) ((a)<(b)?(a):(b))\n', encoding="utf-8")
        executable = temp / "frontend_current_test.exe"
        # Existing ring narrowing and the explicit uint8_t complement of ENBL
        # are intentional target-C conversions, diagnosed differently by MSVC.
        command = [str(compiler), "/nologo", "/std:c11", "/W4", "/WX", "/O2",
                   "/utf-8", "/TC", "/D_CRT_SECURE_NO_WARNINGS", "/wd4244", "/wd4310",
                   f"/I{temp}", f"/I{TESTS}", f"/I{source}", f"/I{source.parent}",
                   f"/I{PROJECT}", f"/I{PROJECT / 'common'}",
                   f"/I{PROJECT / 'data_structure'}", str(source / "uart_rx.c"),
                   str(source / "uart_rx_backend.c"), str(source / "uart_rx_frontend.c"),
                   str(source.parent / "uart_hw.c"), str(source.parent / "uart_callbacks.c"),
                   str(TESTS / "frontend_current_test.c"),
                   f"/Fe{executable}", f"/Fo{temp}{os.sep}"]
        result = subprocess.run(command, cwd=temp, env=environment,
                                capture_output=True, text=True, errors="replace")
        if result.returncode:
            raise RuntimeError(result.stdout + result.stderr)
        cases = subprocess.check_output([str(executable), "--list"], text=True).splitlines()
        for name in cases:
            result = subprocess.run([str(executable), name], capture_output=True,
                                    text=True, errors="replace", timeout=10)
            if result.returncode:
                raise RuntimeError(f"{name}:\n{result.stdout}{result.stderr}")
            print(result.stdout.strip())
        print(f"PASS: {len(cases)} cases using the complete UART RX module and ring code")
        print("Boundary: RTD/kernel/register semantics are mocked; no board timing coverage.")


if __name__ == "__main__":
    main()

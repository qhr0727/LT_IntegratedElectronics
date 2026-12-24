#!/usr/bin/env python3
"""Test real UART RX registration/backend/ring behavior with hardware/kernel mocks.

Each case runs in a fresh process because registration is a startup-only API.
No firmware download, serial transmission, or timing validation is performed.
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

    with tempfile.TemporaryDirectory(prefix="uart_rx_instance_test_") as directory:
        temp = Path(directory)
        for name in ("FreeRTOS.h", "task.h", "semphr.h", "queue.h"):
            (temp / name).write_text(
                '#include "mock_instance_freertos.h"\n', encoding="utf-8")
        (temp / "Lpuart_Uart_Ip.h").write_text(
            '#pragma once\n#define LPUART_INSTANCE_COUNT (5U)\n', encoding="utf-8")
        (temp / "project_compiler.h").write_text(
            '#pragma once\n#include <intrin.h>\n#define ALWAYS_INLINE inline\n'
            '#define COMPILER_BARRIER() _ReadWriteBarrier()\n'
            '#define ALIGNED(n)\n#define SECTION(n)\n', encoding="utf-8")
        (temp / "util.h").write_text(
            '#pragma once\n#include <assert.h>\n#define ASSERT(x) assert(x)\n#define BUILD_ASSERT(x,m) _Static_assert(x,m)\n'
            '#define ASSERT_MSG(x,m) assert(x)\n'
            '#define MIN(a,b) ((a)<(b)?(a):(b))\n', encoding="utf-8")
        executable = temp / "instance_test.exe"
        command = [str(compiler), "/nologo", "/std:c11", "/W4", "/WX", "/O2",
                   "/utf-8", "/TC", "/D_CRT_SECURE_NO_WARNINGS", "/wd4244",
                   f"/I{temp}", f"/I{TESTS}", f"/I{source}", f"/I{source.parent}",
                   f"/I{PROJECT}", f"/I{PROJECT / 'common'}",
                   f"/I{PROJECT / 'data_structure'}", str(source / "uart_rx.c"),
                   str(source / "uart_rx_backend.c"), str(TESTS / "instance_test.c"),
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
        print(f"PASS: {len(cases)} cases using real registration, backend and ring code")
        print("Boundary: frontend and FreeRTOS are mocked; no hardware timing coverage.")


if __name__ == "__main__":
    main()

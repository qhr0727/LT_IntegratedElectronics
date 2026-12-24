"""Run protocol vectors and actual APP registration/parse code with MSVC mocks."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
RX = HERE.parent / "uart_rx"
APP = ROOT / "APP"
sys.dont_write_bytecode = True
sys.path.insert(0, str(RX / "tools"))
from uart_rx_stream_test import compiler_candidates, msvc_environment


def main():
    cl = next(p for p in compiler_candidates() if p.name.lower() in ("cl", "cl.exe"))
    env = msvc_environment(cl.resolve())
    with tempfile.TemporaryDirectory(prefix="uart_apps_") as directory:
        out = Path(directory)
        paths = [out, HERE, RX, APP / "sbus", APP / "jy901s",
                 APP / "labs", ROOT / "BSP/uart", ROOT / "data_structure"]
        flags = [str(cl), "/nologo", "/std:c11", "/TC", "/O2", "/W4", "/WX", "/utf-8",
                 *[f"/I{p}" for p in paths], f"/Fo{directory}{os.sep}"]

        def build(name, sources, extra=()):
            exe = out / (name + ".exe")
            subprocess.run([*flags, *extra, *map(str, sources), f"/Fe{exe}"],
                           cwd=out, env=env, check=True)
            subprocess.run([exe], cwd=out, check=True, timeout=10)
            return exe

        for name in ("sbus", "jy901s"):
            build(name, [APP / name / f"{name}_protocol.c", HERE / f"{name}_test.c"])

        for hdr in ("FreeRTOS", "queue", "semphr", "task"):
            (out / f"{hdr}.h").write_text('#include "mock_apps.h"\n', encoding="utf-8")
        (out / "project_compiler.h").write_text(
            '#pragma once\n#include <intrin.h>\n#define ALWAYS_INLINE inline\n'
            '#define COMPILER_BARRIER() _ReadWriteBarrier()\n#define ALIGNED(n)\n'
            '#define SECTION(n)\n', encoding="utf-8")
        (out / "util.h").write_text(
            '#pragma once\n#include <assert.h>\n#define ASSERT(x) assert(x)\n#define BUILD_ASSERT(x,m) _Static_assert(x,m)\n'
            '#define ASSERT_MSG(x,m) assert(x)\n#define MIN(a,b) ((a)<(b)?(a):(b))\n',
            encoding="utf-8")
        sources = [HERE / "apps_test.c",
                   *sorted((APP / "sbus").glob("*.c")), *sorted((APP / "jy901s").glob("*.c"))]
        for enable in (0, 1):
            (out / "project_config.h").write_text(
                f"#pragma once\n#define APP_TEST_ENABLE {enable}\n#define CONFIG_SMP 0\n",
                encoding="utf-8")
            # Disabled builds do not compile or link the UART1 experiment.
            lab = [APP / "labs/lab_test.c", APP / "labs/uart_lab_protocol.c"] if enable else []
            exe = build(f"apps{enable}", sources + lab, ["/wd4244", "/D_CRT_SECURE_NO_WARNINGS"])
            subprocess.run([exe, "sbus-first"], cwd=out, check=True, timeout=10)


if __name__ == "__main__":
    main()

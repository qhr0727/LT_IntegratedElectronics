"""Run the original CAN lab and the CyberGear console in separate host builds."""
import argparse
from pathlib import Path
import os
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.dont_write_bytecode = True
sys.path.insert(0, str(HERE.parent / "uart_rx/tools"))
from uart_rx_stream_test import compiler_candidates, msvc_environment


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cybergear", action="store_true", help="Run only the CyberGear console tests")
    options = parser.parse_args()
    compiler = next(p for p in compiler_candidates() if p.name.lower() in ("cl", "cl.exe"))
    with tempfile.TemporaryDirectory(prefix="can0_") as directory:
        out = Path(directory)
        for name in ("FreeRTOS", "queue", "task", "semphr", "project_compiler", "util",
                     "FlexCAN_Ip", "FlexCAN_Ip_HwAccess", "FlexCAN_Ip_Sa_PBcfg", "IntCtrl_Ip"):
            (out / (name + ".h")).write_text('#include "mock_can.h"\n', encoding="utf-8")
        if not options.cybergear:
            sources = [*sorted((ROOT / "BSP/can").glob("*.c")),
                       *sorted((ROOT / "APP/labs/can").glob("*.c")),
                       ROOT / "APP/protocol/board_can.c", HERE / "can_test.c"]
            # Match the firmware search paths so tests also require bare header names.
            includes = [out, HERE, ROOT / "common", ROOT / "BSP/can",
                        ROOT / "APP/labs/can", ROOT / "APP/protocol"]
            exe = out / "can_test.exe"
            args = [str(compiler), "/nologo", "/std:c11", "/W4", "/WX", "/O2", "/utf-8", "/TC",
                    "/DCONFIG_CYBERGEAR_ENABLE=0", *(f"/I{p}" for p in includes), *map(str, sources),
                    f"/Fe{exe}", f"/Fo{directory}{os.sep}"]
            subprocess.run(args, cwd=out, env=msvc_environment(compiler.resolve()), check=True)
            for case in ("normal", "start-failure", "capacity"):
                subprocess.run([str(exe), case], cwd=out, check=True, timeout=10)

        # Use the application's real driver headers and mock only the host dependencies.
        (out / "FreeRTOS.h").write_text(
            '#pragma once\n#include "mock_can.h"\n'
            'typedef void (*TaskFunction_t)(void *);\n'
            'TickType_t xTaskGetTickCount(void);\n'
            'BaseType_t xQueueReset(QueueHandle_t);\n'
            'BaseType_t xQueuePeek(QueueHandle_t, void *, TickType_t);\n'
            '#define configSTACK_DEPTH_TYPE uint32_t\n', encoding="utf-8")
        (out / "ring_buffer.h").write_text(
            '#pragma once\nstruct ring_buf { int unused; };\n#define RING_BUFFER_MAX_SIZE 65535U\n',
            encoding="utf-8")
        gear = ROOT / "app/cybergear"
        includes = [out, HERE, ROOT / "common", ROOT / "drivers/include",
                    ROOT / "app", gear, ROOT / "app/protocol"]
        exe = out / "cybergear_test.exe"
        args = [str(compiler), "/nologo", "/std:c11", "/W4", "/WX", "/O2", "/utf-8", "/TC",
                "/DCONFIG_CYBERGEAR_ENABLE=1",
                *(f"/I{p}" for p in includes),
                *map(str, sorted(gear.glob("*.c"))), str(ROOT / "app/protocol/board_can.c"),
                str(HERE / "cybergear_test.c"), f"/Fe{exe}", f"/Fo{directory}{os.sep}"]
        subprocess.run(args, cwd=out, env=msvc_environment(compiler.resolve()), check=True)
        subprocess.run([str(exe)], cwd=out, check=True, timeout=10)


if __name__ == "__main__":
    main()

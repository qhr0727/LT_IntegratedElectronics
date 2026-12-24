"""按副本 .cproject 的源目录、排除项和头文件路径生成 M7_0 的 Flash 和 RAM 镜像。"""
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import argparse
import os
import subprocess
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[1]
TOOL = Path("Toolchain/NXP/gcc-10.2-arm32-eabi-b1728")
GCC = TOOL / "bin/arm-none-eabi-gcc.exe"
OUT = Path("build")
CPU = ["-mcpu=cortex-m7", "-mthumb", "-mlittle-endian", "-mfloat-abi=hard", "-mfpu=fpv5-sp-d16",
       "-specs=nano.specs", "-specs=nosys.specs", f"--sysroot={TOOL.as_posix()}/arm-none-eabi/lib"]
CFLAGS = ["-std=c11", "-O0", "-ggdb3", "-funsigned-char", "-fomit-frame-pointer",
          "-fno-short-enums", "-funsigned-bitfields", "-fno-common", "-ffunction-sections",
          "-fdata-sections", "-Wall", "-Wextra", "-Wstrict-prototypes", "-Wsign-compare",
          "-Werror=implicit-function-declaration", "-Wundef", "-Wdouble-promotion", "-Werror=parentheses"]


def sources(config):
    """只使用 S32DS 的构建源目录。排除项针对当前工程，按完整相对路径匹配。"""
    files = []
    for entry in config.findall(".//sourceEntries/entry"):
        base = Path(entry.get("name"))
        excludes = [base / p for p in entry.get("excluding", "").split("|") if p]
        for path in base.rglob("*"):
            if path.suffix.lower() not in (".c", ".s"):
                continue
            if any(path == x or x in path.parents for x in excludes):
                continue
            files.append(path)
    return sorted(files)


def flags(config):
    """将 S32DS 相对于 Debug_FLASH 的配置转换为相对于项目根目录的参数。"""
    option = config.find(".//option[@superClass='gnu.c.compiler.option.include.paths']")
    dirs = [x.get("value").strip('"').removeprefix("$"+"{ProjDirPath}/").removeprefix("../")
            for x in option.findall("listOptionValue")]
    symbols = config.find(".//option[@valueType='definedSymbols']")
    return ["-I" + p for p in dirs] + ["-D" + x.get("value") for x in symbols.findall("listOptionValue")]


def compile_object(path, options):
    obj = OUT / "obj" / path.with_suffix(".o")
    obj.parent.mkdir(parents=True, exist_ok=True)
    args = CFLAGS if path.suffix.lower() == ".c" else ["-x", "assembler-with-cpp", "-ggdb3"]
    subprocess.run([GCC, *CPU, *args, *options, "-c", path, "-o", obj], check=True)
    return obj


def link(objects, mode, loopback):
    """两个镜像共用同一批目标文件。RAM 调试保留 PEmicro 的多核停驻区。"""
    script = Path("Project_Settings/Linker_Files") / f"linker_{mode}_s32k396.ld"
    if mode == "ram":
        raw = script.read_text(encoding="utf-8")
        assert raw.count(".sram :") == 1
        script = OUT / "linker_uart_ram.ld"
        script.write_text(raw.replace(".sram :", ".sram ORIGIN(int_sram) + 0x4000 :"), encoding="utf-8")
    dst = OUT / f"Empty_UART_{mode}"
    response = dst.with_suffix(".args")
    response.write_text("\n".join(f'"{p.as_posix()}"' for p in objects), encoding="utf-8")
    elf = dst.with_suffix(".elf")
    wrap = ["-Wl,--wrap=hal_can_init"] if loopback else []
    subprocess.run([GCC, *CPU, *wrap, "-nostartfiles", "--entry=Reset_Handler", "-ggdb3",
                    "-T", script, "-Wl,--gc-sections", f"-Wl,-Map,{dst}.map", f"@{response}",
                    "-lc", "-lm", "-lgcc", "-o", elf], check=True)
    subprocess.run([TOOL / "bin/arm-none-eabi-size.exe", elf], check=True)


def main():
    global OUT
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--bench", action="store_true", help="恢复 UART1 双向压测和 CAN0 外部台架，输出到 build/bench")
    parser.add_argument("--can-loopback", action="store_true", help="使用内部回环，输出到 build/loopback")
    args = parser.parse_args()
    OUT = Path("build/loopback" if args.can_loopback else "build/bench" if args.bench else "build")
    os.chdir(ROOT)
    config = ET.parse(".cproject")
    inputs, options = sources(config), flags(config)
    if args.bench or args.can_loopback:
        options.append("-DCONFIG_CYBERGEAR_ENABLE=0")
    if args.can_loopback:
        inputs.append(Path("tests/can/loopback.c"))
        options.append("-DCAN_BENCH_LOOPBACK=1")
    print(f"{len(inputs)} translation units", flush=True)
    with ThreadPoolExecutor(max_workers=8) as executor:
        objects = list(executor.map(lambda path: compile_object(path, options), inputs))
    for mode in ("flash", "ram"):
        link(objects, mode, args.can_loopback)


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
"""Synchronize this S32DS C project's IntelliSense configurations.

Reads .cproject and .vscode/s32ds_paths.json without changing the build.
--watch monitors both inputs and the generator itself once per second.
The generated c_cpp_properties.json is only rewritten when its content changes.
"""
from __future__ import annotations

import argparse
import json
import os
from pathlib import Path
import re
import runpy
import shlex
import sys
import time
import xml.etree.ElementTree as ET

PROJECT = Path(__file__).resolve().parents[1]
VARIABLE = re.compile(r"\$\{([^{}]+)\}")


def expand(value: str, variables: dict[str, str]) -> str:
    """Resolve Eclipse variables without silently dropping an unknown path."""
    def replace(match: re.Match[str]) -> str:
        name = match.group(1)
        if name.startswith("workspace_loc:/" + variables["ProjName"]):
            suffix = name[len("workspace_loc:/" + variables["ProjName"]):]
            return variables["ProjDirPath"] + suffix
        if name not in variables:
            raise ValueError(f"Unknown S32DS variable: {name}; add it to s32ds_paths.json")
        return variables[name]

    for _ in range(10):
        if "${" not in value:
            return value
        updated = VARIABLE.sub(replace, value)
        if updated == value:
            break
        value = updated
    raise ValueError(f"Unresolved S32DS variable: {value}")


def option(options: list[ET.Element], suffix: str) -> ET.Element | None:
    """Tool options override matching toolchain options."""
    return next((item for item in reversed(options)
                 if item.get("superClass", item.get("id", "")).endswith(suffix)), None)


def value(options: list[ET.Element], suffix: str, default: str = "") -> str:
    item = option(options, suffix)
    return item.get("value", default) if item is not None else default


def list_values(options: list[ET.Element], suffix: str) -> list[str]:
    item = option(options, suffix)
    return [] if item is None else [entry.get("value", "")
                                   for entry in item.findall("listOptionValue")]


def absolute_path(raw: str, base: Path, variables: dict[str, str]) -> Path:
    path = Path(expand(raw, variables).strip('"').replace("\\", "/"))
    return (base / path).resolve() if not path.is_absolute() else path.resolve()


def vscode_path(path: Path, project: Path) -> str:
    """Never persist the machine's absolute path in IntelliSense settings."""
    try:
        relative = os.path.relpath(path, project)
    except ValueError as error:
        raise ValueError(f"Cannot make {path} relative to {project}") from error
    return (Path("${workspaceFolder}") / relative).as_posix()


def compiler_arguments(options: list[ET.Element], variables: dict[str, str]) -> list[str]:
    args = []
    for suffix, flag in ((".target.mcpu", "-mcpu="),
                         (".target.fpu.abi", "-mfloat-abi="),
                         (".target.fpu.unit", "-mfpu=")):
        selected = value(options, suffix).rsplit(".", 1)[-1]
        if selected:
            args.append(flag + selected)
    instruction = value(options, ".target.instructionset").rsplit(".", 1)[-1]
    endian = value(options, ".target.endianness").rsplit(".", 1)[-1]
    if instruction:
        args.append("-m" + instruction)
    if endian:
        args.append("-m" + endian + "-endian")
    for suffix in (".target.sysroot", ".optimization.flags", ".misc.other"):
        args.extend(shlex.split(expand(value(options, suffix), variables)))
    if value(options, ".optimization.unsignedbitfields") == "true":
        args.append("-funsigned-bitfields")
    level = value(options, ".optimization.level").rsplit(".", 1)[-1]
    levels = {"none": "0", "optimize": "1", "more": "2", "most": "3", "size": "s"}
    if level:
        args.append("-O" + levels[level])
    args.extend("-U" + expand(item, variables)
                for item in list_values(options, ".preprocessor.undef.symbols"))
    return list(dict.fromkeys(arg for arg in args if arg != "-c"))


def configuration(project: Path, build: ET.Element, variables: dict[str, str]) -> dict:
    name = build.attrib["name"]
    folders = build.findall("folderInfo")
    if any(item.get("resourcePath", "") for item in folders) or build.findall("fileInfo"):
        raise ValueError(f"{name}: per-file/folder overrides need a compilation database")
    chain = next(item for item in folders if not item.get("resourcePath")).find("toolChain")
    compiler = next(item for item in chain.findall("tool")
                    if ".tool.c.compiler" in item.get("superClass", ""))
    options = chain.findall("option") + compiler.findall("option")
    builder = chain.find("builder")
    build_path = builder.get("buildPath", str(project / name))
    build_dir = absolute_path(build_path, project, variables)
    compiler_dir = absolute_path(value(options, ".option.compiler.path"), project, variables)
    executable = compiler_dir / "bin/arm-none-eabi-gcc.exe"
    if not executable.is_file():
        raise ValueError(f"Compiler does not exist: {executable}")

    includes = []
    for item in list_values(options, ".compiler.option.include.paths"):
        directory = absolute_path(item, build_dir, variables)
        if not directory.is_dir():
            raise ValueError(f"{name}: include directory does not exist: {directory}")
        text = vscode_path(directory, project)
        if text not in includes:
            includes.append(text)
    standard = value(options, ".dialect.std").rsplit(".", 1)[-1]
    if not standard:
        raise ValueError(f"{name}: C language standard is not explicitly configured")
    args = compiler_arguments(options, variables)
    for index, arg in enumerate(args):
        if arg.startswith("--sysroot="):
            sysroot = absolute_path(arg.removeprefix("--sysroot="), build_dir, variables)
            args[index] = "--sysroot=" + vscode_path(sysroot, project)
        elif index and args[index - 1] in ("--sysroot", "-isysroot"):
            args[index] = vscode_path(absolute_path(arg, build_dir, variables), project)
    return {
        "name": name,
        "compilerPath": vscode_path(executable, project),
        "compilerArgs": args,
        "intelliSenseMode": "windows-gcc-arm",
        "cStandard": standard,
        "defines": [expand(item, variables) for item in
                    list_values(options, ".preprocessor.def.symbols")],
        "includePath": includes,
    }


def sync(project: Path) -> bool:
    """Validate every configuration before replacing the editor's previous one."""
    variables = dict(os.environ)
    variables.update(json.loads((project / ".vscode/s32ds_paths.json").read_text(encoding="utf-8")))
    variables.update(ProjDirPath=project.as_posix(), ProjName=project.name)
    root = ET.parse(project / ".cproject").getroot()
    builds = root.findall("./storageModule/cconfiguration/storageModule/configuration")
    if not builds:
        raise ValueError("No S32DS build configurations found")
    result = {"configurations": [configuration(project, build, variables) for build in builds],
              "version": 4}
    content = json.dumps(result, indent=4, ensure_ascii=False) + "\n"
    output = project / ".vscode/c_cpp_properties.json"
    if output.exists() and output.read_text(encoding="utf-8") == content:
        return False
    temporary = output.with_suffix(".json.tmp")
    temporary.write_text(content, encoding="utf-8")
    temporary.replace(output)
    return True


def watch(project: Path) -> None:
    generator = Path(__file__).resolve()
    inputs = [project / ".cproject", project / ".vscode/s32ds_paths.json", generator]
    previous = None
    last_error = None
    print("[s32ds-sync] Watching .cproject, s32ds_paths.json and the sync script", flush=True)
    while True:
        try:
            signature = tuple((path.stat().st_mtime_ns, path.stat().st_size) for path in inputs)
            if signature != previous:
                # A folder-open task can outlive edits to this script. Load the
                # same generator as a fresh manual sync on each input change.
                changed = runpy.run_path(str(generator))["sync"](project)
                print("[s32ds-sync] " + ("Updated" if changed else "Up to date"), flush=True)
                previous = signature
                last_error = None
        except (OSError, ValueError, ET.ParseError, KeyError, StopIteration,
                SyntaxError, ImportError) as error:
            # Either the generator or its inputs may be mid-save.
            if str(error) != last_error:
                print(f"[s32ds-sync] Kept previous configuration: {error}", file=sys.stderr, flush=True)
                last_error = str(error)
        time.sleep(1)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--watch", action="store_true", help="sync automatically after saved changes")
    parser.add_argument("--project", type=Path, default=PROJECT, help="S32DS project directory")
    args = parser.parse_args()
    try:
        if args.watch:
            watch(args.project.resolve())
        else:
            changed = sync(args.project.resolve())
            print("[s32ds-sync] " + ("Updated" if changed else "Up to date"))
    except KeyboardInterrupt:
        return 0
    except (OSError, ValueError, ET.ParseError, KeyError, StopIteration) as error:
        print(f"[s32ds-sync] Failed; previous configuration kept: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())

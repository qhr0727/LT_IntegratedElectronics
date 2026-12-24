#!/usr/bin/env python3
"""Legacy raw stream sender and local APP/labs/stream_check.c tests.

For firmware with HELLO/TEST handshakes, use uart_rx_suite.py.

Serial sending needs pyserial: python -m pip install pyserial
Self-test and dry-run use only the Python standard library and never open a port.

Independent board validation: stop this sender, reset the board, wait for RX ready,
then start a fresh sender process. Every process starts at the fixed seed. Feed
boundaries never reseed. A hardware-fault recovery invalidates that test session;
it cannot automatically realign an already running sender to a reset checker.

Each write sends one segment followed by a flush and at least 2 ms before the
next segment. Verify actual gaps (within 300 us per segment) on the wire.
boundary uses sizes around 128/256/2048. stress sends a finite sequence.
continuous sends until Ctrl+C (or --bytes).
"""

from __future__ import annotations

import argparse
import json
import math
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import time


SEED = 0xC0DEF00D
MASK32 = 0xFFFFFFFF
GOLDEN16 = bytes.fromhex("c5394e3703088ba85d9dcbe39b9ec31a")
BOUNDARY_CHUNKS = (1, 2, 3, 7, 31, 63, 64, 65, 127, 128, 129,
                   255, 256, 257, 511, 512, 513, 1023, 2047, 2048, 2049)
PROJECT = Path(__file__).resolve().parents[3]


def next_state(state: int) -> int:
    """Unsigned 32-bit xorshift(13,17,5); emit high byte after advancing."""
    state ^= (state << 13) & MASK32
    state ^= state >> 17
    state ^= (state << 5) & MASK32
    return state & MASK32


class StreamGenerator:
    def __init__(self) -> None:
        self.state = SEED

    def take(self, count: int) -> bytes:
        result = bytearray(count)
        for index in range(count):
            self.state = next_state(self.state)
            result[index] = self.state >> 24
        return bytes(result)


def expected_stats(data: bytes, mode: int) -> dict[str, int]:
    result = dict(expected_state=SEED, reset_count=0, total_bytes=0,
                  session_bytes=0, mismatch_count=0, first_error_valid=0,
                  first_error_offset=0, first_error_session_offset=0,
                  last_error_offset=0, first_error_session=0,
                  first_expected=0, first_actual=0)

    def feed(block: bytes) -> None:
        for actual in block:
            result["expected_state"] = next_state(result["expected_state"])
            expected = result["expected_state"] >> 24
            if actual != expected:
                if not result["first_error_valid"]:
                    result.update(first_error_valid=1,
                                  first_error_offset=result["total_bytes"],
                                  first_error_session_offset=result["session_bytes"],
                                  first_error_session=result["reset_count"],
                                  first_expected=expected, first_actual=actual)
                result["mismatch_count"] += 1
                result["last_error_offset"] = result["total_bytes"]
            result["total_bytes"] += 1
            result["session_bytes"] += 1

    if mode == 3:
        feed(data[:37])
    elif mode == 4:
        feed(bytes([(data[0] if data else 0xC5) ^ 0x80]))
    if mode >= 3:
        result.update(expected_state=SEED, session_bytes=0, reset_count=1)
    feed(data)
    return result


def compiler_candidates() -> list[Path]:
    candidates = []
    for name in ("gcc", "clang", "cc", "cl"):
        found = shutil.which(name)
        if found:
            candidates.append(Path(found))
    if os.name == "nt":
        for root in (Path(os.environ.get("ProgramFiles(x86)", "C:/Program Files (x86)")),
                     Path(os.environ.get("ProgramFiles", "C:/Program Files"))):
            candidates.extend(sorted(root.glob(
                "Microsoft Visual Studio/*/*/VC/Tools/MSVC/*/bin/Hostx64/x64/cl.exe"),
                reverse=True))
        for prefix in ("C:/msys64", "D:/msys64"):
            for flavor in ("ucrt64", "mingw64"):
                candidate = Path(prefix) / flavor / "bin/gcc.exe"
                if candidate.is_file():
                    candidates.append(candidate)
    return candidates


def msvc_environment(compiler: Path) -> dict[str, str]:
    """Configure only compiler/SDK paths; no shell or vcvars invocation needed."""
    env = os.environ.copy()
    vc_root = compiler.parents[3]
    kits = Path(env.get("ProgramFiles(x86)", "C:/Program Files (x86)")) / "Windows Kits/10"
    versions = sorted((kits / "Include").glob("10.*"), reverse=True)
    for include in versions:
        libraries = kits / "Lib" / include.name
        if (include / "ucrt/stdio.h").is_file() and (libraries / "um/x64/kernel32.lib").is_file():
            env["INCLUDE"] = os.pathsep.join(str(path) for path in (
                vc_root / "include", include / "ucrt", include / "shared", include / "um"))
            env["LIB"] = os.pathsep.join(str(path) for path in (
                vc_root / "lib/x64", libraries / "ucrt/x64", libraries / "um/x64"))
            env["PATH"] = str(compiler.parent) + os.pathsep + env.get("PATH", "")
            return env
    if env.get("INCLUDE") and env.get("LIB"):
        return env
    raise RuntimeError("MSVC found, but Windows SDK include/lib paths are unavailable")


def build_host_test(temp: Path, compiler_arg: str | None) -> Path:
    candidates = [Path(compiler_arg)] if compiler_arg else compiler_candidates()
    if not candidates:
        raise RuntimeError("No host C compiler found; pass --cc PATH (gcc/clang/MSVC)")
    compiler = candidates[0]
    source = PROJECT / "APP/labs/stream_check.c"
    test_source = PROJECT / "tests/uart_rx/stream_check_test.c"
    include = source.parent
    executable = temp / ("stream_check_test.exe" if os.name == "nt" else "stream_check_test")
    env = None
    if compiler.name.lower() in ("cl", "cl.exe"):
        env = msvc_environment(compiler.resolve())
        command = [str(compiler), "/nologo", "/std:c11", "/W4", "/WX", "/O2",
                   "/utf-8", "/D_CRT_SECURE_NO_WARNINGS", "/TC", f"/I{include}",
                   str(source), str(test_source), f"/Fe{executable}", f"/Fo{temp}{os.sep}"]
    else:
        command = [str(compiler), "-std=c99", "-Wall", "-Wextra", "-Werror", "-O2",
                   "-I", str(include), str(source), str(test_source), "-o", str(executable)]
    completed = subprocess.run(command, cwd=temp, env=env, capture_output=True,
                               text=True, errors="replace", check=False)
    if completed.returncode:
        raise RuntimeError("Host C compilation failed:\n" + completed.stdout + completed.stderr)
    print(f"Host compiler: {compiler}")
    return executable


def self_test(compiler_arg: str | None) -> None:
    state = 1
    for known in (0x00042021, 0x04080601, 0x9DCCA8C5, 0x1255994F, 0x8EF917D1):
        state = next_state(state)
        assert state == known, "xorshift32 state reference mismatch"
    assert StreamGenerator().take(16) == GOLDEN16, "fixed-seed golden vector mismatch"
    generator = StreamGenerator()
    assert b"".join(generator.take(n) for n in (1, 7, 128, 256, 3)) == StreamGenerator().take(395)
    valid = StreamGenerator().take(16384)
    corrupt = bytearray(valid)
    corrupt[777] ^= 0xA5
    cases = [
        ("empty", b"", 2),
        ("golden16", GOLDEN16, 0),
        ("whole-feed", valid, 0),
        ("one-byte-feed", valid, 1),
        ("split-127-128-129-255-256-257-2048", valid, 2),
        ("loss-1", valid[:1000] + valid[1001:], 2),
        ("loss-256", valid[:1024] + valid[1280:], 2),
        ("duplicate-1", valid[:1000] + valid[999:1000] + valid[1000:], 2),
        ("duplicate-256", valid[:1024] + valid[768:1024] + valid[1024:], 2),
        ("corruption-one", bytes(corrupt), 2),
        ("reset-clean", valid, 3),
        ("reset-preserves-error", valid, 4),
        ("long-one-million", StreamGenerator().take(1_000_000), 2),
    ]
    with tempfile.TemporaryDirectory(prefix="uart_rx_stream_") as directory:
        temp = Path(directory)
        executable = build_host_test(temp, compiler_arg)
        for name, data, mode in cases:
            vector = temp / "vector.bin"
            vector.write_bytes(data)
            result = subprocess.run([str(executable), str(vector), str(mode)],
                                    capture_output=True, text=True, check=True)
            actual = json.loads(result.stdout)
            expected = expected_stats(data, mode)
            if actual != expected:
                raise AssertionError(f"{name}: C={actual}, expected={expected}")
            if name.startswith(("loss-", "duplicate-")):
                assert actual["mismatch_count"] > 0, f"{name}: loss/dup was not detected"
            if name == "corruption-one":
                assert actual["mismatch_count"] == 1 and actual["first_error_offset"] == 777
            if name == "reset-preserves-error":
                assert actual["mismatch_count"] == 1 and actual["first_error_session"] == 0
            print(f"PASS {name}: bytes={actual['total_bytes']} mismatches={actual['mismatch_count']}")
    print(f"PASS actual C execution: {len(cases)} cases; split/loss/dup/corruption/reset/long sequence")


def send_stream(args: argparse.Namespace) -> None:
    try:
        import serial  # Optional dependency; never imported by --self-test/--dry-run.
    except ImportError as error:
        raise RuntimeError("Serial sending needs pyserial: python -m pip install pyserial") from error
    total = args.bytes if args.bytes is not None else (0 if args.mode == "continuous" else
                                                       65536 if args.mode == "boundary" else 1048576)
    generator = StreamGenerator()
    sent = 0
    chunk_index = 0
    drain_complete = False
    started = time.monotonic()
    print(f"Start fresh seed=0x{SEED:08X}; {args.port}, {args.baud} 8N1, mode={args.mode}")
    print("Board must already be RX-ready. After a fault, stop sender and reset board before a new run.")
    try:
        with serial.Serial(port=args.port, baudrate=args.baud, bytesize=serial.EIGHTBITS,
                           parity=serial.PARITY_NONE, stopbits=serial.STOPBITS_ONE,
                           timeout=0, write_timeout=5, xonxoff=False, rtscts=False,
                           dsrdtr=False) as port:
            while total == 0 or sent < total:
                count = (BOUNDARY_CHUNKS[chunk_index % len(BOUNDARY_CHUNKS)]
                         if args.mode == "boundary" else args.chunk)
                if total:
                    count = min(count, total - sent)
                data = generator.take(count)
                port.write_timeout = max(5.0, len(data) * 10 / args.baud * 2 + 5)
                written = port.write(data)
                sent += written or 0
                if written != len(data):
                    raise RuntimeError(f"Short serial write: {written}/{len(data)} bytes")
                chunk_index += 1
                port.flush()
                if total == 0 or sent < total:
                    time.sleep(args.gap_ms / 1000.0)
            drain_complete = True
    except KeyboardInterrupt:
        print("Stopped by Ctrl+C")
    finally:
        elapsed = max(time.monotonic() - started, 0.001)
        print(f"submitted_bytes={sent} drain_complete={drain_complete} "
              f"elapsed_s={elapsed:.3f} average_Bps={sent / elapsed:.1f}")
        if not drain_complete:
            print("Interrupted/error run: queued serial bytes may not all have reached the board.")
        print("Compare board total/session bytes, mismatch_count, first-error and hardware/ring fault counters.")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--self-test", action="store_true", help="compile and execute actual C host tests; no serial access")
    parser.add_argument("--cc", help="host C compiler path for --self-test")
    parser.add_argument("--dry-run", action="store_true", help="show fixed vector/configuration; never open serial")
    parser.add_argument("--port", help="serial port, e.g. COM7 (only opened when explicitly supplied)")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--mode", choices=("boundary", "stress", "continuous"), default="boundary")
    parser.add_argument("--bytes", type=int, help="finite stream length; 0 means unlimited only in continuous mode")
    parser.add_argument("--chunk", type=int, default=4096, help="dense write size for stress/continuous")
    parser.add_argument("--gap-ms", type=float, default=5.0, help="gap between segments after flush (>= 2 ms, default 5)")
    args = parser.parse_args()
    if args.chunk <= 0 or args.baud <= 0 or not math.isfinite(args.gap_ms) or args.gap_ms < 2:
        parser.error("baud/chunk must be positive and gap must be at least 2 ms")
    if args.bytes is not None and (args.bytes < 0 or (args.bytes == 0 and args.mode != "continuous")):
        parser.error("--bytes must be positive (0 is allowed only for continuous)")
    try:
        if args.self_test:
            self_test(args.cc)
        elif args.dry_run:
            print(json.dumps({"seed": f"0x{SEED:08X}", "golden16": GOLDEN16.hex(),
                              "mode": args.mode, "boundary_chunks": BOUNDARY_CHUNKS,
                              "gap_ms": args.gap_ms, "intra_max_us": 300, "inter_min_ms": 2,
                              "serial_opened": False}, indent=2))
        else:
            if not args.port:
                parser.error("provide --port to send, or use --self-test/--dry-run")
            send_stream(args)
    except (RuntimeError, OSError, subprocess.SubprocessError, AssertionError) as error:
        print(f"ERROR: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

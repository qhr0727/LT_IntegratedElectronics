#!/usr/bin/env python3
"""UART1 batch acceptance tests: handshake, raw payload, board result, host verdict.

No realtime echo. --list/--self-test never open a serial port. Board runs the
APP/labs/uart_test_protocol.c application; the old raw stream sender is separate.
Wire limits are 300 us maximum idle within a segment and 2 ms minimum idle
between segments. USB buffering and scheduling require separate wire validation.
"""
from __future__ import annotations

import argparse
from dataclasses import asdict, dataclass, replace
from datetime import datetime, timezone
import json
from pathlib import Path
import random
import subprocess
import sys
import time
import zlib

SEED = 0xC0DEF00D
MASK32 = 0xFFFFFFFF
MAX_INTRA_US = 300
MIN_INTER_MS = 2
HOST_GAP_MS = 5
TEXT = b"S32K396|START=1;TEMP=-20.5;RPM=1500;CRC=*\r\n"
PATTERNS = ("prng", "zero", "ff", "55aa", "increment", "walking-one",
            "walking-zero", "text", "mixed")
BOUNDARIES = (1, 2, 3, 7, 15, 16, 17, 31, 63, 64, 65, 127, 128, 129,
              255, 256, 257, 511, 512, 513, 2047, 2048, 2049)


@dataclass(frozen=True)
class Case:
    name: str
    size: int
    pattern: int = 0
    seed: int = SEED
    chunks: tuple[int, ...] = ()  # Empty: one dense write of the entire payload.
    gaps_ms: tuple[float, ...] = (HOST_GAP_MS,)
    random_chunks: bool = False
    quiet_ms: int = 300
    mutation: str = ""

    def __post_init__(self):
        if any(size <= 0 for size in self.chunks):
            raise ValueError("Segment sizes must be positive")
        if not self.gaps_ms or any(not MIN_INTER_MS <= gap < self.quiet_ms for gap in self.gaps_ms):
            raise ValueError(f"Segment gaps must be >= {MIN_INTER_MS} ms and below quiet_ms")


SOAK_CASES = (
    Case("soak-dense", 1048576),
    Case("soak-mixed", 65536, 8, random_chunks=True, gaps_ms=(5, 10, 30)),
    Case("soak-idle-resume", 2048, 0, chunks=(1, 17, 127), gaps_ms=(20.0,)),
)


def payload(pattern: int, size: int, seed: int) -> bytes:
    """Match the C checker's byte order and PRNG advancement, including mixed mode."""
    state = seed
    result = bytearray(size)
    for index in range(size):
        state ^= (state << 13) & MASK32
        state ^= state >> 17
        state ^= (state << 5) & MASK32
        mode = (index // 256) % 8 if pattern == 8 else pattern
        if mode == 0:
            value = state >> 24
        elif mode == 1:
            value = 0
        elif mode == 2:
            value = 255
        elif mode == 3:
            value = 0x55 if index % 2 == 0 else 0xAA
        elif mode == 4:
            value = index & 255
        elif mode == 5:
            value = 1 << (index & 7)
        elif mode == 6:
            value = 255 ^ (1 << (index & 7))
        else:
            value = TEXT[index % len(TEXT)]
        result[index] = value
    return bytes(result)


def mutate(data: bytes, kind: str) -> bytes:
    """Deliberate host-side defects check that the test reports a failure."""
    if not kind:
        return data
    middle = len(data) // 2
    if kind == "flip":
        return data[:middle] + bytes([data[middle] ^ 0x80]) + data[middle + 1:]
    if kind == "drop-middle":
        return data[:middle] + data[middle + 1:]
    if kind == "drop-tail":
        return data[:-17]
    if kind == "duplicate":
        return data[:middle] + data[middle:middle + 1] + data[middle:]
    if kind == "swap":
        return data[:middle] + data[middle:middle + 2][::-1] + data[middle + 2:]
    if kind == "silence":
        return b""
    raise ValueError(f"Unknown mutation: {kind}")


def schedule(case: Case, length: int):
    """Yield offset, count, requested gap; PC timing is not a wire-time guarantee."""
    rng = random.Random(case.seed ^ 0x13579BDF)
    offset = 0
    index = 0
    while offset < length:
        count = (rng.randint(1, 4097) if case.random_chunks else
                 case.chunks[index % len(case.chunks)] if case.chunks else length)
        count = min(count, length - offset)
        gap = (rng.choice(case.gaps_ms) if case.random_chunks else
               case.gaps_ms[index % len(case.gaps_ms)])
        yield offset, count, gap if offset + count < length else 0.0
        offset += count
        index += 1


def cases_for(suite: str, include_negative: bool) -> list[Case]:
    cases = [Case(f"boundary-{size}", size, index % len(PATTERNS))
             for index, size in enumerate(BOUNDARIES)]
    cases += [Case(f"pattern-{name}", 8192, index)
              for index, name in enumerate(PATTERNS)]
    cases += [
        Case("zero-length", 0),
        Case("idle-only-bytes", 32, chunks=(1,), gaps_ms=(20.0,)),
        Case("idle-resume-short", 1024, 8, chunks=(1, 3, 17, 63, 127), gaps_ms=(20.0,)),
    ]
    if suite != "quick":
        cases += [
            Case("dma-boundaries-with-idle", 32768, 0, chunks=(127, 128, 129, 255, 256, 257), gaps_ms=(10.0,)),
            Case("ring-wrap-with-idle", 65536, 8, chunks=(2047, 2048, 2049), gaps_ms=(5.0,)),
            Case("random-sizes-random-gaps", 131072, 8, random_chunks=True, gaps_ms=(5, 10, 20, 50)),
            Case("short-segments", 16384, 4, chunks=(1, 17, 127, 129, 257), gaps_ms=(5, 10, 20)),
            Case("long-idle-then-resume", 1024, 0, chunks=(127, 1, 128, 257), gaps_ms=(800.0,), quiet_ms=2000),
            Case("burst-then-one-byte-tail", 4097, 0, chunks=(4096, 1), gaps_ms=(100.0,)),
            Case("one-byte-then-long-burst", 8193, 0, chunks=(1, 8192), gaps_ms=(100.0,)),
            Case("dense-64k-new-seed", 65536, 0, seed=0x12345678),
            Case("dense-1mib", 1048576, 0),
        ]
    if include_negative:
        cases += [Case(f"negative-{name}", 4096, mutation=name)
                  for name in ("flip", "drop-middle", "drop-tail", "duplicate", "swap", "silence")]
        cases.append(Case("after-negative-clean", 4096, seed=0x6C8E9CF5))
    return cases


def parse_line(line: str, token: str) -> dict[str, str]:
    parts = line.strip().split()
    if not parts or parts[0] != token:
        raise RuntimeError(f"Expected {token}, received {line!r}")
    fields = {}
    for item in parts[1:]:
        key, separator, value = item.partition("=")
        if not separator or key in fields:
            raise RuntimeError(f"Invalid response field: {item!r}")
        fields[key] = value
    return fields


def read_line(port, timeout: float) -> str:
    deadline = time.monotonic() + timeout
    line = bytearray()
    while time.monotonic() < deadline:
        byte = port.read(1)
        if byte:
            line += byte
            if len(line) > 512:
                raise RuntimeError("Oversized board response")
            if byte == b"\n":
                return line.decode("ascii").strip()
    raise TimeoutError(f"Board response timeout; partial={line!r}")


def write_all(port, data: bytes) -> None:
    """Submit one segment. Retrying a partial write would add an unplanned gap."""
    count = port.write(data)
    if count != len(data):
        raise RuntimeError(f"Short serial write: {count}/{len(data)} bytes")
    port.flush()


def check_result(case: Case, case_id: int, data: bytes, result: dict[str, str]) -> None:
    expected_status = ("SHORT" if len(data) < case.size else "EXTRA" if len(data) > case.size
                       else "DATA" if case.mutation else "PASS")
    expected = {"id": case_id, "expected": case.size, "received": len(data)}
    for key, value in expected.items():
        if int(result[key]) != value:
            raise AssertionError(f"{key}: board={result[key]}, host={value}")
    if result["status"] != expected_status:
        raise AssertionError(f"status: board={result['status']}, expected={expected_status}")
    if int(result["crc"], 16) != zlib.crc32(data):
        raise AssertionError("Received CRC differs from the actual bytes submitted by the host")
    mismatches = int(result["mismatch"])
    if not case.mutation and mismatches != 0:
        raise AssertionError(f"Unexpected mismatches: {mismatches}")
    if case.mutation in ("flip", "drop-middle", "duplicate", "swap") and mismatches == 0:
        raise AssertionError("The injected content/order error was not detected")
    if case.mutation == "flip" and mismatches != 1:
        raise AssertionError("Single-bit corruption must produce exactly one mismatching byte")


def run_case(port, case: Case, case_id: int, baud: int) -> dict:
    # Prepare all data before READY: slow PRNG generation cannot create UART gaps.
    data = mutate(payload(case.pattern, case.size, case.seed), case.mutation)
    command = f"TEST {case_id} {case.size} {case.pattern} {case.seed} {case.quiet_ms}\n"
    port.write_timeout = max(5.0, len(data) * 10 / baud * 2 + 5)
    # Start a new segment after the previous HELLO or RESULT reply.
    time.sleep(HOST_GAP_MS / 1000)
    write_all(port, command.encode("ascii"))
    ready = parse_line(read_line(port, 3.0), "READY")
    expected_ready = dict(id=case_id, size=case.size, pattern=case.pattern,
                          seed=case.seed, quiet_ms=case.quiet_ms)
    if {key: int(value) for key, value in ready.items()} != expected_ready:
        raise RuntimeError(f"READY parameters differ: {ready}")
    if data:
        time.sleep(HOST_GAP_MS / 1000)
    started = time.monotonic()
    blocks = 0
    for offset, count, gap_ms in schedule(case, len(data)):
        write_all(port, data[offset:offset + count])
        blocks += 1
        if gap_ms:
            time.sleep(gap_ms / 1000)
    send_seconds = time.monotonic() - started
    result = parse_line(read_line(port, case.quiet_ms / 1000 + 5.0), "RESULT")
    record = dict(id=case_id, case=asdict(case), submitted=len(data), blocks=blocks,
                  send_seconds=send_seconds, host_crc=f"{zlib.crc32(data):08X}",
                  board=result, passed=False)
    try:
        check_result(case, case_id, data, result)
        record["passed"] = True
    except (AssertionError, KeyError, ValueError) as error:
        record["error"] = str(error)
    return record


def run_suite(args: argparse.Namespace) -> int:
    import serial  # Only an explicit serial run imports pyserial and opens a port.

    report = dict(started_utc=datetime.now(timezone.utc).isoformat(), port=args.port,
                  baud=args.baud, suite=args.suite, completed=False, cases=[],
                  timing=dict(intra_max_us=MAX_INTRA_US, inter_min_ms=MIN_INTER_MS,
                              handshake_gap_ms=HOST_GAP_MS, wire_timing_measured=False))
    results = Path(__file__).resolve().parents[1] / "results"
    output = Path(args.report) if args.report else results / f"uart_rx_{datetime.now():%Y%m%d_%H%M%S_%f}.json"
    output.parent.mkdir(parents=True, exist_ok=True)

    def save() -> None:
        output.write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding="utf-8")

    try:
        with serial.Serial(args.port, args.baud, timeout=0.1, write_timeout=5,
                           xonxoff=False, rtscts=False, dsrdtr=False) as port:
            port.reset_input_buffer()
            write_all(port, b"HELLO\n")
            hello = parse_line(read_line(port, 3.0), "HELLO")
            if hello != {"version": "1"}:
                raise RuntimeError(f"Unsupported firmware: {hello}")
            plan = cases_for(args.suite, args.include_negative)
            soak_end = None
            index = 0
            while True:
                if index < len(plan):
                    case = plan[index]
                elif args.suite == "soak":
                    if soak_end is None:
                        soak_end = time.monotonic() + args.minutes * 60
                    if time.monotonic() >= soak_end:
                        break
                    template = SOAK_CASES[(index - len(plan)) % len(SOAK_CASES)]
                    case = replace(template, seed=(SEED + index) & MASK32 or 1)
                else:
                    break
                print(f"RUN {index + 1} {case.name}: {case.size} bytes, {PATTERNS[case.pattern]}", flush=True)
                report["active_case"] = dict(id=index + 1, case=asdict(case))
                save()
                record = run_case(port, case, index + 1, args.baud)
                report["cases"].append(record)
                report.pop("active_case", None)
                save()
                board = record["board"]
                verdict = "PASS" if record["passed"] else "FAIL"
                print(f"{verdict} {case.name}: board={board['status']} received={board['received']} "
                      f"mismatch={board['mismatch']} crc={board['crc']}", flush=True)
                if not record["passed"]:
                    raise RuntimeError(record["error"])
                index += 1
            report["completed"] = True
    except (OSError, RuntimeError, ValueError, KeyboardInterrupt) as error:
        report["error"] = str(error) or "Interrupted by user"
        print(f"FAIL: {report['error']}", file=sys.stderr)
    finally:
        report["finished_utc"] = datetime.now(timezone.utc).isoformat()
        save()
        print(f"Report: {output.resolve()}")
    return 0 if report["completed"] else 1


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", help="Required for board tests, for example COM53")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--suite", choices=("quick", "standard", "soak"), default="standard")
    parser.add_argument("--minutes", type=float, default=30, help="Soak duration after standard cases; completes the current case")
    parser.add_argument("--include-negative", action="store_true", help="Intentionally corrupt/drop/duplicate data to verify rejection")
    parser.add_argument("--report", help="JSON report path, updated after every case")
    parser.add_argument("--list", action="store_true", help="Print test plan without opening serial")
    parser.add_argument("--self-test", action="store_true", help="Run actual C protocol and Python tests; no serial")
    args = parser.parse_args()
    if args.baud <= 0 or args.minutes <= 0:
        parser.error("baud/minutes must be positive")
    if args.self_test:
        return subprocess.call([sys.executable, "-B", str(Path(__file__).parent / "host/test_uart_rx_suite.py")])
    if args.list:
        print(f"Wire limits: within segment <= {MAX_INTRA_US} us, between segments >= {MIN_INTER_MS} ms. "
              "One host write per segment. Wire timing requires separate measurement.")
        for index, case in enumerate(cases_for(args.suite, args.include_negative), 1):
            gaps = str(case.gaps_ms) + "ms" if case.chunks or case.random_chunks else "-"
            print(f"{index:2} {case.name:30} {case.size:8} bytes {PATTERNS[case.pattern]:12} "
                  f"quiet={case.quiet_ms}ms gaps={gaps}")
        if args.suite == "soak":
            print(f"Then alternate dense/mixed/idle-resume for >= {args.minutes:g} minutes.")
        return 0
    if not args.port:
        parser.error("Pass --port for board tests, or use --list/--self-test")
    try:
        return run_suite(args)
    except ImportError:
        print("Install pyserial: python -m pip install pyserial", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())

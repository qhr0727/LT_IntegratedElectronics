#!/usr/bin/env python3
"""Execute real C checker/protocol with host-generated vectors and mocked time.

Does not model DMA, hardware IDLE, RTD, or the physical serial link.
"""
from __future__ import annotations

import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import Mock, call, patch
import zlib

sys.dont_write_bytecode = True
TOOLS = Path(__file__).resolve().parents[1]
PROJECT = TOOLS.parents[2]
sys.path.insert(0, str(TOOLS))
import uart_rx_suite as suite
from uart_rx_stream_test import compiler_candidates, msvc_environment


def feed(now: int, data: bytes) -> bytes:
    return b"F" + struct.pack("<II", now & 0xFFFFFFFF, len(data)) + data


def poll(now: int) -> bytes:
    return b"P" + struct.pack("<I", now & 0xFFFFFFFF)


def command(case: suite.Case, number: int = 1) -> bytes:
    return f"TEST {number} {case.size} {case.pattern} {case.seed} {case.quiet_ms}\n".encode()


class ProtocolTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.directory = tempfile.TemporaryDirectory(prefix="uart_test_protocol_")
        cls.temp = Path(cls.directory.name)
        cls.executable = cls.temp / ("protocol.exe" if os.name == "nt" else "protocol")
        compiler = compiler_candidates()[0]
        sources = [PROJECT / "APP/labs/stream_check.c", PROJECT / "APP/labs/uart_test_protocol.c",
                   PROJECT / "common/crc.c", TOOLS / "host/uart_test_protocol_host.c"]
        includes = [PROJECT / "APP/labs", PROJECT / "common"]
        environment = None
        if compiler.name.lower() in ("cl", "cl.exe"):
            environment = msvc_environment(compiler.resolve())
            args = [str(compiler), "/nologo", "/std:c11", "/W4", "/WX", "/O2", "/utf-8", "/TC",
                    "/D_CRT_SECURE_NO_WARNINGS", *[f"/I{x}" for x in includes],
                    *map(str, sources), f"/Fe{cls.executable}", f"/Fo{cls.temp}{os.sep}"]
        else:
            args = [str(compiler), "-std=c99", "-Wall", "-Wextra", "-Werror", "-O2",
                    *[f"-I{x}" for x in includes], *map(str, sources), "-o", str(cls.executable)]
        result = subprocess.run(args, cwd=cls.temp, env=environment, capture_output=True, text=True, errors="replace")
        if result.returncode:
            raise RuntimeError(result.stdout + result.stderr)

    @classmethod
    def tearDownClass(cls):
        cls.directory.cleanup()

    def execute(self, events: bytes) -> list[str]:
        path = self.temp / "events.bin"
        path.write_bytes(events)
        return subprocess.check_output([str(self.executable), str(path)], text=True, timeout=15).splitlines()

    def exercise(self, case, pieces=None, start=100, number=1):
        data = suite.mutate(suite.payload(case.pattern, case.size, case.seed), case.mutation)
        events = feed(start, command(case, number)) + poll(start)
        now = start + 10
        if pieces is None:
            pieces = [(0, len(data), 0)] if data else []
        for offset, count, gap in pieces:
            events += feed(now, data[offset:offset + count]) + poll(now)
            now += int(gap)
        events += poll(now + case.quiet_ms + 1)
        lines = self.execute(events)
        self.assertEqual(len(lines), 2, lines)
        result = suite.parse_line(lines[1], "RESULT")
        suite.check_result(case, number, data, result)
        return result

    def test_golden_patterns(self):
        self.assertEqual(suite.payload(0, 16, suite.SEED).hex(), "c5394e3703088ba85d9dcbe39b9ec31a")
        self.assertEqual(suite.payload(4, 260, 1), bytes(range(256)) + bytes(range(4)))
        self.assertEqual(suite.payload(5, 8, 1), bytes((1, 2, 4, 8, 16, 32, 64, 128)))
        for pattern in range(9):
            for seed in (1, suite.SEED, 0xFFFFFFFF):
                with self.subTest(pattern=pattern, seed=seed):
                    case = suite.Case("patterns", 8193, pattern, seed, chunks=(1, 127, 128, 129, 255, 256, 257, 2049))
                    self.exercise(case, list(suite.schedule(case, case.size)))

    def test_all_planned_vectors_and_pacing(self):
        for case in suite.cases_for("standard", True):
            with self.subTest(case=case.name):
                length = len(suite.mutate(suite.payload(case.pattern, case.size, case.seed), case.mutation))
                self.exercise(case, list(suite.schedule(case, length)))

    def test_partial_command_and_binary_payload(self):
        case = suite.Case("binary", 256, 4)
        cmd = command(case)
        events = b"".join(feed(index * 2, bytes([byte])) for index, byte in enumerate(cmd))
        events += poll(100) + feed(110, bytes(range(256))) + poll(410)
        lines = self.execute(events)
        suite.check_result(case, 1, bytes(range(256)), suite.parse_line(lines[1], "RESULT"))

    def test_gap_smaller_than_quiet_does_not_finish(self):
        case = suite.Case("gap", 3, 4, quiet_ms=1000)
        events = feed(0, command(case)) + poll(0)
        for now, data in ((10, b"\0"), (800, b"\1"), (1590, b"\2")):
            events += feed(now, data) + poll(now + 700)
        events += poll(2590)
        lines = self.execute(events)
        self.assertEqual(len(lines), 2)
        self.assertIn("status=PASS", lines[1])

    def test_short_tail_is_detected_even_without_mismatch(self):
        result = self.exercise(suite.Case("tail", 128, mutation="drop-tail"))
        self.assertEqual(result["status"], "SHORT")
        self.assertEqual(result["mismatch"], "0")

    def test_extra_after_expected_count_is_not_early_pass(self):
        case = suite.Case("extra", 1, 4)
        lines = self.execute(feed(0, command(case)) + poll(0) + feed(10, b"\0") + poll(10)
                             + feed(100, b"\1") + poll(399) + poll(400))
        self.assertEqual(len(lines), 2)
        self.assertIn("status=EXTRA", lines[1])

    def test_millisecond_wrap(self):
        self.exercise(suite.Case("wrap", 17), start=0xFFFFFFF0)

    def test_same_uart_multiple_sessions_no_reset(self):
        events = b""
        for index in range(20):
            case = suite.Case("session", 17, index % 9, index + 1)
            now = index * 1000
            events += feed(now, command(case, index)) + poll(now)
            events += feed(now + 10, suite.payload(case.pattern, 17, case.seed)) + poll(now + 310)
        lines = self.execute(events)
        self.assertEqual(len(lines), 40)
        for line in lines[1::2]:
            self.assertIn("status=PASS", line)

    def test_invalid_commands_then_resynchronize(self):
        invalid = (b"TEST 1 4 0 1\n", b"TEST 1 4 0 1 300 extra\n",
                   b"TEST 1 4 99 1 300\n", b"TEST 1 4 0 0 300\n",
                   b"TEST 1 4294967296 0 1 300\n", b"TEST 1 -4 0 1 300\n",
                   b"TEST 1 4 0 1 49\n", b"TEST 1 4 0 1 60001\n", b"X" * 200 + b"\n",
                   b"HELLO\0ignored\n", b"TEST 1 4 0 1 300\0ignored\n")
        events = b"".join(feed(i * 10, data) + poll(i * 10) for i, data in enumerate(invalid))
        events += feed(1000, b"HELLO\n") + poll(1000)
        self.assertEqual(self.execute(events), ["ERROR command"] * len(invalid) + ["HELLO version=1"])

    def test_unterminated_command_timeout(self):
        lines = self.execute(feed(0, b"TES") + poll(2000) + feed(2100, b"HELLO\n") + poll(2100))
        self.assertEqual(lines, ["HELLO version=1"])

    def test_host_rejects_false_pass_count_crc_and_id(self):
        case = suite.Case("host", 1, 4)
        valid = dict(id="1", expected="1", received="1", status="PASS", mismatch="0", crc=f"{zlib.crc32(b'\0'):08X}")
        for key, value in (("id", "2"), ("received", "0"), ("expected", "2"),
                           ("status", "DATA"), ("mismatch", "1"), ("crc", "00000000")):
            with self.subTest(field=key), self.assertRaises(AssertionError):
                suite.check_result(case, 1, b"\0", {**valid, key: value})

    def test_host_report_parser_and_schedule(self):
        with self.assertRaises(RuntimeError):
            suite.parse_line("RESULT id=1 id=2", "RESULT")
        plan = suite.cases_for("standard", True)
        self.assertEqual(len(plan), 51)
        self.assertEqual(plan[38].name, "short-segments")
        self.assertEqual(suite.MAX_INTRA_US, 300)
        self.assertEqual(suite.MIN_INTER_MS, 2)
        self.assertGreaterEqual(suite.HOST_GAP_MS, 5)
        for case in [*plan, *suite.SOAK_CASES]:
            chunks = list(suite.schedule(case, case.size))
            self.assertEqual(sum(count for _, count, _ in chunks), case.size)
            if chunks:
                self.assertEqual(chunks[-1][2], 0)
                self.assertTrue(all(gap >= 5 for gap in case.gaps_ms), case)
                self.assertTrue(all(gap >= 5 for _, _, gap in chunks[:-1]), case)
                self.assertLess(max(gap for _, _, gap in chunks), case.quiet_ms)

    def test_segment_gap_limits(self):
        for gap in (0, 0.2, 1, 1.999, 300, float("nan")):
            with self.subTest(gap=gap), self.assertRaises(ValueError):
                suite.Case("unsafe", 18, chunks=(1, 17), gaps_ms=(gap,))
        case = suite.Case("limit", 18, chunks=(1, 17), gaps_ms=(2,))
        self.assertEqual(list(suite.schedule(case, 18)), [(0, 1, 2), (1, 17, 0)])

    def test_short_write_aborts_segment_without_retry(self):
        port = Mock()
        port.write.return_value = 1
        with self.assertRaisesRegex(RuntimeError, "Short serial write"):
            suite.write_all(port, b"AB")
        port.write.assert_called_once_with(b"AB")

    def test_host_handshake_segment_writes_and_actual_c_results(self):
        class SerialStub:
            def __init__(self, responses):
                self.responses = bytearray(responses)
                self.writes = []
                self.flushes = 0
                self.write_timeout = 5

            def write(self, data):
                self.writes.append(bytes(data))
                return len(data)

            def read(self, count):
                result = bytes(self.responses[:count])
                del self.responses[:count]
                return result

            def flush(self):
                self.flushes += 1

        for mutation in ("", "flip", "drop-tail", "duplicate", "silence"):
            case = suite.Case("transport", 257, mutation=mutation, chunks=(1, 127, 129),
                              gaps_ms=(10, 20))
            data = suite.mutate(suite.payload(0, 257, suite.SEED), mutation)
            events = feed(0, command(case)) + poll(0) + feed(10, data) + poll(310)
            serial = SerialStub(("\r\n".join(self.execute(events)) + "\r\n").encode())
            with patch.object(suite.time, "sleep") as sleep:
                record = suite.run_case(serial, case, 1, 115200)
            self.assertTrue(record["passed"], record)
            segments = list(suite.schedule(case, len(data)))
            self.assertEqual(serial.writes, [command(case)] + [data[i:i+n] for i, n, _ in segments])
            self.assertEqual(serial.flushes, len(serial.writes))
            expected = [call(0.005)] * (2 if data else 1)
            self.assertEqual(sleep.call_args_list, expected + [call(g / 1000) for _, _, g in segments[:-1]])

    def test_host_missing_reply_is_a_failure(self):
        class EmptySerial:
            def read(self, count):
                return b""

        with patch.object(suite.time, "monotonic", side_effect=(0, 0.1, 0.5, 1.1)):
            with self.assertRaises(TimeoutError):
                suite.read_line(EmptySerial(), 1.0)


if __name__ == "__main__":
    unittest.main(verbosity=2)

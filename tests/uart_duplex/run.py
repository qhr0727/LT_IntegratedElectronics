#!/usr/bin/env python3
"""UART1 hardware acceptance. Offline modes never open a serial port."""
from __future__ import annotations

import argparse
import dataclasses as dc
import hashlib
import json
from pathlib import Path
import random
import struct
import subprocess
import sys
import threading
import time
import zlib
from datetime import datetime, timezone

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
PING, RX, TX, BOTH, MULTI, RESTART, CAPACITY, HOLD, BREAK, STOP, TX_WAIT = range(11)
COMMAND = struct.Struct("<4s7I")
REPLY = struct.Struct("<4s19I")
FIELDS = ("magic id mode flags received crc mismatches first calls max_chunk submitted "
          "retries free queued ms overlap min_stack detail rejected checksum").split()
SIZES = (1, 2, 3, 7, 8, 9, 15, 16, 17, 31, 32, 33, 63, 64, 65, 126, 127, 128, 129,
         130, 254, 255, 256, 257, 258, 383, 384, 385, 511, 512, 513, 1023, 1024, 1025,
         2047, 2048, 2049, 4095, 4096, 4097)
SEED = 0xC0DEF00D
MASK = 0xFFFFFFFF
XOR = 0xA5C39D71
BAUD = 115200
TX_GUARD_NS = 3_000_000


@dc.dataclass(frozen=True)
class Case:
    name: str
    mode: int
    size: int = 0
    param: int = 0
    pattern: int = 0
    change: str = ""
    chunks: tuple = ()
    seed: int = SEED
    gap_ms: int = 5


def require(condition, message):
    if not condition:
        raise ValueError(message)


def command(c, seq):
    frame = COMMAND.pack(b"ULB2", seq, c.mode, c.size, c.param, c.seed, c.pattern, 0)
    return frame[:-4] + struct.pack("<I", zlib.crc32(frame[:-4]))


def sample(seed, i):
    x = (seed + i) & MASK
    x = ((x ^ (x >> 16)) * 0x7FEB352D) & MASK
    x = ((x ^ (x >> 15)) * 0x846CA68B) & MASK
    return (x ^ (x >> 16)) & 255


def stream(n, seed, pattern):
    if not pattern:
        return bytes(sample(seed, i) for i in range(n))
    unit = (None, b"\0", b"\xff", b"\x55\xaa", bytes(range(256)),
            bytes(1 << i for i in range(8)), bytes(255 ^ (1 << i) for i in range(8)))[pattern]
    return (unit * (n // len(unit) + 1))[:n]


def packet(c, source, seq):
    return struct.pack("<BH", source, seq) + bytes(
        sample(c.seed ^ source, seq * 64 + i) for i in range(3, 64))


def generate(c):
    """Build both directions before starting the board's receive deadline."""
    rx = c.mode in (RX, BOTH, MULTI, HOLD)
    original = stream(c.size, c.seed, c.pattern) if rx else b""
    data = original
    p = len(data) // 2
    if c.change == "flip":
        data = data[:p] + bytes([data[p] ^ 128]) + data[p+1:]
    elif c.change == "swap":
        data = data[:p] + data[p:p+2][::-1] + data[p+2:]
    elif c.change == "drop":
        data = data[:p] + data[p+1:]
    elif c.change == "short":
        data = data[:-17]
    elif c.change == "duplicate":
        data = data[:p] + data[p:p+1] + data[p:]
    elif c.change == "extra":
        data += b"\x00\xff"
    elif c.change == "silence":
        data = b""
    expected = data[:2048] if c.mode == HOLD else data
    diffs = [i for i, (a, b) in enumerate(zip(expected, original)) if a != b] if c.change else []
    for i in range(len(original), len(expected)):
        if expected[i] != sample(c.seed, i):
            diffs.append(i)
    wrong = rx and (len(expected) != c.size or bool(diffs))
    result = dict(flags=2 if wrong else 0, received=len(expected), crc=zlib.crc32(expected),
                  mismatches=len(diffs), first=(diffs[0] if diffs else MASK) if rx else 0)
    if c.mode == CAPACITY:
        out = b"".join(bytes((n+i) & 255 for i in range(n)) for n in (1, 3, 127, 128, 256))
    elif c.mode == TX_WAIT:
        out = b"".join(bytes([0x10+i])*256 for i in range(5)) + b"\xa5"
    elif c.mode in (TX, BOTH):
        out = stream(c.size, c.seed ^ XOR, c.pattern)
    else:
        out = b""
    result["submitted"] = c.param * 128 if c.mode == MULTI else len(out)
    result["retries"] = int(c.mode == TX_WAIT)
    return data, out, result


def validate_multi(c, output):
    seq = {1: 0, 2: 0}
    switches = 0
    last = 0
    for i in range(0, len(output), 64):
        source = output[i]
        require(source in seq, f"bad source at {i}")
        require(output[i:i+64] == packet(c, source, seq[source]), f"damaged or reordered packet at {i}")
        switches += int(last != 0 and last != source)
        seq[source] += 1
        last = source
    require(seq[1] == seq[2] == c.param, f"producer counts {seq}")
    require(switches >= 2, f"only {switches} producer transitions")
    return switches


def reply(frame, seq, c, token):
    require(len(frame) == REPLY.size, f"short reply: {len(frame)}")
    result = dict(zip(FIELDS, REPLY.unpack(frame)))
    require(result.pop("magic") == token, f"expected {token!r}, got {frame[:8].hex()}")
    require(result["checksum"] == zlib.crc32(frame[:-4]), "bad response CRC")
    require((result["id"], result["mode"]) == (seq, c.mode), f"wrong transaction {result}")
    require(result["free"] == 5 and not result["queued"], f"pool not restored: {result}")
    return result


def cases(profile):
    yield Case("hello-invalid-api", PING)
    if profile == "sweep":
        for n in range(1, 257):
            yield Case(f"duplex-block-{n}", BOTH, 5*n + 1, n, seed=SEED ^ n)
        yield Case("sweep-pool", CAPACITY)
        yield Case("sweep-end", PING)
        return
    yield Case("pool-5-reject-6-copy", CAPACITY)
    yield Case("tx-submit-wait", TX_WAIT)
    yield Case("rx-single", RX, 1)
    yield Case("tx-single", TX, 1, 1)
    yield Case("full-8k", BOTH, 8192, 256)
    yield Case("two-producers", MULTI, 4096, 32)
    yield Case("parser-stop", STOP)
    yield Case("restart", RESTART, 10)
    yield Case("rx-after-restart", RX, 257)
    if profile == "smoke":
        return
    for method in ("noise", "bad-crc", "bad-mode", "bad-size", "split", "joined"):
        yield Case("commands-" + method, PING, change=method)
    for n in SIZES:
        yield Case(f"rx-{n}", RX, n)
        yield Case(f"tx-{n}", TX, n, min(256, n))
    for n in (1, 2, 3, 7, 31, 63, 127, 128, 129, 255, 256):
        yield Case(f"tx-reuse-{n}", TX, n * 32, n)
    for p in range(7):
        yield Case(f"duplex-pattern-{p}", BOTH, 8193, 256, p)
    yield Case("single-byte-idle", RX, 256, chunks=(1,))
    yield Case("every-tail-forward", RX, sum(range(1, 257)), chunks=tuple(range(1, 257)))
    yield Case("every-tail-backward", RX, sum(range(1, 257)), chunks=tuple(range(256, 0, -1)))
    yield Case("duplex-idle", BOTH, 32768, 0, chunks=(1, 127, 128, 129, 255, 256, 257, 513))
    rng = random.Random(SEED)
    yield Case("random-idle", RX, 65536, chunks=tuple(rng.randint(1, 768) for _ in range(200)))
    for n in (2048, 2049, 2304):
        yield Case(f"pause-consumer-{n}", HOLD, n)
        yield Case(f"recover-{n}", RX, 513)
    for change in ("flip", "swap", "drop", "short", "duplicate", "extra", "silence"):
        yield Case("detect-" + change, RX, 1024, pattern=4 if change == "swap" else 0, change=change)
    yield Case("after-negative", BOTH, 8192, 0)
    yield Case("restart-200", RESTART, 200)
    yield Case("concurrent-duplex", MULTI, 65536, 512)
    yield Case("after-stress-pool", CAPACITY)
    if profile == "full":
        yield Case("rx-1MiB", RX, 1048576)
        yield Case("tx-1MiB", TX, 1048576, 256)
        yield Case("duplex-1MiB", BOTH, 1048576, 256)
    yield Case("end", PING)

def write(port, payload):
    require(port.write(payload) == len(payload), "short serial write")


def send(port, c, data, errors, stop, record):
    try:
        if c.mode == BREAK:
            time.sleep(0.02)
            port.send_break(0.04)
        if not data:
            return
        # Keep PC timestamps in memory until the case ends. They do not measure TXD.
        if c.chunks:
            record["pc_timing_ns"] = []
        time.sleep(0.006)
        start = index = 0
        while start < len(data) and not stop.is_set():
            size = c.chunks[index % len(c.chunks)] if c.chunks else len(data)
            part = data[start:start+size]
            write_start = time.perf_counter_ns()
            write(port, part)
            write_end = time.perf_counter_ns()
            start += len(part)
            index += 1
            record["pc_sent"] = start
            record["segments"] = index
            if not c.chunks:
                break
            timing = dict(segment=index, size=len(part), write_start=write_start,
                          write_end=write_end)
            record["pc_timing_ns"].append(timing)
            if start == len(data):
                break

            port.flush()
            flush_end = time.perf_counter_ns()
            # 8N1 takes 10 bits per byte. Allow the full gap even after a slow flush.
            wire_ns = (len(part) * 10 * 1_000_000_000 + BAUD - 1) // BAUD
            deadline = max(write_start + wire_ns + TX_GUARD_NS, flush_end) + c.gap_ms * 1_000_000
            timing.update(flush_end=flush_end, next_earliest=deadline)
            while (remaining := deadline - time.perf_counter_ns()) > 0:
                time.sleep(remaining / 1_000_000_000)
    except Exception as exc:
        errors.append(exc)


def receive(port, count, deadline, record):
    data = bytearray()
    while len(data) < count:
        if time.perf_counter() >= deadline:
            record["partial"] = dict(bytes=len(data), head=data[:40].hex(), tail=data[-100:].hex())
            raise TimeoutError(f"COM read {len(data)} / {count}")
        data += port.read(min(8192, count - len(data)))
    return bytes(data)


def exchange(port, c, seq, record):
    incoming, outgoing, expected = generate(c)
    record.update(expected=expected, pc_planned=len(incoming), pc_sent=0, segments=0)
    cmd = command(c, seq)
    time.sleep(0.01)
    require(port.in_waiting == 0, f"unexpected extra bytes before command: {port.in_waiting}")
    if c.change == "split":
        for b in cmd:
            write(port, bytes([b]))
            time.sleep(0.009)
    elif c.change == "joined":
        write(port, cmd + command(c, seq+100000))
    elif c.change == "noise":
        write(port, b"\x00\xffUULULBULBU" + cmd)
    elif c.change in ("bad-crc", "bad-mode", "bad-size"):
        if c.change == "bad-crc":
            bad = cmd[:-1] + bytes([cmd[-1] ^ 1])
        else:
            bad = command(dc.replace(c, mode=255) if c.change == "bad-mode" else
                          dc.replace(c, size=1048577), seq + 50000)
        write(port, bad + cmd)
    else:
        write(port, cmd)
    start = time.perf_counter()
    ready = receive(port, 80, start + 2.5, record)
    record["ready"] = reply(ready, seq, c, b"RDY2")
    require(not record["ready"]["flags"], "unexpected READY flags")
    count = expected["submitted"]
    limit = 4 + max(count, len(incoming)) / 8000 + len(c.chunks) * 0.05
    if c.chunks:
        limit += (0.05 + c.gap_ms/1000) * len(incoming) / (sum(c.chunks) / len(c.chunks))
    if c.mode == TX and c.param:
        limit += count / c.param * 0.003
    errors = []
    stop = threading.Event()
    sender = threading.Thread(target=send, args=(port, c, incoming, errors, stop, record), daemon=True)
    sender.start()
    try:
        wire = receive(port, count+80, start+limit, record)
        record["wire_tail"] = wire[-80:].hex()
        record["done"] = reply(wire[count:], seq, c, b"END2")
    finally:
        stop.set()
        sender.join(timeout=1)
        if sender.is_alive():
            port.cancel_write()
            sender.join(timeout=1)
            raise TimeoutError("board finished while PC writer was still busy")
        if errors:
            raise errors[0]
        record["pc_crc"] = zlib.crc32(incoming[:record["pc_sent"]])
    record["wall_s"] = round(time.perf_counter() - start, 5)
    actual = wire[:count]
    record["pc_received"] = len(actual)
    record["pc_rx_crc"] = zlib.crc32(actual)
    result = record["done"]
    require(record["pc_sent"] == len(incoming), "board stopped before all segments were sent")
    require(result["min_stack"] > 0, "stack exhausted")
    for field, value in expected.items():
        require(result[field] == value, f"{field}: got {result[field]}, expected {value}")
    require(result["max_chunk"] <= 2048, "invalid ring span")
    if result["received"]:
        require(result["calls"] and result["max_chunk"], "missing parse statistics")
    if c.mode == MULTI:
        record["transitions"] = validate_multi(c, actual)
    elif actual != outgoing:
        pos = next(i for i, (a,b) in enumerate(zip(actual, outgoing)) if a != b)
        record["mismatch"] = [pos, actual[pos:pos+16].hex(), outgoing[pos:pos+16].hex()]
        raise ValueError(f"TX mismatch at {pos}")
    if c.mode in (BOTH, MULTI) and c.size >= 4096:
        require(result["overlap"] > 0, "no RX while a TX block was held")
    if c.mode in (HOLD, CAPACITY, RESTART, BREAK):
        detail = {HOLD:2048, CAPACITY:5, RESTART:c.size, BREAK:1}[c.mode]
        require(result["detail"] == detail, f"unexpected detail: {result['detail']}")
    if c.mode == TX_WAIT:
        require(result["detail"] >= 5, f"free block wait returned too early: {result['detail']} ticks")
    if c.change == "joined":
        pair = receive(port, 160, time.perf_counter()+2, record)
        reply(pair[:80], seq+100000, c, b"RDY2")
        require(not reply(pair[80:], seq+100000, c, b"END2")["flags"], "second command failed")
    return result


def git(*args):
    return subprocess.run(["git", "--no-optional-locks", *args], cwd=ROOT,
                          capture_output=True, text=True, check=False).stdout.strip()


def wait_for_status(port):
    """只在首条请求前同步空闲状态帧，后续事务继续严格检查额外字节。"""
    deadline = time.monotonic() + 5
    sbus = False
    while time.monotonic() < deadline:
        line = port.read_until(b"\n", 256)
        if line.startswith(b"SBUS "):
            sbus = True
        elif sbus and line.startswith(b"JY901S angle=") and line.endswith(b"\r\n"):
            return
    raise TimeoutError(f"{port.port} did not report SBUS and JY901S status")


def run(port, selected, path, elf=None):
    if elf is None:
        elf = ROOT / "Debug_FLASH" / "Empty_UART.elf"
        if not elf.exists():
            elf = None
    meta = dict(started=datetime.now(timezone.utc).isoformat(), port=port.port, baud=port.baudrate,
                git=git("rev-parse","HEAD"), source=hashlib.sha256(Path(__file__).read_bytes()).hexdigest(),
                elf=elf.name if elf else None,
                local_elf_sha256=hashlib.sha256(elf.read_bytes()).hexdigest() if elf else None)
    path.parent.mkdir(parents=True, exist_ok=True)
    print("LOG", path, flush=True)
    with path.open("x", encoding="utf8") as log:
        print(json.dumps(meta), file=log, flush=True)
        last_rejected = None
        for i, case in enumerate(selected, 1):
            item = dict(seq=i, case=dc.asdict(case), started=datetime.now(timezone.utc).isoformat())
            try:
                print(f"{i:03} {case.name} ...", end=" ", flush=True)
                result = exchange(port, case, i, item)
                if last_rejected is not None:
                    bad = case.change in ("bad-crc","bad-mode","bad-size")
                    require(result["rejected"] == last_rejected + int(bad), "bad command rejection count")
                last_rejected = result["rejected"]
                item["pass"] = True
                print("PASS",result["received"],result["submitted"],result["ms"],flush=True)
            except Exception as exc:
                item.update({"pass":False,"error":repr(exc)})
                print("FAIL", exc, item.get("done",item.get("partial")),flush=True)
                raise
            finally:
                print(json.dumps(item, ensure_ascii=False), file=log, flush=True)
        time.sleep(0.1)
        require(not port.in_waiting, "unexpected bytes after last reply")
        print(json.dumps(dict(end=datetime.now(timezone.utc).isoformat(), passed=len(selected))),
              file=log, flush=True)
    print("PASS", len(selected), "cases", flush=True)


def main():
    args = argparse.ArgumentParser(description=__doc__)
    args.add_argument("--port")
    args.add_argument("--elf", type=Path, help="ELF associated with this board session")
    args.add_argument("--sync-status", action="store_true",
                      help="wait for the application idle report before the first transaction")
    args.add_argument("--profile", choices=("smoke","boundary","full","sweep"), default="smoke")
    args.add_argument("--gap-ms", type=int, default=5,
                      help="minimum PC guard after each delimited segment (5..500 ms)")
    args.add_argument("--case", action="append")
    args.add_argument("--list",action="store_true")
    args.add_argument("--break-test",action="store_true",help="include a physical 40 ms BREAK and recovery")
    args.add_argument("--repeat",type=int,default=1)
    args.add_argument("--output",type=Path)
    opt = args.parse_args()
    selected = list(cases(opt.profile))
    if opt.case:
        table = {case.name:case for p in ("full","sweep") for case in cases(p)}
        selected = [table[name] for name in opt.case]
    if opt.break_test:
        selected += [Case("physical-break",BREAK),Case("after-break", BOTH, 4096,256)]
    require(1 <= opt.repeat <= 100, "repeat range 1..100")
    require(5 <= opt.gap_ms <= 500, "valid PC guard is 5..500 ms")
    selected = [dc.replace(c, gap_ms=opt.gap_ms) if c.chunks else c for c in selected] * opt.repeat
    if opt.list:
        for i, case in enumerate(selected,1):
            print(i,case.name,case.size,case.param)
        return
    if not opt.port:
        args.error("specify --port for a board run or --list for offline inspection")
    import serial
    path = opt.output or HERE / "results" / (datetime.now().strftime("%Y%m%d_%H%M%S_")+opt.profile+".jsonl")
    with serial.Serial(opt.port,BAUD,timeout=0.025,write_timeout=150) as port:
        if opt.sync_status:
            wait_for_status(port)
        else:
            time.sleep(0.15)
        run(port, selected, path, opt.elf)


if __name__ == "__main__":
    main()

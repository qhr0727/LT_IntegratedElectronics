"""UART1 控制 FlexCAN0 内部回环。默认只查询，必须明确指定 --port 和压测套件才会发起测试。"""
from __future__ import annotations

import argparse
import random
import struct
import time
import zlib

CAN = 0x43414E31
STATUS, SINGLE, ROUTE, DLC, BURST, DUAL, PAUSE, OVERLAP, SLOW = range(9)
NAMES = "status single route dlc burst dual pause overlap slow".split()
FLAGS = "idle loopback filter tx rx data driver restore peer hold wire trace".split()
FIELDS = ("magic id test flags requested submitted tx rx motor bms debug drop_m drop_b drop_d "
          "bad dup first lost overflow water errors retry peer ms pending free state mode "
          "last_error esr erfsr stack tx_status peer_status hash_m hash_b hash_d crc").split()
HEADER = struct.Struct("<4s19I")
REPORT = struct.Struct("<4s37I")
MASK = 0xFFFFFFFF
DIAG = 10
DIAG_FIELDS = ("magic id uptime_ms des fes frec lvsc ecr errors last_error "
               "batch seed observed_ms sequence tx rx pending observed_ecr observed_error crc").split()


def packet(token, case, count, seed, pattern):
    """沿用 ULB2 32 字节小端命令，最后四个字节覆盖前 28 字节的 CRC32。"""
    data = struct.pack("<4s6I", b"ULB2", token, CAN, count, case, seed, pattern)
    return data + struct.pack("<I", zlib.crc32(data))


def sample(seed, pattern, pos):
    """独立重建板端所用的七种字节流，包括交替位、行走位和伪随机字节。"""
    if pattern:
        return (0, 0, 255, (0x55, 0xAA)[pos % 2], pos & 255,
                1 << (pos % 8), 255 ^ (1 << (pos % 8)))[pattern]
    x = (seed + pos) & MASK
    x = ((x ^ (x >> 16)) * 0x7FEB352D) & MASK
    x = ((x ^ (x >> 15)) * 0x846CA68B) & MASK
    return (x ^ (x >> 16)) & 255


def expected(case, count, seed, pattern):
    """按协议地址与各 APP 命令集合生成预期值，不依赖板端上报的命中数。"""
    hashes, reads = [0] * 3, [0] * 3
    rx = 0
    for seq in range(count):
        cmd, dst, length = 0x11, 5, 8
        if case == ROUTE:
            cmd, dst = ((16, 5), (32, 5), (17, 5), (17, 255), (48, 5), (16, 4))[seq % 6]
        if case == DLC:
            length = seq % 10
            if length == 9:  # 标准帧，硬件应拒收
                continue
        if dst not in (5, 255):
            continue
        rx += 1
        can_id = 0x80000000 | ((0x102 + seq) << 16) | cmd << 8 | dst
        data = bytes(sample(seed, pattern, 8 * seq + i) for i in range(length))
        value = 2166136261
        for b in struct.pack("<IB3x8s", can_id, length, data):
            value = ((value ^ b) * 16777619) & MASK
        for i, match in enumerate((cmd in (16, 17), cmd in (32, 17), case != PAUSE)):
            if match:
                reads[i] += 1
                hashes[i] ^= value
    result = dict(requested=count, submitted=count, tx=count, rx=rx, motor=reads[0],
                  bms=reads[1], debug=reads[2], drop_m=0, drop_b=0, drop_d=0, bad=0,
                  dup=0, lost=0, overflow=0, errors=0, tx_status=0, peer_status=0,
                  peer=count // 2 if case == DUAL else 0, hash_m=hashes[0], hash_b=hashes[1])
    if case == SLOW:
        # 慢读时 Debug 只保留最先到达的 32 帧，板端逐帧核对内容。
        result.update(debug=32, drop_d=count-32)
    else:
        result.update(hash_d=hashes[2])
    return result


def read_frame(port, fmt, magic, token, timeout):
    """跳过原有 JY901S、SBUS 文本和旧应答。CRC 错误立即报错，绝不自动重发用例。"""
    deadline = time.monotonic() + timeout
    buf = bytearray()
    while time.monotonic() < deadline:
        # RDY2 和 CAR3 可能在同一次 USB 传输内到达，禁止取走下一帧的头部。
        buf.extend(port.read(max(1, min(port.in_waiting, fmt.size - len(buf)))))
        while len(buf) >= 4:
            start = buf.find(magic)
            if start < 0:
                del buf[:-3]
                break
            del buf[:start]
            if len(buf) < fmt.size:
                break
            frame = buf[:fmt.size]
            fields = fmt.unpack(frame)
            if fields[1] != token:
                del buf[0]
                continue
            if zlib.crc32(frame[:-4]) != fields[-1]:
                raise ValueError(f"{magic!r} CRC32 error, id={token}")
            return fields
    raise TimeoutError(f"No {magic!r} reply for id={token}, check UART1 and firmware")


def read_diag(port):
    """仅查询 CDG1，不发 CAN 帧。启动锁存值与最近异常上下文分别显示，便于对照重启。"""
    token = time.time_ns() & MASK
    data = packet(token, DIAG, 0, 0, 0)
    if port.write(data) != len(data):
        raise IOError("short UART diagnostic query")
    ready = read_frame(port, HEADER, b"RDY2", token, 2)
    if ready[2] != CAN or ready[3]:
        raise ValueError(f"diagnostic handshake {ready}")
    d = dict(zip(DIAG_FIELDS, read_frame(port, HEADER, b"CDG1", token, 2)))
    print(f"CDG1 uptime_ms={d['uptime_ms']} DES={d['des']:#010x} FES={d['fes']:#010x} "
          f"FREC={d['frec']} LVSC={d['lvsc']:#010x} ECR={d['ecr']:#010x} "
          f"errors={d['errors']} last_error={d['last_error']:#010x}", flush=True)
    if d["observed_ms"] != MASK:
        print(f"last WIRE error id={d['batch']} seed={d['seed']:#010x} "
              f"at_ms={d['observed_ms']} near_seq={d['sequence'] if d['sequence'] != MASK else '-'} "
              f"tx={d['tx']} rx={d['rx']} pending={d['pending']:#x} "
              f"ECR={d['observed_ecr']:#010x} ESR1_saved={d['observed_error']:#010x}", flush=True)
    return d


def run_case(port, token, case, count, seed, pattern):
    """一问一答。普通模式恢复失败、重复、错帧、漏帧或非预期丢弃一律停止后续批次。"""
    want = dict(test=case, flags=0, state=3, mode=0, pending=0, free=1)
    if case != STATUS:
        want.update(expected(case, count, seed, pattern))
    data = packet(token, case, count, seed, pattern)
    if port.write(data) != len(data):
        raise IOError("short UART write")
    ready = read_frame(port, HEADER, b"RDY2", token, 3)
    if ready[2] != CAN or ready[3]:
        raise ValueError(f"unexpected RDY2 {ready}")
    result = dict(zip(FIELDS, read_frame(port, REPORT, b"CAR3", token, 8)))
    if case == STATUS and ready[17] == int.from_bytes(b"CDG1", "little"):
        result["diag"] = read_diag(port)
    failures = {k: (v, result[k]) for k, v in want.items() if result[k] != v}
    if not result["stack"]:
        failures["stack"] = (">0", result["stack"])
    if failures:
        flags = [name for bit, name in enumerate(FLAGS) if result["flags"] & (1 << bit)]
        raise ValueError(f"{NAMES[case]} id={token} flags={flags} expected/actual={failures} {result}")
    print(f"{NAMES[case]:7} id={token} p={pattern} tx={result['tx']} rx={result['rx']} "
          f"apps={result['motor']}/{result['bms']}/{result['debug']} "
          f"drops={result['drop_m']}/{result['drop_b']}/{result['drop_d']} "
          f"ms={result['ms']} busy={result['retry']} water={result['water']} "
          f"stack={result['stack']} err={result['errors']} lost={result['lost']} "
          f"ESR1={result['esr']:08x}", flush=True)
    return result


def plan(suite):
    """每次先读状态，逐级加压。慢读后重发哨兵帧，检查恢复情况。"""
    yield STATUS, 0, 0
    if suite == "status":
        return
    yield SINGLE, 1, 0
    yield ROUTE, 6, 3
    yield DLC, 90, 4
    yield BURST, 256, 0
    yield DUAL, 512, 0
    yield PAUSE, 128, 1
    yield OVERLAP, 128, 2
    yield SLOW, 256, 5
    yield SINGLE, 1, 6
    if suite == "stress":
        for pattern in range(7):
            yield ROUTE, 4092, pattern
            yield DLC, 4090, pattern
            yield BURST, 4096, pattern
            yield DUAL, 4096, pattern
        yield PAUSE, 4096, 0
        yield OVERLAP, 4096, 0
        yield SLOW, 4096, 0
        yield SINGLE, 1, 0
    yield STATUS, 0, 0


def main():
    """只打开明确指定的板载 UART1，释放串口后退出。"""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", required=True)
    parser.add_argument("--suite", choices=("status", "smoke", "stress"), default="status")
    parser.add_argument("--rounds", type=int, choices=range(1, 101), default=1, metavar="1..100")
    parser.add_argument("--seed", type=lambda s: int(s, 0), default=0x32C396)
    args = parser.parse_args()
    import serial
    port = serial.Serial(baudrate=115200, timeout=0.04, write_timeout=1)
    port.port = args.port
    port.dtr = port.rts = False
    rng = random.Random(args.seed)
    total = duration = jobs = 0
    token = time.time_ns() & MASK
    with port:
        for _ in range(args.rounds):
            for case, count, pattern in plan(args.suite):
                token = (token + 1) & MASK
                result = run_case(port, token, case, count, rng.getrandbits(32), pattern)
                if case != STATUS:
                    total += result["tx"]
                    duration += result["ms"]
                    jobs += 1
    print(f"PASS batches={jobs} frames={total} transfer_ms={duration} seed={args.seed:#x}")


if __name__ == "__main__":
    main()

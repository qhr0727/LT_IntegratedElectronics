"""独立台架正常模式实测。UART1 控制 MCU，维特发请求并读应答，ZLG 只听。"""
from __future__ import annotations

import argparse
from collections import deque
import random
import struct
import time

import can_stress as lab

WIRE = 9
REQUEST = 0x01021105
REPLY = 0x0105A102


def at(can_id, payload):
    """按维特扩展数据帧格式封装，包内的 0D 0A 不作为结束符。"""
    return b"AT" + struct.pack(">IB", (can_id << 3) | 4, len(payload)) + payload + b"\r\n"


def vectors(count, seed):
    """主机独立生成请求、应答和三个 APP 读取的 16 字节帧摘要。"""
    requests, replies, digest = [], [], 0
    for seq in range(count):
        head = seq.to_bytes(2, "big")
        tail = bytes(lab.sample(seed, 0, seq * 8 + i) for i in range(2, 8))
        data = head + tail
        requests.append(at(REQUEST, data))
        replies.append(at(REPLY, head + bytes(b ^ 0xA5 for b in tail)))
        value = 2166136261
        for b in struct.pack("<IB3x8s", 0x80000000 | REQUEST, 8, data):
            value = ((value ^ b) * 16777619) & lab.MASK
        digest ^= value
    return requests, replies, digest


def exchange(wit, requests, replies, window, recent=None):
    """限制未回包的请求数量，连续读取适配器。逐帧检查 FIFO 顺序、重复和载荷。"""
    start = time.perf_counter()
    seen, buf, sent = set(), bytearray(), 0
    while len(seen) < len(requests):
        if time.perf_counter() - start > 4.3:
            missing = sorted(set(range(sent)) - seen)
            raise TimeoutError(f"WIT sent={sent}, replies={len(seen)}, "
                               f"missing={missing[:16]}, tail={buf[:34].hex()}")
        end = min(len(requests), len(seen) + window)
        if sent < end:
            data = b"".join(requests[sent:end])
            if wit.write(data) != len(data):
                raise IOError("short WIT write")
            sent = end
        buf.extend(wit.read(max(1, min(wit.in_waiting, 4096))))
        while len(buf) >= 17:
            frame = bytes(buf[:17])
            del buf[:17]
            seq = int.from_bytes(frame[7:9], "big")
            if seq >= sent or seq != len(seen) or frame != replies[seq]:
                raise ValueError(f"WIT invalid or duplicate at #{len(seen)}: {frame.hex()}")
            seen.add(seq)
            if recent is not None:
                recent.append(seq)
    elapsed = time.perf_counter() - start
    if buf:
        raise ValueError(f"WIT trailing bytes {buf[:34].hex()}")
    return elapsed


def batch(uart, wit, count, window, seed):
    """先验收 ARM3，再发送 CAN 请求。CAR3 由板端独立汇总发送完成和接收结果。"""
    requests, replies, digest = vectors(count, seed)
    if wit.in_waiting:
        raise ValueError("WIT already has traffic, check the isolated bench")
    token = time.time_ns() & lab.MASK
    data = lab.packet(token, WIRE, count, seed, 0)
    if uart.write(data) != len(data):
        raise IOError("short UART1 write")
    for magic in (b"RDY2", b"ARM3"):
        reply = lab.read_frame(uart, lab.HEADER, magic, token, 2)
        if reply[2] != lab.CAN or reply[3]:
            raise ValueError(f"bad handshake {reply}")
    # 发生重启时，CAN 超时和 CAR3 超时可能同时出现。后者不能覆盖前者。
    recent = deque(maxlen=8)
    failure = None
    try:
        duration = exchange(wit, requests, replies, window, recent)
    except (TimeoutError, ValueError, OSError) as exc:
        failure = exc
    context = (f"id={token} seed={seed:#010x} count={count} window={window} "
               f"last_verified={list(recent)} WIT={failure or 'OK'}")
    try:
        result = lab.read_frame(uart, lab.REPORT, b"CAR3", token, 6)
    except (TimeoutError, ValueError, OSError) as exc:
        raise RuntimeError(f"{context} UART={exc}") from exc
    r = dict(zip(lab.FIELDS, result))
    expected = dict(test=WIRE, flags=0, requested=count, submitted=count, tx=count, rx=count,
                    motor=count, bms=count, debug=count, drop_m=0, drop_b=0, drop_d=0,
                    bad=0, dup=0, lost=0, overflow=0, errors=0, tx_status=0, pending=0,
                    free=1, state=3, mode=0, hash_m=digest, hash_b=digest, hash_d=digest)
    mismatches = {k: (v, r[k]) for k, v in expected.items() if r[k] != v}
    extra = wit.read(64)
    if failure or mismatches or extra or not r["stack"]:
        raise ValueError(f"{context} WIT tail={extra.hex()} last_error={r['last_error']:#010x} "
                         f"expected/actual={mismatches}, MCU={r}")
    print(f"PASS id={token} n={count} window={window} rx={r['rx']} tx={r['tx']} "
          f"apps={r['motor']}/{r['bms']}/{r['debug']} host_ms={duration*1000:.1f} "
          f"mcu_ms={r['ms']} stack={r['stack']} water={r['water']} seed={seed:#x}", flush=True)
    return r, duration


def connect(name, baud, timeout):
    """仅连接命令行指定的串口。关闭硬件流控，不使用复位控制线。"""
    import serial
    port = serial.Serial(baudrate=baud, timeout=timeout, write_timeout=0.5)
    port.port, port.dtr, port.rts = name, False, False
    return port


def enter_at(wit):
    """维特切换至模拟 CAN 模式。仅显式指定时发送一次，不修改速率、过滤器或透传 ID。"""
    if wit.in_waiting:
        raise ValueError("unexpected WIT traffic before AT command")
    command = b"AT+AT\r\n"
    if wit.write(command) != len(command):
        raise IOError("short AT command")
    wit.flush()
    limit = time.monotonic() + 0.5
    reply = bytearray()
    while len(reply) < 4 and time.monotonic() < limit:
        reply.extend(wit.read(4 - len(reply)))
    if reply != b"OK\r\n":
        raise ValueError(f"WIT AT mode not confirmed: {bytes(reply)!r}")


def main():
    """从单帧到多帧并发，任何异常立即停止，关闭两个串口并保留原始诊断。"""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--uart", required=True)
    parser.add_argument("--wit", required=True)
    parser.add_argument("--wit-at", action="store_true", help="仅维特处于透传模式时，先发 AT+AT 并校验 OK")
    parser.add_argument("--count", type=int, default=1)
    parser.add_argument("--window", type=int, default=1)
    parser.add_argument("--rounds", type=int, default=1)
    parser.add_argument("--seed", type=lambda x: int(x, 0), default=0x396C0)
    parser.add_argument("--replay", type=lambda x: int(x, 0), metavar="SEED",
                        help="每批直接使用指定种子复现原始载荷，不用随机数生成器二次转换")
    args = parser.parse_args()
    if (args.uart.upper() == args.wit.upper() or not 1 <= args.count <= 4096 or
            not 1 <= args.rounds <= 100 or not 1 <= args.window <= min(args.count, 128)):
        parser.error("distinct ports, 1..4096 requests, 1..100 rounds, 1..min(count,128) outstanding")
    rng = random.Random(args.seed)
    if args.replay is not None and not 1 <= args.replay <= lab.MASK:
        parser.error("replay seed must be a nonzero uint32")
    total = 0
    elapsed = 0.0
    with connect(args.uart, 115200, 0.03) as uart, connect(args.wit, 921600, 0.003) as wit:
        before = lab.run_case(uart, time.time_ns() & lab.MASK, lab.STATUS, 0, 0, 0)
        if args.wit_at:
            enter_at(wit)
        try:
            for _ in range(args.rounds):
                seed = args.replay if args.replay is not None else rng.randrange(1, 2**32)
                r, seconds = batch(uart, wit, args.count, args.window, seed)
                total += r["tx"]
                elapsed += seconds
        except (OSError, ValueError, RuntimeError):
            # 保留原始异常，仅追加一次状态查询，绝不自动重发出错批次。
            try:
                status = lab.run_case(uart, time.time_ns() & lab.MASK, lab.STATUS, 0, 0, 0)
                print(f"post-failure errors={status['errors']} last_error={status['last_error']:#010x} "
                      f"tx={before['tx']}->{status['tx']} rx={before['rx']}->{status['rx']}", flush=True)
            except (OSError, ValueError, RuntimeError) as exc:
                print(f"post-failure status unavailable: {exc}", flush=True)
            raise
        after = lab.run_case(uart, time.time_ns() & lab.MASK, lab.STATUS, 0, 0, 0)
        for key in ("tx", "rx", "motor", "bms", "debug", "drop_m", "drop_b", "drop_d",
                    "lost", "overflow", "errors"):
            want = total if key in ("tx", "rx", "motor", "bms", "debug") else 0
            if (after[key] - before[key]) & lab.MASK != want:
                raise ValueError(f"unexpected {key}: {before[key]} -> {after[key]}")
    print(f"WIRE PASS requests={total} verified_replies={total} total_frames={2*total} "
          f"exchange_ms={elapsed*1000:.1f} " +
          (f"replay={args.replay:#010x}" if args.replay is not None else f"rng_seed={args.seed:#x}"))


if __name__ == "__main__":
    main()

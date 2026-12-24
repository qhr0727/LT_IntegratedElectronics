"""隔离台架上的单邮箱与软件 TX FIFO 压测。只控制 USBCAN-4E-U 设备 0 通道 0，UART1 负责握手和验收。"""
from __future__ import annotations

import argparse
import contextlib
import ctypes as ct
import functools
import struct
import time

import can_stress as lab
import can_wire as wire

STUDY = 12
T_FIELDS = ("magic id capacity timer_hz received queued started completed peak_used queue_high "
            "full failures max_write write_seq max_rx rx_seq max_wait wait_seq max_mb mb_seq "
            "max_total total_seq over1 over5 over10 over139 order_errors faults drops_during_write crc").split()
TIMING = struct.Struct("<4s29I")
CHANNEL = (31, 0, 0)
FRAME = struct.Struct("<II5B8s3x")
DRIVER = r"C:\Windows\System32\USBCAN_4E_U_x64.dll"


@contextlib.contextmanager
def channel():
    """只在设备型号、通道数和 1 Mbps 设置符合台架时启动。异常退出也释放 CAN0。"""
    z = ct.WinDLL(DRIVER)
    if z.VCI_OpenDevice(*CHANNEL) != 1:
        raise OSError("ZLG open failed, check ZCANPRO")
    started = False
    try:
        info = ct.create_string_buffer(256)
        if (z.VCI_ReadBoardInfo(31, 0, info) != 1 or info.raw[10] != 4 or
                info.raw[31:42] != b"USBCAN_4E_U"):
            raise OSError("expected USBCAN-4E-U device 0")
        rate = ct.c_uint32(1_000_000)
        config = struct.pack("<III4B", 0, lab.MASK, 0, 1, 0, 0x14, 0)
        if (z.VCI_SetReference(*CHANNEL, 0, ct.byref(rate)) != 1 or
                z.VCI_InitCAN(*CHANNEL, config) != 1 or z.VCI_StartCAN(*CHANNEL) != 1):
            raise OSError("ZLG CAN0 start failed")
        started = True
        time.sleep(0.12)
        check_idle(z)
        yield z
    finally:
        reset = z.VCI_ResetCAN(*CHANNEL) if started else 1
        closed = z.VCI_CloseDevice(31, 0)
        print(f"ZLG reset={reset} close={closed}", flush=True)


def check_idle(z):
    """不清空接收缓冲。发现其他总线流量或适配器报错时停止下一批。"""
    error = ct.create_string_buffer(64)
    if (z.VCI_GetReceiveNum(*CHANNEL) != 0 or z.VCI_ReadErrInfo(*CHANNEL, error) != 1 or
            any(error.raw[:4])):
        raise OSError(f"unexpected CAN traffic or ZLG error {error.raw[:8].hex()}")


def frame_bits(can_id, data):
    """经典扩展数据帧的线长估算，含 CRC、动态填充、ACK、EOF 和三位帧间隔。"""
    bits = (f"0{can_id >> 18:011b}11{can_id & 0x3ffff:018b}000{len(data):04b}" +
            "".join(f"{byte:08b}" for byte in data))
    crc = 0
    for bit in bits:
        feedback = (crc >> 14) ^ int(bit)
        crc = ((crc << 1) & 0x7fff) ^ (0x4599 if feedback else 0)
    last, run, stuff = "", 0, 0
    for bit in bits + f"{crc:015b}":
        run = run + 1 if bit == last else 1
        last = bit
        if run == 5:
            stuff += 1
            last, run = ("0" if bit == "1" else "1"), 1
    return len(bits) + 15 + 13 + stuff


@functools.lru_cache(maxsize=8)
def vectors(n, seed):
    """复用旧台架载荷，去掉维特串口封装。SendType=0 正常发送，不把软件回显当总线时间。"""
    a, b, digest = wire.vectors(n, seed)
    requests = [frame[7:15] for frame in a]
    replies = [frame[7:15] for frame in b]
    tx = ct.create_string_buffer(b"".join(
        FRAME.pack(wire.REQUEST, 0, 0, 0, 0, 1, 8, data) for data in requests))
    bits = sum(frame_bits(wire.REQUEST, x) + frame_bits(wire.REPLY, y)
               for x, y in zip(requests, replies))
    return tx, replies, digest, bits


def arm(uart, n, seed):
    """只有固件声明支持 CTF1 且已准备好应答，才允许 ZLG 发送真实帧。"""
    token = time.time_ns() & lab.MASK
    cmd = lab.packet(token, STUDY, n, seed, 0)
    if uart.write(cmd) != len(cmd):
        raise OSError("short UART1 command")
    for magic in (b"RDY2", b"ARM3"):
        header = lab.read_frame(uart, lab.HEADER, magic, token, 2)
        if header[2] != lab.CAN or header[3] or header[17] != int.from_bytes(b"CTF1", "little"):
            raise ValueError(f"invalid handshake {header}")
    return token


def exchange(z, tx, replies, window, group, period_us):
    """按设定节拍投递请求，限制在途数。调度长时间停顿后不集中补发，漏帧也不自动重发。"""
    n = len(replies)
    rx = ct.create_string_buffer(1024 * FRAME.size)
    stamps = [None] * n
    order = []
    sent = 0
    start = time.perf_counter()
    due = start - 3 * period_us * 1e-6
    while len(order) < n:
        now = time.perf_counter()
        if now - start > 4.1:
            break
        k = min(n, len(order) + window, sent + group) - sent
        if k > 0 and now >= due:
            if sent and now - due > 0.00068:
                due = now
            due += k * period_us * 1e-6
            if z.VCI_Transmit(*CHANNEL, ct.byref(tx, sent * FRAME.size), k) != k:
                raise OSError(f"short ZLG write at {sent}")
            sent += k
        if not z.VCI_GetReceiveNum(*CHANNEL):
            if due - now > 0.0003 or sent == n or k == 0:
                time.sleep(0.00004)
            continue
        count = z.VCI_Receive(*CHANNEL, rx, 1024, 0)
        if not 0 <= count <= 1024:
            raise OSError(f"ZLG read {count}")
        for cid, stamp, valid, _, remote, ext, dlc, data in FRAME.iter_unpack(rx[:count * FRAME.size]):
            seq = int.from_bytes(data[:2], "big")
            if ((cid, valid, remote, ext, dlc) != (wire.REPLY, 1, 0, 1, 8) or
                    seq >= sent or stamps[seq] is not None or data != replies[seq]):
                raise ValueError(f"unexpected or duplicate CAN frame id={cid:#x} data={data.hex()}")
            stamps[seq] = stamp
            order.append(seq)
    return time.perf_counter() - start, sent, stamps, order


def batch(uart, z, n, seed, window=24, group=1, period_us=275.5):
    """逐帧核对应答，并对照 MCU 的发送完成、各订阅者摘要和各段的耗时峰值。"""
    tx, replies, digest, bits = vectors(n, seed)
    check_idle(z)
    token = arm(uart, n, seed)
    failure = None
    try:
        seconds, sent, stamps, order = exchange(z, tx, replies, window, group, period_us)
    except (OSError, ValueError) as exc:
        # 中途停止发帧，仍等待板端超时归还邮箱，保留原始异常与板端报告。
        failure = exc
    r = dict(zip(lab.FIELDS, lab.read_frame(uart, lab.REPORT, b"CAR3", token, 6)))
    m = dict(zip(T_FIELDS, lab.read_frame(uart, TIMING, b"CTF1", token, 2)))
    if failure:
        raise ValueError(f"exchange={failure} CAR3={r} CTF1={m}") from failure
    check_idle(z)
    want = dict(test=STUDY, flags=0, requested=n, submitted=n, tx=n, rx=n, motor=n, bms=n,
                debug=n, drop_m=0, drop_b=0, drop_d=0, bad=0, dup=0, lost=0, overflow=0,
                errors=0, tx_status=0, pending=0, free=1, retry=0, state=3, mode=0, hash_m=digest,
                hash_b=digest, hash_d=digest)
    bad = {k: (v, r[k]) for k, v in want.items() if r[k] != v}
    missing = [i for i, stamp in enumerate(stamps) if stamp is None]
    stages = ("write", "rx", "wait", "mb", "total")
    seq = [m[f"{name}_seq"] for name in stages]
    valid = (m["capacity"] == 32 and 1 <= m["peak_used"] <= m["capacity"] and m["timer_hz"]
             and all(m[k] == n for k in ("received", "queued", "started", "completed"))
             and not any(m[k] for k in ("full", "failures", "order_errors", "faults", "drops_during_write"))
             and m["over139"] <= m["over10"] <= m["over5"] <= m["over1"] <= n
             and max(m["max_rx"], m["max_wait"], m["max_mb"]) <= m["max_total"]
             and max(seq) < n)
    wrong = next(((i, q) for i, q in enumerate(order) if i != q), None)
    if bad or sent != n or missing or wrong or not r["stack"] or not valid:
        raise ValueError(f"sent={sent} missing={missing[:16]} order={wrong} expected/actual={bad} "
                         f"CAR3={r} CTF1={m}")
    # 负载按双向实际帧的估算位数和本批主机收发时间计算。各阶段延迟使用板端 STM0。
    result = dict(id=token, seed=hex(seed), n=n, load=round(bits / seconds / 1e4, 3),
                  seq=seq, errors=r["errors"], bits=bits, seconds=seconds)
    for k in ("capacity", "peak_used", "queue_high", "over1", "over5", "over10", "over139"):
        result[k] = m[k]
    for name in stages:
        result[f"{name}_ms"] = round(m[f"max_{name}"] * 1000 / m["timer_hz"], 4)
    return result


def main():
    """固定载荷连续测试单邮箱与软件 FIFO，任一批不合格则停止并读取 MCU 累计诊断。"""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--uart", required=True)
    parser.add_argument("--count", type=int, default=4096)
    parser.add_argument("--rounds", type=int, default=1)
    parser.add_argument("--seed", type=lambda x: int(x, 0), default=0x78227011)
    parser.add_argument("--window", type=int, default=24)
    parser.add_argument("--group", type=int, default=1)
    parser.add_argument("--period-us", type=float, default=275.5)
    args = parser.parse_args()
    if not (1 <= args.count <= 4096 and 1 <= args.seed <= lab.MASK and
            1 <= args.rounds <= 256 and 1 <= args.group <= args.window <= 32 and
            250 <= args.period_us <= 4000 and args.count * args.period_us <= 3_500_000):
        parser.error("invalid count, seed, rounds, window, group or request period")
    with channel() as z, wire.connect(args.uart, 115200, 0.03) as uart:
        before = lab.run_case(uart, time.time_ns() & lab.MASK, lab.STATUS, 0, 0, 0)
        try:
            for _ in range(args.rounds):
                print(batch(uart, z, args.count, args.seed, args.window, args.group,
                            args.period_us), flush=True)
        finally:
            after = lab.run_case(uart, time.time_ns() & lab.MASK, lab.STATUS, 0, 0, 0)
        for key in ("tx", "rx", "motor", "bms", "debug", "drop_m", "drop_b", "drop_d",
                    "lost", "overflow", "errors"):
            expected = args.count * args.rounds if key in ("tx", "rx", "motor", "bms", "debug") else 0
            if (after[key] - before[key]) & lab.MASK != expected:
                raise ValueError(f"unexpected {key}: {before[key]} -> {after[key]}")


if __name__ == "__main__":
    main()

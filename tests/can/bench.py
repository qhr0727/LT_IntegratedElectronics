"""在隔离台架验证 CAN0 扩展帧应答。先通过 UART1 确认测试固件已就绪。"""
from __future__ import annotations

import argparse
from contextlib import nullcontext
import ctypes as ct
from datetime import datetime, timezone
import hashlib
import json
from pathlib import Path
import re
import sys
import time

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "app" / "labs"))
import can_wire as wire
import can_zlg as zlg

COUNTERS = ("rx", "tx", "a", "b", "d", "drop", "fail", "err", "off")
DIAGNOSTICS = ("last", "used", "peak", "wm")
STATUS = re.compile(rb"CAN0 EXT ready=1" + b"".join(
    b" " + name.encode() + rb"=([0-9]{1,10})" for name in COUNTERS + DIAGNOSTICS) + rb"\r\n")


def counters(uart, report, count, *, settling=False):
    """发帧前连续两次读到稳定计数；之后允许逐步增长，禁止超量和新增错误。"""
    deadline = time.monotonic() + 8.0
    previous, line = None, b""
    before = report.get("before")
    while time.monotonic() < deadline:
        line += uart.read_until(b"\n", 256)
        if len(line) > 512:
            raise ValueError("UART1 line too long")
        if not line.endswith(b"\n"):
            continue
        raw, line = line, b""
        if not raw.startswith(b"CAN0 EXT"):
            continue  # 打开 UART 时可能恰好位于半行状态中间。
        match = STATUS.fullmatch(raw)
        if not match:
            raise ValueError(f"invalid CAN0 status: {raw!r}")
        sample = dict(zip(COUNTERS + DIAGNOSTICS, map(int, match.groups())))
        now = {k: sample[k] for k in COUNTERS}
        diag = {k: sample[k] for k in DIAGNOSTICS}
        report["diagnostics"] = diag
        if max(sample.values()) > 0xFFFFFFFF:
            raise ValueError("invalid uint32 counter")
        report["last"] = now
        if before is None:
            if previous is not None:
                if previous != now:
                    # 停发后可能还有传输期间的旧状态行。发帧前仍要求首次两行稳定。
                    if settling:
                        previous = now
                        continue
                    raise ValueError(f"CAN0 not idle: {previous} -> {now}")
                if diag["used"]:
                    raise ValueError(f"CAN0 still pending: {diag}")
                report["diagnostics_before"] = diag
                report["before"] = now
                return
            previous = now
            continue
        delta = {k: (now[k] - before[k]) & 0xFFFFFFFF for k in COUNTERS}
        report["delta"] = delta
        expected = {k: count if k in ("rx", "tx", "a", "b", "d") else 0 for k in COUNTERS}
        if any(delta[k] > expected[k] for k in COUNTERS):
            raise ValueError(f"unexpected counter change: {delta}")
        if delta == expected and diag["used"] == 0:
            report["after"] = now
            return
    raise TimeoutError(f"no matching UART1 status: {report.get('last')}")


def exchange_zlg(dev, requests, replies, window):
    """复用 ZLG 的设备与帧布局。在本批继续发送之前逐帧核对次序、类型和载荷。"""
    frame = zlg.FRAME
    tx = ct.create_string_buffer(b"".join(
        frame.pack(wire.REQUEST, 0, 0, 0, 0, 1, 8, data[7:15]) for data in requests))
    rx = ct.create_string_buffer(64 * frame.size)
    sent = received = 0
    start = time.perf_counter()
    while received < len(requests):
        if time.perf_counter() - start > 4.3:
            raise TimeoutError(f"ZLG sent={sent} replies={received}")
        amount = min(len(requests), received + window) - sent
        if amount:
            if dev.VCI_Transmit(*zlg.CHANNEL, ct.byref(tx, sent * frame.size), amount) != amount:
                raise OSError(f"short ZLG write at {sent}")
            sent += amount
        waiting = dev.VCI_GetReceiveNum(*zlg.CHANNEL)
        if waiting < 0:
            raise OSError(f"ZLG receive count {waiting}")
        if not waiting:
            time.sleep(0.00004)
            continue
        n = dev.VCI_Receive(*zlg.CHANNEL, rx, 64, 0)
        if not 0 <= n <= 64:
            raise OSError(f"ZLG read {n}")
        for cid, _, valid, _, remote, ext, dlc, data in frame.iter_unpack(rx[:n * frame.size]):
            if (received >= sent or (cid, valid, remote, ext, dlc) != (wire.REPLY, 1, 0, 1, 8)
                    or data != replies[received][7:15]):
                raise ValueError(f"ZLG invalid reply #{received}: id={cid:#x} data={data.hex()}")
            received += 1
    return time.perf_counter() - start


class TracedWit:
    """记录串口已接受的完整请求数量。写成功不代表适配器已将每帧发上 CAN。"""

    def __init__(self, dev):
        self.dev = dev
        self.sent = 0

    def __getattr__(self, name):
        return getattr(self.dev, name)

    def write(self, data):
        count = self.dev.write(data)
        self.sent += count // 17
        return count


def capture(monitor, traced, requests, replies, report):
    """发送停止后排空 ZLG 已接收的帧，比较两个方向的序号、格式和每个有效字节。"""
    time.sleep(0.08)
    buffer = ct.create_string_buffer(64 * zlg.FRAME.size)
    sequences = {"request": [], "reply": []}
    witness = dict(serial_written=traced.sent, sequences=sequences)
    report["zlg_monitor"] = witness
    deadline = time.monotonic() + 0.5
    while monitor.VCI_GetReceiveNum(*zlg.CHANNEL):
        if time.monotonic() > deadline:
            raise TimeoutError("ZLG monitor did not become idle")
        count = monitor.VCI_Receive(*zlg.CHANNEL, buffer, 64, 0)
        if not 1 <= count <= 64:
            raise OSError(f"ZLG monitor read {count}")
        for cid, _, valid, _, remote, ext, dlc, data in zlg.FRAME.iter_unpack(buffer[:count * zlg.FRAME.size]):
            if (valid, remote, ext, dlc) != (1, 0, 1, 8) or cid not in (wire.REQUEST, wire.REPLY):
                raise ValueError(f"unexpected bus frame {cid:#x}")
            seq = int.from_bytes(data[:2], "big")
            direction, vectors = ("request", requests) if cid == wire.REQUEST else ("reply", replies)
            if seq >= traced.sent or data != vectors[seq][7:15]:
                raise ValueError(f"bad bus payload {direction} {data.hex()}")
            sequences[direction].append(seq)
    zlg.check_idle(monitor)
    expected = list(range(traced.sent))
    witness["missing"] = {k: sorted(set(expected) - set(v)) for k, v in sequences.items()}
    witness["same_order"] = sequences["request"] == sequences["reply"]
    witness["complete"] = all(v == expected for v in sequences.values())


def test_wit(args, uart, requests, replies, report):
    """可选 ZLG 记录。首个错误立即停发，保存两个方向的帧序号。"""
    with wire.connect(args.wit, 921600, 0.003) as dev:
        if dev.read(1):
            raise ValueError("unexpected WIT traffic before exchange")
        if args.wit_at:
            wire.enter_at(dev)
        with (zlg.channel() if args.monitor_zlg else nullcontext()) as monitor:
            traced = TracedWit(dev)
            try:
                report["exchange_seconds"] = wire.exchange(traced, requests, replies, args.window)
                report["verified"] = args.count
            finally:
                report["serial_written"] = traced.sent
                if monitor is not None:
                    capture(monitor, traced, requests, replies, report)
            if monitor is not None and not report["zlg_monitor"]["complete"]:
                raise ValueError("ZLG did not observe every request and reply in sequence")
            counters(uart, report, args.count)
            if dev.in_waiting or dev.read(1):
                raise ValueError("unexpected WIT traffic after exchange")


def run(args, report):
    """UART1 全程只读。维特仅在指定 --wit-at 时切换模式，不自动重传。"""
    requests, replies, _ = wire.vectors(args.count, args.seed)
    with wire.connect(args.port, 115200, 0.03) as uart:
        counters(uart, report, args.count)
        if args.adapter == "wit":
            try:
                test_wit(args, uart, requests, replies, report)
            except Exception:
                snapshot = {}
                try:
                    counters(uart, snapshot, 0, settling=True)
                    report["after_failure"] = snapshot["before"]
                except Exception as exc:
                    report["snapshot_error"] = str(exc)
                raise
        else:
            with zlg.channel() as dev:
                report["exchange_seconds"] = exchange_zlg(dev, requests, replies, args.window)
                report["verified"] = args.count
                try:
                    counters(uart, report, args.count)
                except Exception:
                    snapshot = {}
                    try:
                        counters(uart, snapshot, 0, settling=True)
                        report["after_failure"] = snapshot["before"]
                        report["diagnostics_after_failure"] = snapshot["diagnostics"]
                    except Exception as exc:
                        report["snapshot_error"] = str(exc)
                    raise
                zlg.check_idle(dev)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--adapter", choices=["wit", "zlg"], required=True)
    parser.add_argument("--port", required=True, help="MCU UART1 串口，115200 8N1")
    parser.add_argument("--wit", help="WIT 串口，921600 8N1，仅 wit 方式使用")
    parser.add_argument("--monitor-zlg", action="store_true", help="ZLG 记录维特请求及应答，最多 256 对")
    parser.add_argument("--wit-at", action="store_true", help="仅维特当前为透传模式时，发送一次 AT+AT 并校验 OK")
    parser.add_argument("--count", type=int, default=1)
    parser.add_argument("--window", type=int, default=1)
    parser.add_argument("--seed", type=lambda x: int(x, 0), default=0x78227011)
    parser.add_argument("--elf", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True, help="新建 JSON 文件，禁止覆盖")
    args = parser.parse_args()
    if args.adapter == "wit" and (not args.wit or args.port.upper() == args.wit.upper()):
        parser.error("WIT requires a distinct --wit port")
    if not (1 <= args.count <= 4096 and 1 <= args.window <= min(args.count, 32)
            and 1 <= args.seed <= 0xFFFFFFFF):
        parser.error("count 1..4096, window 1..min(count,32), seed 1..0xffffffff")
    if (args.wit_at or args.monitor_zlg) and args.adapter != "wit":
        parser.error("WIT options require --adapter wit")
    if args.monitor_zlg and args.count > 256:
        parser.error("ZLG monitor is limited to 256 pairs")
    data = args.elf.read_bytes()
    if not data.startswith(b"\x7fELF"):
        parser.error("--elf must be an ELF image")
    report = dict(utc=datetime.now(timezone.utc).isoformat(), adapter=args.adapter, port=args.port, wit_at=args.wit_at,
                  wit=args.wit if args.adapter == "wit" else None, count=args.count, window=args.window,
                  seed=hex(args.seed), request=hex(wire.REQUEST), reply=hex(wire.REPLY),
                  elf=str(args.elf.resolve()), elf_sha256=hashlib.sha256(data).hexdigest(), ok=False)
    with args.output.open("x", encoding="utf-8") as output:
        try:
            run(args, report)
            report["ok"] = True
        except (Exception, KeyboardInterrupt) as exc:
            report["error"] = f"{type(exc).__name__}: {exc}"
        text = json.dumps(report, ensure_ascii=False, indent=2)
        output.write(text + "\n")
        print(text)
    return 0 if report["ok"] else 1


if __name__ == "__main__":
    raise SystemExit(main())

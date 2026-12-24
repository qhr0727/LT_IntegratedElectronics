"""CAN0 接收路径对照。ZLG 使用同一载荷，依次测试硬件拒收、只接收和请求应答。"""
import argparse
import ctypes as ct
from datetime import datetime, timezone
import hashlib
import json
from pathlib import Path
import time

from bench import COUNTERS, counters, wire, zlg


def measure(uart, dev, mode, cid, count, seed, gap_ms, log):
    """核对每批稳定后的增量。记录错误计数的变化，数据错误时立即结束。"""
    requests, replies, _ = wire.vectors(count, seed)
    log.update(mode=mode, can_id=hex(cid), count=count, gap_ms=gap_ms)
    counters(uart, log, 0)
    frame = zlg.FRAME
    rx = ct.create_string_buffer(frame.size)
    start = time.perf_counter()
    for index, data in enumerate(requests):
        tx = ct.create_string_buffer(frame.pack(cid, 0, 0, 0, 0, 1, 8, data[7:15]))
        if dev.VCI_Transmit(*zlg.CHANNEL, tx, 1) != 1:
            raise OSError(f"ZLG transmit failed at {index}")
        log["submitted"] = index + 1
        if mode == "echo":
            if dev.VCI_Receive(*zlg.CHANNEL, rx, 1, 100) != 1:
                raise OSError(f"missing reply {index}")
            rid, _, valid, _, remote, ext, dlc, payload = frame.unpack(rx.raw)
            if (rid, valid, remote, ext, dlc, payload) != (wire.REPLY, 1, 0, 1, 8, replies[index][7:15]):
                raise ValueError(f"unexpected reply {index}")
            log["verified"] = index + 1
        time.sleep(gap_ms / 1000)
    log["seconds"] = time.perf_counter() - start
    # 消化传输期间的旧串口报告，再等两次新的稳定计数，避免把旧快照作为最终值。
    time.sleep(0.05)
    uart.read(uart.in_waiting)
    end = {}
    counters(uart, end, 0, settling=True)
    log["after"] = end["before"]
    log["diagnostics_after"] = end["diagnostics"]
    diff = {k: (log["after"][k] - log["before"][k]) & 0xFFFFFFFF for k in COUNTERS}
    log["delta"] = diff
    print(mode, diff, log["diagnostics_after"], flush=True)
    if dev.VCI_GetReceiveNum(*zlg.CHANNEL) != 0:
        raise ValueError("unexpected CAN traffic")
    status = ct.create_string_buffer(64)
    if dev.VCI_ReadErrInfo(*zlg.CHANNEL, status) != 1:
        raise OSError("ZLG status read failed")
    log["zlg_error"] = int.from_bytes(status.raw[:4], "little")
    print("ZLG status", hex(log["zlg_error"]), flush=True)
    expected = dict.fromkeys(COUNTERS, 0)
    if mode != "reject":
        expected.update(rx=count, a=count, b=count, d=count)
    if mode == "echo":
        expected.update(tx=count)
    log["data_ok"] = all(diff[k] == expected[k] for k in COUNTERS if k != "err")
    if log["zlg_error"] not in (0, 0x10):
        raise OSError(f"unexpected ZLG status {status.raw[:8].hex()}")
    if not log["data_ok"]:
        raise ValueError(f"{mode} data mismatch {diff}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", required=True)
    parser.add_argument("--elf", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--count", type=int, default=512)
    parser.add_argument("--gap-ms", type=int, default=5)
    args = parser.parse_args()
    if not 1 <= args.count <= 1024 or not 1 <= args.gap_ms <= 20:
        parser.error("count 1..1024, gap 1..20 ms")
    seed = 0x403805CC
    log = dict(utc=datetime.now(timezone.utc).isoformat(), port=args.port, seed=hex(seed),
               elf_sha256=hashlib.sha256(args.elf.read_bytes()).hexdigest(), batches=[], ok=False)
    with args.output.open("x", encoding="utf-8") as output:
        try:
            with wire.connect(args.port, 115200, 0.05) as uart, zlg.channel() as dev:
                for mode, cid in (("reject", 0x01021106), ("receive", 0x010211FF), ("echo", wire.REQUEST)):
                    batch = {}
                    log["batches"].append(batch)
                    measure(uart, dev, mode, cid, args.count, seed, args.gap_ms, batch)
            # 已观察到的 0x10 也按失败记录，保留其余路径的对照数据。
            log["ok"] = all(b["delta"]["err"] == 0 and b["zlg_error"] == 0 for b in log["batches"])
        except (Exception, KeyboardInterrupt) as exc:
            log["error"] = f"{type(exc).__name__}: {exc}"
            print(log["error"])
        json.dump(log, output, indent=2)
        output.write("\n")
    return 0 if log["ok"] else 1


if __name__ == "__main__":
    raise SystemExit(main())

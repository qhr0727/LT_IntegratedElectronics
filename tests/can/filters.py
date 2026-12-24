"""ZLG 分别发送六种扩展帧，维特核对线上字节，UART1 逐行核对 APP 分发。"""
import argparse
import ctypes as ct
from datetime import datetime, timezone
import hashlib
import json
from pathlib import Path

from bench import COUNTERS, counters, wire, zlg

# 硬件放行低字节为 05 和 FF 的帧，A/B 独立匹配业务字节，D 接收所有放行帧。
CASES = (
    (0x01021005, "ad"),
    (0x01022005, "bd"),
    (0x01021105, "abd"),
    (0x010211FF, "abd"),
    (0x01023005, "d"),
    (0x01021106, ""),
)


def verify(uart, wit, dev, log):
    """每次仅在总线和板端计数已稳定后发送一帧。末帧须在线上出现且未进入驱动。"""
    counters(uart, log, 0)
    previous = log["before"]
    requests, replies, _ = wire.vectors(len(CASES), 0x39605)
    for i, (cid, readers) in enumerate(CASES):
        case = dict(id=hex(cid), readers=readers, expected_reply=(cid == wire.REQUEST))
        log["cases"].append(case)
        data = requests[i][7:15]
        tx = ct.create_string_buffer(zlg.FRAME.pack(cid, 0, 0, 0, 0, 1, 8, data))
        if wit.in_waiting or dev.VCI_Transmit(*zlg.CHANNEL, tx, 1) != 1:
            raise OSError(f"unexpected traffic or transmit failure at {cid:#x}")
        expected = wire.at(cid, data) + (replies[i] if case["expected_reply"] else b"")
        observed = wit.read(len(expected))
        case["wire"] = observed.hex()
        if observed != expected:
            raise ValueError(f"unexpected WIT trace at {cid:#x}")
        snapshot = {}
        counters(uart, snapshot, 0, settling=True)
        after = snapshot["before"]
        if case["expected_reply"]:
            buf = ct.create_string_buffer(zlg.FRAME.size)
            if dev.VCI_Receive(*zlg.CHANNEL, buf, 1, 100) != 1:
                raise OSError("ZLG did not receive the expected reply")
            rid, _, valid, _, remote, ext, dlc, payload = zlg.FRAME.unpack(buf.raw)
            if (rid, valid, remote, ext, dlc, payload) != (wire.REPLY, 1, 0, 1, 8, replies[i][7:15]):
                raise ValueError("ZLG frame mismatch")
        zlg.check_idle(dev)
        if wit.in_waiting:
            raise ValueError("extra CAN traffic")
        delta = {k: (after[k] - previous[k]) & 0xFFFFFFFF for k in COUNTERS}
        case["delta"] = delta
        wanted = dict.fromkeys(COUNTERS, 0)
        wanted.update(rx=int(bool(readers)), tx=int(case["expected_reply"]))
        for name in readers:
            wanted[name] = 1
        if delta != wanted:
            raise ValueError(f"{cid:#x} delta={delta}, expected={wanted}")
        print(hex(cid), delta, flush=True)
        previous = after
    log["after"] = previous


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", required=True, help="UART1 串口")
    parser.add_argument("--wit", required=True, help="已进入 AT 模式的维特串口")
    parser.add_argument("--elf", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
    args = parser.parse_args()
    if args.port.upper() == args.wit.upper():
        parser.error("expected two distinct serial ports")
    report = dict(utc=datetime.now(timezone.utc).isoformat(), port=args.port, wit=args.wit,
                  elf_sha256=hashlib.sha256(args.elf.read_bytes()).hexdigest(), cases=[], ok=False)
    with args.output.open("x", encoding="utf-8") as output:
        try:
            with wire.connect(args.port, 115200, 0.05) as uart, wire.connect(args.wit, 921600, 0.3) as wit:
                with zlg.channel() as dev:
                    verify(uart, wit, dev, report)
            report["ok"] = True
        except (Exception, KeyboardInterrupt) as exc:
            report["error"] = f"{type(exc).__name__}: {exc}"
            print(report["error"])
        json.dump(report, output, indent=2)
        output.write("\n")
    return 0 if report["ok"] else 1


if __name__ == "__main__":
    raise SystemExit(main())

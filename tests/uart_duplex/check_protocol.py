"""Cross-check PC oracle against the actual on-target C decoder and stream checker, without serial."""
import ctypes as ct
from pathlib import Path
import subprocess
import sys
import tempfile

import run as lab

sys.path.insert(0, str(lab.ROOT / "tests/uart_rx/tools"))
from uart_rx_stream_test import compiler_candidates, msvc_environment


def check(folder):
    compiler = next(x.resolve() for x in compiler_candidates() if x.name.lower() == "cl.exe")
    dll = folder / "protocol.dll"
    subprocess.run([str(compiler), "/nologo", "/std:c11", "/utf-8", "/W4", "/WX", "/LD", "/O2",
                    f"/I{lab.ROOT/'common'}", str(lab.ROOT/"APP/labs/uart_lab_protocol.c"),
                    "/link", "/EXPORT:Lab_Decode", "/EXPORT:Lab_Check", "/EXPORT:Lab_Byte",
                    "/EXPORT:Lab_Crc", f"/OUT:{dll}"], cwd=folder, env=msvc_environment(compiler), check=True)
    module = ct.CDLL(str(dll))
    ptr, n = ct.c_void_p, ct.c_uint32
    module.Lab_Decode.argtypes = (ptr, ct.c_uint8, ptr)
    module.Lab_Decode.restype = ct.c_bool
    module.Lab_Check.argtypes = (ptr, ptr, n)
    module.Lab_Check.restype = None
    module.Lab_Byte.argtypes = (n,n,n)
    module.Lab_Byte.restype = ct.c_uint8
    module.Lab_Crc.argtypes = (n,ptr,n)
    module.Lab_Crc.restype = n
    assert module.Lab_Crc(0, b"123456789", 9) == 0xCBF43926
    decoder, cmd = (n*10)(), (n*8)()
    def decode(data):
        return [bytes(cmd) for b in data if module.Lab_Decode(decoder, b, cmd)]
    ping = lab.command(lab.Case("hello",0),1)
    assert decode(b"UULB2\x00"+ping*2) == [ping,ping]
    assert not decode(lab.command(lab.Case("bad", 0xFFFFFF),2))
    assert not decode(ping[:-1]+bytes([ping[-1]^1]))
    seq = 0
    for seq, c in enumerate([*lab.cases("full"),*lab.cases("sweep")],1):
        frame = lab.command(c,seq)
        assert decode(frame) == [frame], c.name
        data, out, expected = lab.generate(c)
        if c.mode in (lab.RX,lab.BOTH,lab.MULTI,lab.HOLD):
            received = data[:2048] if c.mode == lab.HOLD else data
            stream = (n*8)(c.seed,c.pattern,0,0,0,lab.MASK,0,0)
            for start in range(0,len(received),127):
                part = received[start:start+127]
                module.Lab_Check(stream,part,len(part))
            assert tuple(stream[2:6]) == tuple(expected[key] for key in
                                              ("received","crc","mismatches","first")),c.name
        if c.mode in (lab.TX, lab.BOTH):
            for i in range(0,len(out), max(1,len(out)//1000)):
                assert module.Lab_Byte(c.seed ^ lab.XOR,c.pattern,i) == out[i]
        if c.mode == lab.MULTI:
            wire = b"".join(lab.packet(c, src, i) for i in range(c.param) for src in (1,2))
            assert lab.validate_multi(c,wire) == c.param*2-1
            try:
                lab.validate_multi(c,wire[64:]+wire[:64])
            except ValueError:
                pass
            else:
                raise AssertionError("missed out-of-order packet")
    print(f"PASS {seq} inputs, actual C decoder/CRC/checker vs Python, resync and reorder negatives")


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "--child":
        check(Path(sys.argv[2]))
    else:
        # Windows keeps a loaded DLL locked until the process exits.
        with tempfile.TemporaryDirectory(prefix="lab_protocol_") as tmp:
            subprocess.run([sys.executable, "-B", __file__, "--child", tmp], check=True)

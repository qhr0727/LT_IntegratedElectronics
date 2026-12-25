from pathlib import Path
from struct import unpack_from as read
from hashlib import sha256
import sys
elf=Path("build/rtd_control/Empty_UART_ram.elf")
raw=elf.read_bytes()
assert raw[:6]==b"\x7fELF\x01\x01"
assert read("<H",raw,18)[0]==40
entry, ph=read("<II",raw,24)
stride,total=read("<HH",raw,42)
out=Path("tmp/can_rtd")
stage=[]
check=[]
ranges=[]
for k in range(total):
    kind,offset,vaddr,lma,count,mem,flags,align=read("<8I",raw,ph+k*stride)
    if kind!=1 or not count: continue
    assert vaddr==lma and lma>=0x20404000 and lma+count<=0x20480000 and count<=mem
    data=raw[offset:offset+count]
    assert len(data)==count
    if lma==0x20460000:
        sp,pc=read("<2I",data)
        assert sp==0x20010000 and pc==entry and pc&1
    ranges.append((lma,count))
    f=out/f"ram_{lma:08x}.bin"
    rb=out/f"check_{lma:08x}.bin"
    if "--verify" in sys.argv:
        assert rb.read_bytes()==data,rb
        print("verified",hex(lma),count,sha256(data).hexdigest())
    else:
        f.write_bytes(data)
        print(hex(lma),hex(lma+count),len(data))
        stage.append(f"restore {f.as_posix()} binary {lma:#x}")
        check.append(f"dump binary memory {rb.as_posix()} {lma:#x} {lma+count:#x}")
assert [x for x,_ in ranges]==[0x20404000,0x20460000] and ranges[0][0]<=entry<ranges[0][0]+ranges[0][1]
if stage:
    (out/"write.gdb").write_text("\n".join(stage+check+["x/4wx 0x20460000","x/3i Reset_Handler"])+"\n",encoding="ascii")
print("Application ELF",sha256(raw).hexdigest())

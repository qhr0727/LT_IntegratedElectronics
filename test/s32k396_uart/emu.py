"""Deterministic S32K396 register harness for a flat Thumb image and 'nm -n' text.

Load with 'from emu import *' after passing the binary and symbols as argv[1:3].
Host w8/w16/w32 inject raw state. Only emulated CPU accesses trigger MMIO effects.
There is no scheduler, automatic exception entry, wire traffic or DMA movement.
"""
import sys
from pathlib import Path

from unicorn import (Uc, UcError, UC_ARCH_ARM, UC_MODE_MCLASS, UC_MODE_THUMB,
                     UC_MODE_LITTLE_ENDIAN, UC_HOOK_MEM_READ, UC_HOOK_MEM_WRITE,
                     UC_MEM_READ)
from unicorn.arm_const import (UC_CPU_ARM_CORTEX_M7, UC_ARM_REG_XPSR, UC_ARM_REG_SP,
                               UC_ARM_REG_PC, UC_ARM_REG_LR, UC_ARM_REG_R0,
                               UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_R3)

__all__ = ["uc", "symbols", "call", "run_irq", "r8", "r16", "r32", "w8", "w16", "w32"]

def _load_symbols(path):
    raw = Path(path).read_bytes()
    encoding = "utf-16" if raw[:2] in (b"\xff\xfe", b"\xfe\xff") else "utf-8-sig"
    entries = {}
    for line in raw.decode(encoding, errors="replace").splitlines():
        fields = line.split(None, 2)
        if len(fields) == 3:
            try:
                entries[fields[2]] = int(fields[0], 16)
            except ValueError:
                pass
    return entries

symbols = _load_symbols(sys.argv[2])
uc = Uc(UC_ARCH_ARM, UC_MODE_MCLASS | UC_MODE_THUMB | UC_MODE_LITTLE_ENDIAN)
uc.ctl_set_cpu_model(UC_CPU_ARM_CORTEX_M7)
for _base, _size in ((0x00400000, 0x100000), (0x20000000, 0x10000),
                     (0x20400000, 0x80000), (0x40000000, 0x700000),
                     (0xE0000000, 0x100000)):
    uc.mem_map(_base, _size)

uc.mem_write(0x00400000, Path(sys.argv[1]).read_bytes())
_VTOR = 0xE000ED08
_STACK = 0x2000E000
_RETURN = 0x2000FFF0
_MASK = 0xFFFFFFFF
_REGS = (UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_R3)
uc.reg_write(UC_ARM_REG_XPSR, 1 << 24)
uc.reg_write(UC_ARM_REG_SP, _STACK)

def r8(addr):
    return uc.mem_read(addr, 1)[0]

def r16(addr):
    return int.from_bytes(uc.mem_read(addr, 2), "little")

def r32(addr):
    return int.from_bytes(uc.mem_read(addr, 4), "little")

def w8(addr, value):
    uc.mem_write(addr, bytes([value & 0xFF]))

def w16(addr, value):
    uc.mem_write(addr, (value & 0xFFFF).to_bytes(2, "little"))

def w32(addr, value):
    uc.mem_write(addr, (value & _MASK).to_bytes(4, "little"))

w32(_VTOR, 0x20000000)
for _irq in range(240):
    w16(0x40260880 + 2 * _irq, 1)  # MSCM IRSPRC, M7_0
for _off in (0x110, 0x114, 0x310, 0x314, 0x318, 0x31C, 0x510, 0x514, 0x518):
    w32(0x402DC000 + _off, _MASK)   # MC_ME clock status
w32(0x40274000, 0x0F01)           # STM0 enabled, prescaler 15
_UART = {0x40328000 + i * 0x4000 for i in range(4)}
_TCD = {base + 0x4000 * i for base, count in
        ((0x40210000, 12), (0x40410000, 20), (0x40014000, 16), (0x40600000, 16))
        for i in range(count)}

def _uart_reset(base):
    uc.mem_write(base + 0x0C, bytes(0x24))
    w32(base + 0x14, 0x00C00000)   # TC and TDRE
    w32(base + 0x28, 0x00C00000)   # RXEMPT and TXEMPT

for _base in _UART:
    _uart_reset(_base)

# Unicorn invokes memory write hooks before writing to RAM. Apply the corrected
# register contents at the next MMIO access or when the CPU returns to Python.
_pending = {}

def _flush():
    for a, v in _pending.items():
        w32(a, v)
    _pending.clear()

def _mmio(cpu, access, address, size, value, data):
    _flush()
    base = address & ~0x3FFF
    a = address & ~3
    off = a - base
    if access == UC_MEM_READ:
        if a == 0x40274004 and r32(0x40274000) & 1:
            w32(a, r32(a) + 1)
        elif base in _UART and off == 0x1C:
            w32(base + 0x14, r32(base + 0x14) & ~(1 << 21))
            w32(base + 0x28, r32(base + 0x28) | (1 << 22))
            w32(base + 0x2C, r32(base + 0x2C) & 0x00FFFFFF)
        return
    shift = (address & 3) * 8
    mask = ((1 << (8 * size)) - 1) << shift
    val = (value << shift) & mask
    if base in _UART:
        if off == 0x08 and val & 2:
            _uart_reset(base)
        elif off == 0x14:     # STAT, read-only status, W1C errors and writable controls
            rw = 0x3E000003 & mask
            _pending[a] = (r32(a) & ~rw & ~(val & 0xC01FC300)) | (val & rw)
        elif off == 0x1C:
            status = r32(base + 0x14)
            w32(base + 0x14, status & ~(1 << 22))  # no automatic transmission complete
            if status & (1 << 21):
                _pending[a] = r32(a)    # independent receive register
        elif off == 0x28:
            rw = 0x1F88 & mask
            _pending[a] = (r32(a) & ~rw & ~(val & 0x30000)) | (val & rw)
            if val & 0x4000:
                w32(base + 0x14, r32(base + 0x14) & ~(1 << 21))
                _pending[a] |= 1 << 22
    elif base in _TCD:
        if off == 0:          # CH_CSR: ACTIVE read-only, DONE W1C
            rw = 0x0F & mask
            _pending[a] = (r32(a) & ~rw & ~(val & 0x40000000)) | (val & rw)
        elif off == 4:        # CH_ES: ERR clears the error summary and cause
            _pending[a] = 0 if val & 0x80000000 else r32(a)
        elif off == 8:        # CH_INT
            _pending[a] = r32(a) & ~(val & 1)
    elif 0xE000E100 <= a < 0xE000E300 and (a & 0x7F) < 32:
        first = a & ~0x80     # ISER/ICER, ISPR/ICPR are two views of one mask
        old = r32(first)
        _pending[first] = _pending[first + 0x80] = old & ~val if a & 0x80 else old | val

for _lo, _hi in ((0x40000000, 0x406FFFFF), (0xE000E100, 0xE000E2FF)):
    uc.hook_add(UC_HOOK_MEM_READ | UC_HOOK_MEM_WRITE, _mmio, begin=_lo, end=_hi)

def _invoke(address, args, exception, label):
    if not address:
        raise ValueError(f"{label}: null entry point")
    sp = _STACK - ((max(0, len(args) - 4) * 4 + 7) & ~7)
    uc.reg_write(UC_ARM_REG_XPSR, (1 << 24) | exception)
    uc.reg_write(UC_ARM_REG_SP, sp)
    for reg, arg in zip(_REGS, args):
        uc.reg_write(reg, arg & _MASK)
    for i, arg in enumerate(args[4:]):
        w32(sp + i * 4, arg)
    uc.reg_write(UC_ARM_REG_LR, _RETURN | 1)
    try:
        uc.emu_start(address | 1, _RETURN, count=1_000_000)
        pc = uc.reg_read(UC_ARM_REG_PC)
        if pc != _RETURN:
            raise TimeoutError(f"{label}: instruction limit at {pc:#010x}")
        return uc.reg_read(UC_ARM_REG_R0)
    except UcError as exc:
        pc = uc.reg_read(UC_ARM_REG_PC)
        raise RuntimeError(f"{label}: {exc}, PC={pc:#010x}") from exc
    finally:
        _flush()
        uc.reg_write(UC_ARM_REG_XPSR, 1 << 24)
        uc.reg_write(UC_ARM_REG_SP, _STACK)

def call(name, *args):
    """Call an AAPCS function with 32-bit argument words, returning unsigned R0."""
    return _invoke(symbols[name], args, 0, name)

def run_irq(irq):
    """Force a handler through the active vector table, ignoring hardware arbitration."""
    if not 0 <= irq < 240:
        raise ValueError(f"Invalid IRQ {irq}")
    slot = irq + 16
    addr = r32(r32(_VTOR) + 4 * slot)
    if not addr & 1:
        raise ValueError(f"IRQ {irq}: missing Thumb vector {addr:#010x}")
    return _invoke(addr, (), slot, f"IRQ {irq}")

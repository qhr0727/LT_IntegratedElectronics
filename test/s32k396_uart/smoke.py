"""python -B smoke.py flash.bin nm.txt -- deterministic register tests, no Drivers."""
from unicorn import UC_HOOK_MEM_READ

from emu import uc, call, r8, r16, r32, w8, w16, w32, run_irq, symbols

if not __debug__:
    raise RuntimeError("Assertions must be enabled")

# Independent reference values from the selected Empty package and SDK register layout.
INST = (0, 1, 3, 2)
BAUD = (9600, 115200, 100000, 115200)
CLOCK = (80000000, 80000000, 40000000, 40000000)
PADS = ((33, 32, 187), (97, 96, 188), (83, 84, 190), (103, 104, 189))
ALT = ((2, 2), (8, 9), (10 | 0x4000, 7), (2 | 0x4000, 9))
U = (0x40328000, 0x4032C000, 0x40334000, 0x40330000)
IRQ = (141, 142, 144, 143)
TX = (0x4021C000, 0x40218000, 0x40428000, 0x4042C000)  # eDMA0 physical 3, 2, 18, 19
RX = (0x40214000, 0x40210000, 0x40420000, 0x40424000)  # eDMA0 physical 1, 0, 16, 17
TXMUX = (0x40280000, 0x40280001, 0x40284001, 0x40284000)
RXMUX = (0x40280002, 0x40280003, 0x40284003, 0x40284002)
TXREQ = (37, 39, 40, 38)
RXREQ = (38, 40, 41, 39)
TXBUF = (0x2046C000, 0x2046C100, 0x2046C200, 0x2046C300)
RXBUF = (0x2046C080, 0x2046C180, 0x2046C280, 0x2046C380)
TC, TDRE, RDMA, TDMA = 1 << 22, 1 << 23, 1 << 21, 1 << 23
ACTIVE = 1 << 31
OK, BUSY, NOT_READY, ERROR = 0, 3, 4, 5
METRICS = ("tx_done", "tx_error", "tx_count", "tx_fault", "rx_half", "rx_full",
           "rx_error", "rx_fault", "idle", "uart_error", "uart_fault", "bad",
           "uart_ipsr", "dma_ipsr", "rx_pending")
IRQS = (4, 5, 12, 13, *IRQ)
checks = 0


def check(got, expected, label):
    global checks
    checks += 1
    assert got == expected, f"{label}: got {got:#x}, expected {expected:#x}"


def action(op, n, arg=0, expect=OK):
    status = call("probe", op, n, arg)
    check(status & 255, expect, f"UART{INST[n]} op={op}, probe.c:{status >> 8}")
    if status >> 8 and expect == OK:
        raise AssertionError(f"probe.c:{status >> 8} returned {status:#x}")


def hit(n, metric):
    word = len(METRICS) * n + METRICS.index(metric)
    return r32(symbols["probe_hits"] + word * 4)


def event(n, metric, expected):
    check(hit(n, metric), expected, f"UART{INST[n]} {metric}")


def slot(irq):
    return 0x20000000 + 4 * (16 + irq)


def irq_enabled(irq):
    return (r32(0xE000E100 + 4 * (irq // 32)) >> (irq % 32)) & 1


def fire(irq):
    check(irq_enabled(irq), 1, f"NVIC {irq} enabled")
    pending = 0xE000E200 + 4 * (irq // 32)
    w32(pending, r32(pending) & ~(1 << (irq % 32)))
    run_irq(irq)


def pad_registers(n):
    tx, rx, mux = PADS[n]
    return 0x40290240 + tx * 4, 0x40290240 + rx * 4, 0x40290A40 + mux * 4


def original_vector(irq):
    return 0x004FE001 + 4 * irq


def assert_released(irq):
    check(irq_enabled(irq), 0, f"NVIC {irq} released")
    check(r32(slot(irq)), original_vector(irq), f"IRQ {irq} vector restored")
    check(r8(0xE000E400 + irq), 0x90, f"IRQ {irq} priority restored")


def verify_uart(n):
    inst = INST[n]
    tx, rx, mux = pad_registers(n)
    check(r32(tx), 0x200000 | ALT[n][0], f"UART{inst} TX MSCR")
    check(r32(rx), 0x84000 if inst == 2 else 0x80000, f"UART{inst} RX MSCR")
    check(r32(mux), ALT[n][1], f"UART{inst} RX IMCR")
    baud, stat, ctrl = (r32(U[n] + k) for k in (0x10, 0x14, 0x18))
    check(stat & (1 << 28), (1 << 28) if inst == 3 else 0, "RX inversion")
    check(ctrl & 0x713, (0, 0x300, 0x312, 0x300)[n], "idle/word width/parity")
    check(baud & 0x2000, 0x2000 if inst == 3 else 0, "stop bits")
    osr = ((baud >> 24) & 31) + 1
    sbr = baud & 0x1FFF
    assert 4 <= osr <= 32 and sbr != 0
    check(bool(baud & (1 << 17)), osr < 8, "BOTHEDGE")
    check(osr, (13, 21, 25, 29)[n], "Empty oversampling")
    check(sbr, (641, 33, 16, 12)[n], "Empty divisor")
    rate = (CLOCK[n] + osr * sbr // 2) // (osr * sbr)
    check(call("probe", 6, n, 0), rate, "reported baud")
    assert abs(rate - BAUD[n]) * 100 <= 3 * BAUD[n], (inst, rate)
    check(r32(slot(IRQ[n])), symbols[f"S32_Uart{inst}_Irq"] | 1, f"UART{inst} handler")
    print(f"UART{inst}: {rate} Bd, OSR={osr}, SBR={sbr}, pinmux and IRQ OK")


def verify_dma(n, tx):
    reg = TX[n] if tx else RX[n]
    mux = TXMUX[n] if tx else RXMUX[n]
    src = TXBUF[n] if tx else U[n] + 0x1C
    dst = U[n] + 0x1C if tx else RXBUF[n]
    amount = 4 if tx else 64
    check(r32(reg + 0x20), src, "DMA SADDR")
    check(r32(reg + 0x30), dst, "DMA DADDR")
    check(r16(reg + 0x24), int(tx), "SOFF")
    check(r16(reg + 0x34), int(not tx), "DOFF")
    check(r32(reg + 0x28), 1, "NBYTES")
    check(r16(reg + 0x36), amount, "CITER")
    check(r16(reg + 0x3E), amount, "BITER")
    check(r16(reg + 0x3C) & 0xE, 0xA if tx else 6, "DREQ/INTHALF/INTMAJOR")
    check(r32(reg + 0x38), 0 if tx else 0xFFFFFFC0, "DLAST")
    check(r32(reg) & 5, 5, "ERQ/EEI")
    check(r8(mux), 0x80 | (TXREQ[n] if tx else RXREQ[n]), "DMAMUX source")


def inject_tx_complete(n):
    # End of DMA: bytes delivered, line still shifting the last character.
    w32(U[n] + 0x14, r32(U[n] + 0x14) & ~TC)
    w32(TX[n] + 0x20, TXBUF[n] + 4)
    w32(TX[n], (r32(TX[n]) & ~1) | (1 << 30))
    w32(TX[n] + 8, 1)


def inject_rx(n, left):
    w16(RX[n] + 0x36, left)
    w32(RX[n] + 0x30, RXBUF[n] + 64 - left)
    w32(RX[n] + 8, 1)


def deliver_tc(n):
    w32(U[n] + 0x14, r32(U[n] + 0x14) | TC | TDRE)
    fire(IRQ[n])


def init():
    for irq in IRQS:
        w32(slot(irq), original_vector(irq))
        w8(0xE000E400 + irq, 0x90)
    for n in range(len(INST)):
        for addr, old in zip(pad_registers(n), (0x2000, 0x10000, 1)):
            w32(addr, old)
        w32(TXBUF[n], 0xD4C3B2A1)

    # Negative checks happen before any successful registration.
    w16(0x40260880 + 2 * IRQ[0], 0)
    action(0, 0, 1, NOT_READY)
    w16(0x40260880 + 2 * IRQ[0], 1)
    gates = r32(0x402DC318)
    w32(0x402DC318, gates & ~(1 << 10))
    action(0, 0, 1, NOT_READY)
    w32(0x402DC318, gates)
    assert_released(IRQ[0])

    for n in range(len(INST)):
        action(0, n, 1)
        verify_uart(n)
        action(0, n, 1, BUSY)
        action(2, n, RXBUF[n])
        verify_dma(n, False)
        check(r32(U[n] + 0x10) & RDMA, RDMA, "RX request")
        action(9, n, 0, BUSY)  # no simultaneous RIE and RDMAE
        action(8, n, 0, BUSY)
    for irq in IRQS:
        check(r8(0xE000E400 + irq), 0x60, f"IRQ {irq} priority")
        check(irq_enabled(irq), 1, f"IRQ {irq} registered")


def transfers():
    for n in range(len(INST)):
        action(1, n, TXBUF[n])
        action(1, n, TXBUF[n], BUSY)
        verify_dma(n, True)
        check(r32(U[n] + 0x10) & (RDMA | TDMA), RDMA | TDMA, "full duplex")

    # A stale DMA IRQ may arrive while UART TC is still high from the last frame.
    # Without DONE, CH_INT alone must not release the buffer or complete anything.
    w32(TX[0] + 8, 1)
    fire(5)
    fire(IRQ[0])
    event(0, "tx_done", 0)
    event(0, "tx_error", 0)
    check(r32(TX[0] + 8), 0, "spurious TX IRQ acknowledged")
    check(r32(U[0] + 0x10) & TDMA, TDMA, "spurious TX IRQ keeps request enabled")
    verify_dma(0, True)
    action(1, 0, TXBUF[0], BUSY)

    # UART0 and UART1 share both DMA vectors. Neither event may leak to the other port.
    inject_rx(0, 32)
    fire(4)
    event(0, "rx_half", 1)
    event(1, "rx_half", 0)
    check(call("probe", 7, 0, 0), 32, "remaining after half")
    inject_rx(0, 64)
    inject_rx(1, 32)
    fire(4)
    event(0, "rx_full", 1)
    event(1, "rx_half", 1)
    inject_rx(1, 64)
    fire(4)
    # UART3 and UART2 share DMA CH16/17. Check isolated and simultaneous requests.
    inject_rx(2, 32)
    fire(12)
    event(3, "rx_half", 0)
    inject_rx(2, 64)
    inject_rx(3, 32)
    fire(12)
    event(2, "rx_full", 1)
    event(3, "rx_half", 1)
    inject_rx(3, 64)
    fire(12)
    for n in range(len(INST)):
        event(n, "rx_half", 1)
        event(n, "rx_full", 1)
        event(n, "dma_ipsr", (4 if n < 2 else 12) + 16)
        check(r32(RX[n] + 8), 0, "CH_INT acknowledged")
        check(r32(RX[n]) & 1, 1, "circular DMA retained")
        inject_tx_complete(n)
    fire(5)
    fire(13)
    for n in range(len(INST)):
        event(n, "tx_done", 0)
        check(r32(U[n] + 0x10) & (RDMA | TDMA), RDMA, "RX survives TX DMA completion")
        check(r32(U[n] + 0x18) & TC, TC, "TC interrupt armed")
        deliver_tc(n)
        event(n, "tx_done", 1)
        event(n, "tx_count", 4)
        event(n, "uart_ipsr", 16 + IRQ[n])
        check(r32(TX[n] + 8), 0, "TX CH_INT acknowledged")
        check(r8(TXMUX[n]), 0, "TX DMAMUX off")
        deliver_tc(n)
        event(n, "tx_done", 1)
    print("Full duplex, shared IRQs, circular half/reload, TX DMA then line TC OK")


def errors():
    # UART2 has its own IDLE interrupt even though UART3 shares the DMA vectors.
    w32(U[3] + 0x14, r32(U[3] + 0x14) | (1 << 20))
    fire(IRQ[3])
    event(3, "idle", 1)
    event(2, "idle", 0)
    # UART3 RX inversion must survive every W1C acknowledgement.
    for flag, metric in ((1 << 20, "idle"), (1 << 17, "uart_error")):
        w32(U[2] + 0x14, r32(U[2] + 0x14) | flag)
        fire(144)
        event(2, metric, 1)
        check(r32(U[2] + 0x14) & (flag | (1 << 28)), 1 << 28, "W1C preserved inversion")
    event(2, "uart_fault", 2)

    # Simultaneous ES and INT must result in one error, not a completion.
    w32(RX[0] + 4, 0x80000001)
    w32(RX[0] + 8, 1)
    fire(4)
    event(0, "rx_error", 1)
    event(0, "rx_fault", 2)
    event(0, "rx_full", 1)
    event(1, "rx_error", 0)
    check(r32(RX[0] + 4), 0, "RX error acknowledged")
    check(r8(RXMUX[0]), 0, "faulted RX disabled")
    action(3, 0)
    check(irq_enabled(4), 1, "other RX retained its IRQ")
    action(2, 0, RXBUF[0])
    inject_rx(0, 32)
    fire(4)
    event(0, "rx_half", 2)

    action(1, 1, TXBUF[1])
    w32(TX[1] + 4, 0x80000002)
    w32(TX[1] + 8, 1)
    fire(5)
    event(1, "tx_error", 0)
    check((r32(0xE000E210) >> (142 - 128)) & 1, 1, "UART1 IRQ pended on TX error")
    fire(142)
    event(1, "tx_error", 1)
    event(1, "tx_fault", 16)
    event(1, "tx_done", 1)
    event(1, "uart_ipsr", 158)
    action(1, 0, TXBUF[0])
    action(5, 0)
    check(r8(TXMUX[0]), 0, "aborted TX disabled")
    event(0, "tx_done", 1)
    event(0, "tx_error", 0)
    print("UART idle/framing, simultaneous DMA error and INT, recovery and abort OK")


def stable_snapshot():
    # Read the API out parameter independently. A failed snapshot must leave it unchanged.
    n, output, sentinel = 2, 0x2046C400, 0xDEADBEEF
    channel = RX[n]
    w32(output, sentinel)
    w32(channel, r32(channel) | ACTIVE)
    action(16, n, output, BUSY)
    check(r32(output), sentinel, "no snapshot while DMA active")
    w32(channel, r32(channel) & ~ACTIVE)

    # Advance CITER between the two reads, without asserting another interrupt.
    samples = 0

    def move_byte(_cpu, _access, address, _size, _value, _data):
        nonlocal samples
        samples += 1
        if samples == 2:
            w16(address, 63)
            w32(channel + 0x30, RXBUF[n] + 1)

    count = channel + 0x36
    hook = uc.hook_add(UC_HOOK_MEM_READ, move_byte, begin=count, end=count + 1)
    try:
        action(16, n, output, BUSY)
    finally:
        uc.hook_del(hook)
    check(r32(output), sentinel, "unstable snapshot not published")
    action(16, n, output)
    check(r32(output), 63, "stable count after movement")

    # Blocking new requests must not transfer ownership of the current buffer.
    w32(channel, r32(channel) | ACTIVE)
    action(15, n)
    action(13, n)
    check(r8(RXMUX[n]), 0, "blocked DMAMUX")
    check(r32(channel) & 5, 0, "blocked ERQ and EEI")
    action(17, n, expect=BUSY)
    action(14, n, expect=BUSY)
    w32(channel, r32(channel) & ~ACTIVE)
    action(14, n)
    action(13, n, expect=NOT_READY)
    action(3, n)
    action(2, n, RXBUF[n])
    print("ACTIVE, changing CITER, stable snapshot and two-stage DMA stop OK")


def active_fault():
    n, channel = 2, RX[2]
    w32(channel, r32(channel) | ACTIVE)
    w32(channel + 4, 0x80000001)
    w32(channel + 8, 1)
    fire(12)
    event(n, "rx_pending", 1)
    event(n, "rx_fault", 2)
    event(n, "rx_error", 0)
    event(n, "rx_full", 1)
    check(r32(channel) & 5, 0, "active RX fault blocked ERQ and EEI")
    check(r32(channel + 4), 0, "active RX fault acknowledged")
    check(r32(channel + 8), 0, "coincident RX CH_INT acknowledged")
    check(r8(RXMUX[n]), 0, "active RX fault blocked DMAMUX")
    fire(12)
    event(n, "rx_pending", 1)
    action(15, n)
    action(14, n, expect=BUSY)
    action(17, n, expect=BUSY)
    w32(channel, r32(channel) & ~ACTIVE)
    action(14, n)
    action(3, n)
    action(2, n, RXBUF[n])
    inject_rx(n, 32)
    fire(12)
    event(n, "rx_half", 2)
    event(n, "rx_pending", 1)

    # A TX error with outstanding DMA accesses must keep the original block owned.
    channel = TX[n]
    action(1, n, TXBUF[n])
    w32(channel, r32(channel) | ACTIVE)
    w32(channel + 4, 0x80000002)
    w32(channel + 8, 1)
    fire(13)
    check(r32(U[n] + 0x10) & (RDMA | TDMA), RDMA, "TX error only blocks TX")
    check(r32(channel) & 5, 0, "active TX fault blocked ERQ and EEI")
    check(r8(TXMUX[n]), 0, "active TX fault blocked DMAMUX")
    fire(IRQ[n])
    event(n, "tx_done", 1)
    event(n, "tx_error", 0)
    action(12, n, expect=ERROR)
    action(5, n, expect=BUSY)
    action(1, n, TXBUF[n], BUSY)
    w32(channel, r32(channel) & ~ACTIVE)
    action(5, n)
    fire(IRQ[n])
    event(n, "tx_error", 0)
    print("ACTIVE + ERROR blocked requests, retained buffers and allowed cleanup OK")


def lost_tx_interrupts():
    n = 2
    for deliver_dma in (False, True):
        action(1, n, TXBUF[n])
        action(12, n, expect=BUSY)  # stale TC alone does not prove DMA completion
        inject_tx_complete(n)
        if deliver_dma:
            fire(13)
        action(12, n, expect=BUSY)  # line still shifting despite DONE
        w32(U[n] + 0x14, r32(U[n] + 0x14) | TC | TDRE)
        action(12, n)
        action(12, n, expect=NOT_READY)
        check(r32(U[n] + 0x10) & (RDMA | TDMA), RDMA, "timeout recovery only stops TX")
        check(r8(TXMUX[n]), 0, "timeout recovery releases TX DMA")
        check(r32(TX[n] + 8), 0, "stale TX CH_INT cleared by recovery")
        fire(13)
        fire(IRQ[n])
        event(n, "tx_done", 1)
        event(n, "tx_error", 0)

    # A pending hardware error wins over DONE + TC even when no ISR has run.
    action(1, n, TXBUF[n])
    inject_tx_complete(n)
    w32(TX[n] + 4, 0x80000002)
    w32(U[n] + 0x14, r32(U[n] + 0x14) | TC | TDRE)
    action(12, n, expect=ERROR)
    action(5, n)
    action(1, n, TXBUF[n])
    inject_tx_complete(n)
    fire(13)
    deliver_tc(n)
    event(n, "tx_done", 2)
    event(n, "tx_error", 0)
    print("Lost DMA/UART IRQ, timeout completion, error priority and subsequent TX OK")


def close():
    for n in range(len(INST)):
        action(3, n)
        action(4, n)
        assert_released(IRQ[n])
        check(r8(RXMUX[n]), 0, "RX DMAMUX off")
        for addr, old in zip(pad_registers(n), (0x2000, 0x10000, 1)):
            check(r32(addr), old, "pad restored")
        if n == 0:
            check(irq_enabled(4), 1, "retained shared RX")
            check(irq_enabled(5), 1, "retained shared TX")
        if n == 2:
            check(irq_enabled(12), 1, "UART2 retains shared RX IRQ")
            check(irq_enabled(13), 1, "UART2 retains shared TX IRQ")
    for irq in IRQS:
        assert_released(irq)


def interrupt_tx():
    action(0, 0, 0)
    action(10, 0, TXBUF[0])
    if r32(U[0] + 0x18) & (1 << 23):
        fire(141)
    check(r32(U[0] + 0x1C) & 255, 0xA1, "interrupt TX data")
    event(0, "tx_done", 1)
    deliver_tc(0)
    event(0, "tx_done", 2)
    event(0, "tx_count", 1)
    action(4, 0)
    for irq in IRQS:
        assert_released(irq)
    for n in range(len(INST)):
        event(n, "bad", 0)
    print("Pinmux, priorities and vectors restored; interrupt TX OK")


if __name__ == "__main__":
    init()
    transfers()
    errors()
    stable_snapshot()
    active_fault()
    lost_tx_interrupts()
    close()
    interrupt_tx()
    print(f"PASS: {checks} register/API comparisons, S32K396 M7_0 simulation")

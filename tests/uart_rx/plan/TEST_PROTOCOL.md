# 测试协议 v1

测试任务在 UART1 上逐项接收数据并返回校验结果。每次只允许一个在途用例。命令使用十进制整数和 ASCII 空格，以 LF 结束，板端按 CRLF 回应。原始数据可包含任意字节，不插入命令或调试日志。

```text
PC    → 板    HELLO
板    → PC    HELLO version=1
PC    → 板    TEST <id> <expected_bytes> <pattern_id> <nonzero_seed> <quiet_ms>
板    → PC    READY id=... size=... pattern=... seed=... quiet_ms=...
PC    → 板    <一个或多个原始二进制段>
板    → PC    RESULT id=... status=... expected=... received=... mismatch=... crc=... first_valid=... first=... want=... got=... elapsed_ms=...
```

1. 主机先生成全部数据，核对 HELLO 版本后发送 TEST。板端收到合法命令即初始化本次校验器和 CRC，无需停启 UART。参数无效时返回 `ERROR command`。
2. 主机核对 READY 的五个字段后才发送原始内容。每个段内最大空闲 300 μs，相邻两段至少间隔 2 ms。正式脚本每段一次写入并等待发送队列排空，短写时直接报告失败。收到 HELLO、READY 或 RESULT 后，下一次发送前均留 5 ms。
3. ISR 将新字节提交到 Ring 并给出信号量，任务调用 `UartTestProtocol_Feed` 更新校验和计时。一次 IDLE 可结束一个接收段，同一测试会话可跨多个段。IDLE 不结束测试。
4. 任务排空 Ring 后轮询 `UartTestProtocol_Poll`，在达到 `quiet_ms` 后回复 RESULT。测试任务无数据时最多等待 10 ms 再次检查。发送使用 RTD 同步发送，未使用 TX DMA。
5. 主机核对编号、长度、内容和 CRC 后再开始下一次握手。强制停止后先确认旧会话已结束。若模块已经停收，须先恢复接收并准备好应用会话，当前测试固件可通过复位重新开始。

## 字段和时限

| 字段 | 含义 |
|---|---|
| id、expected_bytes | 用例编号及期望字节数，允许 0～1 GiB |
| pattern_id | 0～8 依次为伪随机、全 00、全 FF、55/AA 交替、00～FF 递增、游走 1、游走 0、工控文本、每 256 字节切换模式的混合流 |
| nonzero_seed | 非零 32 位种子，各段共享一个连续序列 |
| quiet_ms | 允许 50～60000 ms，通常为 300 ms，含 800 ms 间隔的用例用 2000 ms |
| status | PASS 正常，SHORT 少收，EXTRA 多收，DATA 长度相同但内容错误 |
| received、mismatch | 交给校验器的总量及其中不匹配的字节数。缺尾可能同时出现 SHORT 和 mismatch=0 |
| crc | 已收字节的 CRC-32/IEEE，八位大写十六进制，对应 Python `zlib.crc32` |
| first_valid、first、want、got | 首错有效标志、从零开始的偏移、期望值和实收值 |
| elapsed_ms | 从任务接受测试命令到确定结果的耗时，包含结束等待 |

测试任务按实际消费数据的时刻更新计时。段内的 **300 μs** 与测试结束等待 **300 ms** 相差千倍，均不能替代硬件 IDLE 阈值。端到端时序测量方法见[测试计划](TEST_PLAN.md)。

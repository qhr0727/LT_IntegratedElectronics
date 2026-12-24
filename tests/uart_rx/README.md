# UART RX 验证入口

当前 [LabTest](../../APP/labs/lab_test.c) 验证 [UART1 单路收发](../uart_duplex/README.md)。接收驱动的主机回归可独立运行，无需连接板卡。

## 当前 BSP 回归

在工程根目录使用 Python 和 MSVC 执行以下命令。

```powershell
python -B tests/uart_rx/run_instance_tests.py
python -B tests/uart_rx/run_frontend_current_tests.py
```

[接收接口与时序](../../docs/UART_RX_REQUIREMENTS_AND_DESIGN.md)说明中断采集、任务消费和重新开启接收的条件。[发送实验](../../docs/UART_TX_DMA_DESIGN_OPTIONS.md)列出本版固件的输出和验收标准。

## 接收实验存档

以下内容对应基线 `d43ebff` 的接收校验程序。批量脚本依赖板端 HELLO 和 TEST 协议，两个旧的 `--self-test` 入口也依赖当时的校验源码。复现历史用例时应使用该基线的完整工程和配套固件。

- [测试计划](plan/TEST_PLAN.md)、[测试用例](plan/TEST_CASES.md)和[握手协议](plan/TEST_PROTOCOL.md)
- [当时的验收报告](results/2026-12-15_uart1_fresh/REPORT.md)和[原始记录](results/2026-12-15_uart1_fresh/raw/)
- [历次板测汇总](reports/UART_RX_VALIDATION_SUMMARY.md)和[历史批量脚本](tools/uart_rx_suite.py)

历史接收时序约定为段内额外空闲不超过 300 µs、段间空闲至少 2 ms，以 RX 引脚波形为准。历史报告不能作为本版 TX 的验证结果。

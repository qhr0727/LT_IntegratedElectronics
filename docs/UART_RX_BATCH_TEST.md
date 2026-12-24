# UART1 RX 批量自校验存档

测试计划、协议、工具、原始记录和报告已统一到 [tests/uart_rx](../tests/uart_rx/README.md)。记录对应接收校验基线 `d43ebff`。

- [测试环境与时序规范](../tests/uart_rx/plan/TEST_PLAN.md)
- [用例、分段与判定](../tests/uart_rx/plan/TEST_CASES.md)
- [HELLO、TEST、READY 和 RESULT 协议](../tests/uart_rx/plan/TEST_PROTOCOL.md)
- [历次板测汇总](../tests/uart_rx/reports/UART_RX_VALIDATION_SUMMARY.md)
- [历史离线验证](../tests/uart_rx/reports/2026-12-14_HOST.md)

当前固件只注册 UART1 TX，复位后主动发送五段数据。验收方法见 [UART1 发送实验](UART_TX_DMA_DESIGN_OPTIONS.md) 第 8 节。

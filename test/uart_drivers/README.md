# UART Drivers 主机回归

在仓库根目录执行。Windows 可使用 Visual Studio 的 x64 开发者命令提示符，需安装支持 C11 原子操作的 MSVC、CMake 3.20 以上版本和 Ninja。

```text
cmake -S test/uart_drivers -B tmp/uart_refactor/host/current -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build tmp/uart_refactor/host/current
ctest --test-dir tmp/uart_refactor/host/current --output-on-failure
```

CMake 分别编译 Board A、Board B 与七位串口测试配置，CTest 执行 50 个用例。每个场景独立启动进程，调用公开接口注册资源。复查单项时，可在最后一条命令后追加 `-R board_a.rx_idle -V`。

| 场景 | 检查内容 |
| --- | --- |
| `rx_stream` | 保留解析中的数据，满环精确计数，2000 轮变长突发，DMA 与软件环分别回绕 |
| `rx_stop`、`rx_error` | 立即阻断新请求和中断，DMA 未停稳时延后回收，重启后不交付旧数据 |
| `rx_rollback`、`rx_probe_error` | DMA 启动后使能中断失败，尾部补查遇到 DMA 故障，确认停稳后恢复 |
| `rx_idle`、`rx_active` | 启动时已出现空闲标志，同位置半程中断后第 129 字节迟到，连续多个忙快照时不会提前读入第 128 字节的旧值 |
| `rx_irq` | 任务身份校验，逐字节接收，停收与恢复，七位发送范围检查 |
| `tx_queue`、`tx_busy`、`tx_not_ready` | 提交时复制，队满拒绝，短时拒绝或回插失败后保持顺序，永久错误不重试，启动返回前到达的回调 |
| `tx_finish`、`tx_abort`、`tx_release`、`tx_duplicate` | 漏中断同步复核与复核时收到完成通知，中止重试，归还块失败后重试，首个终止通知生效 |
| `tx_pool`、`tx_queue_control`、`tx_queue_storage` | 两路静态资源部分重叠，队列控制块或存储复用，拒绝后已注册资源仍可用 |

编译使用实际 UART 驱动、字节环和 HAL 头文件。测试替身在单线程中模拟队列、信号量与外设事件。中断顺序和 DMA 剩余量由测试注入，调度器抢占、实板中断时序及缓存一致性需在目标环境验证。

# SPI HAL 层封装修改方案

> 本文档基于对 RT-Thread 当前版本 SPI core 与 ACM32 BSP 驱动的源码对照整理，明确新 SPI HAL 的分层边界、头文件依赖与接口语义。当前状态：只做了源码对照，没有改代码。

## 1. RT-Thread 参考实现

### 1.1 核心调用关系

```text
应用调用 rt_spi_*()
    ↓
SPI core 管配置切换、总线锁和消息流程
    ↓
bus->ops->configure() / bus->ops->xfer()
    ↓
BSP 驱动操作芯片外设和 GPIO 片选
```

### 1.2 源码对照

| 源码位置 | 实现要点 |
| --- | --- |
| `components/drivers/spi/dev_spi_core.c:30-90` | 注册总线，core 保存 BSP 提供的 `rt_spi_ops`。 |
| `dev_spi_core.c:92-128` | 将 SPI device 挂到物理 bus，并把片选信息放在设备用户数据中。 |
| `dev_spi_core.c:293-365` 的 `rt_spi_send_then_send()` | 只拿一次锁、必要时配置控制器，再连续调用两次 `ops->xfer()`。第一段设置 `cs_take=1`，第二段设置 `cs_release=1`，因此片选在两段之间保持有效。 |
| `dev_spi_core.c:368-440` 的 `rt_spi_send_then_recv()` | 同样用两个消息段实现命令发送后读回数据。 |
| `dev_spi_core.c:443-499` 的单次 `rt_spi_transfer()` | 构造一段消息，设置 `cs_take=1` 和 `cs_release=1`，然后把底层返回的实际传输长度交给调用者。 |
| `dev_spi_core.c:544-598` 的 `rt_spi_transfer_message()` | 在一次总线锁内遍历消息链，对每段调用 `ops->xfer()`。 |
| `bsp/acm32/acm32f0x0-nucleo/drivers/drv_spi.c:246-358` 的 `spixfer()` | BSP 的传输函数：按消息标志拉片选，调用芯片的传输函数，最后释放片选并返回长度。 |
| `drv_spi.c:360-375`、`378-425` | 绑定 `configure` 和 `xfer` 回调；注册控制器。 |

### 1.3 关键边界：xfer

**最关键的一点是 xfer 边界。** RT-Thread core 不直接操作芯片寄存器。它负责事务编排，并把一段传输和 CS 边界交给 BSP。BSP 负责完成这段硬件传输。

## 2. 新 HAL 分层目标

```text
应用
    ↓
公开 hal_spi_* API
    ↓
hal_spi.c 做参数检查、锁、配置切换和消息编排
    ↓
BSP SPI port 函数
    ↓
芯片寄存器 / 芯片 SDK / GPIO
```

这样运行时仍然是抽象层调用平台驱动，但实现形式会按新 HAL 的目标改成 **HAL → BSP 的直接端口调用**。

### 2.1 头文件依赖约束

为保证 BSP 不依赖公开 HAL 头文件：

1. BSP 端口声明应由 BSP 提供；
2. HAL 实现包含该端口接口；
3. 公开的 [`landtower_hal_spi.h`](../HAL/landtower_hal_spi.h) 则不再声明 BSP 回调或 bus 注册对象。

## 3. 接口对应关系

| 新 HAL 接口 | 消息与片选语义 | RT-Thread 对照 |
| --- | --- | --- |
| `hal_spi_transfer()` | 生成一个 `cs_take` 和 `cs_release` 都为真的消息段。 | `rt_spi_transfer()` |
| `hal_spi_send_then_recv()` | 生成发送段和接收段，片选从第一段保持到第二段结束。 | `rt_spi_send_then_recv()` |
| `hal_spi_send_then_send()` | 也是两段消息，采用相同的 CS 生命周期。 | `rt_spi_send_then_send()` |
| `hal_spi_transfer_message()` | 拿锁一次，按链表逐段调用 BSP 传输接口。 | `rt_spi_transfer_message()` |
| `hal_spi_take_bus()` / `hal_spi_release_bus()` | 管理物理控制器互斥。 | `rt_spi_take_bus()` / `rt_spi_release_bus()` |
| `hal_spi_take()` / `hal_spi_release()` | 操作设备片选。 | `rt_spi_take()` / `rt_spi_release()` |

## 4. 实现注意事项

**不建议照抄这个 ACM32 示例的具体实现细节**：

- 它限制为 8 位帧；
- 传输超时处理也不统一，例如发送路径有 `timeout=0`。

适合参考的是 core 和 BSP 的**职责边界及消息语义**，传输错误、超时和清理行为应按新 HAL 的契约实现。

---

相关文档：[SPI、UART、Flash 与 CAN 接口对照](peripheral-interfaces.md)
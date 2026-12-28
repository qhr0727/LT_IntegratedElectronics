# SPI 设备接入

[公开接口](../include/spi.h) 中的 `channel` 标识设备。例子中两路设备共享 SPI4，驱动只创建一个互斥量、一个完成信号量和一对收发区。每个设备有自己的片选、参数和统计。APP、Device、Service 无需持有 HAL 句柄。

## 给同一控制器添加设备

1. 在 [板表](../../bsp/board/zfevb_sr5e1e3/board_spi_config.h) 增加一行，使用相同的 `instance`、SCK/MISO/MOSI、主机角色、IRQ 优先级和两路 DMA 编号。选择独立的 `cs_pin`，设置设备极性、模式、帧格式、填充字节和最高频率。板表的 `max_hz` 也是初始请求值。
2. 在 [逻辑通道定义](../../app/spi_channels.h) 为新行定义名称。例如第二行使用 `APP_SPI_SENSOR = 1U`。按名称调用一次 `Spi_InitHardware`，检查返回值。不要在 GPIO 驱动里再次绑定片选。建议在第一笔传输前初始化同一总线的所有设备，确保每路片选在上电和释放时都具有可靠的无效电平。
3. 在任务中调用收发接口。驱动先选中目标配置，再开始一个片选周期。多次调用 `Spi_Transfer` 会产生多个片选周期。一个命令有地址、数据等多段时用 `Spi_TransferSegments`。
4. 用 `Spi_DeinitHardware` 释放设备。仍有调用在等锁、传输或领取结果时返回 `SPI_BUSY`。释放最后一个设备才归还硬件。可在调度前或任务中重新初始化，恢复板表初值并清零该设备的统计。

以下板表行来自[主机测试](../../test/spi_drivers/model/board_spi_config.h)，PH8 仅演示配置。实板保留原 LAN8651 接线，没有启用这个虚拟设备。

```c
[1] = {
    .instance = 4U,
    .sck_pin = {6U, 5U}, .miso_pin = {6U, 6U}, .mosi_pin = {6U, 7U},
    .cs_pin = {7U, 8U}, .cs_active_high = true,
    .tx_dma_channel = BOARD_DMA_NONE, .rx_dma_channel = BOARD_DMA_NONE,
    .irq_priority = 4U, .max_hz = 5000000U,
    .role = BOARD_SPI_ROLE_MASTER, .mode = BOARD_SPI_MODE_3,
    .frame = { .data_bits = 8U, .bit_order = BOARD_SPI_LSB_FIRST },
    .dummy_data = 0xffU
},
```

## 从任务读寄存器

命令含义由设备定义。以下例子发送一个命令字节，丢弃该字节对应的输入，在同一个片选周期内继续输出填充值并读取两个字节。成功时 `count` 为 3。调用前已成功绑定 `channel`。

```c
#include "spi.h"

static Spi_Status ReadTwo(uint16_t channel, uint8_t command, uint8_t data[2])
{
    const Spi_Segment parts[] = {
        { .tx = &command, .rx = NULL, .length = 1U },
        { .tx = NULL, .rx = data, .length = 2U }
    };
    size_t count;
    return Spi_TransferSegments(channel, parts, 2U, pdMS_TO_TICKS(20U), &count);
}
```

同步传输的超时预算包含取锁和等待完成。0 表示只立即尝试，仍可能已经产生时钟。失败时 `transferred` 是已确认的总字节数，可能只有前缀。驱动不重发，是否能重试由设备协议决定。

## 调整通信参数

`Spi_GetConfig` 读取本设备的请求值。一次改多个参数时，在副本上修改后用 `Spi_Configure` 一次提交。只改一项可调用 `Spi_SetBaudrate`、`Spi_SetMode` 或 `Spi_SetFrame`。驱动只有在 HAL 接受后才保存新值。对同一设备需要跨多次调用保持配置的上层协议，应自行串行化这组调用。

```c
static Spi_Status SetClock(uint16_t channel, uint32_t limit, uint32_t *actual)
{
    Spi_Status status = Spi_SetBaudrate(channel, limit);
    if (status != SPI_OK) { return status; }
    return Spi_GetBaudrate(channel, actual);
}
```

`Spi_GetBaudrate` 在锁内加载此设备的配置，返回分频后的实际 SCK，不产生片选脉冲。设置或读取实际频率时总线被占用会返回 `SPI_BUSY`。`Spi_GetConfig`、`Spi_GetStats` 和 `Spi_GetState` 可以在传输期间读取。

## 异步与故障处理

- `Spi_TransferAsync` 立即尝试启动，成功后 TX 已复制。RX 存储一直保留到同一任务调用 `Spi_Wait` 或 `Spi_Abort`。即使已到达中断，仍然要收尾，任务不能带着请求退出。其他设备在这段时间访问同一控制器会收到 `SPI_BUSY`。
- `Spi_GetState` 可查询 `SPI_STATE_RESULT_READY`。这表示通知已到，成功与否由 `Spi_Wait` 报告。等待预算从调用 Wait 开始。零等待会复核并中止仍在途的请求，轮询状态请使用 GetState。
- `Spi_Abort` 放弃结果，不回写用户接收区，也不能撤回已发出的时钟。已报告的硬件超时和故障仍返回对应错误。`Spi_GetStats` 分设备记录成功、失败、超时、主动放弃和确认的字节数，主动放弃的结果不累计字节。
- `SPI_STATE_FAULT` 表示控制器未恢复，所有设备共享故障状态。下一笔传输先尝试复位，也可主动调用 `Spi_Reset`。若最后一路释放时资源已部分归还，只能重试 `Spi_DeinitHardware`。
- 所有接口禁止在 ISR 调用。驱动使用单核 FreeRTOS 的临界区、静态互斥量和二值信号量。无需为每个设备创建工作任务。

## 静态资源与验证

| 参数 | 默认和约束 |
| --- | --- |
| `BOARD_SPI_BUS_COUNT` | 所选板表可设置物理控制器数量，未指定时按设备数预留。当前实板为 1 |
| `SPI_TRANSFER_CAPACITY` | 每个控制器的驱动收发区各 544 字节。总段长还受 HAL 的单笔上限约束 |
| `SR5E1_SPI_CAPACITY` | SPI4 DMA 收发区各 544 字节，需是 32 的倍数且不超过 DMA 计数范围。变更时统一所有编译单元并核对 RAM |
| `SR5E1_SPI_MAX_DEVICES` | 默认 8 路，含首个设备。PG8 保留给低有效片选，普通 GPIO 支持高或低有效 |
| `SR5E1_GPIO_HANDLE_COUNT` | 默认 16 个。每路扩展片选占用一个普通 GPIO 句柄，PG8 不占用 |

SR5E1 目前支持 SPI4 主机、PG5/6/7、8 位帧、四种模式和两种位序。通用驱动在模拟板表上验证了不同物理控制器并行使用。运行 `./test/run_sr5e1_models.ps1` 可执行 [驱动回归](../../test/spi_drivers/README.md) 和 [SPI4 寄存器与集成测试](../../test/sr5e1_spi_port/README.md)。实际接线、电平与最高可靠速率须用实板核对。

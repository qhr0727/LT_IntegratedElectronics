# SPI HAL、SR5E1 移植与 LAN8651 验证方案

## 文档状态

父仓已接入 SPI HAL、SR5E1 port、Board、通用 SPI Driver 和 LAN8651 验证 APP。单板只需在父仓执行 `make all BOARD=SR5E1E3`。固件入口见 [main.c](../src/main.c)。移除 `Lan8651SpiTest_Init()` 或 `devices_storage_init()` 对应行即可停用该项。当前板只使用 SPI4，存储使用独立的片内 Data Flash。最终构建及实板结果待确认。

`s_spiTestInit == pdPASS` 表示 SPI 绑定和测试任务创建成功。任务执行 TC6 初始化，连续三次读取 DEVID，拒绝全零、全一及不一致的结果。成功时 HOST 串口会输出 `[SPI] LAN8651 passed DEVID=0x...`。验证结束后任务退出，不启动完整网络栈。

**SPI 沿用 UART 的板表配置方式。** 每个逻辑通道分别填写 `tx_dma_channel` 和 `rx_dma_channel`。`BOARD_DMA_NONE` 表示该方向用中断，有效的非负通道号表示用 DMA。SR5E1E3 的 LAN8651 验证默认收发均用中断。修改板表并重新编译可切换到 DMA，APP 调用保持不变。

**SPI HAL 支持初始化后在总线空闲时调整 SCK 上限、时钟模式和帧格式。** Board 提供初始值，HAL 提供配置接口，当前验证 APP 使用板表初值。请求的频率上限与实际 SCK 分开查询。引脚、片选接线和 DMA 资源保持初始化时的绑定。

## 目标与边界

在父仓架构中建立与 OS 无关的 SPI HAL 公共合同，为 SR5E1 增加对应硬件实现，并通过 LAN8651 应用验证 SPI 配置、片选、全双工传输和超时清理。

### 实施边界

- 参考旧驱动中已经用到的 SPI 行为和 SR5E1 硬件映射。硬件逻辑按父仓分层重新实现，不直接搬运旧 HAL。
- HAL 不读取 Board 配置，不依赖 FreeRTOS。HAL 按 `hal_def.h` 的异步约定管理中断、完成事件和缓冲区。Drivers 负责任务同步和事务超时。
- Board 只提供静态资源和默认参数。Drivers 负责逻辑通道到物理 SPI 实例的映射，并转换 Board 参数到 HAL 参数。
- LAN8651 验证代码直接作为 `app/labs` 下的 APP，按父仓现有用法调用通用 SPI Driver。
- 第一轮硬件目标为 SR5E1E3 上的 LAN8651 网络端口。未映射或未测量的 SPI 实例不宣称可用。

## 当前硬件配置

LAN8651 当前使用 Mode 0、主机、8 位帧、MSB first、15 MHz 上限和 20 ms 事务超时。现有板级资料给出的 LAN8651 连接为 SPI4 的 PG5/SCK、PG6/MISO、PG7/MOSI、PG8/CS，PI1/RESET 和 PI0/IRQ。启动时由 `SR5E1_SpiBindClock(CLOCK_SPI4CLK)` 绑定 PCLK2。新配置使用父仓的物理实例编号约定，SPI4 写作实例 `4`，不沿用旧 HAL 的零基逻辑设备号。

## 目标分层与文件落点

```text
app/labs/lan8651_spi_test.*
              |
drivers/include/spi.h + drivers/spi/*
              |                    |
bsp/board/.../board_spi_config.h  bsp/hal/include/hal_spi.h
                                        |
                               bsp/hal/sr5e1/sr5e1_spi*.c
                                        |
                          bsp/hal/sr5e1/sr5e1_port.c
```

各层的源码位置如下。

| 层 | 实现位置 |
| --- | --- |
| HAL 公共合同 | `bsp/hal/include/hal_spi.h` |
| SR5E1 SPI 实现 | `bsp/hal/sr5e1/sr5e1_spi_config.c`、`sr5e1_spi_transfer.c`、`sr5e1_spi_irq.c` 和私有头文件，DMA 复用 `hal_dma.h` |
| SR5E1 共享 port | `bsp/hal/sr5e1/sr5e1_port.c`、`sr5e1_internal.h`，增加 SPI 时钟、外设使能及引脚复用支持 |
| Board 公共类型 | `bsp/board/include/board_spi.h` |
| SR5E1E3 板级表 | `bsp/board/zfevb_sr5e1e3/board_spi_config.h` |
| 通用 SPI Drivers | `drivers/include/spi.h`、`drivers/spi/spi.c`、`drivers/spi/spi_hw.c`、`drivers/spi/spi_callbacks.c` 和 `drivers/spi/spi_internal.h`，按 UART/CAN 分层 |
| APP 逻辑通道 | `app/spi_channels.h`，参照 `app/uart_channels.h` 定义应用使用的逻辑通道别名 |
| LAN8651 验证 APP | `app/labs/lan8651_spi_test.c` 及头文件，直接使用 SPI Driver，按现有 APP 入口接入 |
| 主机寄存器模型 | `test/sr5e1_spi_port/`，并纳入 `test/run_sr5e1_models.ps1` |
| 单板构建 | `SR5E1E3/Makefile`、`SR5E1E3/driver_code/platform.mk` 及源文件清单，接入父仓 SPI HAL/Driver 和 LAN8651 验证 APP |

LAN8651 验证代码留在 `app/labs`，不新增 `device/` 层。它通过逻辑 SPI 通道访问 `drivers/include/spi.h`，不操作物理 SPI 实例，也不包含 SR5E1 SDK 头文件。此处沿用父仓 CAN/UART 的做法，由 APP 调用通用 Drivers。

## 逻辑通道与物理实例的映射

**Board 定义对应关系，Drivers 查表并绑定句柄，HAL 按物理实例操作硬件。** 板表下标是 APP 使用的逻辑通道号，表项的 `.instance` 是传给 HAL 的物理实例号。芯片 port 再将物理实例对应到寄存器、时钟和中断。沿用父仓的 [架构准则](架构准则.md)，无需增加映射模块或在 HAL 中维护第二份板表。

SR5E1E3 构建通过 [platform.mk](../SR5E1E3/driver_code/platform.mk) 的 `PARENT_PORT_INCS` 选择 `bsp/board/zfevb_sr5e1e3/`。同一块板的三个例子如下。

| 外设 | APP 逻辑通道 | 所选 Board 的表项 | Drivers 执行绑定的位置 | HAL 收到的物理实例 |
| --- | --- | --- | --- | --- |
| UART，已有 | [`APP_UART_HOST = 1U`](../app/uart_channels.h) | [`board_uart_configs[1].instance = 3U`](../bsp/board/zfevb_sr5e1e3/board_uart_config.h) | [`Uart_InitHardware`](../drivers/uart/uart_hw.c) | `3U`，UART3 |
| CAN，已有 | [`CAN_INSTANCE_0`](../app/can_bench.c) | [`board_can_configs[0].instance = 1U`](../bsp/board/zfevb_sr5e1e3/board_can_config.h) | [`CanHw_Init`](../drivers/can/can_hw.c) | `1U`，FDCAN1 |
| SPI，已有 | `APP_SPI_LAN8651 = 0U` | `board_spi_configs[0].instance = 4U` | `drivers/spi/spi_hw.c` 的 `Spi_InitHardware` | `4U`，SPI4，片选 PG8 |

### SPI 初始化与后续访问

1. APP 调用 `Spi_InitHardware(APP_SPI_LAN8651)`。首版仅配置 LAN8651，`BOARD_SPI_COUNT` 为 1，合法下标只有 0。把物理编号 4 当作逻辑通道传入时应在查表前拒绝。
2. `spi_hw.c` 取 `board = &board_spi_configs[channel]`，逐项转换引脚、CS、速率和收发配置。能力查询和初始化都传 `board->instance`，即 `hal_spi_get_capabilities(4U, &caps)` 和 `hal_spi_init(4U, &config, &handle)`。这里的 4 是查表结果，通用驱动中不写死实例号。
3. Drivers 按逻辑下标保存绑定，将该绑定作为回调上下文。后续 `Spi_Transfer(APP_SPI_LAN8651, …)` 和配置操作均按逻辑通道取回同一 HAL 句柄。完成回调核对句柄和上下文后通知所属通道，无需通过物理编号反查 APP。

切换到另一块板时，在目标板表的相同下标填写该板实际使用的实例、引脚、片选和 DMA 资源。只要目标 port 已支持这些资源，APP 与通用 Drivers 均可沿用。SPI 逻辑通道 0、物理实例 4 和候选 DMA 通道 8/9 各自独立。

## Board 与 Drivers 的传输方式选择

### 板表按方向配置

`bsp/board/include/board_spi.h` 中的 `board_spi_config_t` 沿用 `board_uart_config_t` 的 `int16_t tx_dma_channel`、`int16_t rx_dma_channel` 和 `uint8_t irq_priority`。每个方向独立选择，两个字段都要显式填写。通道 0 有效，未指定字段时 C 的零初始化会误选 DMA 0。

下表给出 SR5E1E3 的 SPI4 配置示例。四种组合均列入实现和验收范围，通道号 9 和 8 是候选资源。

| `tx_dma_channel` | `rx_dma_channel` | 发送 | 接收 | 适用说明 |
| --- | --- | --- | --- | --- |
| `BOARD_DMA_NONE` | `BOARD_DMA_NONE` | 中断 | 中断 | 默认值，与本板 HOST UART 一致 |
| `9` | `8` | DMA | DMA | 两路 DMA 独占各自的 Stream |
| `9` | `BOARD_DMA_NONE` | DMA | 中断 | TX 每段最多 3 字节，RX 中断取完该段后再继续 |
| `BOARD_DMA_NONE` | `8` | 中断 | DMA | 先准备 RX DMA，再允许 TX 中断写数据 |

SPI 全双工每发一帧同时接收一帧。**搬运方式按方向选，片选、超时和完成结果按整笔事务管理。** 仅配置一个 DMA 通道时，另一方向仍由中断处理。两方向均未分配 DMA 时使用中断。无需额外的 `use_dma` 开关，APP 不传模式参数，也不按报文长度自动切换。

### LAN8651 板表与初始化

在 `bsp/board/zfevb_sr5e1e3/board_spi_config.h` 中定义静态表 `board_spi_configs[]`，表长给出 `BOARD_SPI_COUNT`。以下为第 0 项的硬件资源和默认参数。

| 板表项 | 建议值 |
| --- | --- |
| `instance` | `4U` |
| SCK / MISO / MOSI | PG5 / PG6 / PG7 |
| CS | PG8，低有效 |
| 模式、帧宽、位序 | 主机，Mode 0，8 bit，MSB first |
| SCK 上限、dummy 数据 | 15 MHz，`0x00` |
| `tx_dma_channel` / `rx_dma_channel` | `BOARD_DMA_NONE` / `BOARD_DMA_NONE` |
| `irq_priority` | 按本板 FreeRTOS 允许调用 FromISR 的优先级范围校验，SPI 及其 DMA 中断使用相同抢占优先级 |

沿用 `drivers/uart/uart_hw.c` 和 `drivers/can/can_hw.c` 的做法，仅 `drivers/spi/spi_hw.c` 包含 `board_spi_config.h`。调度器启动前由 `Spi_InitHardware(channel)` 完成绑定。

1. 检查逻辑通道、板表项、引脚、速率和 IRQ 优先级。拒绝除 `BOARD_DMA_NONE` 外的负值，以及 TX、RX 共用同一非负通道号。
2. 逐字段转换 Board 与 HAL 类型。按方向把 `BOARD_DMA_NONE` 映射成 `HAL_SPI_TRANSFER_INTERRUPT` 和 `HAL_SPI_DMA_NONE`，把非负通道号映射成 `HAL_SPI_TRANSFER_DMA` 和对应编号。独立填写 `tx_transfer`、`rx_transfer`。
3. 查询实例能力，校验收发组合和速率，创建静态互斥量与完成信号量，初始化 HAL 并注册回调。只有全部成功才发布绑定。失败时撤销本次已申请的资源。
4. 物理实例、引脚、CS 极性、主从角色、IRQ 优先级、TX/RX 搬运方式及 DMA 通道在初始化时绑定。调整这些资源需修改板表并重新编译。调整当前 SCK、时钟模式和帧格式可使用下节的 HAL 接口，不重新申请资源。

## SPI HAL 与 Driver 接口

`bsp/hal/include/hal_spi.h` 沿用 `hal_def.h` 的 `hal_status_t`、`hal_pin_t` 和不透明句柄惯例。公共头不依赖 Board、FreeRTOS 或芯片 SDK。首轮目标为主机、8 位全双工、Mode 0～3、MSB/LSB first 和低有效软件片选，LAN8651 使用上表参数。

| 接口 | 职责 |
| --- | --- |
| `hal_spi_get_capabilities`、`hal_spi_init` | 初始化前按物理实例查询支持的时钟模式、帧宽、位序和收发方式。初始化时校验具体组合、复制配置并返回 `hal_spi_t *` |
| `hal_spi_set_baudrate`、`hal_spi_get_baudrate` | 设置 SCK 上限，读取分频后的实际 SCK，单位均为 Hz |
| `hal_spi_set_mode`、`hal_spi_config_frame`、`hal_spi_get_config` | 设置 CPOL/CPHA、帧宽及位序，读取最近一次生效的完整配置 |
| `hal_spi_register_callback`、`hal_spi_unregister_callback`、`hal_spi_transfer_async` | 空闲时注册或注销回调。异步启动成功仅表示请求已受理，失败时不占用缓冲区、不派发回调 |
| `hal_spi_get_status`、`hal_spi_abort`、`hal_spi_reset`、`hal_spi_deinit` | 查询进度与错误，中止或复位后确认硬件停止访问缓冲区。占用期间禁止释放 |
| `Spi_Transfer` | Drivers 对 APP 提供同步接口，以逻辑通道、TX/RX、字节数和等待预算提交。返回 Driver 状态和已确认完成的字节数 |

### 初始化后的配置接口

接口声明放在 `bsp/hal/include/hal_spi.h`，SR5E1 实现放在 `bsp/hal/sr5e1/sr5e1_spi_config.c`。以下原型沿用 UART 的句柄、状态码和输出参数约定。

```c
hal_status_t hal_spi_set_baudrate(hal_spi_t *handle, uint32_t max_hz);
hal_status_t hal_spi_get_baudrate(const hal_spi_t *handle, uint32_t *actual_hz);
hal_status_t hal_spi_set_mode(hal_spi_t *handle, hal_spi_mode_t mode);
hal_status_t hal_spi_config_frame(hal_spi_t *handle, const hal_spi_frame_config_t *frame);
hal_status_t hal_spi_get_config(const hal_spi_t *handle, hal_spi_config_t *config);
```

| 配置项 | 语义与约束 |
| --- | --- |
| SCK 频率 | 沿用 `hal_uart_set_baudrate` / `hal_uart_get_baudrate` 的调用形式。SPI 接收非零的 SCK 上限 `max_hz`，选取不超过该上限且符合硬件及当前收发组合限制的最快分频。没有可用档位时返回 `HAL_STATUS_NOT_SUPPORTED` |
| 时钟模式 | `hal_spi_mode_t` 的 Mode 0、1、2、3 分别对应 `(CPOL, CPHA)` 的 `(0,0)`、`(0,1)`、`(1,0)`、`(1,1)`。一次更新两个位，主从角色和中断/DMA 选择保持不变 |
| 帧格式 | `hal_spi_frame_config_t` 包含 `data_bits` 和 `bit_order`。一次校验并更新帧宽和位序。SR5E1 首版仅承诺 8 位，支持 MSB first 和 LSB first。请求 16 位时明确返回 `HAL_STATUS_NOT_SUPPORTED`，保留原配置 |
| 配置回读 | `hal_spi_get_config` 复制当前完整配置，包括最近成功设置的 `max_hz`、`mode`、`frame` 及原资源绑定。`hal_spi_get_baudrate` 返回按有效内核时钟和当前分频计算的实际 Hz 值。所有查询失败时保留调用方的输出值 |

父仓 `hal_can_config_filter` 按 CAN ID 和掩码把报文路由到接收端点。SPI 主机用片选选择从机，传输内容没有通用的报文 ID 字段，因此不增加 `hal_spi_config_filter`。LAN8651 的 MAC 地址过滤由 LAN8651 APP 通过 TC6 配置。

### 配置生效与并发约束

1. Drivers 串行化同一控制器上的修改和传输，按逻辑通道核对板级限制。LAN8651 保持 Mode 0、8 位、MSB first，调速上限为 15 MHz。APP 不持有 HAL 句柄，当前验证 APP 沿用 `Spi_InitHardware` 和 `Spi_Transfer`，不新增直接操作硬件的入口。
2. 设置接口仅用于已初始化的空闲实例。TX/RX 仍在传输、CS 有效、DMA 未停稳、回调执行中或硬件 `BSY` 置位时立即返回 `HAL_STATUS_BUSY`，不打断当前事务。禁止在 ISR 或回调中修改配置。
3. 先校验参数与完整组合，再改硬件。空指针、无效句柄、零频率或非法枚举返回 `HAL_STATUS_INVALID_PARAM`。合法但硬件或当前传输方式无法支持的配置返回 `HAL_STATUS_NOT_SUPPORTED`。拒绝请求时原配置和寄存器不变。
4. 成功后从下一笔事务起使用新配置，保留回调和 DMA 绑定，不改写静态板表。`hal_spi_reset` 成功后恢复最近生效的配置。释放并重新初始化时使用本次初始化传入的参数。

### 传输与完成通知

SPI 的 TX 和 RX 由同一笔请求启动，HAL 统一管理指定方向的 DMA，使用 `hal_dma` 的单次模式。UART 接收前端为连续字节流管理循环 DMA，SPI 每笔有确定长度，无需循环接收任务。一次 `Spi_Transfer` 只产生一个 CS 周期。

- **同步等待**。Drivers 按物理控制器串行化访问，获取锁和等待完成共用一次预算。LAN8651 传入 `pdMS_TO_TICKS(20U)`。先准备等待状态再启动 HAL，允许中断先于启动函数返回。回调仅记录状态并通过 FromISR 通知等待任务。HAL 内部需要限时检查硬件时使用微秒时基。
- **收发长度**。`length` 必须大于零。TX 为空时发送 dummy，RX 为空时仍读走数据。完成字节数以已收妥的完整帧为准，禁止仅用 TX 装载量作为结果。
- **超时保护**。超时后先复核状态，仍在途则中止。中止未成功时保持缓冲区归属，直到成功中止、复位或确认终止。Drivers 使用静态 DMA 中转区时可隔离故障中的中转区并拒绝新请求，确保返回后 TC6 能安全复用自己的缓冲区。

## SR5E1 port 实现要点

### 时钟和引脚

- 将 SPI4 纳入 SR5E1 port 时钟门和时钟查询路径。通过启动平台传入或 port 查询取得实际 SPI 内核时钟，不能把旧工程中的 150 MHz 常量写死在 HAL。
- 初始化和调速共用分频计算。SR5E1 从 2、4、8、16、32、64、128、256 分频中选取满足上限的最小除数。用足够宽的整数比较 `clock_hz <= max_hz × divisor`，避免整数除法截断后误选超频档位。
- 例如模型设 SPI4 输入为 150 MHz，且当前收发组合允许该频率时，请求上限 15 MHz 选 16 分频。`hal_spi_get_config` 的 `max_hz` 为 15 000 000，`hal_spi_get_baudrate` 为 9 375 000。此例仅用于验证分频和回读语义。
- 在 `sr5e1_spi_config.c` 中复用初始化的参数校验。写寄存器前在短临界区内复核空闲状态，保持 CS 无效，按芯片要求停用 `SPE`，只更新相关的 `BR`、`CPOL/CPHA`、`LSBFIRST` 或 `DS/FRXTH` 位，再恢复使能。确认成功才更新配置副本。若写入失败且无法恢复旧配置，返回 `HAL_STATUS_ERROR` 并禁止继续收发，直至复位成功。
- 扩展 pinmux 白名单，首轮仅接受已核对的 SPI4 PG5/PG6/PG7 AF5 路由。CS 作为 GPIO 输出，由 Board 配置传入并按极性控制。
- 配置时先使 CS 处于无效电平，再使能 SPI 外设。MISO 的引脚模式、SPI AF 和 PG8 的 GPIO 模式须分别验证。
- SPI4 的寄存器实例、复位时钟域、IRQ/DMA 请求号和 SDK 差异只存在于 SR5E1 实现，不出现在公共 HAL 头文件。

### SPI4 的 DMA 资源和单板构建

下表依据 SDK 的 `dmamux.h` 和父仓 `sr5e1_dma.c`。板表只填写逻辑 DMA 通道号。

| 方向 | 父仓 DMA 通道 | 硬件 | DMAMUX1 请求源 | 中断向量 |
| --- | --- | --- | --- | --- |
| SPI4 RX | 8 | DMA2 Stream 0 | `DMAMUX1_SPI4_RX`，106 | `Vector120` |
| SPI4 TX | 9 | DMA2 Stream 1 | `DMAMUX1_SPI4_TX`，107 | `Vector124` |

[platform.mk](../SR5E1E3/driver_code/platform.mk) 固定接入父仓 SPI、DMA HAL 和通用 SPI Driver。SDK 的 TIM、ADC 等使用 DMA1，通道 0～7。父仓 HAL 使用 DMA2，通道 8～15。SDK 中的任意通道申请限定在 DMA1，释放 DMA1 时保留 DMAMUX1 时钟。使用外部 SDK 时需确认其按同一规则划分中断向量和通道。

SPI4 对应 `Vector110`。SDK 的 SPI 模块不参与构建。HAL 在初始化时按方向申请 DMA，第二路申请失败会回滚第一路，不能自动降为中断。两个方向若都使用 DMA，必须选不同通道。

### 一笔事务的时序与恢复

1. 校验长度、状态和 DMA 可达性。DMA 中转区按缓存行隔离并维护缓存一致性。父仓 DMA 的内存地址逐元素递增，空 TX 或空 RX 使用足够长的填充区或接收区，禁止用单字节地址代替整段。超出容量时在片选前拒绝。
2. 先准备 RX 中断或 RX DMA，再拉低 CS，最后打开 TX 中断或 TX DMA 请求。每个方向只由选定的路径访问数据寄存器。中断收发处理 RXNE、TXE 和 OVR/MODF 等错误。TX DMA 配 RX 中断时，每次最多发送 3 字节，必须收到该段所有回复且 TX DMA 已完成才会继续。同一事务各段之间保持片选，SCK 可有间隔。
3. 两个方向均完成且发送 FIFO 排空、接收数据已取走、`BSY` 清零后才释放 CS，整笔只报告一次成功。单路 DMA 完成只更新该方向进度。中断内禁止无限等待线路空闲。
4. 发生错误或超时时，禁止继续发起传输，关闭对应中断和 DMA 请求，停止已启动的 DMA，清理残留状态并撤销 CS。`HAL_DMA_EVENT_ERROR_PENDING` 仍表示 DMA 持有缓冲区，由任务调用中止接口完成停稳确认。旧请求的迟到通知不得唤醒下一笔。

## LAN8651 APP 验证设计

LAN8651 验证代码放在 `app/labs/lan8651_spi_test.c`。APP 通过 `drivers/include/spi.h` 的逻辑通道接口完成 SPI 操作，并通过现有 TC6 操作回调执行 LAN8651 初始化和器件 ID 读取。此验证代码只服务于 SPI 验收，不新增器件抽象层。

### APP 初始化与验证顺序

1. 由单板启动流程完成平台时钟和共享 SR5E1 port 初始化。
2. 调度前调用 `Spi_InitHardware(APP_SPI_LAN8651)` 并创建静态验证任务，初始化失败时记录原因并停止验证。
3. 调度启动后在任务中准备 OA TC6 port 的通知资源，再使能 LAN8651 的复位和 IRQ 接口。
4. 运行 LAN8651 的硬件复位及官方 TC6 初始化序列。
5. 读取并打印设备 ID，重复读取以确认连续 SPI 事务和 CS 周期正常。
6. 若连有 T1S 对端，再执行 link/PLCA 状态和帧收发验证。无对端时，设备 ID 与初始化成功仍可作为 SPI 的独立验收结果。

TC6 的 `spi_xfer` 对四种配置都调用同一个 `Spi_Transfer`。仅在返回成功且完成字节数等于 `len` 时报告成功。保留现有 `TC6_CB_OnSpiTransaction` 的失败清空 RX 和 `TC6_SpiBufferDone` 单次通知语义，SPI 中断不直接调用 TC6。

首阶段的 APP 验证不把网络链路建立当成 SPI 验收前置条件。LAN8651 初始化失败时应分开报告 SPI 初始化、SPI 事务、设备 ID、TC6 配置和网络链路状态。

首个 SPI 验证以复位和寄存器读写为主。需要 PI1 复位或 PI0 IRQ 时，在 `app/labs` 中按当前单板已有 GPIO/EXTI 接口接入，不把 LAN8651 控制逻辑放进 SPI HAL 或通用 SPI Driver。

## 单板入口与验收

| 阶段 | 实施与检查 | 通过条件 |
| --- | --- | --- |
| 1. Board 与接口 | 定义 `board_spi.h`、板表、`hal_spi.h` 和 `drivers/include/spi.h`。核对 SPI4 引脚、时钟和 DMA 映射 | Board 与 HAL 相互独立，均无 OS 依赖，APP 只使用逻辑通道 |
| 2. SR5E1 port | 在 `test/sr5e1_spi_port/` 建立寄存器模型，纳入 `test/run_sr5e1_models.ps1`。覆盖 Mode 0～3、分频、片选、FIFO、DMA 完成先后顺序和硬件错误 | 四种配置均可测试，缺少任一方向完成或 `BSY` 仍置位时不得提前报告成功。现有 UART、DMA、CAN 模型通过 |
| 3. Drivers | 测试板表四种映射、通道 0、非法负值、收发同号、资源冲突和第二路申请失败。模拟启动期间立即回调、中止失败和迟到中断 | 只申请配置了 DMA 的方向，无静默回退、资源泄漏、重复完成或提前复用缓冲区 |
| 4. 验证镜像 | 通过 `SR5E1E3/Makefile` 和 `driver_code/platform.mk` 接入父仓 SPI 与 `app/labs` 验证 APP，核对链接 map 和向量表 | SPI4 与每路 DMA Stream 的中断向量均由唯一入口处理 |
| 5. 实板 | 同一 LAN8651 APP 依次用表中四组板表值重新编译，逐组核对实际启用的中断、DMA 请求及传输计数，执行下列测试 | 按组合记录实测结果和支持速率。未通过的组合不得宣称支持 |

### 逻辑通道映射验收

- 用模拟 HAL 记录调用参数。逻辑通道 0 的能力查询和初始化都应收到物理实例 4，后续传输和调速使用初始化返回的句柄。传入越界通道、重复初始化或访问未初始化的通道时，不启动硬件事务。
- 在主机测试中仅替换板表，将第 0 项指向模拟 HAL 支持的另一物理实例并更换 CS。保持 APP 调用不变，核对新实例、CS 和完成回调的通道归属。

### 配置接口验收

- **频率与回读**。主机模型固定输入为 150 MHz，分别请求 15 MHz 和 5 MHz，期望实际 SCK 为 9.375 MHz 和 4.6875 MHz。检查配置副本保存各自的请求值。再测试零频率、低于最慢分频的上限和恰好命中分频的边界。
- **模式与帧格式**。在寄存器模型中切换 Mode 0～3 和两种位序，逐项检查寄存器、配置副本和下一笔事务。拒绝不支持的帧宽后仍能按原配置传输。LAN8651 实板只用其规定的模式与位序。
- **忙态与恢复**。分别在 CS 有效、单向 DMA 完成、`BSY` 未清和回调执行期间请求改速或改格式，期望 `HAL_STATUS_BUSY`。确认原事务正常结束，空闲后重试成功，回调和 DMA 资源保持原绑定。验证复位后回读结果和重新初始化后的初始值。

### 每组配置的实板检查

- 逻辑分析仪确认 Mode 0、MSB first、低有效 CS 和实际 SCK 不超过 15 MHz。用驱动集成测试在两次读取器件 ID 之间降低再恢复 SCK 上限，逐档比对 HAL 回读与实测波形。调速期间 CS 保持无效，一次 TC6 事务对应一个完整 CS 周期，末位传完再撤选。
- 完成 TC6 初始化并连续读取器件 ID，检查型号有效且读数一致。覆盖短寄存器访问和较长的 TC6 事务，检查无丢字节、重复完成和 RX 溢出。若有 T1S 对端，再测链路与帧收发。
- 通过测试注入屏蔽完成通知或模拟 DMA 错误，核对超时、中止、CS 释放和下一笔恢复。断开从机只用于验证异常数据识别，SPI 主机仍可能正常产生全部时钟。
- 记录 TX/RX 配置、实测 SCK、完成字节数、错误码和波形。两种混合配置分别验收，不能用双 DMA 成功代替。

## 待实板确认

- 对比 HAL 分频回读和实测 SCK，检查上电期间 PG8 保持高电平、PG6 与 PI0 没有输出冲突。
- 核对实际链接的中断向量及 DMA 可达 SRAM，检查四种搬运组合在目标 SCK 下的数据完整性，尤其关注混合模式的时钟间隔。
- 检查正常完成、超时中止、错误后复位路径的片选波形，确认没有迟到回调。

## 参考文件

- `docs/架构准则.md`
- `bsp/hal/include/hal_def.h`
- `bsp/hal/include/hal_uart.h`
- `bsp/hal/include/hal_can.h`
- `bsp/hal/sr5e1/sr5e1_uart_config.c`
- `bsp/hal/sr5e1/sr5e1_can.c`
- `bsp/hal/sr5e1/sr5e1_can_config.c`
- `drivers/can/can_hw.c`
- `bsp/hal/sr5e1/sr5e1_port.c`
- `bsp/hal/include/hal_dma.h`
- `bsp/hal/sr5e1/sr5e1_dma.c`
- `bsp/board/include/board_uart.h`
- `drivers/uart/uart_hw.c`
- `drivers/uart/rx/uart_rx_frontend.c`
- `drivers/uart/tx/uart_tx.c`
- `bsp/board/zfevb_sr5e1e3/board_uart_config.h`
- `test/sr5e1_uart_port/README.md`
- `test/run_sr5e1_models.ps1`
- `SR5E1E3/PORTING.md`
- `SR5E1E3/driver_code/platform.mk`
- `SR5E1E3/SDK/ZFEVB_SR5E1E3/Modules/Drivers/Comms/SPI/include/spi.h`
- `SR5E1E3/SDK/ZFEVB_SR5E1E3/Modules/Drivers/System/DMA/include/dmamux.h`
- `SR5E1E3/SDK/ZFEVB_SR5E1E3/Modules/Platform/MCU/include/sr5e1/irq_numbers.h`
- `SR5E1E3/device_code/lan8651/oa_tc6/oa_tc6_port.c`
- `SR5E1E3/device_code/lan8651/lan8651.c`

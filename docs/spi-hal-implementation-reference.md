# SPI HAL 与 BSP 实现参考溯源

> 本文档记录按 [SPI HAL 层封装修改方案](spi-hal-modification-plan.md) 完成的本次实现：每个函数和机制参考了哪份代码、位置在哪里、做了哪些有意调整。行号以当前工作区文件为准。
>
> 本次范围：实现 `HAL/landtower_hal_spi.c` 函数体，新建 SR5E1E3 BSP 端口层。**应用层与器件层未改动**（LAN8651、SPI FRAM 等仍走旧实现），未做编译验证。

## 1. 交付文件与分层

```text
应用 / 器件（本次未改动）
    ↓
公开 hal_spi_* API            HAL/landtower_hal_spi.h（既有声明，未改动）
    ↓
HAL 核心                      HAL/landtower_hal_spi.c（本次实现）
    ↓ 包含 BSP 提供的端口头
BSP 端口接口                  SOC/SR5E1E3_code/BSP/bsp_spi_port.h（本次新建）
BSP 端口实现                  SOC/SR5E1E3_code/BSP/bsp_spi_port.c（本次新建）
    ↓
StellarESDK / 寄存器 / GPIO   SDK/ZFEVB_SR5E1E3/Modules/...
```

| 文件 | 动作 | 说明 |
| --- | --- | --- |
| [HAL/landtower_hal_spi.c](../HAL/landtower_hal_spi.c) | 实现 | 17 个公开接口 + 内部锁/配置/消息编排 |
| [BSP/bsp_spi_port.h](../SOC/SR5E1E3_code/BSP/bsp_spi_port.h) | 新建 | BSP 端口声明，不依赖公开 HAL 头（方案 §2.1） |
| [BSP/bsp_spi_port.c](../SOC/SR5E1E3_code/BSP/bsp_spi_port.c) | 新建 | SR5E1E3 轮询后端 |
| [driver_code/platform.mk](../SOC/SR5E1E3_code/driver_code/platform.mk) | 修改 | 接入 BSP 源码与头文件搜索路径 |
| HAL/landtower_hal_spi.h | 未改动 | 公开声明保持原样 |
| driver_code/spi_config.c、device_code、protocol_code、user_code、src、test | 未改动 | 旧实现保留，见 §6 |

逻辑设备映射（由 [bsp_board_devices.h](../SOC/SR5E1E3_code/BSP/bsp_board_devices.h) 提供，SPI 信号资源由 [bsp_board_pinmux.h](../SOC/SR5E1E3_code/BSP/bsp_board_pinmux.h) 提供）：

| HAL 实例 | BSP 设备 | 控制器 | SCK / MISO / MOSI / CS | 用途 |
| --- | --- | --- | --- | --- |
| `HAL_SPI_INSTANCE_0` | 0 | SPI1（锁 0） | PE7 / PE6 / PE5 / PE8 | 存储（FRAM） |
| `HAL_SPI_INSTANCE_1` | 1 | SPI4（锁 1） | PG5 / PG6 / PG7 / PG8 | 网络（LAN8651） |

## 2. HAL 层实现溯源

### 2.1 公开接口对照

实现文件：[landtower_hal_spi.c](../HAL/landtower_hal_spi.c)。RT-Thread 参考为本地 `rt-thread` 仓 [dev_spi_core.c](../../rt-thread/components/drivers/spi/dev_spi_core.c)。

| 公开接口（实现行号） | 语义要点 | RT-Thread 参考位置 |
| --- | --- | --- |
| `hal_spi_open`（L336-L369） | 静态句柄、幂等打开；实例→BSP 设备/控制器映射经 `bsp_spi_port_device_info` | 设备挂载思路见 `dev_spi_core.c:92-128` `rt_spi_bus_attach_device_cspin`；本 HAL 改为静态数组，无注册表 |
| `hal_spi_init`（L371-L391） | 校验并复制配置，持锁应用硬件配置 | `dev_spi_core.c:249-291` `rt_spi_configure`（保存配置副本 + 锁内 configure） |
| `hal_spi_configure`（L393-L413） | 持锁立即重新编程，配置缓存强制失效 | 同上；RT-Thread 在总线被他人占用时延迟生效（`dev_spi_core.c:211-247`），本 HAL 持锁立即应用，语义更贴近头文件“成功后应用于后续传输” |
| `hal_spi_transfer`（L415-L441） | 单段消息 `cs_take=cs_release=true`，输出实际字节数 | `dev_spi_core.c:443-499` `rt_spi_transfer` |
| `hal_spi_send`（L443-L451） | 转调 transfer，recv_buf=NULL 丢弃接收 | `dev_spi_core.c` 无独立 send，语义同 transfer 只发；BSP 侧参考 ACM32 `drv_spi.c:311-328` |
| `hal_spi_recv`（L453-L461） | 转调 transfer，send_buf=NULL 发 0 填充产生时钟 | ACM32 `drv_spi.c:329-350`（其填充 0xFF，本实现填 0，见 §4） |
| `hal_spi_sendrecv8`（L463-L477） | 帧宽必须为 8，否则 STATE；单字节 transfer | `dev_spi_core.c:501-514` `rt_spi_sendrecv8` |
| `hal_spi_sendrecv16`（L479-L495） | 帧宽必须为 16；原生半字帧，不做字节交换 | `dev_spi_core.c:516-542` `rt_spi_sendrecv16`（其为 8 位帧 + MSB 字节交换，本实现不同，见 §4） |
| `hal_spi_send_then_recv`（L497-L532） | 两段消息，第一段 take、第二段 release，一次持锁 | `dev_spi_core.c:368-441` `rt_spi_send_then_recv` |
| `hal_spi_send_then_send`（L534-L569） | 同上，两段均为发送 | `dev_spi_core.c:293-366` `rt_spi_send_then_send` |
| `hal_spi_transfer_message`（L571-L586） | 预检链表后一次持锁逐段传输，输出失败段 | `dev_spi_core.c:544-598` `rt_spi_transfer_message`（返回失败节点指针的语义转为 `failed_message` 出参） |
| `hal_spi_take_bus`（L588-L608） | 持锁 + 立即切到本设备配置；可嵌套 | `dev_spi_core.c:600-633` `rt_spi_take_bus` |
| `hal_spi_release_bus`（L610-L621） | 校验当前任务持有后释放一层 | `dev_spi_core.c:635-643` `rt_spi_release_bus` |
| `hal_spi_take`（L623-L633） | 持锁前提下使能片选 | `dev_spi_core.c:645-663` `rt_spi_take`（其经空消息 xfer，本 HAL 直调 BSP set_cs） |
| `hal_spi_release`（L635-L645） | 持锁前提下释放片选 | `dev_spi_core.c:665-683` `rt_spi_release` |
| `hal_spi_deinit`（L647-L686） | 未占用才允许；同控制器无其他已初始化设备才关硬件 | RT-Thread 无对应（设备生命周期走通用设备 API）；硬件关闭序列参考 SDK `spi.c:1118-1143` `spi_stop` |
| `hal_spi_close`（L688-L699） | 已反初始化且未占用才关闭句柄 | 同上，句柄生命周期为本 HAL 自有设计 |

`hal_spi_message_append` 为头文件内联函数（landtower_hal_spi.h:328-343），无需实现。

### 2.2 内部机制对照

| 机制（实现行号） | 参考位置 | 说明 |
| --- | --- | --- |
| 控制器递归互斥量 `hal_spi_lock`/`hal_spi_unlock`（L123-L154） | `dev_spi_core.c:171-209` `spi_lock`/`spi_unlock`；FreeRTOS API 见 SDK [semphr.h](../SOC/SR5E1E3_code/SDK/ZFEVB_SR5E1E3/Modules/OS/FreeRTOS/include/semphr.h) L394（TakeRecursive）、L547（GiveRecursive）、L943（CreateRecursiveMutexStatic） | RT-Thread 互斥量天然递归；FreeRTOS 选用递归互斥量对齐该语义，`take_bus` 与内部传输可嵌套。静态创建依据 [FreeRTOSConfig.h](../SOC/SR5E1E3_code/driver_code/FreeRTOSConfig.h) L31、L48 |
| 启动阶段绕过锁（L129-L133、L148-L152） | 旧 [spi_config.c](../SOC/SR5E1E3_code/driver_code/spi_config.c#L238-L241) `bus_lock` 的 `taskSCHEDULER_NOT_STARTED` 分支 | 板级初始化在调度器启动前执行，此时不触碰互斥量，仅做配对计数 |
| ISR 上下文拒绝（L127 等） | FreeRTOS Cortex-M4F 移植 [portmacro.h](../SOC/SR5E1E3_code/SDK/ZFEVB_SR5E1E3/Modules/OS/FreeRTOS/portable/GCC/ARM_CM4F/portmacro.h#L172-L190) `xPortIsInsideInterrupt` | 替代旧 BSP 的 `__get_IPSR()`，HAL 不直接依赖 CMSIS |
| 持有者校验 `hal_spi_bus_held_by_current`（L167-L175） | `dev_spi_core.c:639` `rt_spi_release_bus` 的 owner 断言；FreeRTOS `xSemaphoreGetMutexHolder`（semphr.h:1146） | 用于 release_bus/take/release/deinit/close 的前置检查 |
| 配置缓存与切换 `hal_spi_apply_config`（L178-L194） | `dev_spi_core.c:308-323` 等处的 `bus->owner != device` 判断 + `ops->configure` | 每控制器记录 `applied_device`/`config_valid`，锁内按需重编程；传输出错后缓存失效 |
| 消息链执行 `hal_spi_run_messages`（L198-L261） | `dev_spi_core.c:580-591` 逐段 xfer 循环；片选边界参考 ACM32 [drv_spi.c](../../rt-thread/bsp/acm32/acm32f0x0-nucleo/drivers/drv_spi.c) L262-L265（cs_take）、L352-L355（cs_release） | 本 HAL 把 CS 操作从 BSP xfer 中拆出，由 HAL 按段标志直调 `bsp_spi_port_set_cs`；出错时强制释放片选（头文件契约） |
| 一次持锁的复合操作 `hal_spi_xfer_chain`（L265-L299） | `dev_spi_core.c:305-365`（send_then_send 只拿一次锁） | 预算覆盖等锁 + 全部消息段；等锁失败报告链表头为失败段 |
| 超时预算折算 `hal_spi_ticks_to_ms`（L91-L98） | [FreeRTOSConfig.h](../SOC/SR5E1E3_code/driver_code/FreeRTOSConfig.h) L37（1 kHz 节拍）；旧 `spi_config.c:243-245` 的 ms→tick 换算为反向参考 | tick→ms；`portMAX_DELAY` 映射 `UINT32_MAX`，BSP 轮询另有迭代保护 |
| 毫秒计时 | BSP `bsp_spi_port_time_ms`（bsp_spi_port.c:308-316），折算方式参考 [board.c](../SOC/SR5E1E3_code/driver_code/board.c#L64-L72) `hal_time_ms` | 低 32 位无符号差值处理回绕，同旧 `spi_config.c:140` |
| 链表预检（长度非 0 + Floyd 判环）`hal_spi_validate_chain`（L302-L334） | 头文件契约（landtower_hal_spi.h:309）；RT-Thread 无判环，属新增防护 | 成环报告链表头；长度为 0 报告该段 |
| 结果码映射 `hal_spi_map_result`（L45-L58） | BSP 端口枚举与 HAL 枚举一一对应（bsp_spi_port.h:41-50 ↔ landtower_hal_spi.h:36-45） | 显式 switch 映射，边界清晰 |

## 3. BSP 层实现溯源

### 3.1 端口接口设计

[bsp_spi_port.h](../SOC/SR5E1E3_code/BSP/bsp_spi_port.h) 由 BSP 提供、HAL 包含，满足方案 §2.1 的三条依赖约束：

- 不 include 公开 HAL 头，自带结果码/配置/设备信息类型；
- 函数粒度对应方案 §1.3 的 xfer 边界：`configure` / `transfer` / `set_cs` / `deinit` / `device_info` / `time_ms`；
- 职责划分参考 ACM32 BSP 的 `rt_spi_ops` 绑定（[drv_spi.c:360-376](../../rt-thread/bsp/acm32/acm32f0x0-nucleo/drivers/drv_spi.c)），但改为直接函数调用，无 ops 表、无总线注册对象。

### 3.2 各函数参考位置

实现文件：[bsp_spi_port.c](../SOC/SR5E1E3_code/BSP/bsp_spi_port.c)。SDK 根：[SDK/ZFEVB_SR5E1E3/Modules](../SOC/SR5E1E3_code/SDK/ZFEVB_SR5E1E3/Modules)。

| BSP 函数（行号） | 直接参考 | 说明 |
| --- | --- | --- |
| 引脚映射表 `wiring` | 旧 [spi_config.c:28-38](../SOC/SR5E1E3_code/driver_code/spi_config.c#L28-L38)；当前 [bsp_spi_port.c](../SOC/SR5E1E3_code/BSP/bsp_spi_port.c) | 设备表只保留实例、控制器锁和 CS，SCK/MISO/MOSI/AF 从 BSP pinmux 资源表按实例取得 |
| `bsp_spi_configure_pins`（L63-L76） | 旧 `spi_config.c:51-65` `configure_pins`；GPIO API 见 SDK [gpio.h](../SOC/SR5E1E3_code/SDK/ZFEVB_SR5E1E3/Modules/Drivers/System/GPIO/include/gpio.h)（`gpio_set_pin_mode` L668、`gpio_set_pin` L852、`gpio_clear_pin` L870） | 先写片选无效电平再切模式；复用 AF5、MISO 输入使能等细节不变。RT-Thread 侧对照 ACM32 `drv_spi.c:570-637` `HAL_SPI_MspInit` |
| `bsp_spi_port_configure`（L128-L188） | 旧 `spi_config.c:67-118` `bus_configure`（分频搜索 L90-L94、CR1/CR2 序列 L97-L115）；SDK [spi.c:947-1077](../SOC/SR5E1E3_code/SDK/ZFEVB_SR5E1E3/Modules/Drivers/Comms/SPI/src/spi.c) `spi_start`（CR1/CR2 组装 L1036-L1071、软件 NSS L1073-L1076） | 时钟查询用 SDK `spi_dev_get_clock`（[spi_dev.c:92-107](../SOC/SR5E1E3_code/SDK/ZFEVB_SR5E1E3/Modules/Drivers/Comms/SPI/src/sr5e1/spi_dev.c)）；上限宏 `CLOCK_SPICLK_MS_SPI1_4_MAX`/`..._SPI2_3_MAX` 见 [clock.h:377-378](../SOC/SR5E1E3_code/SDK/ZFEVB_SR5E1E3/Modules/Platform/Clock/include/sr5e1/clock.h)；`spi_init` 建立寄存器指针（SDK `spi.c:784-793`）；时钟使能 `spi_dev_clock_enable`（`spi_dev.c:116-127`） |
| `bsp_spi_port_transfer`（L190-L271） | 旧 `spi_config.c:159-218` `bus_transfer`（TXE/RXNE 轮询、8 位 DR 字节访问 L193/L204、16 位对齐检查 L172-L177、BSY 收尾 L208）；SDK `spi.c:308-389` 中断收发中的 DR 访问宽度（L323-L328、L350-L355） | 新增：逐帧更新 `*transferred`（部分传输计数，头文件契约）；`timeout_ms=0` 立即超时沿用旧语义 |
| `bsp_spi_wait_status`（L93-L115） | 旧 `spi_config.c:126-145` `wait_status` | OVR/MODF/FRE 错误检查、100 万次迭代保护、每 16 次查一次毫秒超时，全部保留 |
| `bsp_spi_stop_and_reset`（L79-L89） | 旧 `spi_config.c:147-157` `stop_and_reset`；复位 API `clock_reset_SPIx` 见 clock.h（如 SPI1 在 L3101-L3104） | 出错时先停 SPE 再复位外设，防止 HAL 释放片选后继续出时钟；复位后 `configured=false`，须重新 configure |
| `bsp_spi_port_set_cs`（L273-L288） | 旧 `spi_config.c:220-229` `device_set_cs`；NOP 延时 `spi_config.c:45-49` | 极性换算 `asserted == cs_active_high` 不变；RT-Thread 侧对照 ACM32 `drv_spi.c:262-265/352-355` |
| `bsp_spi_port_deinit`（L290-L306） | SDK `spi.c:1118-1143` `spi_stop`（停 SPE、关时钟）；`spi_dev_clock_disable`（`spi_dev.c:136-147`） | 停止 + 复位 + 关时钟；不排空 FIFO（复位即清），与 SDK `spi_lld_stop`（`spi.c:736-755`）的等待序列有意不同，见 §4 |
| `bsp_spi_port_device_info`（L117-L126） | 新增接口，无直接对照 | 替代旧 `hal_spi_platform_device` 端点枚举（旧 `spi_config.c:311-315`），向 HAL 暴露控制器编号 |
| `bsp_spi_port_time_ms`（L308-L316） | [board.c:64-72](../SOC/SR5E1E3_code/driver_code/board.c#L64-L72) `hal_time_ms` | 1 kHz 直接取 tick；其他节拍用 64 位折算。BSP 自包含，不再依赖 protocol 层 `hal_board.h` |

寄存器定义来源：[SR5E1_SPI.h](../SOC/SR5E1E3_code/SDK/ZFEVB_SR5E1E3/Modules/Platform/MCU/include/sr5e1/SR5E1_SPI.h)（`SPI_TypeDef` L22-L33、CR1 位段 L36-L81、CR2.DS/FRXTH L108-L117、SR 状态位 L125-L162）。SDK 驱动实例 `DRV_SPI1~4` 声明见 [spi_instances.h:51-54](../SOC/SR5E1E3_code/SDK/ZFEVB_SR5E1E3/Modules/Drivers/Comms/SPI/include/sr5e1/spi_instances.h)。

## 4. 有意差异与关键决策

方案 §4 要求不照抄 ACM32 细节。本次实现的决策点：

1. **轮询而非 SDK 中断/DMA 收发。** SDK `spi_exchange`（spi.c:1079-1089）走中断 + OSAL 超时，且恒返回 `n_frames`，无法表达部分传输与精确超时。BSP 只复用 SDK 的初始化/时钟/复位服务，传输路径直接轮询寄存器，沿用旧 `spi_config.c` 已验证的序列。
2. **8 位帧按字节访问 DR。** `*(volatile uint8_t *)&spi->DR`，避免 32 位写把两帧打包进 FIFO（SDK 中断处理同款写法，spi.c:324/351）。16 位帧按半字访问，要求偶数长度 + 两字节对齐。
3. **填充值为 0。** 空发送指针发 0（旧后端行为）；ACM32 示例填 0xFF（drv_spi.c:331），SDK DMA 路径填 0xFFFFFFFF（spi.c:569）。电器语义等价，保持与本板旧实现一致。
4. **sendrecv16 不做字节交换。** RT-Thread 的 16 位收发是 8 位帧 + MSB 交换（dev_spi_core.c:523-539）；本实现配置原生 16 位帧，位序由 CR1.LSBFIRST 硬件处理，`hal_spi_sendrecv16` 直接传 `uint16_t`。
5. **递归互斥量 + 启动绕过。** 对齐 RT-Thread 递归锁语义；调度器启动前单线程直通（旧后端同款处理）。`take_bus` 嵌套、`take_bus` 内再调 transfer 均安全。
6. **超时语义。** `timeout_ticks=0`：等锁失败报 `BUSY`，拿到锁但预算为 0 报 `TIMEOUT`（不触碰硬件）；`portMAX_DELAY` 映射为最大 ms 预算，BSP 迭代保护计数兜底，不会真死等。预算覆盖等锁 + 配置 + 全部消息段。
7. **错误清理。** BSP 传输失败先停控制器再返回（片选仍有效），HAL 随后强制释放片选并使配置缓存失效；下次操作自动重新 configure。对应头文件“出错时 HAL 尝试释放片选”“不会回滚已传输数据”。
8. **CS 由 HAL 编排。** ACM32 把 CS 操作放在 BSP xfer 内；本实现 BSP `transfer` 不碰 CS，HAL 按每段 `cs_take`/`cs_release` 直调 `set_cs`，边界更清晰，也支持 `take_bus`+`take`/`release` 的手动片选流程。
9. **deinit 的共享控制器保护。** 同控制器还有其他已初始化设备时只清本设备状态，不动硬件；RT-Thread 无此场景对照，属本 HAL 生命周期契约的防护。

## 5. 构建接线

[platform.mk](../SOC/SR5E1E3_code/driver_code/platform.mk) 改动两处：

- `PLATFORM_SRCS` 追加 `BSP/bsp_spi_port.c`（本地路径优先于根 Makefile 的 `vpath BSP/%.c`）；
- `C_INCS` 追加 `BSP`，使 `HAL/landtower_hal_spi.c` 能包含 `bsp_spi_port.h`。HAL 目标沿用全局 `C_INCS`，不受 protocol/device 层的私有路径限制影响。

根 [Makefile](../SOC/SR5E1E3_code/Makefile) 已有 `HAL_SRCS := HAL/landtower_hal_spi.c`，无需改动。换平台时由新平台的 `platform.mk` 提供同名 `bsp_spi_port.h` 与实现即可。

## 6. 本次未改动的部分

按任务要求，以下保持旧实现，**当前树处于迁移中间态，整体链接不会通过，属预期**：

- [device_code/lan8651/lan8651.c](../SOC/SR5E1E3_code/device_code/lan8651/lan8651.c#L22-L56)、[device_code/fram/spi_fram.c](../SOC/SR5E1E3_code/device_code/fram/spi_fram.c#L34-L141)：仍调用旧签名（`hal_spi_device_t`、`hal_spi_platform_device`、带 `timeout_ms` 的 `hal_spi_configure` 等）。
- [driver_code/spi_config.c](../SOC/SR5E1E3_code/driver_code/spi_config.c)：旧总线注册后端原样保留，仍在 `PLATFORM_SRCS` 中；其引用的 `hal_spi_bus_register`/`hal_spi_ops_t` 等旧核心符号已随旧头文件移除，待应用层迁移后整体删除。
- [driver_code/board.c:19](../SOC/SR5E1E3_code/driver_code/board.c#L19) 的 `hal_spi_platform_init()` 调用、[test/hal_spi_test.c](../test/hal_spi_test.c)：未改动。
- [PORTING.md](../SOC/SR5E1E3_code/PORTING.md) 第 5 条与 [peripheral-interfaces.md](peripheral-interfaces.md) 的 SPI 章节仍描述旧 ops 表接口，后续迁移时同步更新。

## 7. 后续迁移建议（不在本次范围）

1. 器件层改用新 API：`hal_spi_open(HAL_SPI_INSTANCE_x)` → `hal_spi_init`（配置沿用 `FRAM_SPI_MAX_HZ` 7.5 MHz / `LAN8651_SPI_MAX_HZ` 15 MHz，超时 20 ms 改 `pdMS_TO_TICKS(20)`）→ 收发接口签名按新头文件调整。
2. 迁移完成后删除 `driver_code/spi_config.c` 及 `hal_board.h` 中的旧端点声明，`board.c` 去掉 `hal_spi_platform_init()` 调用（新 HAL 互斥量在首次 open 时自创建，无需板级注册）。
3. 按 PORTING.md“构建检查”一节验证各构建组合，再按“实板验收”用逻辑分析仪核对 SCK 频率（SPI1 4.6875 MHz / SPI4 9.375 MHz）、片选时序与超时后的片选释放。
4. 参照旧测试覆盖点重写 `test/hal_spi_test.c`：超时、失败清理、消息链判环、16 位对齐、共享控制器锁。

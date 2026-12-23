# SPI、UART、Flash 与 CAN 接口对照

这四类外设最重要的区别是一次调用处理什么。SPI 处理**带片选时序的总线事务**，UART 处理**一段字节流**，Flash 处理**指定范围的读、编程与擦除**，CAN 处理**一帧报文**。因此可以共用设备句柄、状态码和超时规则，收发接口应保留各自的参数和返回语义。

工程部分以本地工作区为准。主仓基线为 `a5b2e6b`，SR5E1E3 单板仓基线为 `0478a2b`，包含单板仓尚未提交的共享 SPI HAL 适配。单板使用 [FreeRTOS](../SOC/SR5E1E3_code/driver_code/platform.mk#L33)。RT-Thread v5.2.1、Zephyr v4.2.0、CMSIS-Driver（CMSIS 6.1.0）及 SFUD 用作设计参照。下文列出常用接口，具体功能受编译选项和硬件驱动支持限制。

## 工程里从哪里调用

| 场景 | 上层入口 | 平台实现和实际用法 |
| --- | --- | --- |
| SPI 访问芯片 | [共享 SPI HAL](../HAL/landtower_hal_spi.h) | BSP pinmux 先描述 SPI1～SPI4 物理资源，BSP device map 再把 FRAM/LAN8651 绑定到实例和 CS |
| UART 收发字节 | [uart_protocol.h](../SOC/SR5E1E3_code/protocol_code/uart_protocol.h) | [uart_config.c](../SOC/SR5E1E3_code/driver_code/uart_config.c#L155) 直接实现。目前只映射 UART3 控制台 |
| 片内 Data Flash 原始操作 | [flash_storage.h](../SOC/SR5E1E3_code/protocol_code/flash_storage.h) | [flash_config.c](../SOC/SR5E1E3_code/driver_code/flash_config.c#L101) 负责边界检查、编程和校验 |
| 按地址覆盖存储内容 | [devices.h](../SOC/SR5E1E3_code/device_code/devices.h) | [devices.c](../SOC/SR5E1E3_code/device_code/devices.c#L78) 根据构建开关选择 FRAM 或片内 Flash 后端 |
| CAN 收发帧 | [can_protocol.h](../SOC/SR5E1E3_code/protocol_code/can_protocol.h) | [hal_can()](../SOC/SR5E1E3_code/driver_code/board.c#L25) 返回 CAN1 操作表，[can_protocol.c](../SOC/SR5E1E3_code/protocol_code/can_protocol.c) 分发到 [can_config.c](../SOC/SR5E1E3_code/driver_code/can_config.c#L155) |

只有 SPI 的公共实现已进入主仓 `HAL/`。其他接口随单板仓维护。单板目录由 [submodule.json](../submodule.json) 指定，下载对应单板后可打开这些相对链接。

## RT-Thread 的两层接口

[通用设备 API](https://github.com/RT-Thread/rt-thread/blob/v5.2.1/include/rtthread.h#L673-L703) 管理设备生命周期和通用 I/O。[设备操作表](https://github.com/RT-Thread/rt-thread/blob/v5.2.1/include/rtdef.h#L1341) 和各类驱动操作表负责对接硬件。

| 谁调用 | 常用入口 | 作用 |
| --- | --- | --- |
| 驱动或框架 | `rt_device_register`、`rt_device_unregister` | 按名称注册、注销设备。串口、CAN 等还有各自的注册函数 |
| 应用 | `rt_device_find`、`rt_device_init`、`rt_device_open`、`rt_device_close` | 找到设备、初始化、按模式打开、关闭。首次打开通常会触发初始化 |
| 应用 | `rt_device_control`、`rt_device_read`、`rt_device_write` | 配置及读写。串口传字节数组，CAN 传帧结构体 |
| 应用注册，驱动通知 | `rt_device_set_rx_indicate`、`rt_device_set_tx_complete` | 通知可读或发送完成，是否触发取决于具体驱动与工作模式 |

SPI 通常直接调用专用的 `rt_spi_*` 组合事务。Flash 分区常用 FAL。移植时，应分别看应用调用的函数、平台实现的函数指针、异步通知的执行上下文。

## 1. SPI 的总线、设备和事务

一条总线可以挂多个片选设备。频率、Mode 0～3、位序、数据位宽和片选极性跟随设备。总线锁保护配置切换及本次传输，片选决定芯片怎样区分命令。

| 能力 | [RT-Thread SPI](https://github.com/RT-Thread/rt-thread/blob/v5.2.1/components/drivers/include/drivers/dev_spi.h#L327-L549) | 本工程 |
| --- | --- | --- |
| 注册控制器、挂载设备 | `rt_spi_bus_register`、`rt_spi_bus_attach_device`、`rt_spi_bus_attach_device_cspin` | `hal_spi_bus_register`、`hal_spi_device_attach` |
| 取得设备、配置参数 | `rt_device_find`、`rt_spi_configure` | `hal_spi_platform_device`、`hal_spi_configure` |
| 只发、只收、全双工 | `rt_spi_send`、`rt_spi_recv`、`rt_spi_transfer` | `hal_spi_send`、`hal_spi_recv`、`hal_spi_transfer` |
| 发命令后读、发头后写 | `rt_spi_send_then_recv`、`rt_spi_send_then_send` | `hal_spi_send_then_recv`、`hal_spi_send_then_send` |
| 自定义多段传输 | `rt_spi_transfer_message` | `hal_spi_transfer_message`，每段指定 `cs_take` 和 `cs_release` |
| 单独占用总线或片选 | `rt_spi_take_bus`、`rt_spi_release_bus`、`rt_spi_take`、`rt_spi_release` | 由一次消息链管理，未公开跨调用持锁或保持片选的接口 |
| 板级移植 | [rt_spi_ops](https://github.com/RT-Thread/rt-thread/blob/v5.2.1/components/drivers/include/drivers/dev_spi.h#L190) 的 `configure`、`xfer` | [hal_spi_ops_t](../HAL/landtower_hal_spi.h#L95) 的 `configure`、`transfer`、`set_cs`、`lock`、`unlock`、`get_time_ms` |

**读写示例。** [FRAM 读数据](../SOC/SR5E1E3_code/device_code/fram/spi_fram.c#L74) 在同一次片选内先发命令和地址，再收数据。拆成独立的 `send` 和 `recv` 会在中途释放片选。写数据时，写使能 WREN 单独占一个片选周期，之后 WRITE 的命令头和数据共用下一个周期。[LAN8651](../SOC/SR5E1E3_code/device_code/lan8651/lan8651.c#L24) 直接使用全双工收发。

**移植差异。** 本工程同步操作成功返回 0，负数表示错误，超时预算覆盖等锁和全部消息段，`timeout_ms` 必须大于 0。长度按字节，16 位传输要求偶数长度和两字节对齐。SR5E1E3 仅实现主机模式。[RT-Thread 的实现](https://github.com/RT-Thread/rt-thread/blob/v5.2.1/components/drivers/spi/dev_spi_core.c#L358-L512) 中，`rt_spi_transfer` 返回传输长度，`rt_spi_transfer_message` 成功返回空指针，失败可返回出错的消息节点。适配层应转换返回值。

- [Zephyr SPI](https://github.com/zephyrproject-rtos/zephyr/blob/v4.2.0/include/zephyr/drivers/spi.h) 用 `spi_transceive` 配合 `spi_buf_set` 表示多缓冲区，另有 `spi_read`、`spi_write`、`spi_transceive_cb` 和 `spi_release`。
- [CMSIS-Driver SPI](https://github.com/ARM-software/CMSIS_6/blob/v6.1.0/CMSIS/Driver/Include/Driver_SPI.h#L234) 提供 `Send`、`Receive`、`Transfer`、`Control`、`GetDataCount` 和 `GetStatus`。异步操作需等完成事件后才能复用缓冲区。

## 2. UART 的字节流与事件

| 能力 | RT-Thread 串口 | 本工程 |
| --- | --- | --- |
| 初始化、配置 | `rt_device_find`、`rt_device_open`、`rt_device_control` 配合 `RT_DEVICE_CTRL_CONFIG` 和 `struct serial_configure` | `uart_protocol_init(port, baudrate)`。默认 460800，固定 8N1，重新初始化会清空接收环 |
| 接收 | `rt_device_read`、`rt_device_set_rx_indicate` | `uart_protocol_read(port, buf, len, timeout_ms)`。中断填充环形缓冲，任务读取实际字节数 |
| 发送 | `rt_device_write`、`rt_device_set_tx_complete` | `uart_protocol_write(port, buf, len, timeout_ms)`。轮询发送，全部发完返回 0，失败返回 -1 |
| 阻塞与超时 | V2 支持分别设置收发阻塞模式和 `RT_SERIAL_CTRL_SET_RX_TIMEOUT`、`RT_SERIAL_CTRL_SET_TX_TIMEOUT`，具体支持取决于模式 | 读超时为 0 立即返回，正值可返回部分数据。写超时为 0 使用默认轮询预算，正值按循环次数估算 |
| 平台接入 | `rt_hw_serial_register` 注册，`rt_hw_serial_isr` 上报中断事件 | 平台直接实现三个 `uart_protocol_*` 函数，未定义通用操作表 |

[串口 V1](https://github.com/RT-Thread/rt-thread/blob/v5.2.1/components/drivers/include/drivers/dev_serial.h#L274) 和 [串口 V2](https://github.com/RT-Thread/rt-thread/blob/v5.2.1/components/drivers/include/drivers/dev_serial_v2.h#L327) 的 `rt_uart_ops` 都有 `configure`、`control`、`putc`、`getc`。V1 有 `dma_transmit`，V2 改用 `transmit`。上层可按需配置波特率、数据位、停止位、校验、流控及缓冲区大小。

**接收示例。** [CLI](../SOC/SR5E1E3_code/user_code/cli.c#L553) 通过 [hal_console_read](../SOC/SR5E1E3_code/driver_code/board.c#L44) 非阻塞取字节，再组装命令行。一次读取可能只拿到半条命令，也可能拿到多条。当前接收环分配 256 字节，有效容量 255 字节，满时丢最旧字节。多个任务同时发送需自行串行化。

- [Zephyr UART](https://github.com/zephyrproject-rtos/zephyr/blob/v4.2.0/include/zephyr/drivers/uart.h) 区分轮询 `uart_poll_in`、`uart_poll_out`、中断 `uart_irq_rx_enable` 与 `uart_fifo_read`、异步 `uart_callback_set` 与 `uart_tx`、`uart_rx_enable`、`uart_rx_buf_rsp`。同一个串口的中断驱动模式和异步模式应择一使用。
- [CMSIS-Driver USART](https://github.com/ARM-software/CMSIS_6/blob/v6.1.0/CMSIS/Driver/Include/Driver_USART.h#L324) 通过 `Control` 设置异步串口模式及帧格式，用 `Send`、`Receive`、`GetTxCount`、`GetRxCount`、`GetStatus` 和事件回调管理收发。

## 3. Flash 的原始操作、分区与覆盖写

### 本工程的两种写入路径

| 需求 | 调用 | 调用者需要知道的约束 |
| --- | --- | --- |
| 初始化、查询布局 | `flash_storage_init`、`flash_storage_capacity`、`flash_storage_block_size`、`flash_storage_program_size` | Data Flash 共 64 KiB，分 4 个 16 KiB 擦除块，每次硬件编程 16 字节 |
| 原始读、写、擦 | `flash_storage_read`、`flash_storage_write`、`flash_storage_erase_block` | 读写传相对 Data Flash 起点的字节偏移，擦除传块号 0～3。写入前调用方须确保目标编程页已擦除 |
| 保护多步事务 | `flash_storage_acquire`、`flash_storage_release` | 同一任务成对使用。单次操作内部已有递归锁，禁止在中断中执行擦写 |
| 普通数据覆盖写 | `devices_storage_capacity`、`devices_storage_read`、`devices_storage_write` | 由构建选择存储介质。服务未启用或未就绪时容量为 0，读写返回 -1 |

例如更新一个已写过的配置字节，若使用 [Flash 后端](../SOC/SR5E1E3_code/device_code/flash/flash_backend.c#L66)，它会读出所在的 16 KiB 块、修改一个字节、擦除整块、写回整块。这样能保留同块的其他数据，但增加擦写次数，擦写途中掉电仍可能丢失数据。原始 `flash_storage_write` 会拼成 16 字节编程单位并校验，不会自动擦除。SPI FRAM 可直接写，无须擦块。

**默认构建。** [main.c](../SOC/SR5E1E3_code/src/main.c#L28) 会尝试初始化原始 Data Flash 服务。[devices.mk](../SOC/SR5E1E3_code/device_code/devices.mk#L2) 默认 `WITH_FLASH=0`、`WITH_FRAM=0`，此时统一存储后端关闭，原始 Flash 服务仍可独立使用。二者最多启用一个。[CLI 的 fram 命令](../SOC/SR5E1E3_code/user_code/cli.c#L325) 调用统一存储服务，实际介质可能是片内 Flash。[flash 命令](../SOC/SR5E1E3_code/user_code/cli.c#L389) 直接访问原始服务。

### 开源库各管哪一层

| 层次 | 接口 | 负责的事情 |
| --- | --- | --- |
| [RT-Thread FAL 设备层](https://github.com/RT-Thread/rt-thread/blob/v5.2.1/components/fal/inc/fal_def.h#L31-L53) | `struct fal_flash_dev` 的 `init`、`read`、`write`、`erase` | 对接片内或外部 Flash 驱动，描述容量、擦除块大小和最小编程粒度 |
| [RT-Thread FAL 分区层](https://github.com/RT-Thread/rt-thread/blob/v5.2.1/components/fal/inc/fal.h#L28-L116) | `fal_init`、`fal_flash_device_find`、`fal_partition_find`、`fal_get_partition_table`、`fal_partition_read`、`fal_partition_write`、`fal_partition_erase`、`fal_partition_erase_all` | 按名字找分区，使用分区内相对偏移访问，校验分区边界。读取、写入和擦除成功时返回操作大小 |
| [SFUD](https://github.com/armink/SFUD/blob/6b4bef82e6c603b783a17968f1b75da89cc5e2f8/sfud/inc/sfud.h#L44-L172) | `sfud_init`、`sfud_get_device`、`sfud_read`、`sfud_write`、`sfud_erase`、`sfud_erase_write`、`sfud_read_status` | 适配外部 SPI NOR Flash 的芯片识别、命令、分页编程及忙状态。移植时通过 `sfud_spi_port_init` 绑定 SPI 读写和锁 |
| [Zephyr Flash](https://github.com/zephyrproject-rtos/zephyr/blob/v4.2.0/include/zephyr/drivers/flash.h) 和 [Flash Map](https://github.com/zephyrproject-rtos/zephyr/blob/v4.2.0/include/zephyr/storage/flash_map.h) | `flash_read`、`flash_write`、`flash_erase`、`flash_get_write_block_size`、`flash_get_page_info_by_offs`，以及 `flash_area_open`、`flash_area_read`、`flash_area_write`、`flash_area_erase`、`flash_area_close` | 分开处理物理设备和分区访问 |
| [CMSIS-Driver Flash](https://github.com/ARM-software/CMSIS_6/blob/v6.1.0/CMSIS/Driver/Include/Driver_Flash.h#L191) | `ReadData`、`ProgramData`、`EraseSector`、`EraseChip`、`GetInfo`、`GetStatus` | 提供芯片级读、编程、擦除和状态查询 |

**选型建议。** 片内 Flash 需要分区时可以参考 FAL。将来接入外部 SPI NOR 时，可在 FAL 设备层下接 SFUD，再接现有 SPI HAL。当前 SPI FRAM 继续用 [fram_read / fram_write](../SOC/SR5E1E3_code/device_code/fram/spi_fram.h#L40)。SFUD 的 [sfud_erase_write](https://github.com/armink/SFUD/blob/6b4bef82e6c603b783a17968f1b75da89cc5e2f8/sfud/src/sfud.c#L825-L834) 顺序执行擦除和写入，没有备份同一擦除块的其他字节。

**单位换算。** FAL 的 `write_gran` 用位表示，本工程 `flash_storage_program_size()` 用字节表示。若描述本板 16 字节的硬件编程粒度，对应 128 位。FAL 擦除参数为偏移和长度，转到本板块号前要检查对齐和范围，避免误擦相邻分区。

## 4. CAN 的帧、过滤器和总线状态

[RT-Thread CAN](https://github.com/RT-Thread/rt-thread/blob/v5.2.1/components/drivers/include/drivers/dev_can.h#L335-L345) 的应用收发入口仍是通用设备 API。配置命令传给 `rt_device_control`。帧使用 [struct rt_can_msg](https://github.com/RT-Thread/rt-thread/blob/v5.2.1/components/drivers/include/drivers/dev_can.h#L438-L462)，包括 ID、标准或扩展帧标志、远程帧标志、长度和数据，启用 CAN FD 后增加 FD 和 BRS 等字段。

| 能力 | RT-Thread | 本工程 |
| --- | --- | --- |
| 打开、设置波特率和工作模式 | `rt_device_open`、`RT_CAN_CMD_SET_BAUD`、`RT_CAN_CMD_SET_MODE`、`RT_CAN_CMD_START` | `canp_init(hal_can(), bitrate)`。当前 CAN1 默认经典 CAN，1 Mbit/s |
| 发一帧、取一帧 | `rt_device_write(dev, 0, &msg, sizeof(msg))`、`rt_device_read(dev, 0, &msg, sizeof(msg))`，接收通知用 `rt_device_set_rx_indicate` | `canp_transmit(ops, &frame)`、`canp_receive(ops, &frame, timeout_ms)` |
| 接收过滤 | `RT_CAN_CMD_SET_FILTER` | `canp_add_filter(ops, id, mask, ide)`，追加后重启控制器 |
| CAN FD、数据段速率 | `RT_CAN_CMD_SET_CANFD`、`RT_CAN_CMD_SET_BAUD_FD`、`RT_CAN_CMD_SET_BITTIMING` | `canp_set_fd_mode(ops, enable, brs)`。当前按控制器设置 BRS，未公开独立的数据段速率接口 |
| 状态和异常通知 | `RT_CAN_CMD_GET_STATUS`、`RT_CAN_CMD_SET_STATUS_IND`、`RT_CAN_CMD_SET_BUS_HOOK` | 公共层尚未提供错误计数、Bus-Off 查询或恢复接口 |
| 驱动接入 | [rt_can_ops](https://github.com/RT-Thread/rt-thread/blob/v5.2.1/components/drivers/include/drivers/dev_can.h#L510-L539) 提供 `configure`、`control`、`sendmsg`、`recvmsg`，使用 `rt_hw_can_register`、`rt_hw_can_isr` 对接框架 | `canp_ops_t` 提供 `init`、`transmit`、`receive`、`add_filter`、`set_fd_mode` |

**收发语义。** RT-Thread 读写一帧所传的长度是整个消息结构体的大小。工程的 `canp_frame_t.dlc` 则表示有效载荷字节数。经典 CAN 最多 8 字节，FD 最多 64 字节，超过 8 字节时只支持规定的离散长度。当前 [发送路径](../SOC/SR5E1E3_code/SDK/ZFEVB_SR5E1E3/Modules/Drivers/Comms/CAN/src/can.c#L1190-L1200) 返回成功表示已向控制器提交请求，无法据此确认对端收到。[接收中断](../SOC/SR5E1E3_code/driver_code/can_config.c#L34) 将帧放入 16 帧队列，队满丢弃新帧。任务取帧时传 0 立即返回，超时和未初始化都可能返回 -1。

**当前单板有一处接收风险，需实板验证。** [初始化代码](../SOC/SR5E1E3_code/driver_code/can_config.c#L90-L102) 用两个零参数设置标准帧和扩展帧全通规则，未检查返回值。[SDK 过滤函数](../SOC/SR5E1E3_code/SDK/ZFEVB_SR5E1E3/Modules/Drivers/Comms/CAN/src/can.c#L1006-L1008) 对两个参数均为 0 的调用返回 `false`，[全局过滤配置](../SOC/SR5E1E3_code/SDK/ZFEVB_SR5E1E3/Modules/Drivers/Comms/CAN/src/can.c#L725-L729) 又拒绝未匹配帧。因此即使初始化返回 0，默认配置仍可能收不到帧。建议先检查两次返回值及生效的过滤器数量，再由同速率的另一节点分别发送标准帧和扩展帧，用 [can rx 1000](../SOC/SR5E1E3_code/user_code/cli.c#L300) 检查收帧。

- [Zephyr CAN](https://github.com/zephyrproject-rtos/zephyr/blob/v4.2.0/include/zephyr/drivers/can.h) 提供 `can_start`、`can_stop`、`can_set_mode`、`can_set_bitrate`、`can_set_bitrate_data`、`can_send`。接收可选 `can_add_rx_filter` 绑定回调或 `can_add_rx_filter_msgq` 绑定队列，另有 `can_remove_rx_filter`、`can_get_state` 和 `can_recover`。
- [CMSIS-Driver CAN](https://github.com/ARM-software/CMSIS_6/blob/v6.1.0/CMSIS/Driver/Include/Driver_CAN.h#L351) 提供 `SetBitrate`、`SetMode`、`ObjectConfigure`、`ObjectSetFilter`、`MessageSend`、`MessageRead` 和 `GetStatus`，适合按控制器的收发对象组织驱动。

## 5. RTOS 给驱动提供哪些服务

本板使用 [FreeRTOS 10.4.6](../SOC/SR5E1E3_code/SDK/ZFEVB_SR5E1E3/Modules/OS/FreeRTOS/include/task.h#L56)。下表把常用能力与 [RT-Thread 内核 API](https://github.com/RT-Thread/rt-thread/blob/v5.2.1/include/rtthread.h) 对照，供切换系统或抽取 OS 适配层时参考。

| 机制 | RT-Thread | FreeRTOS | 外设中的用途 |
| --- | --- | --- | --- |
| 线程与延时 | `rt_thread_create`、`rt_thread_startup`、`rt_thread_mdelay` | `xTaskCreate`、`vTaskDelay` | 把协议解析、慢速擦写放到任务中 |
| 时间与单位转换 | `rt_tick_get`、`rt_tick_from_millisecond` | `xTaskGetTickCount`、`pdMS_TO_TICKS` | 计算剩余等待时间 |
| 互斥 | `rt_mutex_create`、`rt_mutex_take`、`rt_mutex_release` | `xSemaphoreCreateMutexStatic`、`xSemaphoreTake`、`xSemaphoreGive` | 保护共享 SPI 总线。Flash 多步事务需要递归互斥 |
| 信号量 | `rt_sem_create`、`rt_sem_take`、`rt_sem_release` | `xSemaphoreCreateBinary`、`xSemaphoreTake`、`xSemaphoreGiveFromISR` | 中断通知任务处理已到数据或 DMA 完成事件 |
| 消息队列 | `rt_mq_create`、`rt_mq_send`、`rt_mq_recv` | `xQueueCreateStatic`、`xQueueSendFromISR`、`xQueueReceive` | 缓存完整 CAN 帧，任务按超时取出 |
| 事件与定时器 | `rt_event_send`、`rt_event_recv`、`rt_timer_create`、`rt_timer_start` | `xEventGroupSetBits`、`xEventGroupWaitBits`、`xTimerCreate`、`xTimerStart` | 多事件等待、周期性维护 |

这些函数按用途对应，调用条件和参数仍需转换。中断里只能使用允许在该上下文调用的非阻塞操作。仓内 [lwIP 的 sys_arch.c](../SOC/SR5E1E3_code/protocol_code/lwip/port/sys_arch.c) 已示范如何隔离任务、互斥量、信号量和队列。

## 6. 如果继续抽取主仓 HAL

以下是建议，尚未实现。优先复用现有调用方式，把参数和返回语义写进头文件。

| 模块 | 建议保留的核心操作 | 有需求再增加 |
| --- | --- | --- |
| SPI | 沿用现有总线、设备和消息接口 | 异步提交、取消、完成通知及缓冲区归还规则 |
| UART | `init`、`configure`、`read`、`write`，明确超时、部分收发和错误的区别 | `get_status`、接收通知、输出排空、DMA、流控 |
| Flash | `get_info`、`read`、`program`、`erase`，用设备内偏移和字节长度，约定擦除对齐 | 分区、覆盖写、掉电保护、磨损均衡按存储需求单独提供 |
| CAN | `init`、`transmit`、`receive`、`add_filter`、`get_state`，区分发送已提交和已完成 | 删除过滤器、错误统计、Bus-Off 恢复、独立 FD 数据段速率 |
| 系统适配 | 单调毫秒时钟、锁、带超时等待、可在中断中投递的队列 | 任务管理和定时器按跨系统复用范围引入 |

最先要约定的是 **0 超时的含义、长度单位、错误返回和缓冲区有效期**。现有 SPI 的 0 超时表示参数错误，UART 读取和 CAN 接收的 0 表示立即返回，UART 发送的 0 则使用默认轮询预算。若统一这些约定，应在旧接口处做兼容转换，并参照 [SPI 测试](../test/hal_spi_test.c) 覆盖超时、失败清理和边界条件。


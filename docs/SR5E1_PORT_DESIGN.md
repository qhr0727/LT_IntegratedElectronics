# SR5E1 PORT 移植设计与实施方案

> V4 完整版 · 设计基线 `38e45d6` · 目标板 ZFEVB-SR5E1E3 · Cortex-M7 Core1 单核
> 当前交付物为设计文档。下文列出的新 Board、PORT 源文件和测试均待实现，示例参数的依据与验证状态见第 3、4 节。

**实施目标**是在父仓内新增一套独立 Board 配置和 SR5E1 的 UART、DMA、CAN HAL 实现。保留原板表、公共接口和通用 Drivers。首次验证使用逻辑串口 1 对应 UART3，逻辑总线 0 对应 CAN1。后续才接入子仓和整机应用。

## 1. 交接说明

### 1.1 在新对话中开始工作

目标父仓为 `F:\work\code\test\LT_IntegratedElectronics`。正文中的项目路径相对该仓库根目录，文档链接相对 `docs/`。若工作区迁移，以包含本文件、`bsp/hal/include/` 和 `drivers/` 的父仓为准。先阅读[架构准则](架构准则.md)和第 2～4 节，再按第 10 节分步实施。第 12 节列出所有公共函数及其归属，可用来逐项检查遗漏。

可将下面这段作为下一次对话的任务说明。

> 请读取父仓 `docs/SR5E1_PORT_DESIGN.md` 和 `docs/架构准则.md`，根据实际工作区检查已完成项，按第 10 节实施父仓 SR5E1 PORT。新增独立 Board 和 UART、DMA、CAN 硬件适配，保持现有板表、公共接口和通用 Drivers 不变。旧 ST 工程仅供只读参考。暂不做 SPI、子仓适配、整机启动与目录重构。每个阶段说明实际改动、验证命令、结果及尚未验证的硬件条件。不要把空实现或仅通过链接当成已支持。

### 1.2 已确定的边界

| 类别 | 处理方式 |
|---|---|
| 新板 | 在 `bsp/board/zfevb_sr5e1e3/` 增加两份配置头。板名指具体开发板，Board 不按 MCU 型号写条件分支 |
| 原板 | `s32k396_empty/`、`board_a/`、`board_b/` 和 `bsp/board/include/` 全部保留。无须参数化原表，无须增加公共的未分配实例标识 |
| Drivers | 保留 `drivers/uart/`、`drivers/can/`、`drivers/include/`，包括 [uart_hw.c](../drivers/uart/uart_hw.c) 和 [can_hw.c](../drivers/can/can_hw.c) |
| HAL | 复用 `bsp/hal/include/` 的四个头文件。在现有 `bsp/hal/` 中增加 `sr5e1_` 前缀文件。保留 `bsp/hal/s32k3/s32k396/` |
| 其他父仓代码 | `app/`、`src/main.c`、`common/`、`data_struct/` 及现有构建工具保持原状。新增验证用例优先放在已有测试目录，隔离测试依赖 |
| 本次排除 | SPI、网络、存储、旧协议兼容层、子仓下载与适配、SDK 导入、启动和链接脚本、整机应用移植。不创建 `SOC/`，不移动或重命名现有目录 |

父仓已有 [Makefile](../Makefile)、[submodule.json](../submodule.json) 和 [boards.ps1](../tools/boards.ps1)。清单将子仓定位在根目录下的 `SR5E1E3/` 与 `S32K396/`。`make all BOARD=SR5E1E3` 会把构建转交给子仓。此次不引入 `PORT=legacy/framework` 开关，也不假定该命令已经能构建新 PORT。

## 2. 现有架构和复用路径

### 2.1 模块职责

```text
                APP / Service / Device
                    逻辑通道与业务数据
                            │
                UART Drivers / CAN Drivers
                   ┌────────┴────────┐
                读取只读表         调用公共 HAL
                   │                 │
             选择一个 Board      链接一个 PORT
                   │                 │
          资源、引脚和默认参数    SDK 基础定义、寄存器、IRQ
```

- APP 可按需调用 Service、Device 或 Drivers。APP 使用逻辑号，协议解析、设备地址和应用订阅留在上层。
- Drivers 是唯一同时依赖 Board 和 HAL 的层。它检查逻辑号、逐字段转换配置，管理任务、队列、互斥量、超时和统计。禁止将 Board 结构指针强转为 HAL 类型。
- Board 只包含标准 C 类型和本层配置定义，不提供初始化、查询函数或 SDK 对象。表下标是逻辑号，`instance` 是物理实例号。
- HAL 按调用方传入的实例与参数操作硬件，不读取 Board 表，不包含 FreeRTOS 头，不创建内核对象。SDK 调用也要检查是否间接引入 OSAL 等调度器依赖。
- [common](../common/) 提供编译器属性、断言和配置。[RingBuffer](../data_struct/ringbuffer/ring_buffer.h) 为纯头文件实现，依赖 `common/`，保持单核单写端、单读端模型。

### 2.2 下一位实现者的阅读顺序

| 先读 | 需要明确的行为 |
|---|---|
| [Board 类型](../bsp/board/include/board.h)、[UART 类型](../bsp/board/include/board_uart.h)、[CAN 类型](../bsp/board/include/board_can.h) | 引脚从 0 编号，未连接引脚和未分配 DMA 有各自约定 |
| [串口角色](../app/uart_channels.h)、[CAN 应用规则](../app/protocol/board_can.c) | HOST 固定在逻辑 1，CAN 固定在逻辑 0。APP 的过滤规则不进入 PORT |
| [UART 公共 API](../drivers/include/uart.h)、[UART Drivers](../drivers/uart/README.md)、[静态存储](../drivers/include/uart_storage.h) | 硬件绑定、RX/TX 独立注册、任务上下文、缓冲区归属 |
| [CAN 公共 API](../drivers/include/can.h)、[CAN Drivers](../drivers/can/README.md)、[帧和订阅者](../drivers/include/can_storage.h) | 配置与启动分离、按值复制、软件订阅、单发送邮箱续发 |
| [hal_def.h](../bsp/hal/include/hal_def.h)、[hal_uart.h](../bsp/hal/include/hal_uart.h)、[hal_dma.h](../bsp/hal/include/hal_dma.h)、[hal_can.h](../bsp/hal/include/hal_can.h) | 函数签名、上下文、参数有效期、状态和回调时序以这四份头文件为准 |
| [S32K396 PORT](../bsp/hal/s32k3/s32k396/)、[UART 移植说明](S32K396_UART.md)、[CAN 移植说明](S32K396_CAN.md) | 可参考模块拆分和事件语义。NXP 的寄存器地址、向量表、时钟和 DMA 路由不能直接用于 ST |

### 2.3 架构落地后的文件布局

下图只展开与本任务直接相关的路径。`+` 表示拟新增内容，唯一需要新建的产品目录是独立 Board。

```text
LT_IntegratedElectronics/
├── app/                     应用角色、协议和任务
├── bsp/
│   ├── board/
│   │   ├── include/         公共类型
│   │   ├── board_a/         保留示例
│   │   ├── board_b/         保留示例
│   │   ├── s32k396_empty/   保留原板
│   │   └── zfevb_sr5e1e3/   +
│   │       ├── board_uart_config.h  +
│   │       └── board_can_config.h   +
│   └── hal/
│       ├── include/         公共 HAL 契约
│       ├── s32k3/s32k396/   原有实现
│       └── sr5e1_*.c/.h     + 文件清单见第 5 节
├── common/  data_struct/    公共定义和数据结构
├── drivers/                 include/、uart/、can/
├── src/                     当前应用入口
├── test/  tests/            主机用例和台架验证资料
├── docs/  tools/            文档和现有工具
└── Makefile  submodule.json
```

## 3. 硬件依据与旧工程迁移关系

### 3.1 参考资料位置

本机旧 ST 工程位于 `F:\work\code\LT_IntegratedElectronics\SOC\SR5E1E3_code`，核对版本 `2651bd3`。这个位置只用于查原理、管脚和 SDK 定义，不能作为新父仓的固定编译依赖。旧 SDK 的模块根目录为 `SDK/ZFEVB_SR5E1E3/Modules/`，下表以 `Modules/` 简写。如果新工作区没有该参考工程，按文件名在实际 SDK 中核对，不把旧工程复制进父仓。

| 原始依据 | 可以沿用的事实 | 新实现的处理 |
|---|---|---|
| `src-gen/Config.h` 中 `DEBUG_UART_RX_E9_CFG`、`DEBUG_UART_TX_E10_CFG` | UART3 使用 PE9 RX、PE10 TX，AF7 | Board 写端口和引脚号。PORT 校验实例、方向、AF 和输入开关 |
| 同文件中 `CAN1_RX_A4_CFG`、`CAN1_TX_A5_CFG` | CAN1 使用 PA4 RX、PA5 TX，AF6 | CAN1 对应 FDCAN1，板表中不出现 SDK 宏 |
| `driver_code/uart_config.c` | 旧控制台 460800 Bd、8N1、IRQ 4，包含 SDK 接收环、`_write` 和 `_sbrk` | 只参考硬件参数。数据环和同步复用 Drivers，标准输出和堆钩子留给后续系统集成 |
| `driver_code/can_config.c`、`protocol_code/can_protocol.h` | 旧 CAN1 使用经典 CAN、1 Mbit/s 和 IRQ 4 | HAL 负责帧和事件转换，现有 CAN Drivers 负责软件队列和回调分发 |
| `Modules/Drivers/Comms/UART/src/sr5e1/uart_dev.c`、`Modules/Drivers/System/DMA/include/dmamux.h` | UART3 的 DMAMUX1 请求号为 RX 28、TX 29 | 只有 PORT 解析请求源，Board 分配的是 DMA 逻辑通道 |
| `Modules/Drivers/Comms/CAN/src/sr5e1/can_dev.c`、`Modules/Drivers/Comms/CAN/include/can.h` | 旧 SDK 默认将 16 KiB 共享 Message RAM 分成四份，每实例 4 KiB | 计算所需空间并校验目标实例的实际分区，不能清空其他控制器区域 |
| `driver_code/board.c`、`driver_code/system_boot.c`、`driver_code/platform.mk` | 时钟、默认引脚、复位和启动环境已有 ST 实现 | 作为后续接入条件，本阶段不移入新 Board 或 HAL |

### 3.2 与 S32K396 的差异

| 能力 | 参考实现 | SR5E1 实现方向 |
|---|---|---|
| 临界区与屏障 | M7 PRIMASK、DSB/ISB | 保存并恢复原 PRIMASK，明确寄存器写入顺序 |
| 中断 | MSCM、NVIC、RAM 向量表 | ST IRQ 入口和 NVIC。先确认向量归属，不照搬 S32K396 的 VTOR 地址 |
| 时钟、管脚 | MC_ME、SIUL2 | RCC、GPIO、AF，核对实际外设时钟源 |
| 微秒时基 | STM0 | 独立硬件计数器，候选 TIM2 或 TIM5 |
| UART | LPUART | UART3 的 RDR、TDR、状态位和请求控制 |
| DMA | eDMA、TCD、DMAMUX | DMA1/2 的 Stream、剩余计数和 DMAMUX1 |
| CAN | FlexCAN MB、Enhanced FIFO | FDCAN 专用 Buffer、FIFO0、Message RAM 和过滤表 |

## 4. 新 Board 的完整配置

### 4.1 选择与绑定

现有 [S32K396 构建](../tools/s32k396/CMakeLists.txt)继续使用 [原 UART 表](../bsp/board/s32k396_empty/board_uart_config.h)和[原 CAN 表](../bsp/board/s32k396_empty/board_can_config.h)。SR5E1 构建时，Drivers 的 Board 搜索路径只包含 `bsp/board/include/` 和 `bsp/board/zfevb_sr5e1e3/`，公共 HAL 头从 `bsp/hal/include/` 取得。同一目标不要同时包含两块板的配置目录。

| 逻辑通道 | 应用角色 | 原板保持不变 | 新板首版计划 |
|---|---|---|---|
| UART 0 | `APP_UART_JY901S` | LPUART0，9600 Bd | 留位，接线待确认 |
| UART 1 | `APP_UART_HOST` | LPUART1，TX PD1、RX PD0，115200 Bd | UART3，TX PE10、RX PE9，460800 Bd，8N1 |
| UART 2 | `APP_UART_SBUS` | LPUART3，100000 Bd，8E2，RX 反相 | 留位，核对接线、反相和格式支持 |
| UART 3 | `APP_UART_REPORT` | LPUART2，115200 Bd | 留位，接线待确认 |
| CAN 0 | `CAN_INSTANCE_0` | CAN0，TX PA7、RX PA6，经典 CAN 1 Mbit/s | CAN1，TX PA5、RX PA4，经典 CAN 1 Mbit/s |

`uart_hw.c` 唯一包含 `board_uart_config.h`，`can_hw.c` 唯一包含 `board_can_config.h`。表名、数量宏和公共类型保持相同。不要在 Board 引入 `app/uart_channels.h`，其中含 Drivers 依赖。下标和应用枚举的一致性通过测试验证。

### 4.2 拟新增 `bsp/board/zfevb_sr5e1e3/board_uart_config.h`

以下两个代码块是后续实现的配置示例，当前未写入源码。端口按 A = 0、E = 4 编码。首次验证先使用收发中断，两个 DMA 字段显式设为 `BOARD_DMA_NONE`，因为 0 是有效通道。

```c
#ifndef BSP_BOARD_ZFEVB_SR5E1E3_UART_CONFIG_H
#define BSP_BOARD_ZFEVB_SR5E1E3_UART_CONFIG_H

#include "board_uart.h"

/* 逻辑 1 为 HOST。0、2、3 待接线确认后按原下标补齐。 */
static const board_uart_config_t board_uart_configs[4] = {
    [1] = {
        .instance       = 3U,
        .tx_pin         = { .port = 4U, .pin = 10U },
        .rx_pin         = { .port = 4U, .pin = 9U },
        .rts_pin        = BOARD_PIN_UNUSED,
        .cts_pin        = BOARD_PIN_UNUSED,
        .tx_dma_channel = BOARD_DMA_NONE,
        .rx_dma_channel = BOARD_DMA_NONE,
        .irq_priority   = 4U,
        .baudrate       = BOARD_UART_BAUD_460800,
        .data_bits      = BOARD_UART_DATA_BITS_8,
        .stop_bits      = BOARD_UART_STOP_BITS_1,
        .parity         = BOARD_UART_PARITY_NONE,
        .flow_control   = BOARD_UART_FLOW_NONE,
        .rx_inverted    = false,
        .idle_chars     = 0U
    }
};

#define BOARD_UART_COUNT (sizeof(board_uart_configs) / sizeof(board_uart_configs[0]))
#endif
```

**为何不必修改驱动。** 显式指定长度 4，仅初始化 `[1]`。其余元素由 C 静态零初始化。当前 [Uart_InitHardware](../drivers/uart/uart_hw.c#L68) 在查询 HAL 或创建互斥量前检查 `baudrate == 0U`，调用未配置通道会返回 `false`。[资源检查](../drivers/uart/uart_registry.c#L88)会跳过未绑定的通道。若写成 `[]` 且仅指定 `[1]`，数组长度会被推导为 2。

`BOARD_UART_COUNT` 表示 4 个槽位，首版只有 1 路可用。零值是本方案利用现有校验保留位置的做法，并未扩充公共接口。禁止按表长无条件启动所有通道。若驱动以后允许零波特率作为默认值，须重新评估留位方式。
# SR5E1 PORT 移植设计与实施方案

> V4 完整版 · 设计基线 `38e45d6` · 目标板 ZFEVB-SR5E1E3 · Cortex-M7 Core1 单核
> 当前交付物为设计文档。下文列出的新 Board、PORT 源文件和测试均待实现，示例参数的依据与验证状态见第 3、4 节。

**实施目标**是在父仓内新增一套独立 Board 配置和 SR5E1 的 UART、DMA、CAN HAL 实现。保留原板表、公共接口和通用 Drivers。首次验证使用逻辑串口 1 对应 UART3，逻辑总线 0 对应 CAN1。后续才接入子仓和整机应用。

## 1. 交接说明

### 1.1 在新对话中开始工作

目标父仓为 `F:\work\code\test\LT_IntegratedElectronics`。正文中的项目路径相对该仓库根目录，文档链接相对 `docs/`。若工作区迁移，以包含本文件、`bsp/hal/include/` 和 `drivers/` 的父仓为准。先阅读[架构准则](架构准则.md)和第 2～4 节，再按第 10 节分步实施。第 12 节列出所有公共函数及其归属，可用来逐项检查遗漏。

可将下面这段作为下一次对话的任务说明。

> 请读取父仓 `docs/SR5E1_PORT_DESIGN.md` 和 `docs/架构准则.md`，根据实际工作区检查已完成项，按第 10 节实施父仓 SR5E1 PORT。新增独立 Board 和 UART、DMA、CAN 硬件适配，保持现有板表、公共接口和通用 Drivers 不变。旧 ST 工程仅供只读参考。暂不做 SPI、子仓适配、整机启动与目录重构。每个阶段说明实际改动、验证命令、结果及尚未验证的硬件条件。不要把空实现或仅通过链接当成已支持。

### 1.2 已确定的边界

| 类别 | 处理方式 |
|---|---|
| 新板 | 在 `bsp/board/zfevb_sr5e1e3/` 增加两份配置头。板名指具体开发板，Board 不按 MCU 型号写条件分支 |
| 原板 | `s32k396_empty/`、`board_a/`、`board_b/` 和 `bsp/board/include/` 全部保留。无须参数化原表，无须增加公共的未分配实例标识 |
| Drivers | 保留 `drivers/uart/`、`drivers/can/`、`drivers/include/`，包括 [uart_hw.c](../drivers/uart/uart_hw.c) 和 [can_hw.c](../drivers/can/can_hw.c) |
| HAL | 复用 `bsp/hal/include/` 的四个头文件。在现有 `bsp/hal/` 中增加 `sr5e1_` 前缀文件。保留 `bsp/hal/s32k3/s32k396/` |
| 其他父仓代码 | `app/`、`src/main.c`、`common/`、`data_struct/` 及现有构建工具保持原状。新增验证用例优先放在已有测试目录，隔离测试依赖 |
| 本次排除 | SPI、网络、存储、旧协议兼容层、子仓下载与适配、SDK 导入、启动和链接脚本、整机应用移植。不创建 `SOC/`，不移动或重命名现有目录 |

父仓已有 [Makefile](../Makefile)、[submodule.json](../submodule.json) 和 [boards.ps1](../tools/boards.ps1)。清单将子仓定位在根目录下的 `SR5E1E3/` 与 `S32K396/`。`make all BOARD=SR5E1E3` 会把构建转交给子仓。此次不引入 `PORT=legacy/framework` 开关，也不假定该命令已经能构建新 PORT。

## 2. 现有架构和复用路径

### 2.1 模块职责

```text
                APP / Service / Device
                    逻辑通道与业务数据
                            │
                UART Drivers / CAN Drivers
                   ┌────────┴────────┐
                读取只读表         调用公共 HAL
                   │                 │
             选择一个 Board      链接一个 PORT
                   │                 │
          资源、引脚和默认参数    SDK 基础定义、寄存器、IRQ
```

- APP 可按需调用 Service、Device 或 Drivers。APP 使用逻辑号，协议解析、设备地址和应用订阅留在上层。
- Drivers 是唯一同时依赖 Board 和 HAL 的层。它检查逻辑号、逐字段转换配置，管理任务、队列、互斥量、超时和统计。禁止将 Board 结构指针强转为 HAL 类型。
- Board 只包含标准 C 类型和本层配置定义，不提供初始化、查询函数或 SDK 对象。表下标是逻辑号，`instance` 是物理实例号。
- HAL 按调用方传入的实例与参数操作硬件，不读取 Board 表，不包含 FreeRTOS 头，不创建内核对象。SDK 调用也要检查是否间接引入 OSAL 等调度器依赖。
- [common](../common/) 提供编译器属性、断言和配置。[RingBuffer](../data_struct/ringbuffer/ring_buffer.h) 为纯头文件实现，依赖 `common/`，保持单核单写端、单读端模型。

### 2.2 下一位实现者的阅读顺序

| 先读 | 需要明确的行为 |
|---|---|
| [Board 类型](../bsp/board/include/board.h)、[UART 类型](../bsp/board/include/board_uart.h)、[CAN 类型](../bsp/board/include/board_can.h) | 引脚从 0 编号，未连接引脚和未分配 DMA 有各自约定 |
| [串口角色](../app/uart_channels.h)、[CAN 应用规则](../app/protocol/board_can.c) | HOST 固定在逻辑 1，CAN 固定在逻辑 0。APP 的过滤规则不进入 PORT |
| [UART 公共 API](../drivers/include/uart.h)、[UART Drivers](../drivers/uart/README.md)、[静态存储](../drivers/include/uart_storage.h) | 硬件绑定、RX/TX 独立注册、任务上下文、缓冲区归属 |
| [CAN 公共 API](../drivers/include/can.h)、[CAN Drivers](../drivers/can/README.md)、[帧和订阅者](../drivers/include/can_storage.h) | 配置与启动分离、按值复制、软件订阅、单发送邮箱续发 |
| [hal_def.h](../bsp/hal/include/hal_def.h)、[hal_uart.h](../bsp/hal/include/hal_uart.h)、[hal_dma.h](../bsp/hal/include/hal_dma.h)、[hal_can.h](../bsp/hal/include/hal_can.h) | 函数签名、上下文、参数有效期、状态和回调时序以这四份头文件为准 |
| [S32K396 PORT](../bsp/hal/s32k3/s32k396/)、[UART 移植说明](S32K396_UART.md)、[CAN 移植说明](S32K396_CAN.md) | 可参考模块拆分和事件语义。NXP 的寄存器地址、向量表、时钟和 DMA 路由不能直接用于 ST |

### 2.3 架构落地后的文件布局

下图只展开与本任务直接相关的路径。`+` 表示拟新增内容，唯一需要新建的产品目录是独立 Board。

```text
LT_IntegratedElectronics/
├── app/                     应用角色、协议和任务
├── bsp/
│   ├── board/
│   │   ├── include/         公共类型
│   │   ├── board_a/         保留示例
│   │   ├── board_b/         保留示例
│   │   ├── s32k396_empty/   保留原板
│   │   └── zfevb_sr5e1e3/   +
│   │       ├── board_uart_config.h  +
│   │       └── board_can_config.h   +
│   └── hal/
│       ├── include/         公共 HAL 契约
│       ├── s32k3/s32k396/   原有实现
│       └── sr5e1_*.c/.h     + 文件清单见第 5 节
├── common/  data_struct/    公共定义和数据结构
├── drivers/                 include/、uart/、can/
├── src/                     当前应用入口
├── test/  tests/            主机用例和台架验证资料
├── docs/  tools/            文档和现有工具
└── Makefile  submodule.json
```

## 3. 硬件依据与旧工程迁移关系

### 3.1 参考资料位置

本机旧 ST 工程位于 `F:\work\code\LT_IntegratedElectronics\SOC\SR5E1E3_code`，核对版本 `2651bd3`。这个位置只用于查原理、管脚和 SDK 定义，不能作为新父仓的固定编译依赖。旧 SDK 的模块根目录为 `SDK/ZFEVB_SR5E1E3/Modules/`，下表以 `Modules/` 简写。如果新工作区没有该参考工程，按文件名在实际 SDK 中核对，不把旧工程复制进父仓。

| 原始依据 | 可以沿用的事实 | 新实现的处理 |
|---|---|---|
| `src-gen/Config.h` 中 `DEBUG_UART_RX_E9_CFG`、`DEBUG_UART_TX_E10_CFG` | UART3 使用 PE9 RX、PE10 TX，AF7 | Board 写端口和引脚号。PORT 校验实例、方向、AF 和输入开关 |
| 同文件中 `CAN1_RX_A4_CFG`、`CAN1_TX_A5_CFG` | CAN1 使用 PA4 RX、PA5 TX，AF6 | CAN1 对应 FDCAN1，板表中不出现 SDK 宏 |
| `driver_code/uart_config.c` | 旧控制台 460800 Bd、8N1、IRQ 4，包含 SDK 接收环、`_write` 和 `_sbrk` | 只参考硬件参数。数据环和同步复用 Drivers，标准输出和堆钩子留给后续系统集成 |
| `driver_code/can_config.c`、`protocol_code/can_protocol.h` | 旧 CAN1 使用经典 CAN、1 Mbit/s 和 IRQ 4 | HAL 负责帧和事件转换，现有 CAN Drivers 负责软件队列和回调分发 |
| `Modules/Drivers/Comms/UART/src/sr5e1/uart_dev.c`、`Modules/Drivers/System/DMA/include/dmamux.h` | UART3 的 DMAMUX1 请求号为 RX 28、TX 29 | 只有 PORT 解析请求源，Board 分配的是 DMA 逻辑通道 |
| `Modules/Drivers/Comms/CAN/src/sr5e1/can_dev.c`、`Modules/Drivers/Comms/CAN/include/can.h` | 旧 SDK 默认将 16 KiB 共享 Message RAM 分成四份，每实例 4 KiB | 计算所需空间并校验目标实例的实际分区，不能清空其他控制器区域 |
| `driver_code/board.c`、`driver_code/system_boot.c`、`driver_code/platform.mk` | 时钟、默认引脚、复位和启动环境已有 ST 实现 | 作为后续接入条件，本阶段不移入新 Board 或 HAL |

### 3.2 与 S32K396 的差异

| 能力 | 参考实现 | SR5E1 实现方向 |
|---|---|---|
| 临界区与屏障 | M7 PRIMASK、DSB/ISB | 保存并恢复原 PRIMASK，明确寄存器写入顺序 |
| 中断 | MSCM、NVIC、RAM 向量表 | ST IRQ 入口和 NVIC。先确认向量归属，不照搬 S32K396 的 VTOR 地址 |
| 时钟、管脚 | MC_ME、SIUL2 | RCC、GPIO、AF，核对实际外设时钟源 |
| 微秒时基 | STM0 | 独立硬件计数器，候选 TIM2 或 TIM5 |
| UART | LPUART | UART3 的 RDR、TDR、状态位和请求控制 |
| DMA | eDMA、TCD、DMAMUX | DMA1/2 的 Stream、剩余计数和 DMAMUX1 |
| CAN | FlexCAN MB、Enhanced FIFO | FDCAN 专用 Buffer、FIFO0、Message RAM 和过滤表 |

## 4. 新 Board 的完整配置

### 4.1 选择与绑定

现有 [S32K396 构建](../tools/s32k396/CMakeLists.txt)继续使用 [原 UART 表](../bsp/board/s32k396_empty/board_uart_config.h)和[原 CAN 表](../bsp/board/s32k396_empty/board_can_config.h)。SR5E1 构建时，Drivers 的 Board 搜索路径只包含 `bsp/board/include/` 和 `bsp/board/zfevb_sr5e1e3/`，公共 HAL 头从 `bsp/hal/include/` 取得。同一目标不要同时包含两块板的配置目录。

| 逻辑通道 | 应用角色 | 原板保持不变 | 新板首版计划 |
|---|---|---|---|
| UART 0 | `APP_UART_JY901S` | LPUART0，9600 Bd | 留位，接线待确认 |
| UART 1 | `APP_UART_HOST` | LPUART1，TX PD1、RX PD0，115200 Bd | UART3，TX PE10、RX PE9，460800 Bd，8N1 |
| UART 2 | `APP_UART_SBUS` | LPUART3，100000 Bd，8E2，RX 反相 | 留位，核对接线、反相和格式支持 |
| UART 3 | `APP_UART_REPORT` | LPUART2，115200 Bd | 留位，接线待确认 |
| CAN 0 | `CAN_INSTANCE_0` | CAN0，TX PA7、RX PA6，经典 CAN 1 Mbit/s | CAN1，TX PA5、RX PA4，经典 CAN 1 Mbit/s |

`uart_hw.c` 唯一包含 `board_uart_config.h`，`can_hw.c` 唯一包含 `board_can_config.h`。表名、数量宏和公共类型保持相同。不要在 Board 引入 `app/uart_channels.h`，其中含 Drivers 依赖。下标和应用枚举的一致性通过测试验证。

### 4.2 拟新增 `bsp/board/zfevb_sr5e1e3/board_uart_config.h`

以下两个代码块是后续实现的配置示例，当前未写入源码。端口按 A = 0、E = 4 编码。首次验证先使用收发中断，两个 DMA 字段显式设为 `BOARD_DMA_NONE`，因为 0 是有效通道。

```c
#ifndef BSP_BOARD_ZFEVB_SR5E1E3_UART_CONFIG_H
#define BSP_BOARD_ZFEVB_SR5E1E3_UART_CONFIG_H

#include "board_uart.h"

/* 逻辑 1 为 HOST。0、2、3 待接线确认后按原下标补齐。 */
static const board_uart_config_t board_uart_configs[4] = {
    [1] = {
        .instance       = 3U,
        .tx_pin         = { .port = 4U, .pin = 10U },
        .rx_pin         = { .port = 4U, .pin = 9U },
        .rts_pin        = BOARD_PIN_UNUSED,
        .cts_pin        = BOARD_PIN_UNUSED,
        .tx_dma_channel = BOARD_DMA_NONE,
        .rx_dma_channel = BOARD_DMA_NONE,
        .irq_priority   = 4U,
        .baudrate       = BOARD_UART_BAUD_460800,
        .data_bits      = BOARD_UART_DATA_BITS_8,
        .stop_bits      = BOARD_UART_STOP_BITS_1,
        .parity         = BOARD_UART_PARITY_NONE,
        .flow_control   = BOARD_UART_FLOW_NONE,
        .rx_inverted    = false,
        .idle_chars     = 0U
    }
};

#define BOARD_UART_COUNT (sizeof(board_uart_configs) / sizeof(board_uart_configs[0]))
#endif
```

**为何不必修改驱动。** 显式指定长度 4，仅初始化 `[1]`。其余元素由 C 静态零初始化。当前 [Uart_InitHardware](../drivers/uart/uart_hw.c#L68) 在查询 HAL 或创建互斥量前检查 `baudrate == 0U`，调用未配置通道会返回 `false`。[资源检查](../drivers/uart/uart_registry.c#L88)会跳过未绑定的通道。若写成 `[]` 且仅指定 `[1]`，数组长度会被推导为 2。

`BOARD_UART_COUNT` 表示 4 个槽位，首版只有 1 路可用。零值是本方案利用现有校验保留位置的做法，并未扩充公共接口。禁止按表长无条件启动所有通道。若驱动以后允许零波特率作为默认值，须重新评估留位方式。

### 4.3 拟新增 `bsp/board/zfevb_sr5e1e3/board_can_config.h`

```c
#ifndef BSP_BOARD_ZFEVB_SR5E1E3_CAN_CONFIG_H
#define BSP_BOARD_ZFEVB_SR5E1E3_CAN_CONFIG_H

#include "board_can.h"

static const board_can_config_t board_can_configs[] = {
    [0] = {
        .instance        = 1U,
        .tx_pin          = { .port = 0U, .pin = 5U },
        .rx_pin          = { .port = 0U, .pin = 4U },
        .irq_priority    = 4U,
        .rx_fifo_depth   = 20U,
        .protocol        = BOARD_CAN_CLASSIC,
        .nominal_bitrate = BOARD_CAN_BITRATE_1M,
        .data_bitrate    = BOARD_CAN_BITRATE_UNUSED
    }
};

#define BOARD_CAN_COUNT (sizeof(board_can_configs) / sizeof(board_can_configs[0]))
#endif
```

### 4.4 示例值的依据和待核对项

- **HOST 速率。** 460800 Bd 沿用旧 ST 控制台。接入原父仓的上位机工具时核对对端速率，必要时只调整新表和测试端。`idle_chars = 0` 选择外设默认值。
- **中断优先级。** 4 是旧 ST 的候选值。UART、其 RX DMA 和 CAN 中断须落在目标 RTOS 允许调用 `FromISR` 的范围。主机测试替身使用 5～15，见第 11 节。
- **FIFO 深度。** 20 帧是本方案的候选值，便于复用现有水位测试。依据第 9 节检查容量与硬件编码后才能定稿，不把旧板的能力当作新板实测结论。
- **启用 DMA。** 第 8 节的通道归属、内存属性和 IRQ 核实后，先用测试配置分别验证 RX DMA、TX DMA 及并发，再决定新板默认开启的方向。未确认前不写入假定的 Stream 号。

## 5. 文件级实施清单

板级配置共 2 个新文件，见第 4 节。下列 17 个拟新增的 PORT 文件直接放在 `bsp/hal/` 下。公共入口沿用 `hal_*`，平台私有函数使用 `SR5E1_` 前缀或文件内 `static`。同一固件只链接一套实现，避免同名符号和中断入口冲突。

| 文件 | 负责内容 | 需验证的边界 |
|---|---|---|
| `sr5e1_internal.h` | 私有临界区、IRQ、时间和就绪检查声明 | 不包含 Board、Drivers 或 OS 头 |
| `sr5e1_port.c` | PRIMASK、屏障、时基、引脚与 IRQ 归属 | 嵌套恢复、回绕、失败回滚 |
| `sr5e1_uart.h` | 静态句柄、实例路由、TX/RX 独立状态和回调上下文 | 同一实例只能有一个所有者 |
| `sr5e1_uart_config.c` | 能力、管脚、帧格式、分频、生命周期、注册回调 | 拒绝无效组合，初始化失败不遗留资源 |
| `sr5e1_uart_manual.c` | 手动收发器、RDR/TDR、中断掩码、清标志、DMA 端点 | 只操作手动方向，避免抢读 DMA 数据 |
| `sr5e1_uart_poll.c` | 同步收发、部分进度、整笔超时 | 零等待、线路 TC、无异步回调 |
| `sr5e1_uart_transfer.c` | 异步状态、UART ISR、托管 DMA、终止与复核 | 回调重入、丢中断、重复中止 |
| `sr5e1_dma.h` | 通道状态、物理映射、所有者和内部协作接口 | 同一 Stream 在所有路径中唯一 |
| `sr5e1_dma.c` | 通道申请、路由、搬运、快照、IRQ 和停止 | 循环重装、错误待停稳、缓冲区归还 |
| `sr5e1_can_internal.h` | CAN 句柄、端点、请求号、布局与事件状态 | 索引范围、请求生命周期和内存边界 |
| `sr5e1_can_platform.c` | FDCAN 实例、GPIO、时钟、IRQ 及 RAM 分区 | 不干扰其他实例和共享资源 |
| `sr5e1_can.c` | 启停、复位、总线状态、错误计数和恢复 | 停止态配置，恢复不重发旧请求 |
| `sr5e1_can_config.c` | 位时序、标准及扩展过滤表、Buffer/FIFO 布局 | 资源不足或过滤不可表达时明确失败 |
| `sr5e1_can_frame.c` | ID、帧类型、DLC、字节序与 RAM 元素编解码 | 经典帧长度 0～8，拒绝越界访问 |
| `sr5e1_can_transfer.c` | 异步提交、读取、FIFO 确认、中止和在途状态 | 一笔请求只终止一次 |
| `sr5e1_can_irq.c` | IRQ 快照、清标志、事件顺序和分发 | Bus-Off 与完成同时发生，防误清新事件 |
| `sr5e1_can_events.c` | 通知掩码、状态锁存、错误映射、回调注册 | 强制事件不受可选通知开关影响 |

## 6. 公共平台与 HAL 契约

### 6.1 私有平台接口

参考 [s32k396_port.c](../bsp/hal/s32k3/s32k396/s32k396_port.c) 和 [s32k396_internal.h](../bsp/hal/s32k3/s32k396/s32k396_internal.h)。以下名称为内部建议，不增加公共 API。

| 私有接口 | 设计要求 |
|---|---|
| `SR5E1_Lock / Unlock / Barrier` | 短临界区保存和恢复原 PRIMASK，必要时执行 DSB/ISB。退出时不无条件开中断，锁内不做长时间轮询 |
| `SR5E1_ValidPriority / EnableIrq / DisableIrq` | 校验 NVIC 位宽，保存本层接管的资源，先发布状态再开放中断。共享入口只处理自身来源 |
| `SR5E1_UartReady / DmaReady / CanReady` | 检查实例、时钟、管脚复用、请求路由及占用状态。对不支持的组合在写硬件前失败 |
| `SR5E1_TimeReady / NowUs` | 调度前可用的单调微秒计数。评估空闲的 TIM2 或 TIM5，避开旧工程的 TIM3 RGB 和 TIM_TS。明确计数频率、有效位宽与回绕条件 |

目标工程负责系统 PLL、启动向量、时钟基础环境和计时源准备。PORT 从实际内核时钟计算分频，不使用固定的 CPU 频率代替外设时钟。时基不可用时禁止进入无界等待。若采用 32 位微秒计数，约 71.6 分钟回绕一次，使用无符号差值并覆盖跨回绕测试。

### 6.2 所有外设共用的约束

1. 参数错误返回 `HAL_STATUS_INVALID_PARAM`，合法但无法实现的组合返回 `HAL_STATUS_NOT_SUPPORTED`。资源已占用返回 `HAL_STATUS_BUSY`，当前状态不允许操作返回 `HAL_STATUS_NOT_READY`。硬件或搬运故障使用 `HAL_STATUS_ERROR` 并保留错误详情。具体函数的例外以公共头文件为准。
2. 同步等待的 `timeout_us` 覆盖整次调用。0 只检查一次，无法立刻完成时按契约返回 `HAL_STATUS_WOULD_BLOCK`。非零预算耗尽返回 `HAL_STATUS_TIMEOUT`。失败时除明确的进度输出外不改写输出参数。
3. 配置指针只在调用期间有效。初始化先校验，依次申请资源和配置硬件，最后发布句柄。失败按相反顺序撤回本次申请，保留其他实例的状态。
4. 异步受理前写好缓冲区、长度、请求号和回调上下文。中断可能早于提交函数返回。启动失败不占用缓冲区，也不能产生该次回调。回调在 ISR 中执行，只使用接口明确允许的操作。
5. 进度事件不归还整个缓冲区。终止回调前先完成状态转换并归还所有权，允许回调内立即重挂。成功中止或复位后屏蔽旧请求的迟到事件，失败时继续保留缓冲区。不可用返回成功的空函数冒充能力。

## 7. UART PORT 详细设计

### 7.1 绑定与能力

`Uart_InitHardware(1)` 在调度器启动前读取 `board_uart_configs[1]`，通过 `hal_uart_get_capabilities(3, …)` 查询能力，再调用 `hal_uart_init(3, …)` 和 `hal_uart_register_callback()`。HAL 应静态保存实例、路由、实际速率、状态、回调和上下文，不依赖传入配置的后续生命周期。

| 方向 | Drivers 的选择 | PORT 必须满足 |
|---|---|---|
| RX 无 DMA | `HAL_UART_TRANSFER_MANUAL` | 支持 `RX_READY` 和 `RX_ERROR` 中断，能清错误。初始化后手动接收器、中断和 DMA 请求均关闭 |
| RX 有 DMA | 保持手动模式，`rx_dma_channel` 传 `HAL_UART_DMA_NONE` | 声明并实现 `HAL_UART_CAP_MANUAL_DMA`，提供 RX 端点和请求开关，支持 `RX_IDLE`、`RX_ERROR` 的中断和清除 |
| TX 无 DMA | `HAL_UART_TRANSFER_INTERRUPT` | HAL 托管装载和 TC 终止，支持异步提交、复核、中止 |
| TX 有 DMA | `HAL_UART_TRANSFER_DMA` | HAL 独占申请 TX 通道，处理 DMA 错误和 UART 线路完成 |
| 双向并行 | 同一路分别注册 RX、TX | `HAL_UART_CAP_FULL_DUPLEX` 只有能同时收发时才置位。停止一侧不得打断另一侧 |

`hal_uart_get_capabilities()` 的各选项掩码按枚举位值构造。当前 Drivers 可转换 7/8 位数据、1/2 位停止、无/奇/偶校验与 RTS/CTS 组合。HAL 应按 SR5E1 真正可表达的位宽、校验占位、流控引脚和反相能力逐项检查。读取波特率返回按实际时钟与分频计算的值。空闲阈值不能表达时明确拒绝，不能把任意 `idle_chars` 都当作一个字符。

### 7.2 RX 数据路径

```text
UART3 IRQ ── Uart_OnEvent ───────────────┐
DMA IRQ  ── Uart_OnRxDma ───────────────┤
                                         ▼
                               UART RX Frontend
                          字节中断读取 / DMA 增量采集
                                         │
                              RingBuffer 单写端
                                         │
                              UART RX Backend
                                         │
                       UartRx_Process → 应用解析器
```

1. 调度前用 `UART_RX_DEFINE` 提供静态存储并调用 `UartRx_Init()`。`UartRx_Start()` 只请求启动，实际开硬件由已注册 RX 任务调用 [UartRx_Process](../drivers/uart/rx/uart_rx.c) 推进。
2. [接收前端](../drivers/uart/rx/uart_rx_frontend.c)清标志、开 RX、排空旧字节。DMA 模式先启动 DMA，再开外设请求。最后开放 UART 中断并补查使能窗口内已经出现的状态。
3. 手动通知使用 `HAL_UART_EVENT_IRQ`，`count = 0`，`flags` 只携带已使能且触发的状态。按[现有回调](../drivers/uart/uart_callbacks.c)的错误、IDLE、就绪顺序处理。校验、帧错误、噪声、溢出分别映射到 `HAL_UART_ERR_*`。
4. 字符中断模式由 Drivers 调用 `hal_uart_read_data()` 排空，暂时无数据返回 `HAL_STATUS_WOULD_BLOCK`。DMA 正在搬运时 CPU 不抢读 RDR，HAL 不再维护 SDK 接收环。满环保留尚未消费的字节，Drivers 统计新丢弃字节。
5. [接收后端](../drivers/uart/rx/uart_rx_backend.c)在临界区内选择连续段，解析器在临界区外处理，返回后释放。停收时先阻断请求，待通道停稳、已交付段处理完毕后才清环。启动中途失败也走相同的回滚路径。

### 7.3 TX、轮询与终止

```text
UartTx_Submit → 空闲块队列 → 复制报文 → 就绪队列 → TX 任务
                                                   │
                                 hal_uart_send_async
                                     ├─ TX 空中断继续装载
                                     └─ DMA 完成后等待线路 TC
                                                   │
                             TX_COMPLETE / TX_ERROR → 归还块
```

- [发送任务](../drivers/uart/tx/uart_tx.c)使用 `UART_TX_DEFINE` 的静态报文池。单块最多 256 字节，`UartTx_Submit()` 成功表示已复制入队。不得在 HAL 重建同类队列或擅自重发。
- TX 寄存器可写、`HAL_UART_EVENT_TX_EMPTY` 和 DMA 完成均不能证明最后一个停止位已发出。确认 UART TC 后再上报一次 `HAL_UART_EVENT_TX_COMPLETE`。传输错误须在停止访问原缓冲区后报告 `HAL_UART_EVENT_TX_ERROR`。
- 等待超时后先由 `hal_uart_finish_tx()` 非阻塞复核。若全部字符已交硬件且 TC 成立，静默归还并屏蔽旧回调。仍未完成时，Drivers 视当前在途状态调用 `hal_uart_abort_tx()`。中止未确认则保留报文块，避免重复释放。若 ISR 已先完成，沿用该回调结果。
- 轮询同步方向仅在初始化为 `HAL_UART_TRANSFER_POLLING` 时使用，不复用已按托管中断配置的同一 TX 方向。超时返回已处理字符数，发送成功要求最后停止位完成。接收的精确长度和空闲结束条件分开处理。
- 旧 SDK 的 `Modules/Drivers/Comms/UART/src/uart.c` 在 `__uart_serve_interrupt` 末尾写回局部 CR1。新 PORT 不能让旧 ISR 再次消费 RDR 或覆盖回调中的中断变更。通过 ST 寄存器定义控制关键路径，复用前核查 SDK 调用是否隐含状态机。

## 8. DMA PORT 详细设计

### 8.1 通道映射和归属

```text
Board 的逻辑 DMA 通道 ──→ PORT 资源表 ──→ DMA 控制器 / Stream / IRQ
UART 的 DMA 端点 ───────→ 方向、地址和请求源校验 ──→ DMAMUX1
```

区分逻辑通道号、物理 Stream、外设请求号和中断号。UART3 RX 端点为 RDR 和请求 28，TX 端点为 TDR 和请求 29，数字取自旧版 `dmamux.h`。实现时优先使用实际 SDK 的 `DMAMUX1_UART3_RX` 和 `DMAMUX1_UART3_TX` 宏，核对目标版本。RX 与 TX 不得交换请求或访问方向。

旧工程 `BSP/bsp_spi_dma_config.h` 中 DMA2 Stream 0/1、2/3、4/5、6/7 分别预留给 SPI4、SPI1、SPI2、SPI3。具体启用情况由旧构建开关决定。新串口优先评估 DMA1 的空闲 Stream，须核对 DMAMUX 可达性、其他外设、共享 IRQ 和内存区域。当前不预设 Stream，也不修改任何 SPI 代码。

同一物理 Stream 的直接申请与 UART 托管申请使用同一所有权记录。重复申请返回 `HAL_STATUS_BUSY`。初始化失败只释放本次已取得的资源。释放前确认 IRQ、外设请求、在途访问和回调均已结束。

### 8.2 生命周期与错误

| 阶段 | 行为与返回约定 |
|---|---|
| 申请和配置 | `hal_dma_init` 成功进入 `IDLE`。配置方向、宽度、端点、模式、优先级和通知后进入 `READY`。UART RX 需要 8 位、外设到内存、循环、半程、剩余量和至少 256 个元素 |
| 启动 | 外设请求关闭时装载地址、元素数、路由和回调，清本通道旧标志，转 `RUNNING` 并启动。最后由所属外设一侧打开请求 |
| 进度 | 单次完成转 `COMPLETE`。循环模式的 `HALF` 和 `COMPLETE` 仅报告进度，不释放缓冲区。UART 与 RX DMA 使用相同 IRQ 优先级，避免两个写端互相抢占 |
| 阻断 | 先关 UART 中断与 DMA 请求，再用 `hal_dma_block_requests` 断开新请求，尝试关 RX。中断中不等待 Stream 停稳 |
| 停止 | 任务调用 `hal_dma_stop`。尚有访问或回调时返回 `BUSY`，稍后重试。成功后回到 `READY`，清除本次挂起事件，旧缓冲区可归还 |
| 故障 | 已停稳才报告 `HAL_DMA_EVENT_ERROR`。仅阻断时报告一次 `HAL_DMA_EVENT_ERROR_PENDING`，任务主动停稳，不能等待第二次通知。若状态为 `ERROR`，重新配置后才能再次启动 |

### 8.3 循环 DMA 的尾部与缓存

[接收前端](../drivers/uart/rx/uart_rx_frontend.c#L20)将半程、整轮、IDLE 的进度统一换算为 `end = (N - remaining) % N`。仅交付上次游标到本次位置的增量，跨尾拆成两段。剩余量按元素计，0 与重新装载后的位置都可能为 0。

- `hal_dma_get_stable_remaining()` 允许在 ISR 内调用。在途写入未稳或取样期间计数变化时返回 `HAL_STATUS_BUSY`，保留正常循环请求。驱动安排尾部补查，不能为了取得快照暂停每次接收。
- IDLE 可能先于最后一字节落入内存。例如在半程后第 129 字节迟到时，先返回忙，再通过补查交付一次。仅两次读取计数相同不能证明内存对 CPU 已可见，还要核对硬件在途状态和缓存属性。
- `N = 256`，460800 Bd、8N1 每字符 10 位，满速半圈约 2.78 ms，整圈约 5.56 ms。两次有效采集间隔必须小于整圈，否则单一位置快照无法区分原地未动与整圈覆盖。实板压测应记录最坏中断延迟。
- [UART 静态存储](../drivers/include/uart_storage.h)将 256 字节 RX DMA 区和 TX 数据按 32 字节对齐，软件环与 DMA 区分离。优先将循环区放在 DMA 可达且非缓存或硬件一致的内存。若需显式维护缓存，交接区须独占相关缓存行，TX 在设备读取前清理，RX 在 CPU 读取已完成区前按平台规则失效。对齐或段名本身不保证一致性。

## 9. CAN PORT 详细设计

### 9.1 参数、过滤和 Message RAM

首版目标为 CAN1、经典 CAN 1 Mbit/s、正常模式、TX Buffer 0、RX FIFO0。首版不启用 CAN FD/BRS，`CAN_ENABLE_FD` 要在 Drivers 与所有调用方保持一致。现有 [can_storage.h](../drivers/include/can_storage.h) 的经典帧占 16 字节，启用 FD 时占 72 字节。

- 从实际 FDCAN 内核时钟推导预分频、时间段、采样点和 SJW。名义位速率为 `fCAN / (预分频 × (1 + TSEG1 + TSEG2))`。将真实时间段参数与寄存器编码分开，校验可表达范围及实测速率。
- `hal_can_init()` 成功后处于停止态，默认拒收未匹配帧。按[硬件绑定](../drivers/can/can_hw.c)要求，先注册回调并配置 Buffer/FIFO，再逐项设置过滤器和通知，最后才启动控制器。
- `rx_fifo_depth > 0` 时规则汇入 FIFO0，启用溢出通知。如果声明支持水位且深度至少 6 帧，Drivers 设置水位 6。`rx_fifo_depth = 0` 时每条规则占独立接收邮箱，现驱动上限为 3。不能精确表达目标路由时返回 `HAL_STATUS_NOT_SUPPORTED`。
- 标准 ID 11 位，扩展 ID 29 位。规则区分 ID 类型，掩码位 1 表示参与比较，最小索引优先。上层规则包含 `CAN_EFF_FLAG` 和 `CAN_RTR_FLAG`，Drivers 转换为 HAL ID 类型和掩码。不要把应用地址写入 HAL。丢弃非目标远程帧，不能宽化订阅条件。
- 布局以实例分区为界，按实际元素大小、数量、对齐和地址编码检查溢出及重叠。经典帧每个元素按 8 字节头和 8 字节载荷估算。若仅使用 2 条扩展规则、20 个 FIFO 元素、1 个 TX 元素，数据区约 `2 × 8 + 20 × 16 + 1 × 16 = 352` 字节。额外规则、预留区、对齐与事件区另计。此估算不能代替最终布局校验。
- 旧 SDK `Modules/Drivers/Comms/CAN/src/can.c` 的 `can_lld_set_filter` 拒绝双零参数，`can_lld_transmit` 会将转换结果为 0 的 DLC 拒绝。对全收规则、精确 ID 0 和 DLC 0 分别验证，必要时由 PORT 编程过滤表与 TX 元素。每次只读取并确认一帧，避免 SDK ISR 和新 HAL 重复出队。

### 9.2 启动与数据路径

```text
调度前   Can_Init → CanHw_Init → 停止态配置 → Can_Subscribe
调度后   Can_RxTask → hal_can_start → CanRx_Arm → 开放收发

发送     Can_Write → 32 帧软件 FIFO → TX Buffer 0 → 完成中断续发
接收     FIFO0 → 带 tag 的 RX 完成 → 复制并重新挂接 → 32 帧 RX 队列
         → 分发任务 → 各订阅者独立队列 → Can_Read
```

[can_internal.h](../drivers/can/can_internal.h) 中每条逻辑总线最多 8 个订阅者，收发队列各 32 帧，分发任务栈 512 字，单次硬件启动或复位预算 10000 µs。`Can_Write` 成功表示驱动已受理帧副本。HAL 只跟踪硬件端点和在途请求，软件 FIFO 与订阅归 Drivers 管理。应用的 [BoardCan_Init](../app/protocol/board_can.c) 根据当前模式提供两条扩展帧规则，独立总线联调需选择能命中的测试 ID。

### 9.3 请求号、事件与恢复

| 情况 | PORT 行为 |
|---|---|
| 接受异步请求 | 同一实例在途 `tag` 非零且唯一。每个 MB 或 RX FIFO 至多一笔接收。已有帧也须按 ISR 回调契约交付 |
| 单笔完成或错误 | 回调携带原 `tag` 和准确端点。先归还帧并撤销旧绑定，再允许 [Can_Callback](../drivers/can/can_callbacks.c) 立即重挂或续发。旧回调返回后不能把新请求清除 |
| 水位、可读、溢出、总线错误 | 一次回调一个事件，`tag = 0`。通知本身不消费帧。只有 `HAL_CAN_EVENT_RX_COMPLETE` 表示本次成功交付。自动重发期间的总线错误不等于单笔失败 |
| Bus-Off | 控制器事件源为 `HAL_CAN_CONTROLLER`、索引 0。一次终止并归还全部在途帧，只发一次 `BUS_OFF`，不再逐笔通知。单笔终止和 Bus-Off 均由 HAL 强制管理 |
| 与 TX 完成同时发生 | 先核对控制器故障及当前请求归属，不能让同一笔发送既成功又失败。未确认的在途队首由 Drivers 按失败处理，后续队列保留，禁止 PORT 自动重发旧请求 |
| 恢复或复位 | [分发任务](../drivers/can/can_rx.c)通过 `hal_can_busoff_recovery(handle, 0U)` 发起或查询恢复，恢复中不重复发起。超时不取消硬件恢复。必要时复位再启动，成功复位保留配置和回调、清空硬件队列、回到停止态。恢复后重新挂接 RX |

## 10. 分阶段实施与后续集成

### 10.1 父仓执行顺序

开始时先检查 `git status --short`、`git log -1 --oneline` 和各层实际目录。若基线已更新，以现有公共头文件为准，重新核对第 12 节调用清单。保护工作区中已有改动，尤其是尚未跟踪的设计文档。建议按下表分批实现和验证。

| 阶段 | 交付内容 | 进入下一阶段的依据 |
|---|---|---|
| P1 配置与公共平台 | 两份独立板表、平台私有声明、临界区、IRQ、时间与资源检查 | 板表单独可编译，逻辑映射正确，未配置通道不访问 HAL，时基未就绪和回绕有测试 |
| P2 UART 中断 | UART 配置、手动 RX、托管 TX、轮询、复核与中止 | 在无 DMA 配置下双向收发，错误可停收再启动，终止只归还一次 |
| P3 DMA | 独占、映射、单次和循环、错误、阻断和安全停止 | 12 个 DMA 入口可链接，冲突和停稳测试通过，资源释放后可重新申请 |
| P4 UART DMA | RX 端点、半程/整轮/IDLE、TX DMA 和 TC | 接收跨尾不重不漏，迟到字节可补查，发送 DMA 完成不提前释放 |
| P5 CAN | 时序、RAM、过滤、端点、事件、Bus-Off 和恢复 | 经典 CAN 0～8 字节、硬件过滤、异步回调、溢出和恢复场景通过 |
| P6 交付复核 | 公共入口和能力矩阵、依赖检查、父仓回归、剩余硬件验证项 | 第 11 节逐项记录结果，提供新增文件、实际支持范围、构建与实测边界 |

注意 P2 的链接依赖。即使板表两个方向均禁用 DMA，现有 RX 前端仍静态引用 DMA 函数。可先使用仅测试目标可见的 DMA 替身，或提前实现 P3 的公共入口。真实目标链接时不得混入测试替身。未支持的可选模式要能被能力查询和错误码识别。

### 10.2 子仓联调时的启动顺序

以下只描述后续接口，不属于本轮父仓改动。现有 [main.c](../src/main.c#L81) 直接引用 NXP RTD、STM 和 eDMA，并在 HOST 后依次初始化 JY901S、SBUS 等。只更新 Board 和 HAL 无法直接运行该入口，空槽位会使 `Applications_Init()` 返回失败。

```text
启动和平台准备    复位 → 时钟 / GPIO / IRQ → 硬件微秒时基与 DMA 公共环境
调度前串行绑定    Uart_InitHardware(1) → UartRx_Init / UartTx_Init → UartRx_Start(1)
                 Can_Init(CAN_INSTANCE_0, …) → Can_Subscribe(…)
应用注册         仅创建已接线外设需要的任务，记录每个失败步骤
启动调度         vTaskStartScheduler()
运行期           RX 任务启动接收，CAN 分发任务启动与挂接，业务按就绪状态访问
```

图中运行期任务独立调度，应用不能假定两个外设的就绪先后。后续若需兼容旧 ST 工程，保留暖复位时钟恢复、`_sbrk` 和调度前日志。早期轮询输出应在 Drivers 接管 UART3 前完成交接，正常日志走 `UartTx_Submit`，同一路输入只由一个消费者读取。旧 `uart_protocol_*`、`canp_ops_t` 和 CLI 兼容转换放到后续集成任务，不引入当前 HAL。

### 10.3 构建、OS 与内存检查

| 项目 | 后续接入时要核对的条件 |
|---|---|
| 工具链和头文件 | 旧 ST 工程使用 StellarESDK 1.5.0 和 GNU Arm Embedded 10.3。按编译单元隔离 SDK 的 `uart.h`、`can.h` 与 `drivers/include/` 同名文件。应用的 `app/protocol/board_can.h` 和类型头 `bsp/board/include/board_can.h` 也要分开 |
| 中断归属 | 旧 `irq_numbers.h` 将 UART3、CAN1 Line0/Line1 映射到 `VectorDC`、`Vector190`、`Vector194`。旧 SDK 的 `uart_dev.c`、`can_dev.c` 已定义处理器。确认实际向量和驱动清单，每个入口仅有一个处理者。不得同时初始化两套控制器状态机 |
| FreeRTOS | 旧版本为 10.4.6。现有 [UART](../drivers/uart/uart_hw.h) 和 [CAN](../drivers/can/can_internal.h) 要求 `configNUMBER_OF_CORES == 1`。核查静态分配、`xTaskGetSchedulerState`、`xPortIsInsideInterrupt`、当前任务句柄及通知接口。不要把 OS 配置强行预包含到独立 HAL |
| 优先级冲突 | [应用 CAN 配置](../app/protocol/board_can.c#L33)使用 `rxTaskPriority = 5`，[Can_Init](../drivers/can/can.c#L35) 要求小于 `configMAX_PRIORITIES`。旧 ST 的值为 5，只允许 0～4。后续最小联调显式选有效任务优先级，完整接入再核算任务等级。NVIC 的 IRQ 优先级是另一套数值 |
| DMA 内存 | `app/uart_channels.h` 中的 `.mcal_bss_no_cacheable` 是原工程段名。核对 ST 链接文件、MPU、D-Cache、起始地址、对齐及实际 DMA 可达性，不能仅凭段名判断 |
| RAM 预算 | 旧 Debug map 中 Core1 RAM 为 128 KiB，FreeRTOS `ucHeap` 为 48 KiB，`__heap_end__ - __heap_base__` 仅 `0x1B40`，即 6976 字节。这个数值是旧布局留给 newlib 的范围，与 RTOS 可用堆不同。新目标需重新检查静态任务栈、报文池、队列、订阅者、系统栈和堆峰值 |

## 11. 验证计划与完成标准

### 11.1 分层验证，避免混淆验证结果

| 验证层 | 真实参与的组件 | 替代和检查方法 |
|---|---|---|
| 配置与绑定 | 新 Board、`uart_hw.c`、`can_hw.c` | 用 OS 和 HAL 替身记录实例、引脚、参数和失败次数，证明确实选中新表 |
| 硬件实现 | 新 SR5E1 PORT、公共头 | 用寄存器模型或可控外设替身注入 IRQ、时间、DMA 计数和 FDCAN 状态。覆盖只写清除位、自清位和 FIFO 确认副作用 |
| 驱动联调 | 真实 Drivers + 新 PORT | 使用目标工具链和相容的 RTOS 环境，核对符号、编译依赖、优先级和回调顺序。缺少 SDK 或内核时明确哪些测试尚未执行 |
| 实板 | 最终固件、收发器和接线 | 后续测波特率、位时序、引脚电平、总线恢复、缓存一致性、长时间丢包及 RAM 余量。仅主机通过不能替代实板结论 |

### 11.2 最小验收用例

| 编号 | 输入或操作 | 预期观察 |
|---|---|---|
| B01 | 编译新板、原板、示例板，分别检查头文件依赖 | 每个目标只使用自己的配置表。原文件无改动，新板 UART 表长 4、CAN 表长 1 |
| B02 | 依次请求 UART 0、1、2、3、4，重复请求 1 | 仅首次请求 1 成功，HAL 收到实例 3 和 PE10/PE9，其余请求不触发新的硬件初始化 |
| B03 | 请求 CAN 逻辑 0 和越界总线 1 | 0 传入物理 CAN1、PA5/PA4 和目标速率，1 返回参数错误 |
| P01 | 临界区嵌套、微秒计数跨回绕、零等待、未开时钟 | 保留中断原状态，无无限等待，返回值符合头文件 |
| U01 | RX 逐字节、突发、空读、环满、跨尾解析 | 空读立即结束，按顺序交付，满环统计丢弃的新字节 |
| U02 | 同时收发、启动中途失败、接收错误后停止再启动 | 正确回滚，旧数据不重复交付，另一方向仍可工作 |
| U03 | TX 立即回调、漏 TC 中断、重复终止、中止暂忙 | 不重发、不重复归还，未停稳的块保持占用 |
| D01 | RX/TX 复用同一 Stream、错误请求源、传输超容量 | 冲突可见，失败不破坏已有申请，回滚后可重试 |
| D02 | 半程与 IDLE 重叠、第 129 字节迟到、整轮回绕 | 稳定前返回忙，补查后每字节只入环一次 |
| D03 | DMA 故障仍有在途写入，连续两次 stop | 只通知一次待停稳错误，忙时不释放，确认后可重配 |
| C01 | 标准/扩展、ID 0、全收、重叠掩码、远程帧、DLC 0/8/9 | 精确过滤，标准和扩展分开，不交付远程帧，经典 9 字节拒绝 |
| C02 | 单帧接收、水位、FIFO 满与溢出、回调中重挂 | 水位不代替交付，溢出有统计，同一帧仅消费一次 |
| C03 | 重复或过期 tag、错误端点、TX 队列满、恢复后续发 | 旧事件不释放新请求，队列顺序及容量正确 |
| C04 | Bus-Off 与发送完成同时发生，恢复中再次故障 | 一笔仅终止一次，旧请求不自动重发，恢复后重新挂接 |
| R01 | 检查目标符号与依赖 | 每个 HAL 入口恰有一个实现，无 Board ↔ HAL 交叉引用，无 FreeRTOS 或 OSAL 未解析依赖，无重复 IRQ |

### 11.3 当前测试资产的限制

- [UART 主机用例](../test/uart_drivers/README.md)可复用注入场景。[测试清单](../test/uart_drivers/CMakeLists.txt)仍引用不存在的 `ring_buffer.c`，并缺 `common/` 头路径。实际 RingBuffer 为纯头文件。先准备隔离的测试编译清单，避免将历史脚本错误误判为 PORT 故障。
- [模拟内核配置](../test/uart_drivers/os/FreeRTOS.h)允许的 IRQ 数值为 5～15，直接用新板候选值 4 会失败。正向测试使用匹配目标范围的独立替身，保留原替身验证越界拒绝，不为适配测试擅改板卡资源。
- [CAN 脚本](../tests/can/run_tests.py)、[UART TX 脚本](../tests/uart_tx/run_tests.py)仍引用旧 `BSP/can` 或 `BSP/uart` 路径。[S32K396 仿真](../test/s32k396_uart/)依赖 NXP 寄存器模型。可借用用例思路，不能直接声明这些脚本验证了 SR5E1。

### 11.4 可复现检查

以下 PowerShell 片段在父仓根目录执行。第一个片段在 **第 4 节的两个头文件实际创建后** 检查其 C11 语法与表长。编译器路径可按实际安装位置调整。它不生成固件，也不验证引脚。

```powershell
$cc = 'C:\StellarStudio-7.0\SDKS\TOOLS-1.4.0\Toolchain\ARM\MINGW64_NT\10.3-2021.10\bin\arm-none-eabi-gcc.exe'
@'
#include "board_uart_config.h"
#include "board_can_config.h"
_Static_assert(BOARD_UART_COUNT == 4, "UART slot count");
_Static_assert(BOARD_CAN_COUNT == 1, "CAN slot count");
'@ | & $cc -x c -std=c11 -mcpu=cortex-m7 -mthumb -Wall -Wextra -Werror -fsyntax-only -Ibsp/board/include -Ibsp/board/zfevb_sr5e1e3 -
if ($LASTEXITCODE -ne 0) { throw 'Board check failed' }
```

第二个片段统计本基线的公共声明和 Drivers 的直接调用。它只反映源文件中的调用关系。实现后另用 `arm-none-eabi-nm --defined-only` 对完整的 PORT 对象集合逐名比对第 12 节，避免最终 ELF 的未使用段裁剪影响结果。检查编译生成的 `.d` 文件确认依赖方向。

```powershell
foreach ($unit in 'uart', 'dma', 'can') {
    $declared = rg -o --no-filename "^hal_status_t hal_${unit}_[a-z0-9_]+" "bsp/hal/include/hal_$unit.h" |
        ForEach-Object { $_.Split(' ')[1] } | Sort-Object -Unique
    $called = rg -o --no-filename "\bhal_${unit}_[a-z0-9_]+\(" drivers -g '*.c' |
        ForEach-Object { $_.TrimEnd('(') } | Sort-Object -Unique
    [pscustomobject]@{ Module = $unit; Declared = $declared.Count; Called = $called.Count }
}
git status --short
git diff --check
```

设计阶段已用 Arm GCC 10.3.1 将第 4 节两个示例从标准输入与现有 Board 类型头一同进行 C11 语法及表长断言检查。未构建 SR5E1 固件，未执行表中驱动回归或上板测试。新文件可能处于未跟踪状态，`git diff` 不显示其内容，交接前同时核对 `git status` 和实际文件。

## 12. 公共入口与文件归属

统计口径为当前公共头中的 `hal_status_t` 函数声明与 `drivers/` 下 C 文件中的直接调用。共 **86 个入口，46 个被 Drivers 直接调用**。每个入口都应能链接，优先完成现用路径。直接调用列也包含按配置才会执行的分支，能力声明必须与实现一致。其余入口仍需按头文件实现基本语义，确实无法实现的可选能力明确返回不支持。

| 模块 | 公共入口 | Drivers 直接调用 | 其他入口 |
|---|---:|---:|---:|
| UART | 35 | 17 | 18 |
| DMA | 12 | 10 | 2 |
| CAN | 39 | 19 | 20 |

### 12.1 UART

| 实现文件 | Drivers 直接调用 | 其他公共入口 |
|---|---|---|
| `sr5e1_uart_config.c` | `hal_uart_get_capabilities`、`hal_uart_init`、`hal_uart_deinit`、`hal_uart_register_callback` | `hal_uart_reset`、`hal_uart_set_baudrate`、`hal_uart_get_baudrate`、`hal_uart_get_config`、`hal_uart_unregister_callback` |
| `sr5e1_uart_poll.c` | — | `hal_uart_send_sync`、`hal_uart_receive_sync` |
| `sr5e1_uart_transfer.c` | `hal_uart_send_async`、`hal_uart_finish_tx`、`hal_uart_abort_tx` | `hal_uart_receive_async`、`hal_uart_abort_rx`、`hal_uart_set_tx_buffer`、`hal_uart_set_rx_buffer`、`hal_uart_get_tx_status`、`hal_uart_get_rx_status`、`hal_uart_get_tx_remaining`、`hal_uart_get_rx_remaining` |
| `sr5e1_uart_manual.c` | `hal_uart_enable_rx`、`hal_uart_disable_rx`、`hal_uart_read_data`、`hal_uart_enable_interrupt`、`hal_uart_disable_interrupt`、`hal_uart_get_status_flags`、`hal_uart_clear_status_flags`、`hal_uart_get_dma_endpoint`、`hal_uart_enable_dma_request`、`hal_uart_disable_dma_request` | `hal_uart_enable_tx`、`hal_uart_disable_tx`、`hal_uart_write_data` |

### 12.2 DMA

| 实现文件 | Drivers 直接调用 | 其他公共入口 |
|---|---|---|
| `sr5e1_dma.c` | `hal_dma_get_capabilities`、`hal_dma_init`、`hal_dma_deinit`、`hal_dma_config_channel`、`hal_dma_start`、`hal_dma_block_requests`、`hal_dma_stop`、`hal_dma_get_status`、`hal_dma_get_stable_remaining`、`hal_dma_register_callback` | `hal_dma_get_remaining`、`hal_dma_unregister_callback` |

### 12.3 CAN

| 实现文件 | Drivers 直接调用 | 其他公共入口 |
|---|---|---|
| `sr5e1_can.c` | `hal_can_get_capabilities`、`hal_can_init`、`hal_can_deinit`、`hal_can_reset`、`hal_can_start` | `hal_can_stop` |
| `sr5e1_can_config.c` | `hal_can_config_filter`、`hal_can_config_rx_buffer`、`hal_can_config_tx_buffer` | `hal_can_set_mode`、`hal_can_set_bitrate`、`hal_can_get_bitrate`、`hal_can_config_global_filter`、`hal_can_disable_filter` |
| `sr5e1_can_transfer.c` | `hal_can_send_buffer`、`hal_can_receive_buffer` | `hal_can_read_rx_buffer`、`hal_can_get_buffer_status`、`hal_can_abort_transfer` |
| `sr5e1_can_config.c` | `hal_can_config_rx_fifo`、`hal_can_set_fifo_watermark` | `hal_can_config_tx_fifo` |
| `sr5e1_can_transfer.c` | `hal_can_receive_fifo` | `hal_can_read_rx_fifo`、`hal_can_get_rx_fifo_level`、`hal_can_write_tx_fifo`、`hal_can_get_tx_fifo_free` |
| `sr5e1_can_events.c` | `hal_can_enable_interrupt`、`hal_can_get_status_flags`、`hal_can_clear_status_flags`、`hal_can_register_callback` | `hal_can_disable_interrupt`、`hal_can_unregister_callback` |
| `sr5e1_can.c` | `hal_can_get_bus_state`、`hal_can_busoff_recovery` | `hal_can_get_timestamp`、`hal_can_get_error_status`、`hal_can_clear_error_status`、`hal_can_get_error_counters` |

## 13. 下一次交付时的记录

每次完成一个阶段，在实施记录中保留以下信息，便于后续对话从实际进度继续。

- **基线与变更**　提交号、完成阶段、实际新增和修改的文件，以及原板、公共头和 Drivers 的差异检查结果。
- **能力清单**　各模块真实支持的实例、模式、引脚、DMA 方向与限制。逐项说明不支持的组合及返回值。
- **验证证据**　执行的命令、工具链、用例编号、结果和失败原因。区分语法检查、主机替身测试、寄存器仿真、交叉链接和实板结果。
- **遗留条件**　未核实的时钟、DMA Stream、IRQ 归属、内存段、收发器与接线。将子仓联调事项单独列出，不把它们计入父仓已完成功能。

### 4.3 拟新增 `bsp/board/zfevb_sr5e1e3/board_can_config.h`

```c
#ifndef BSP_BOARD_ZFEVB_SR5E1E3_CAN_CONFIG_H
#define BSP_BOARD_ZFEVB_SR5E1E3_CAN_CONFIG_H

#include "board_can.h"

static const board_can_config_t board_can_configs[] = {
    [0] = {
        .instance        = 1U,
        .tx_pin          = { .port = 0U, .pin = 5U },
        .rx_pin          = { .port = 0U, .pin = 4U },
        .irq_priority    = 4U,
        .rx_fifo_depth   = 20U,
        .protocol        = BOARD_CAN_CLASSIC,
        .nominal_bitrate = BOARD_CAN_BITRATE_1M,
        .data_bitrate    = BOARD_CAN_BITRATE_UNUSED
    }
};

#define BOARD_CAN_COUNT (sizeof(board_can_configs) / sizeof(board_can_configs[0]))
#endif
```

### 4.4 示例值的依据和待核对项

- **HOST 速率。** 460800 Bd 沿用旧 ST 控制台。接入原父仓的上位机工具时核对对端速率，必要时只调整新表和测试端。`idle_chars = 0` 选择外设默认值。
- **中断优先级。** 4 是旧 ST 的候选值。UART、其 RX DMA 和 CAN 中断须落在目标 RTOS 允许调用 `FromISR` 的范围。主机测试替身使用 5～15，见第 11 节。
- **FIFO 深度。** 20 帧是本方案的候选值，便于复用现有水位测试。依据第 9 节检查容量与硬件编码后才能定稿，不把旧板的能力当作新板实测结论。
- **启用 DMA。** 第 8 节的通道归属、内存属性和 IRQ 核实后，先用测试配置分别验证 RX DMA、TX DMA 及并发，再决定新板默认开启的方向。未确认前不写入假定的 Stream 号。

## 5. 文件级实施清单

板级配置共 2 个新文件，见第 4 节。下列 17 个拟新增的 PORT 文件直接放在 `bsp/hal/` 下。公共入口沿用 `hal_*`，平台私有函数使用 `SR5E1_` 前缀或文件内 `static`。同一固件只链接一套实现，避免同名符号和中断入口冲突。

| 文件 | 负责内容 | 需验证的边界 |
|---|---|---|
| `sr5e1_internal.h` | 私有临界区、IRQ、时间和就绪检查声明 | 不包含 Board、Drivers 或 OS 头 |
| `sr5e1_port.c` | PRIMASK、屏障、时基、引脚与 IRQ 归属 | 嵌套恢复、回绕、失败回滚 |
| `sr5e1_uart.h` | 静态句柄、实例路由、TX/RX 独立状态和回调上下文 | 同一实例只能有一个所有者 |
| `sr5e1_uart_config.c` | 能力、管脚、帧格式、分频、生命周期、注册回调 | 拒绝无效组合，初始化失败不遗留资源 |
| `sr5e1_uart_manual.c` | 手动收发器、RDR/TDR、中断掩码、清标志、DMA 端点 | 只操作手动方向，避免抢读 DMA 数据 |
| `sr5e1_uart_poll.c` | 同步收发、部分进度、整笔超时 | 零等待、线路 TC、无异步回调 |
| `sr5e1_uart_transfer.c` | 异步状态、UART ISR、托管 DMA、终止与复核 | 回调重入、丢中断、重复中止 |
| `sr5e1_dma.h` | 通道状态、物理映射、所有者和内部协作接口 | 同一 Stream 在所有路径中唯一 |
| `sr5e1_dma.c` | 通道申请、路由、搬运、快照、IRQ 和停止 | 循环重装、错误待停稳、缓冲区归还 |
| `sr5e1_can_internal.h` | CAN 句柄、端点、请求号、布局与事件状态 | 索引范围、请求生命周期和内存边界 |
| `sr5e1_can_platform.c` | FDCAN 实例、GPIO、时钟、IRQ 及 RAM 分区 | 不干扰其他实例和共享资源 |
| `sr5e1_can.c` | 启停、复位、总线状态、错误计数和恢复 | 停止态配置，恢复不重发旧请求 |
| `sr5e1_can_config.c` | 位时序、标准及扩展过滤表、Buffer/FIFO 布局 | 资源不足或过滤不可表达时明确失败 |
| `sr5e1_can_frame.c` | ID、帧类型、DLC、字节序与 RAM 元素编解码 | 经典帧长度 0～8，拒绝越界访问 |
| `sr5e1_can_transfer.c` | 异步提交、读取、FIFO 确认、中止和在途状态 | 一笔请求只终止一次 |
| `sr5e1_can_irq.c` | IRQ 快照、清标志、事件顺序和分发 | Bus-Off 与完成同时发生，防误清新事件 |
| `sr5e1_can_events.c` | 通知掩码、状态锁存、错误映射、回调注册 | 强制事件不受可选通知开关影响 |

## 6. 公共平台与 HAL 契约

### 6.1 私有平台接口

参考 [s32k396_port.c](../bsp/hal/s32k3/s32k396/s32k396_port.c) 和 [s32k396_internal.h](../bsp/hal/s32k3/s32k396/s32k396_internal.h)。以下名称为内部建议，不增加公共 API。

| 私有接口 | 设计要求 |
|---|---|
| `SR5E1_Lock / Unlock / Barrier` | 短临界区保存和恢复原 PRIMASK，必要时执行 DSB/ISB。退出时不无条件开中断，锁内不做长时间轮询 |
| `SR5E1_ValidPriority / EnableIrq / DisableIrq` | 校验 NVIC 位宽，保存本层接管的资源，先发布状态再开放中断。共享入口只处理自身来源 |
| `SR5E1_UartReady / DmaReady / CanReady` | 检查实例、时钟、管脚复用、请求路由及占用状态。对不支持的组合在写硬件前失败 |
| `SR5E1_TimeReady / NowUs` | 调度前可用的单调微秒计数。评估空闲的 TIM2 或 TIM5，避开旧工程的 TIM3 RGB 和 TIM_TS。明确计数频率、有效位宽与回绕条件 |

目标工程负责系统 PLL、启动向量、时钟基础环境和计时源准备。PORT 从实际内核时钟计算分频，不使用固定的 CPU 频率代替外设时钟。时基不可用时禁止进入无界等待。若采用 32 位微秒计数，约 71.6 分钟回绕一次，使用无符号差值并覆盖跨回绕测试。

### 6.2 所有外设共用的约束

1. 参数错误返回 `HAL_STATUS_INVALID_PARAM`，合法但无法实现的组合返回 `HAL_STATUS_NOT_SUPPORTED`。资源已占用返回 `HAL_STATUS_BUSY`，当前状态不允许操作返回 `HAL_STATUS_NOT_READY`。硬件或搬运故障使用 `HAL_STATUS_ERROR` 并保留错误详情。具体函数的例外以公共头文件为准。
2. 同步等待的 `timeout_us` 覆盖整次调用。0 只检查一次，无法立刻完成时按契约返回 `HAL_STATUS_WOULD_BLOCK`。非零预算耗尽返回 `HAL_STATUS_TIMEOUT`。失败时除明确的进度输出外不改写输出参数。
3. 配置指针只在调用期间有效。初始化先校验，依次申请资源和配置硬件，最后发布句柄。失败按相反顺序撤回本次申请，保留其他实例的状态。
4. 异步受理前写好缓冲区、长度、请求号和回调上下文。中断可能早于提交函数返回。启动失败不占用缓冲区，也不能产生该次回调。回调在 ISR 中执行，只使用接口明确允许的操作。
5. 进度事件不归还整个缓冲区。终止回调前先完成状态转换并归还所有权，允许回调内立即重挂。成功中止或复位后屏蔽旧请求的迟到事件，失败时继续保留缓冲区。不可用返回成功的空函数冒充能力。

## 7. UART PORT 详细设计

### 7.1 绑定与能力

`Uart_InitHardware(1)` 在调度器启动前读取 `board_uart_configs[1]`，通过 `hal_uart_get_capabilities(3, …)` 查询能力，再调用 `hal_uart_init(3, …)` 和 `hal_uart_register_callback()`。HAL 应静态保存实例、路由、实际速率、状态、回调和上下文，不依赖传入配置的后续生命周期。

| 方向 | Drivers 的选择 | PORT 必须满足 |
|---|---|---|
| RX 无 DMA | `HAL_UART_TRANSFER_MANUAL` | 支持 `RX_READY` 和 `RX_ERROR` 中断，能清错误。初始化后手动接收器、中断和 DMA 请求均关闭 |
| RX 有 DMA | 保持手动模式，`rx_dma_channel` 传 `HAL_UART_DMA_NONE` | 声明并实现 `HAL_UART_CAP_MANUAL_DMA`，提供 RX 端点和请求开关，支持 `RX_IDLE`、`RX_ERROR` 的中断和清除 |
| TX 无 DMA | `HAL_UART_TRANSFER_INTERRUPT` | HAL 托管装载和 TC 终止，支持异步提交、复核、中止 |
| TX 有 DMA | `HAL_UART_TRANSFER_DMA` | HAL 独占申请 TX 通道，处理 DMA 错误和 UART 线路完成 |
| 双向并行 | 同一路分别注册 RX、TX | `HAL_UART_CAP_FULL_DUPLEX` 只有能同时收发时才置位。停止一侧不得打断另一侧 |

`hal_uart_get_capabilities()` 的各选项掩码按枚举位值构造。当前 Drivers 可转换 7/8 位数据、1/2 位停止、无/奇/偶校验与 RTS/CTS 组合。HAL 应按 SR5E1 真正可表达的位宽、校验占位、流控引脚和反相能力逐项检查。读取波特率返回按实际时钟与分频计算的值。空闲阈值不能表达时明确拒绝，不能把任意 `idle_chars` 都当作一个字符。

### 7.2 RX 数据路径

```text
UART3 IRQ ── Uart_OnEvent ───────────────┐
DMA IRQ  ── Uart_OnRxDma ───────────────┤
                                         ▼
                               UART RX Frontend
                          字节中断读取 / DMA 增量采集
                                         │
                              RingBuffer 单写端
                                         │
                              UART RX Backend
                                         │
                       UartRx_Process → 应用解析器
```

1. 调度前用 `UART_RX_DEFINE` 提供静态存储并调用 `UartRx_Init()`。`UartRx_Start()` 只请求启动，实际开硬件由已注册 RX 任务调用 [UartRx_Process](../drivers/uart/rx/uart_rx.c) 推进。
2. [接收前端](../drivers/uart/rx/uart_rx_frontend.c)清标志、开 RX、排空旧字节。DMA 模式先启动 DMA，再开外设请求。最后开放 UART 中断并补查使能窗口内已经出现的状态。
3. 手动通知使用 `HAL_UART_EVENT_IRQ`，`count = 0`，`flags` 只携带已使能且触发的状态。按[现有回调](../drivers/uart/uart_callbacks.c)的错误、IDLE、就绪顺序处理。校验、帧错误、噪声、溢出分别映射到 `HAL_UART_ERR_*`。
4. 字符中断模式由 Drivers 调用 `hal_uart_read_data()` 排空，暂时无数据返回 `HAL_STATUS_WOULD_BLOCK`。DMA 正在搬运时 CPU 不抢读 RDR，HAL 不再维护 SDK 接收环。满环保留尚未消费的字节，Drivers 统计新丢弃字节。
5. [接收后端](../drivers/uart/rx/uart_rx_backend.c)在临界区内选择连续段，解析器在临界区外处理，返回后释放。停收时先阻断请求，待通道停稳、已交付段处理完毕后才清环。启动中途失败也走相同的回滚路径。

### 7.3 TX、轮询与终止

```text
UartTx_Submit → 空闲块队列 → 复制报文 → 就绪队列 → TX 任务
                                                   │
                                 hal_uart_send_async
                                     ├─ TX 空中断继续装载
                                     └─ DMA 完成后等待线路 TC
                                                   │
                             TX_COMPLETE / TX_ERROR → 归还块
```

- [发送任务](../drivers/uart/tx/uart_tx.c)使用 `UART_TX_DEFINE` 的静态报文池。单块最多 256 字节，`UartTx_Submit()` 成功表示已复制入队。不得在 HAL 重建同类队列或擅自重发。
- TX 寄存器可写、`HAL_UART_EVENT_TX_EMPTY` 和 DMA 完成均不能证明最后一个停止位已发出。确认 UART TC 后再上报一次 `HAL_UART_EVENT_TX_COMPLETE`。传输错误须在停止访问原缓冲区后报告 `HAL_UART_EVENT_TX_ERROR`。
- 等待超时后先由 `hal_uart_finish_tx()` 非阻塞复核。若全部字符已交硬件且 TC 成立，静默归还并屏蔽旧回调。仍未完成时，Drivers 视当前在途状态调用 `hal_uart_abort_tx()`。中止未确认则保留报文块，避免重复释放。若 ISR 已先完成，沿用该回调结果。
- 轮询同步方向仅在初始化为 `HAL_UART_TRANSFER_POLLING` 时使用，不复用已按托管中断配置的同一 TX 方向。超时返回已处理字符数，发送成功要求最后停止位完成。接收的精确长度和空闲结束条件分开处理。
- 旧 SDK 的 `Modules/Drivers/Comms/UART/src/uart.c` 在 `__uart_serve_interrupt` 末尾写回局部 CR1。新 PORT 不能让旧 ISR 再次消费 RDR 或覆盖回调中的中断变更。通过 ST 寄存器定义控制关键路径，复用前核查 SDK 调用是否隐含状态机。

## 8. DMA PORT 详细设计

### 8.1 通道映射和归属

```text
Board 的逻辑 DMA 通道 ──→ PORT 资源表 ──→ DMA 控制器 / Stream / IRQ
UART 的 DMA 端点 ───────→ 方向、地址和请求源校验 ──→ DMAMUX1
```

区分逻辑通道号、物理 Stream、外设请求号和中断号。UART3 RX 端点为 RDR 和请求 28，TX 端点为 TDR 和请求 29，数字取自旧版 `dmamux.h`。实现时优先使用实际 SDK 的 `DMAMUX1_UART3_RX` 和 `DMAMUX1_UART3_TX` 宏，核对目标版本。RX 与 TX 不得交换请求或访问方向。

旧工程 `BSP/bsp_spi_dma_config.h` 中 DMA2 Stream 0/1、2/3、4/5、6/7 分别预留给 SPI4、SPI1、SPI2、SPI3。具体启用情况由旧构建开关决定。新串口优先评估 DMA1 的空闲 Stream，须核对 DMAMUX 可达性、其他外设、共享 IRQ 和内存区域。当前不预设 Stream，也不修改任何 SPI 代码。

同一物理 Stream 的直接申请与 UART 托管申请使用同一所有权记录。重复申请返回 `HAL_STATUS_BUSY`。初始化失败只释放本次已取得的资源。释放前确认 IRQ、外设请求、在途访问和回调均已结束。

### 8.2 生命周期与错误

| 阶段 | 行为与返回约定 |
|---|---|
| 申请和配置 | `hal_dma_init` 成功进入 `IDLE`。配置方向、宽度、端点、模式、优先级和通知后进入 `READY`。UART RX 需要 8 位、外设到内存、循环、半程、剩余量和至少 256 个元素 |
| 启动 | 外设请求关闭时装载地址、元素数、路由和回调，清本通道旧标志，转 `RUNNING` 并启动。最后由所属外设一侧打开请求 |
| 进度 | 单次完成转 `COMPLETE`。循环模式的 `HALF` 和 `COMPLETE` 仅报告进度，不释放缓冲区。UART 与 RX DMA 使用相同 IRQ 优先级，避免两个写端互相抢占 |
| 阻断 | 先关 UART 中断与 DMA 请求，再用 `hal_dma_block_requests` 断开新请求，尝试关 RX。中断中不等待 Stream 停稳 |
| 停止 | 任务调用 `hal_dma_stop`。尚有访问或回调时返回 `BUSY`，稍后重试。成功后回到 `READY`，清除本次挂起事件，旧缓冲区可归还 |
| 故障 | 已停稳才报告 `HAL_DMA_EVENT_ERROR`。仅阻断时报告一次 `HAL_DMA_EVENT_ERROR_PENDING`，任务主动停稳，不能等待第二次通知。若状态为 `ERROR`，重新配置后才能再次启动 |

### 8.3 循环 DMA 的尾部与缓存

[接收前端](../drivers/uart/rx/uart_rx_frontend.c#L20)将半程、整轮、IDLE 的进度统一换算为 `end = (N - remaining) % N`。仅交付上次游标到本次位置的增量，跨尾拆成两段。剩余量按元素计，0 与重新装载后的位置都可能为 0。

- `hal_dma_get_stable_remaining()` 允许在 ISR 内调用。在途写入未稳或取样期间计数变化时返回 `HAL_STATUS_BUSY`，保留正常循环请求。驱动安排尾部补查，不能为了取得快照暂停每次接收。
- IDLE 可能先于最后一字节落入内存。例如在半程后第 129 字节迟到时，先返回忙，再通过补查交付一次。仅两次读取计数相同不能证明内存对 CPU 已可见，还要核对硬件在途状态和缓存属性。
- `N = 256`，460800 Bd、8N1 每字符 10 位，满速半圈约 2.78 ms，整圈约 5.56 ms。两次有效采集间隔必须小于整圈，否则单一位置快照无法区分原地未动与整圈覆盖。实板压测应记录最坏中断延迟。
- [UART 静态存储](../drivers/include/uart_storage.h)将 256 字节 RX DMA 区和 TX 数据按 32 字节对齐，软件环与 DMA 区分离。优先将循环区放在 DMA 可达且非缓存或硬件一致的内存。若需显式维护缓存，交接区须独占相关缓存行，TX 在设备读取前清理，RX 在 CPU 读取已完成区前按平台规则失效。对齐或段名本身不保证一致性。

## 9. CAN PORT 详细设计

### 9.1 参数、过滤和 Message RAM

首版目标为 CAN1、经典 CAN 1 Mbit/s、正常模式、TX Buffer 0、RX FIFO0。首版不启用 CAN FD/BRS，`CAN_ENABLE_FD` 要在 Drivers 与所有调用方保持一致。现有 [can_storage.h](../drivers/include/can_storage.h) 的经典帧占 16 字节，启用 FD 时占 72 字节。

- 从实际 FDCAN 内核时钟推导预分频、时间段、采样点和 SJW。名义位速率为 `fCAN / (预分频 × (1 + TSEG1 + TSEG2))`。将真实时间段参数与寄存器编码分开，校验可表达范围及实测速率。
- `hal_can_init()` 成功后处于停止态，默认拒收未匹配帧。按[硬件绑定](../drivers/can/can_hw.c)要求，先注册回调并配置 Buffer/FIFO，再逐项设置过滤器和通知，最后才启动控制器。
- `rx_fifo_depth > 0` 时规则汇入 FIFO0，启用溢出通知。如果声明支持水位且深度至少 6 帧，Drivers 设置水位 6。`rx_fifo_depth = 0` 时每条规则占独立接收邮箱，现驱动上限为 3。不能精确表达目标路由时返回 `HAL_STATUS_NOT_SUPPORTED`。
- 标准 ID 11 位，扩展 ID 29 位。规则区分 ID 类型，掩码位 1 表示参与比较，最小索引优先。上层规则包含 `CAN_EFF_FLAG` 和 `CAN_RTR_FLAG`，Drivers 转换为 HAL ID 类型和掩码。不要把应用地址写入 HAL。丢弃非目标远程帧，不能宽化订阅条件。
- 布局以实例分区为界，按实际元素大小、数量、对齐和地址编码检查溢出及重叠。经典帧每个元素按 8 字节头和 8 字节载荷估算。若仅使用 2 条扩展规则、20 个 FIFO 元素、1 个 TX 元素，数据区约 `2 × 8 + 20 × 16 + 1 × 16 = 352` 字节。额外规则、预留区、对齐与事件区另计。此估算不能代替最终布局校验。
- 旧 SDK `Modules/Drivers/Comms/CAN/src/can.c` 的 `can_lld_set_filter` 拒绝双零参数，`can_lld_transmit` 会将转换结果为 0 的 DLC 拒绝。对全收规则、精确 ID 0 和 DLC 0 分别验证，必要时由 PORT 编程过滤表与 TX 元素。每次只读取并确认一帧，避免 SDK ISR 和新 HAL 重复出队。

### 9.2 启动与数据路径

```text
调度前   Can_Init → CanHw_Init → 停止态配置 → Can_Subscribe
调度后   Can_RxTask → hal_can_start → CanRx_Arm → 开放收发

发送     Can_Write → 32 帧软件 FIFO → TX Buffer 0 → 完成中断续发
接收     FIFO0 → 带 tag 的 RX 完成 → 复制并重新挂接 → 32 帧 RX 队列
         → 分发任务 → 各订阅者独立队列 → Can_Read
```

[can_internal.h](../drivers/can/can_internal.h) 中每条逻辑总线最多 8 个订阅者，收发队列各 32 帧，分发任务栈 512 字，单次硬件启动或复位预算 10000 µs。`Can_Write` 成功表示驱动已受理帧副本。HAL 只跟踪硬件端点和在途请求，软件 FIFO 与订阅归 Drivers 管理。应用的 [BoardCan_Init](../app/protocol/board_can.c) 根据当前模式提供两条扩展帧规则，独立总线联调需选择能命中的测试 ID。

### 9.3 请求号、事件与恢复

| 情况 | PORT 行为 |
|---|---|
| 接受异步请求 | 同一实例在途 `tag` 非零且唯一。每个 MB 或 RX FIFO 至多一笔接收。已有帧也须按 ISR 回调契约交付 |
| 单笔完成或错误 | 回调携带原 `tag` 和准确端点。先归还帧并撤销旧绑定，再允许 [Can_Callback](../drivers/can/can_callbacks.c) 立即重挂或续发。旧回调返回后不能把新请求清除 |
| 水位、可读、溢出、总线错误 | 一次回调一个事件，`tag = 0`。通知本身不消费帧。只有 `HAL_CAN_EVENT_RX_COMPLETE` 表示本次成功交付。自动重发期间的总线错误不等于单笔失败 |
| Bus-Off | 控制器事件源为 `HAL_CAN_CONTROLLER`、索引 0。一次终止并归还全部在途帧，只发一次 `BUS_OFF`，不再逐笔通知。单笔终止和 Bus-Off 均由 HAL 强制管理 |
| 与 TX 完成同时发生 | 先核对控制器故障及当前请求归属，不能让同一笔发送既成功又失败。未确认的在途队首由 Drivers 按失败处理，后续队列保留，禁止 PORT 自动重发旧请求 |
| 恢复或复位 | [分发任务](../drivers/can/can_rx.c)通过 `hal_can_busoff_recovery(handle, 0U)` 发起或查询恢复，恢复中不重复发起。超时不取消硬件恢复。必要时复位再启动，成功复位保留配置和回调、清空硬件队列、回到停止态。恢复后重新挂接 RX |

## 10. 分阶段实施与后续集成

### 10.1 父仓执行顺序

开始时先检查 `git status --short`、`git log -1 --oneline` 和各层实际目录。若基线已更新，以现有公共头文件为准，重新核对第 12 节调用清单。保护工作区中已有改动，尤其是尚未跟踪的设计文档。建议按下表分批实现和验证。

| 阶段 | 交付内容 | 进入下一阶段的依据 |
|---|---|---|
| P1 配置与公共平台 | 两份独立板表、平台私有声明、临界区、IRQ、时间与资源检查 | 板表单独可编译，逻辑映射正确，未配置通道不访问 HAL，时基未就绪和回绕有测试 |
| P2 UART 中断 | UART 配置、手动 RX、托管 TX、轮询、复核与中止 | 在无 DMA 配置下双向收发，错误可停收再启动，终止只归还一次 |
| P3 DMA | 独占、映射、单次和循环、错误、阻断和安全停止 | 12 个 DMA 入口可链接，冲突和停稳测试通过，资源释放后可重新申请 |
| P4 UART DMA | RX 端点、半程/整轮/IDLE、TX DMA 和 TC | 接收跨尾不重不漏，迟到字节可补查，发送 DMA 完成不提前释放 |
| P5 CAN | 时序、RAM、过滤、端点、事件、Bus-Off 和恢复 | 经典 CAN 0～8 字节、硬件过滤、异步回调、溢出和恢复场景通过 |
| P6 交付复核 | 公共入口和能力矩阵、依赖检查、父仓回归、剩余硬件验证项 | 第 11 节逐项记录结果，提供新增文件、实际支持范围、构建与实测边界 |

注意 P2 的链接依赖。即使板表两个方向均禁用 DMA，现有 RX 前端仍静态引用 DMA 函数。可先使用仅测试目标可见的 DMA 替身，或提前实现 P3 的公共入口。真实目标链接时不得混入测试替身。未支持的可选模式要能被能力查询和错误码识别。

### 10.2 子仓联调时的启动顺序

以下只描述后续接口，不属于本轮父仓改动。现有 [main.c](../src/main.c#L81) 直接引用 NXP RTD、STM 和 eDMA，并在 HOST 后依次初始化 JY901S、SBUS 等。只更新 Board 和 HAL 无法直接运行该入口，空槽位会使 `Applications_Init()` 返回失败。

```text
启动和平台准备    复位 → 时钟 / GPIO / IRQ → 硬件微秒时基与 DMA 公共环境
调度前串行绑定    Uart_InitHardware(1) → UartRx_Init / UartTx_Init → UartRx_Start(1)
                 Can_Init(CAN_INSTANCE_0, …) → Can_Subscribe(…)
应用注册         仅创建已接线外设需要的任务，记录每个失败步骤
启动调度         vTaskStartScheduler()
运行期           RX 任务启动接收，CAN 分发任务启动与挂接，业务按就绪状态访问
```

图中运行期任务独立调度，应用不能假定两个外设的就绪先后。后续若需兼容旧 ST 工程，保留暖复位时钟恢复、`_sbrk` 和调度前日志。早期轮询输出应在 Drivers 接管 UART3 前完成交接，正常日志走 `UartTx_Submit`，同一路输入只由一个消费者读取。旧 `uart_protocol_*`、`canp_ops_t` 和 CLI 兼容转换放到后续集成任务，不引入当前 HAL。

### 10.3 构建、OS 与内存检查

| 项目 | 后续接入时要核对的条件 |
|---|---|
| 工具链和头文件 | 旧 ST 工程使用 StellarESDK 1.5.0 和 GNU Arm Embedded 10.3。按编译单元隔离 SDK 的 `uart.h`、`can.h` 与 `drivers/include/` 同名文件。应用的 `app/protocol/board_can.h` 和类型头 `bsp/board/include/board_can.h` 也要分开 |
| 中断归属 | 旧 `irq_numbers.h` 将 UART3、CAN1 Line0/Line1 映射到 `VectorDC`、`Vector190`、`Vector194`。旧 SDK 的 `uart_dev.c`、`can_dev.c` 已定义处理器。确认实际向量和驱动清单，每个入口仅有一个处理者。不得同时初始化两套控制器状态机 |
| FreeRTOS | 旧版本为 10.4.6。现有 [UART](../drivers/uart/uart_hw.h) 和 [CAN](../drivers/can/can_internal.h) 要求 `configNUMBER_OF_CORES == 1`。核查静态分配、`xTaskGetSchedulerState`、`xPortIsInsideInterrupt`、当前任务句柄及通知接口。不要把 OS 配置强行预包含到独立 HAL |
| 优先级冲突 | [应用 CAN 配置](../app/protocol/board_can.c#L33)使用 `rxTaskPriority = 5`，[Can_Init](../drivers/can/can.c#L35) 要求小于 `configMAX_PRIORITIES`。旧 ST 的值为 5，只允许 0～4。后续最小联调显式选有效任务优先级，完整接入再核算任务等级。NVIC 的 IRQ 优先级是另一套数值 |
| DMA 内存 | `app/uart_channels.h` 中的 `.mcal_bss_no_cacheable` 是原工程段名。核对 ST 链接文件、MPU、D-Cache、起始地址、对齐及实际 DMA 可达性，不能仅凭段名判断 |
| RAM 预算 | 旧 Debug map 中 Core1 RAM 为 128 KiB，FreeRTOS `ucHeap` 为 48 KiB，`__heap_end__ - __heap_base__` 仅 `0x1B40`，即 6976 字节。这个数值是旧布局留给 newlib 的范围，与 RTOS 可用堆不同。新目标需重新检查静态任务栈、报文池、队列、订阅者、系统栈和堆峰值 |

## 11. 验证计划与完成标准

### 11.1 分层验证，避免混淆验证结果

| 验证层 | 真实参与的组件 | 替代和检查方法 |
|---|---|---|
| 配置与绑定 | 新 Board、`uart_hw.c`、`can_hw.c` | 用 OS 和 HAL 替身记录实例、引脚、参数和失败次数，证明确实选中新表 |
| 硬件实现 | 新 SR5E1 PORT、公共头 | 用寄存器模型或可控外设替身注入 IRQ、时间、DMA 计数和 FDCAN 状态。覆盖只写清除位、自清位和 FIFO 确认副作用 |
| 驱动联调 | 真实 Drivers + 新 PORT | 使用目标工具链和相容的 RTOS 环境，核对符号、编译依赖、优先级和回调顺序。缺少 SDK 或内核时明确哪些测试尚未执行 |
| 实板 | 最终固件、收发器和接线 | 后续测波特率、位时序、引脚电平、总线恢复、缓存一致性、长时间丢包及 RAM 余量。仅主机通过不能替代实板结论 |

### 11.2 最小验收用例

| 编号 | 输入或操作 | 预期观察 |
|---|---|---|
| B01 | 编译新板、原板、示例板，分别检查头文件依赖 | 每个目标只使用自己的配置表。原文件无改动，新板 UART 表长 4、CAN 表长 1 |
| B02 | 依次请求 UART 0、1、2、3、4，重复请求 1 | 仅首次请求 1 成功，HAL 收到实例 3 和 PE10/PE9，其余请求不触发新的硬件初始化 |
| B03 | 请求 CAN 逻辑 0 和越界总线 1 | 0 传入物理 CAN1、PA5/PA4 和目标速率，1 返回参数错误 |
| P01 | 临界区嵌套、微秒计数跨回绕、零等待、未开时钟 | 保留中断原状态，无无限等待，返回值符合头文件 |
| U01 | RX 逐字节、突发、空读、环满、跨尾解析 | 空读立即结束，按顺序交付，满环统计丢弃的新字节 |
| U02 | 同时收发、启动中途失败、接收错误后停止再启动 | 正确回滚，旧数据不重复交付，另一方向仍可工作 |
| U03 | TX 立即回调、漏 TC 中断、重复终止、中止暂忙 | 不重发、不重复归还，未停稳的块保持占用 |
| D01 | RX/TX 复用同一 Stream、错误请求源、传输超容量 | 冲突可见，失败不破坏已有申请，回滚后可重试 |
| D02 | 半程与 IDLE 重叠、第 129 字节迟到、整轮回绕 | 稳定前返回忙，补查后每字节只入环一次 |
| D03 | DMA 故障仍有在途写入，连续两次 stop | 只通知一次待停稳错误，忙时不释放，确认后可重配 |
| C01 | 标准/扩展、ID 0、全收、重叠掩码、远程帧、DLC 0/8/9 | 精确过滤，标准和扩展分开，不交付远程帧，经典 9 字节拒绝 |
| C02 | 单帧接收、水位、FIFO 满与溢出、回调中重挂 | 水位不代替交付，溢出有统计，同一帧仅消费一次 |
| C03 | 重复或过期 tag、错误端点、TX 队列满、恢复后续发 | 旧事件不释放新请求，队列顺序及容量正确 |
| C04 | Bus-Off 与发送完成同时发生，恢复中再次故障 | 一笔仅终止一次，旧请求不自动重发，恢复后重新挂接 |
| R01 | 检查目标符号与依赖 | 每个 HAL 入口恰有一个实现，无 Board ↔ HAL 交叉引用，无 FreeRTOS 或 OSAL 未解析依赖，无重复 IRQ |

### 11.3 当前测试资产的限制

- [UART 主机用例](../test/uart_drivers/README.md)可复用注入场景。[测试清单](../test/uart_drivers/CMakeLists.txt)仍引用不存在的 `ring_buffer.c`，并缺 `common/` 头路径。实际 RingBuffer 为纯头文件。先准备隔离的测试编译清单，避免将历史脚本错误误判为 PORT 故障。
- [模拟内核配置](../test/uart_drivers/os/FreeRTOS.h)允许的 IRQ 数值为 5～15，直接用新板候选值 4 会失败。正向测试使用匹配目标范围的独立替身，保留原替身验证越界拒绝，不为适配测试擅改板卡资源。
- [CAN 脚本](../tests/can/run_tests.py)、[UART TX 脚本](../tests/uart_tx/run_tests.py)仍引用旧 `BSP/can` 或 `BSP/uart` 路径。[S32K396 仿真](../test/s32k396_uart/)依赖 NXP 寄存器模型。可借用用例思路，不能直接声明这些脚本验证了 SR5E1。

### 11.4 可复现检查

以下 PowerShell 片段在父仓根目录执行。第一个片段在 **第 4 节的两个头文件实际创建后** 检查其 C11 语法与表长。编译器路径可按实际安装位置调整。它不生成固件，也不验证引脚。

```powershell
$cc = 'C:\StellarStudio-7.0\SDKS\TOOLS-1.4.0\Toolchain\ARM\MINGW64_NT\10.3-2021.10\bin\arm-none-eabi-gcc.exe'
@'
#include "board_uart_config.h"
#include "board_can_config.h"
_Static_assert(BOARD_UART_COUNT == 4, "UART slot count");
_Static_assert(BOARD_CAN_COUNT == 1, "CAN slot count");
'@ | & $cc -x c -std=c11 -mcpu=cortex-m7 -mthumb -Wall -Wextra -Werror -fsyntax-only -Ibsp/board/include -Ibsp/board/zfevb_sr5e1e3 -
if ($LASTEXITCODE -ne 0) { throw 'Board check failed' }
```

第二个片段统计本基线的公共声明和 Drivers 的直接调用。它只反映源文件中的调用关系。实现后另用 `arm-none-eabi-nm --defined-only` 对完整的 PORT 对象集合逐名比对第 12 节，避免最终 ELF 的未使用段裁剪影响结果。检查编译生成的 `.d` 文件确认依赖方向。

```powershell
foreach ($unit in 'uart', 'dma', 'can') {
    $declared = rg -o --no-filename "^hal_status_t hal_${unit}_[a-z0-9_]+" "bsp/hal/include/hal_$unit.h" |
        ForEach-Object { $_.Split(' ')[1] } | Sort-Object -Unique
    $called = rg -o --no-filename "\bhal_${unit}_[a-z0-9_]+\(" drivers -g '*.c' |
        ForEach-Object { $_.TrimEnd('(') } | Sort-Object -Unique
    [pscustomobject]@{ Module = $unit; Declared = $declared.Count; Called = $called.Count }
}
git status --short
git diff --check
```

设计阶段已用 Arm GCC 10.3.1 将第 4 节两个示例从标准输入与现有 Board 类型头一同进行 C11 语法及表长断言检查。未构建 SR5E1 固件，未执行表中驱动回归或上板测试。新文件可能处于未跟踪状态，`git diff` 不显示其内容，交接前同时核对 `git status` 和实际文件。

## 12. 公共入口与文件归属

统计口径为当前公共头中的 `hal_status_t` 函数声明与 `drivers/` 下 C 文件中的直接调用。共 **86 个入口，46 个被 Drivers 直接调用**。每个入口都应能链接，优先完成现用路径。直接调用列也包含按配置才会执行的分支，能力声明必须与实现一致。其余入口仍需按头文件实现基本语义，确实无法实现的可选能力明确返回不支持。

| 模块 | 公共入口 | Drivers 直接调用 | 其他入口 |
|---|---:|---:|---:|
| UART | 35 | 17 | 18 |
| DMA | 12 | 10 | 2 |
| CAN | 39 | 19 | 20 |

### 12.1 UART

| 实现文件 | Drivers 直接调用 | 其他公共入口 |
|---|---|---|
| `sr5e1_uart_config.c` | `hal_uart_get_capabilities`、`hal_uart_init`、`hal_uart_deinit`、`hal_uart_register_callback` | `hal_uart_reset`、`hal_uart_set_baudrate`、`hal_uart_get_baudrate`、`hal_uart_get_config`、`hal_uart_unregister_callback` |
| `sr5e1_uart_poll.c` | — | `hal_uart_send_sync`、`hal_uart_receive_sync` |
| `sr5e1_uart_transfer.c` | `hal_uart_send_async`、`hal_uart_finish_tx`、`hal_uart_abort_tx` | `hal_uart_receive_async`、`hal_uart_abort_rx`、`hal_uart_set_tx_buffer`、`hal_uart_set_rx_buffer`、`hal_uart_get_tx_status`、`hal_uart_get_rx_status`、`hal_uart_get_tx_remaining`、`hal_uart_get_rx_remaining` |
| `sr5e1_uart_manual.c` | `hal_uart_enable_rx`、`hal_uart_disable_rx`、`hal_uart_read_data`、`hal_uart_enable_interrupt`、`hal_uart_disable_interrupt`、`hal_uart_get_status_flags`、`hal_uart_clear_status_flags`、`hal_uart_get_dma_endpoint`、`hal_uart_enable_dma_request`、`hal_uart_disable_dma_request` | `hal_uart_enable_tx`、`hal_uart_disable_tx`、`hal_uart_write_data` |

### 12.2 DMA

| 实现文件 | Drivers 直接调用 | 其他公共入口 |
|---|---|---|
| `sr5e1_dma.c` | `hal_dma_get_capabilities`、`hal_dma_init`、`hal_dma_deinit`、`hal_dma_config_channel`、`hal_dma_start`、`hal_dma_block_requests`、`hal_dma_stop`、`hal_dma_get_status`、`hal_dma_get_stable_remaining`、`hal_dma_register_callback` | `hal_dma_get_remaining`、`hal_dma_unregister_callback` |

### 12.3 CAN

| 实现文件 | Drivers 直接调用 | 其他公共入口 |
|---|---|---|
| `sr5e1_can.c` | `hal_can_get_capabilities`、`hal_can_init`、`hal_can_deinit`、`hal_can_reset`、`hal_can_start` | `hal_can_stop` |
| `sr5e1_can_config.c` | `hal_can_config_filter`、`hal_can_config_rx_buffer`、`hal_can_config_tx_buffer` | `hal_can_set_mode`、`hal_can_set_bitrate`、`hal_can_get_bitrate`、`hal_can_config_global_filter`、`hal_can_disable_filter` |
| `sr5e1_can_transfer.c` | `hal_can_send_buffer`、`hal_can_receive_buffer` | `hal_can_read_rx_buffer`、`hal_can_get_buffer_status`、`hal_can_abort_transfer` |
| `sr5e1_can_config.c` | `hal_can_config_rx_fifo`、`hal_can_set_fifo_watermark` | `hal_can_config_tx_fifo` |
| `sr5e1_can_transfer.c` | `hal_can_receive_fifo` | `hal_can_read_rx_fifo`、`hal_can_get_rx_fifo_level`、`hal_can_write_tx_fifo`、`hal_can_get_tx_fifo_free` |
| `sr5e1_can_events.c` | `hal_can_enable_interrupt`、`hal_can_get_status_flags`、`hal_can_clear_status_flags`、`hal_can_register_callback` | `hal_can_disable_interrupt`、`hal_can_unregister_callback` |
| `sr5e1_can.c` | `hal_can_get_bus_state`、`hal_can_busoff_recovery` | `hal_can_get_timestamp`、`hal_can_get_error_status`、`hal_can_clear_error_status`、`hal_can_get_error_counters` |

## 13. 下一次交付时的记录

每次完成一个阶段，在实施记录中保留以下信息，便于后续对话从实际进度继续。

- **基线与变更**　提交号、完成阶段、实际新增和修改的文件，以及原板、公共头和 Drivers 的差异检查结果。
- **能力清单**　各模块真实支持的实例、模式、引脚、DMA 方向与限制。逐项说明不支持的组合及返回值。
- **验证证据**　执行的命令、工具链、用例编号、结果和失败原因。区分语法检查、主机替身测试、寄存器仿真、交叉链接和实板结果。
- **遗留条件**　未核实的时钟、DMA Stream、IRQ 归属、内存段、收发器与接线。将子仓联调事项单独列出，不把它们计入父仓已完成功能。

# SR5E1 SPI HAL 设计方案

> 实施稿 v1 · 适用于 SR5E1E3、FreeRTOS、四线 SPI 主机。工作区已加入 HAL 后端选择、FIFO 流水轮询和可配置的双向 DMA 同步传输。目标板编译、DMA 内存可达性、实时时序和性能尚未验证。独立 SPI 数据中断及异步队列仍未实现。

**首版按 FIFO 轮询和可选双向 DMA 落地。** DMA 控制器能力、Stream 和 DMAMUX 请求由 BSP 为 SPI1～SPI4 分别配置，HAL 不按逻辑设备编号假定 DMA 分配。当前 SR5E1E3 工程在 `SOC/SR5E1E3_code/driver_code/platform.mk` 中将 SPI4 设为默认分配对象，以覆盖 LAN8651 的长数据段。构建时可启用任意组合。当前板级逻辑设备只接出 SPI1 和 SPI4，SPI2、SPI3 的 DMA 资源配置已包含在内，实际传输还需要补齐对应的引脚和逻辑设备映射。SPI1 上的 FRAM 仍显式使用 FIFO 轮询，直到设备策略另行调整。独立 SPI 数据中断后端留待有实际需求时再启用。

`BSP_SPI1_DMA_ENABLE` 至 `BSP_SPI4_DMA_ENABLE` 是 DMA 配置，`BSP_SPI1_INSTANCE_ENABLE` 至 `BSP_SPI4_INSTANCE_ENABLE` 是外设实例配置，取值均为 `0` 或 `1`。默认构建会根据 `LANDTOWER_NET_SPI_INSTANCE` 自动打开对应的网络 SPI 实例和 DMA，仍可在 make 命令行显式覆盖。SPI 信号引脚按物理实例描述在 `BSP/bsp_board_pinmux.h`，设备映射只选择控制器实例和设备级 CS/IRQ/RESET。这样 LAN8651 选择 SPI2 时不会把 SPI2 的 SCK/MISO/MOSI 定义在 LAN 驱动中。Stream ID 与 DMAMUX 请求映射在 `BSP/bsp_spi_dma_config.h` 中。启用表示该物理控制器允许驱动请求资源，当前已接入 HAL 的逻辑设备会在配置时启用对应信号引脚，并在传输准备阶段成对申请 DMA Stream。多个控制器同时启用时，BSP 校验四个映射中的 Stream 冲突。

LAN8651 的控制器可通过 `LANDTOWER_NET_SPI_INSTANCE=2` 或 `4` 选择。选择 SPI2 时，BSP 使用项目 `Config.gpio` 中的 PG11 SCK、PF2 MISO、PF3 MOSI，软件片选仍使用 PG8。切换控制器时会默认启用目标 SPI 实例和对应 DMA，也可以显式关闭 DMA。CAN1 和 UART3 也有独立的实例开关，驱动初始化时请求对应 pinmux 资源。当前 `Config.gpio` 仍会在板启动阶段初始化其中声明的默认 GPIO，这是兼容过渡，不能把它当作运行时资源占用检查的替代。

| 应用要决定的事 | 可选项 | 谁负责实现 |
| --- | --- | --- |
| 要发送或保留哪些数据 | 单发、单收、同时收发、分段组合 | 应用提供有效缓冲区，BSP 处理缺失的方向 |
| 谁搬运数据 | `AUTO`、`POLLING`、`IRQ`、`DMA` | HAL 按设备策略和 BSP 能力选择，BSP 操作硬件 |
| 什么时候把控制权交回应用 | 同步调用、异步提交 | HAL 负责调度及完成通知 |

这三个选择彼此独立。例如 `recv + DMA + 同步` 会让任务睡眠，硬件同时发送填充值并接收数据。`transfer + IRQ + 异步` 则由 SPI 中断搬运数据，完成后再通知应用。**DMA 使用完成中断时，后端仍归类为 DMA。**

## 1. 当前实现与性能瓶颈

### 1.1 一帧 8 位数据的实际路径

现有 [HAL 单段接口](../HAL/landtower_hal_spi.c#L435) 在调用栈上构造消息，交给 [hal_spi_xfer_chain](../HAL/landtower_hal_spi.c#L252) 处理控制器锁、配置和片选。[BSP 轮询循环](../SOC/SR5E1E3_code/BSP/bsp_spi_port.c#L216) 每写一帧就等待读回一帧。以 SPI4 为例，图中实线表示数据，虚线表示控制或计数。

```text
应用 RAM           HAL 核心                 BSP / CPU                    SPI4 硬件

tx[i] ───────► message.send_buf ─────► 等 SR.TXE=1，写 DR[7:0] ───► TX FIFO
                                                                         │ 自动出队
                                                                         ▼
                                      SCK 产生 8 个时钟周期       发送移位 ──MOSI──► 从机
                                                                 接收移位 ◄─MISO── 从机
                                                                         │ 满 8 位
                                                                         ▼
rx[i] ◄─────── message.recv_buf ◄───── 等 SR.RXNE=1，读 DR[7:0] ◄── RX FIFO

完成字节数 ◄┄┄ segment.transferred ◄┄┄ 读完该帧后加 1，进入下一轮
CS          ┄┄ cs_take / cs_release ┄► GPIO 操作，当前代码在末帧后等 SR.BSY=0 再撤选
```

消息中存放的是指针，数据直接在调用者缓冲区和 `DR` 之间搬运。`transferred` 只记录进度。全双工下 MOSI 与 MISO 共用这 8 个时钟周期，收发各 1 字节只计完成 1 字节。

| 寄存器 | SPI4 地址 | 当前配置或含义 |
| --- | --- | --- |
| `CR1` | `0x42006000` | `MSTR=1`、`SSM=SSI=1`、`BIDIMODE=RXONLY=0`，`BR` 选择分频，`SPE` 使能 |
| `CR2` | `0x42006004` | 8 位配置 `DS=7, FRXTH=1`，16 位配置 `DS=15, FRXTH=0` |
| `SR` | `0x42006008` | `TXE/RXNE` 决定读写时机，`FTLVL/FRLVL` 表示 FIFO 水位，`BSY` 表示忙状态 |
| `DR` | `0x4200600C` | 写入 TX FIFO，读取 RX FIFO。8 位模式用 `volatile uint8_t` 访问，防止一次打包两帧 |

SPI1 基址为 `0x42005C00`，寄存器偏移相同。16 位模式现有代码按 `uint16_t` 处理内存数据，直接访问声明为 `uint32_t` 的 `DR`，只使用低 16 位。目标实现明确指定半字访问，并用反汇编和波形确认每次只搬一帧。

### 1.2 FIFO 能存多少，为什么当前代码用不满

按 [RM0483 Rev 6](https://www.st.com/resource/en/reference_manual/rm0483-sr5e1x-32bit-arm-cortexm7-architecture-microcontroller-for-electrical-vehicle-applications-stmicroelectronics.pdf) 的 SPI FIFO、数据打包与状态位说明，**TX 和 RX 各有 32 位存储**。按 8 位帧理解为各 4 个字节槽是正确的。可连续写入多少帧还取决于访问宽度和 `TXE` 阈值。

| 帧宽 | 每侧物理容量 | 每次写都检查 `TXE` 时的 TX FIFO 排队上限 | RXNE 触发门限 |
| --- | --- | --- | --- |
| 8 位 | 4 帧 | 3 帧。水位不高于一半时 `TXE=1`，写入第 3 字节后会撤销 | 1 字节 |
| 16 位 | 2 帧 | 2 帧 | 2 字节 |

移位寄存器可能同时取走一帧，因此 FIFO 水位和软件累计写入量是两个数。当前循环只有一帧尚未读回，CPU 在每一帧之间都要等 `RXNE`、读数、更新计数、再等 `TXE`。这会增加 SCK 空隙，并占用执行任务的 CPU 时间。

### 1.3 当前板级负载

两端均为 Mode 0、8 位、MSB 先行、低电平片选。按 [板级时钟说明](../SOC/SR5E1E3_code/PORTING.md#L58) 的 PCLK2 = 150 MHz 和 [BSP 分频算法](../SOC/SR5E1E3_code/BSP/bsp_spi_port.c#L153) 推算如下。

| 设备 | SCK / MISO / MOSI / CS | 配置上限 | 分频后 SCK | 代表性事务的纯线时长 |
| --- | --- | --- | --- | --- |
| SPI1 FRAM | PE7 / PE6 / PE5 / PE8 | 7.5 MHz | ÷32 = 4.6875 MHz | 3 字节读命令头 + 256 字节约 442.0 µs |
| SPI4 LAN8651 | PG5 / PG6 / PG7 / PG8 | 15 MHz | ÷16 = 9.375 MHz | 68 字节约 58.0 µs，544 字节约 464.2 µs |

[TC6 配置](../SOC/SR5E1E3_code/device_code/lan8651/oa_tc6/tc6-conf.h#L28) 每块 64 字节载荷加 4 字节开销，一次最多 8 块。满块、无间隙时单向载荷上限约为 `9.375 × 64 / 68 = 8.82 Mbit/s`，尚未扣除其他开销。DMA 可以缩小帧间空隙、释放 CPU。若要求单向 10 Mbit/s 有效载荷，仅块开销就需要至少 10.625 MHz SCK，还要核对器件时序、分频档位和信号质量。

## 2. 统一事务模型

```text
FRAM / LAN8651 / 其他器件驱动
    │  send / recv / transfer / send_then_recv / send_then_send / submit
    ▼
HAL 事务引擎
    ├─ 逻辑设备配置、消息段预检、控制器独占、片选边界、总截止时间
    ├─ SPI1 独立状态与等待者            SPI4 独立状态与等待者
    └─ 查询能力 → 选定各段后端 → 执行 → 统一收尾 → 同步返回或异步回调
    │
    ▼
BSP SPI port
    ├─ 配置时钟、引脚与寄存器，报告实际 SCK 和可用资源
    ├─ FIFO 轮询  /  SPI 数据中断  /  DMA + 完成中断
    └─ 管理 DMA 内存、清除错误、停止硬件，向 HAL 上报事件和进度
```

- **设备**描述从机参数与 CS。**控制器**持有硬件状态、当前请求、DMA 资源和队列。同一 SPI 上不同 CS 的设备串行执行，SPI1 与 SPI4 可并行运行。
- **一次事务**包含一组有序消息段，从第一段开始到最后一段结束独占控制器。一个事务允许多个片选周期。每段包含 TX/RX 指针、字节数及 CS 边界。
- **一个 SPI 帧**是一次 8 位或 16 位移位。一个 TC6 数据块会跨很多 SPI 帧。API 的长度和完成数统一用字节，DMA 的计数用帧。
- HAL 决定何时选中和撤选，BSP 执行 GPIO 时序，满足从机的建立、保持、片选无效时间。BSP 端口使用独立的类型，由 HAL 转换参数，禁止 BSP 反向依赖公开 HAL 头。

### 2.1 建议公开接口

下列声明是目标接口草案。同步便捷函数保持易用的调用方式，复杂同步与异步事务共用一份描述符。建议用定长上限的段数组替代现有链表，提交前一次性校验，便于保存失败段索引。手动持锁、跨调用保持 CS 的接口不进入新异步队列。

```c
typedef enum {
    HAL_SPI_AUTO = 0,
    HAL_SPI_POLLING,
    HAL_SPI_IRQ,                 /* 预留，首版不启用 SPI 数据中断 */
    HAL_SPI_DMA
} hal_spi_backend_t;

/* 设备配置在 mode、role、data_width、max_hz、位序、CS 极性之外增加 */
typedef struct {
    hal_spi_backend_t backend;
    uint16_t dummy_data;
    bool allow_sck_gap;           /* 允许段间停钟，CS 可持续有效 */
} hal_spi_policy_t;

typedef struct {
    const void *tx;
    void *rx;
    size_t length;                /* 字节 */
    bool cs_take;
    bool cs_release;
    size_t transferred;           /* 输出，每段独立统计 */
} hal_spi_segment_t;

typedef struct {
    hal_spi_segment_t *segments;
    size_t count;
    TickType_t timeout_ticks;
    bool override_backend;        /* false 时沿用设备策略 */
    hal_spi_backend_t backend;    /* true 时对整个事务生效 */
} hal_spi_request_t;

typedef struct {
    hal_spi_result_t status;
    size_t transferred;           /* 所有段确认完成的字节数之和 */
    size_t failed_index;          /* 无具体失败段时为 SIZE_MAX */
} hal_spi_completion_t;

typedef void (*hal_spi_done_fn)(const hal_spi_completion_t *result, void *user);

hal_spi_result_t hal_spi_execute(hal_spi_t *dev, hal_spi_request_t *req,
                                 hal_spi_completion_t *out);
hal_spi_result_t hal_spi_submit(hal_spi_t *dev, hal_spi_request_t *req,
                                hal_spi_done_fn done, void *user,
                                hal_spi_ticket_t *ticket);
hal_spi_result_t hal_spi_cancel(hal_spi_ticket_t ticket);
```

`hal_spi_ticket_t` 为 HAL 生成的不透明句柄，包含控制器、请求槽位与代次，防止过期取消请求命中新事务。同步 `execute` 返回最终状态，`submit` 返回是否受理，`cancel` 的完成语义见第 6 节。设备配置复制保存，存在排队或运行中请求时配置变更、关闭与反初始化返回 `BUSY`。

建议在现有 [hal_spi_config_t](../HAL/landtower_hal_spi.h#L85) 中嵌入 `hal_spi_policy_t policy`。设备默认值和临时强制后端的用法如下。能否接受帧间或段间停钟，需对照具体从机手册确认。

```c
/* 设备初始化配置片段 */
hal_spi_policy_t fram_policy = {
    .backend = HAL_SPI_POLLING, .dummy_data = 0x00, .allow_sck_gap = true
};
hal_spi_policy_t lan_policy = {
    .backend = HAL_SPI_AUTO, .dummy_data = 0x00, .allow_sck_gap = true
};

/* 单笔事务强制 DMA，后续请求仍按原设备策略选择 */
req.override_backend = true;
req.backend = HAL_SPI_DMA;       /* 首版强制 HAL_SPI_IRQ 返回 NOT_SUPPORTED */
status = hal_spi_execute(dev, &req, &result);
```

| 便捷接口 | 转换后的消息段 | CS 周期 |
| --- | --- | --- |
| `hal_spi_send(tx, n)` | `(tx, NULL, n)` | 1 |
| `hal_spi_recv(rx, n)` | `(NULL, rx, n)` | 1 |
| `hal_spi_transfer(tx, rx, n)` | `(tx, rx, n)` | 1 |
| `hal_spi_send_then_recv(cmd, m, rx, n)` | `(cmd, NULL, m)` → `(NULL, rx, n)` | 1，段间保持选中 |
| `hal_spi_send_then_send(cmd, m, tx, n)` | `(cmd, NULL, m)` → `(tx, NULL, n)` | 1，段间保持选中 |

表中省略设备句柄、超时和输出参数。便捷接口要求相应的有效指针。通用段允许 TX、RX 都为空，用于只产生时钟。长度必须非零，16 位帧要求长度为偶数且非空指针按 2 字节对齐，内存按本机 `uint16_t` 存放。首版禁止同一段 TX 与 RX 地址范围重叠，保证不同后端行为一致。

### 2.2 单发、单收与双向收发

SR5E1 四线主机统一保持全双工。单收时主机持续写填充值以产生 SCK，单发时仍需读空 RX FIFO，避免 `OVR`。方向由缓冲区决定，应用无需创建等长的占位数组。

| 用途 | 每帧写入 DR 的来源 | 每帧从 DR 读出的去向 | TX / RX 的 DMA `MINC` |
| --- | --- | --- | --- |
| 单发 | `tx[i]` | 固定 `discard`，CPU 路径读后丢弃 | 1 / 0 |
| 单收 | 重复 `dummy_data` | `rx[i]` | 0 / 1 |
| 同时收发 | `tx[i]` | `rx[i]` | 1 / 1 |
| 只产生时钟 | 重复 `dummy_data` | 固定 `discard` | 0 / 0 |

`MINC=0` 只固定内存地址，两个方向仍各搬运 N 帧。每个控制器独立保存对齐的 `dummy` 和 `discard`，避免并发覆盖。设备默认填 `0x00`，需要高电平的器件显式配置 `0xFF` 或 `0xFFFF`。所有后端按帧宽取低 8 或 16 位，切换时 MOSI 内容保持一致。

未来若控制器原生支持单向收发，可由 BSP 在验证时钟数、最后一帧、引脚电平及错误处理后只启动必要的 DMA Stream。三线半双工要求切换数据线方向，另行建模。

## 3. AUTO 怎样选择后端

**首版以 RT-Thread STM32 的长度判断为主，借鉴 Linux BCM2835 的轮询时间预算。** 调度器运行后，若单段长度达到 32 B，或轮询本段会使整笔事务的预计累计轮询时间超过 20 µs，就优先使用双向 DMA。其余短段优先用 FIFO 流水轮询。首版 AUTO 只在这两个后端之间选择。

### 3.1 开源依据与本板取舍

| 参考实现 | 源码中的判断 | SR5E1 采用的做法 |
| --- | --- | --- |
| RT-Thread STM32 BSP，提交 `efb9590505` | [默认策略](https://github.com/RT-Thread/rt-thread/blob/efb9590505d9a44125d4746b86f200d97a4e0cc1/bsp/stm32/libraries/HAL_Drivers/drivers/drv_spi.c#L36-L62) 以 32 B 为 DMA 候选门槛，默认关闭 SPI 数据中断。还会检查[调度器与中断状态](https://github.com/RT-Thread/rt-thread/blob/efb9590505d9a44125d4746b86f200d97a4e0cc1/bsp/stm32/libraries/HAL_Drivers/drivers/drv_spi.c#L471-L473)及[双向 DMA 通道](https://github.com/RT-Thread/rt-thread/blob/efb9590505d9a44125d4746b86f200d97a4e0cc1/bsp/stm32/libraries/HAL_Drivers/drivers/drv_spi.c#L533-L557) | 采用 32 B 作为长度触发点，先检查运行环境和硬件资源。短段可省去 DMA 配置和任务唤醒开销 |
| Linux v6.12 BCM2835 SPI | [默认参数](https://github.com/torvalds/linux/blob/v6.12/drivers/spi/spi-bcm2835.c#L70-L82) 为 30 µs 轮询预算、96 B DMA 门槛。[选择逻辑](https://github.com/torvalds/linux/blob/v6.12/drivers/spi/spi-bcm2835.c#L1090-L1111) 用实际 SCK 和每字节 9 个周期估算轮询长度上限，短传输走轮询，其余优先尝试 DMA，再回退到 IRQ | 借鉴按实际 SCK 估算时间的方式，避免低速短报文长时间占用 CPU。按 SR5E1 每字节 8 个有效时钟估算纯线时长，帧间空隙另行实测 |

**32 B 和 20 µs 是本项目的初始启发值。** 20 µs 按理论纯线时长计算，未覆盖软件循环、帧间空隙、DMA 配置和收尾时间，不代表 CPU 忙时长上限。两个参数都需在目标负载下实测校准。首版关闭 SPI 数据中断，使用 DMA 完成和错误中断唤醒阻塞中的任务。

### 3.2 先确定哪些方案能安全执行

首段选中 CS 前，HAL 对整笔事务完成预检。检查段数、指针范围及加法溢出、帧宽、CS 配对、控制器能力、缓存可用性、剩余预算。CS 从无效开始，只有无效时允许 `take`，传输期间必须有效，最后必须 `release`。所有段的后端、DMA 资源和中转缓冲都要提前落实，避免发送完写使能才发现数据段无法执行。

| 条件 | 处理 |
| --- | --- |
| ISR 中、调度器已挂起 | 普通传输 API 返回 `STATE`，外部中断只唤醒任务 |
| 调度器尚未启动 | 仅允许单线程、有界的同步轮询，使用独立硬件计时或轮询次数保护 |
| 指定 `POLLING / IRQ / DMA` | 只执行指定后端。能力不支持返回 `NOT_SUPPORTED`，资源临时不可得返回 `BUSY`，参数错误返回 `INVALID` |
| DMA 候选 | 必须具备 RX/TX 资源，帧宽和计数合法。还要满足内存可达及缓存一致性要求，或能使用容量足够的专用中转缓冲 |
| DMA 运行环境 | 调度器可运行且完成中断可正常响应。禁止在屏蔽相关中断时阻塞等待 DMA |
| SPI 数据中断 | 首版强制指定 `IRQ` 返回 `NOT_SUPPORTED`。后续需验证最坏响应时间及持续服务能力满足 SCK、帧宽和 FIFO 水位要求 |
| 从机不允许停钟 | 同一 CS 内先合并为能连续执行的单段，要求后端已验证连续供数。无法保证时在 CS 前拒绝 |

只有 `AUTO` 可在预检期间换用其他后端。若同一 CS 内允许停钟，可为短命令和长数据选择不同后端。开始执行后按预定计划走，遇错停止整笔事务，禁止换后端重放已发送的命令。

### 3.3 首版 AUTO 选择算法

建议将两个参数放在 BSP 的板级策略表中，供 HAL 查询。长度按段判断，轮询预算按整笔事务累计。

```c
#define BSP_SPI_DMA_MIN_LEN    32U  /* 单段达到此字节数时优先 DMA */
#define BSP_SPI_POLL_MAX_US    20U  /* AUTO 每笔事务的预计轮询线时长上限 */
```

实际 SCK 取自 BSP 的分频结果。用带溢出检查的 64 位整数计算 `wire_us = ceil(length_bytes × 8 × 1_000_000 / actual_hz)`。全双工只算一次线时长，16 位帧也沿用字节公式。

```text
select(segment, policy, caps, poll_used_us):
    若调度器未启动
        仅对同步 AUTO 或 POLLING 且允许轮询的请求选择有界轮询，其他请求返回 STATE
    若强制指定后端 → 检查该后端，成功即使用，失败即报错

    over_budget = wire_us > BSP_SPI_POLL_MAX_US - poll_used_us
    prefer_dma = length_bytes ≥ BSP_SPI_DMA_MIN_LEN 或 over_budget

    若 DMA 可用 且 (prefer_dma 或 不允许轮询) → 双向 DMA
    若允许轮询 且 非 over_budget              → FIFO 流水轮询
    否则                                    → BUSY 或 NOT_SUPPORTED，保持 CS 无效
```

每笔事务预检时从 `poll_used_us = 0` 开始。选中轮询时累计该段向上取整的 `wire_us`，DMA 段不消耗轮询预算。若 DMA 不可用且设备允许轮询，累计时间不超过 20 µs 时可以回退。无法回退时，资源暂时被占用返回 `BUSY`，控制器缺少所需能力返回 `NOT_SUPPORTED`。

20 µs 用于选择后端，业务超时另按第 6 节处理。若剩余时间连所有未执行段的最短线时长都不够，直接返回 `TIMEOUT`。实际耗时还包括排队、准备、片选、段间空隙和收尾。用周期计数器或逻辑分析仪测量微秒级开销，系统 1 ms tick 的分辨率不足。

### 3.4 选择示例

按 SPI4 的预计 SCK 9.375 MHz，20 µs 内最多能移出 `floor(9.375 × 20 / 8) = 23` 字节。**因此 SPI4 单段从 24 B 起就优先使用 DMA。** 在更高的 SCK 下，32 B 的长度条件可能先触发。下表示例默认调度器已运行且 DMA 可用。

| 调用示例 | 前提 | 选择结果 |
| --- | --- | --- |
| SPI4，23 B / 24 B | 约 19.63 / 20.48 µs，向上取整为 20 / 21 µs | 23 B 轮询，24 B 双向 DMA |
| SPI4，同一事务两段各 12 B | 每段约 10.24 µs，分别按 11 µs 计，允许段间停钟 | 第一段轮询，第二段双向 DMA |
| SPI4，32 B、68 B 或 544 B | 长度与时间条件均触发 | 双向 DMA |
| 模拟 SCK 16 MHz，31 B / 32 B | 约 15.5 / 16 µs，均低于预算 | 31 B 轮询，32 B 双向 DMA |
| 低速设备，8 B，500 kHz | 约 128 µs，超过预算 | 双向 DMA |
| SPI4，24 B，DMA 暂时被占用 | 预计轮询超出预算 | 返回 `BUSY`，不拉 CS |
| SPI1，3 B 命令 + 256 B 数据 | 首版显式选择 `POLLING` | 一次 CS，整笔轮询，按 FRAM 分块限制控制占用 |
| 强制 DMA，第二条 Stream 申请失败 | 不能成对取得 | 回收已取得的资源，返回 `BUSY`，不拉 CS |

网络初始化时检查 SPI4 双向 DMA 能力。调试阶段可显式选轮询完成长包对照测试。SPI1 的 FRAM 显式选用 `POLLING`，不受 AUTO 的 20 µs 预算限制。256 B 分块约占 0.44 ms 线时长，如业务无法接受这段 CPU 占用，应优先评估给 SPI1 增配 DMA。

## 4. 三种后端如何搬运一段数据

### 4.1 FIFO 轮询

8 位先按 `TXE` 尽量预装，未读回的帧总数最多 3 帧。每读回一帧就获得一个新的发送名额。16 位先取 2 帧窗口。窗口包含已进入移位寄存器和 RX FIFO 的数据，任务即使中途被抢占，硬件也只会继续移出已提交的有限帧。

```text
tx = rx = 0                         # 都以帧计数，入口已确认 FIFO 干净
N = length / bytes_per_frame
window = 3 if frame_bits == 8 else 2
while rx < N:
    检查取消、剩余时间、SR.OVR / MODF / FRE
    if SR.RXNE:
        读取一次 DR，写 rx_buf[rx] 或丢弃
        rx += 1
        transferred = rx * bytes_per_frame
    while tx < N and tx - rx < window and SR.TXE:
        按帧宽写一次 DR，来源为 tx_buf[tx] 或 dummy
        tx += 1
等待 TX FIFO 空且 SPI 空闲，复查错误及 RX 残留
```

始终保持 `0 ≤ rx ≤ tx ≤ N` 和 `tx - rx ≤ window`。读取优先，最终以收满 N 帧结束。单发路径仍要读 DR。所有等待点均受同一截止时间约束。

### 4.2 SPI 数据中断

此后端留作扩展。9.375 MHz、8 位时每帧仅约 0.85 µs，若每帧触发一次 IRQ，将达到约 117 万次/秒。后续可先在 SCK ≤ 2 MHz 的范围测最长中断屏蔽时间、响应延迟、每次处理帧数及 CPU 占比，再决定开放区间。

复用轮询的计数与窗口。启动时预装 FIFO，打开 `RXNEIE`、`ERRIE`，仅在还有待写帧且窗口有空位时打开 `TXEIE`。ISR 先处理错误，再读 RX、补 TX，每次只处理有界批次。窗口满或已写完时关闭 `TXEIE`，由 RX 处理释放窗口后再补数，避免 TXE 持续触发空中断。

收满后关闭本段数据中断，记录事件并唤醒执行任务。ISR 不等待 `BSY`，不调用用户回调，不在中断上下文切换设备或启动下一笔事务。

### 4.3 双向 DMA

以 LAN8651 的 544 字节全双工事务为例。首版 BSP 先复制到私有对齐中转区，再由 DMAMUX 路由请求、DMA Stream 搬运数据。SPI 的 TX/RX FIFO 仍在数据路径上。DMA 缓冲固定为 SPI4 私有且同时只支持一笔事务。

```text
RAM 与 DMA                        SPI4 寄存器和 FIFO                     引脚

应用 TX ─复制─► SPI4 TX 中转区 ─► DMA2 Stream1 ─写─► DR ─► TX FIFO ─► 发送移位 ──MOSI──► LAN8651
               ▲                  ▲                                  │
               └┄ DMAMUX1 CH9 ◄┄ TX 请求 107                  SCK 同步移位
                                                                     │
应用 RX ◄复制─ SPI4 RX 中转区 ◄─ DMA2 Stream0 ◄读─ DR ◄─ RX FIFO ◄─ 接收移位 ◄─MISO───┘
               ▲
               └┄ DMAMUX1 CH8 ◄┄ RX 请求 106

DMA 完成 / 错误中断 ┄► 唤醒执行任务 ┄► 检查两路结果、FIFO、BSY ┄► 结束本段
```

| 配置项 | RX Stream0 | TX Stream1 |
| --- | --- | --- |
| `DMAMUX1` 通道及请求 ID | CH8 ← SPI4_RX 106 | CH9 ← SPI4_TX 107 |
| `SxPAR`、`PINC` | `&SPI4->DR`，0 | `&SPI4->DR`，0 |
| `SxM0AR` | `rx` 或 `&discard` | `tx` 或 `&dummy` |
| `SxCR.DIR` | 外设到内存 | 内存到外设 |
| `SxCR.MINC` | 有 RX 数组时为 1 | 有 TX 数组时为 1 |
| `PSIZE / MSIZE` | 本例均为 8 位 | 本例均为 8 位 |
| `SxNDTR` | 544 | 544 |
| SPI 请求位 | `CR2.RXDMAEN` | `CR2.TXDMAEN` |

首版用普通模式、单次传输、收发相同宽度，不做 DMA 打包或循环。16 位后端通过专项验证后再开放，届时两侧均用半字且 `SxNDTR = length / 2`。计数字段为 16 位，单次最多 65 535 帧。超长段只有在允许停钟时才可分块并保持 CS，否则预检失败。

**启动和完成顺序**

1. 确认两条 Stream 都已停止，清本次涉及的 DMA 标志、旧事件及挂起中断。确认 SPI 无残留数据或错误，关闭 SPI 数据中断，准备 DMA 内存和两路寄存器。
2. 绑定请求代次，保持 `TXDMAEN=0`，先使能 RX Stream 和 RX 请求。按本段要求选中 CS 并满足建立时间。使能 TX Stream，最后置 `TXDMAEN=1`，确保发出第一个 SCK 前 RX 已就绪。
3. 两路均监控 DMA 错误，同时处理 SPI 错误。TX 完成仅说明最后一帧已写入外设。RX 完成后还需确认 TX 已结束、两路计数归零且无错误，避免依赖两个 ISR 的到达顺序。
4. 两路搬运结束后关闭 DMA 请求，确认两路已停止。有界等待 `SR.FTLVL=0`、`SR.BSY=0`，若 `SR.FRLVL≠0` 则按异常残留处理，不能继续等空或判成功。按段标志及保持时间要求保持或释放 CS，随后完成 RX 缓存维护和必要的中转复制。
5. 在所有段结束、CS 恢复无效、缓冲区可安全交还后发布一次完成结果。超时或错误走第 6 节的停止流程。

## 5. DMA 资源和缓存

### 5.1 资源按控制器分配

SR5E1 的 DMA1、DMA2 各有 8 条 Stream，共 16 条。DMAMUX 的请求 ID 标识请求来源，通道号与 DMA Stream 对应。**每个使用双向 DMA 的控制器需要一对 Stream，挂在同一控制器上的设备和不同方向的 API 共用这一对。**

| 使用方 | DMAMUX 请求 RX / TX | 建议分配 | 预留数 | 实际使能数 |
| --- | --- | --- | --- | --- |
| SPI1 FRAM | 10 / 11 | 默认 DMA2 Stream2 / Stream3 | 配置启用时 2 | DMA 传输时 2 |
| SPI2 | 12 / 13 | 默认 DMA2 Stream4 / Stream5 | 配置启用时 2 | 接入板级设备后 DMA 传输时 2 |
| SPI3 | 14 / 15 | 默认 DMA2 Stream6 / Stream7 | 配置启用时 2 | 接入板级设备后 DMA 传输时 2 |
| SPI4 LAN8651 | 106 / 107 | 默认 DMA2 Stream0 / Stream1 | 配置启用时 2 | DMA 传输时 2 |
| ADC2 / ADC3 / ADC4 | 各自 ADC 请求 | 若启用，纳入统一表 | 预计各 1 | 依采样配置而定 |

工程默认只启用 SPI4，实际构建由四个开关决定。四组默认 Stream 对互不重叠。若四个 SPI 和三个 ADC 同时使用 DMA，则 SPI 共占 8 条 Stream，连同 ADC 预计 11 条，其他外设、另一核和保留用途还需单独核算。项目中 [sradc_init](../SOC/SR5E1E3_code/driver_code/sradc_sample.c#L64) 使用 `DMA_STREAM_ID_ANY`，不能仅凭初始化函数存在就认定已经占用。最终以启动路径、两核资源表及分配结果为准。

- 首次 DMA 传输准备时按配置成对申请 Stream，第二条申请失败会释放第一条。同一逻辑设备后续复用已申请的 Stream，轮询仅关闭 DMA 请求，设备反初始化时归还资源。
- SDK 的 [dma_stream_take](../SOC/SR5E1E3_code/SDK/ZFEVB_SR5E1E3/Modules/Drivers/System/DMA/src/dma.c#L374) 使用本地位图。建议启动时单点分配，动态分配需串行化。若两核都运行，明确各核的 Stream、DMAMUX 和共享时钟所有权，避免一核释放资源时关闭另一核的时钟。
- [SDK 默认映射](../SOC/SR5E1E3_code/SDK/ZFEVB_SR5E1E3/Modules/Drivers/Comms/SPI/src/spi.c#L114) 都指向 DMA1 Stream0/1。[spi_start](../SOC/SR5E1E3_code/SDK/ZFEVB_SR5E1E3/Modules/Drivers/Comms/SPI/src/spi.c#L947) 随后直接使用分配结果。BSP 应显式分配并检查两个方向，避免不同 SPI 实例争用同一对资源。

### 5.2 缓冲区所有权与 D-Cache

SPI FIFO、DMA 控制器内部的缓冲、CPU D-Cache、应用数组是不同层级。DMA 直接访问内存，CPU 看到的数据还可能在 D-Cache 中。先依据链接映射、MPU 和芯片总线矩阵验证实际地址，再决定是否可直接搬运。

| 内存情况 | 处理原则 |
| --- | --- |
| DMA 可达的非缓存区 | 首选用于固定 DMA 缓冲、`dummy` 与 `discard`。按数据宽度对齐，确保生命周期覆盖整个传输 |
| 可缓存 TX | CPU 写完后清理覆盖的缓存行，执行平台要求的屏障，再启动 DMA。完成前禁止修改 |
| 可缓存 RX | 要求独占所覆盖的完整缓存行。启动前清理并失效，完成或停止后再失效，执行屏障后交还 CPU |
| DMA 不可达或 RX 与其他对象共用缓存行 | 使用预留且容量足够的中转缓冲，TX 启动前复制，RX 成功后复制。否则由 AUTO 重新选型或在 CS 前报错 |

缓存行大小按平台确认。即便首地址对齐，尾部仍可能与其他对象共用缓存行。禁止直接对共享行执行失效操作。对同一事务内后段依赖前段 RX 的场景，预检阶段只确定地址和资源，实际复制、缓存维护在该段启动前进行。

BSP 为两个逻辑控制器分别准备一对 544 B、32-byte 对齐的私有 DMA 中转缓冲，静态数据空间合计 2 176 B，另计对齐与填充。只有启用且申请成功的控制器会使用其对应缓冲区。这样避免未知应用缓冲区的 DMA 可达性和缓存行共享问题，代价是每笔 DMA 多一次 TX/RX 复制。同一控制器的 SPI 传输仍由 HAL 串行化，不同控制器可并行。若后续测得复制开销明显，应先核查 [libtc6 的 TX/RX 数组对齐选项](../SOC/SR5E1E3_code/device_code/lan8651/oa_tc6/libtc6/tc6-queue.h#L38) 和最终链接位置，再增加经过验证的直通路径。

## 6. FreeRTOS 调度、超时和取消

### 6.1 谁执行事务

| 控制器工作方式 | 适用场景 | 提交、等待、收尾由谁负责 |
| --- | --- | --- |
| 直接执行 | 只有同步调用的控制器，如首版 SPI1 | 调用任务取得控制器互斥锁并执行。轮询直接收尾，DMA 或 IRQ 时阻塞等事件，醒来后由同一任务收尾并解锁 |
| 队列执行 | 需要异步提交的控制器，如后续 SPI4 | 启用有界静态队列与服务任务。所有请求按队列顺序执行，同步调用者等待自己的结果，异步调用者受理后返回。服务任务独占控制器并完成收尾 |

模式在初始化时选定。同一控制器一旦开启队列，同步请求也不能绕过队列直接抢硬件。直接执行模式下 `submit` 返回 `NOT_SUPPORTED`。首版 SPI4 可以由唯一网络任务直接执行同步 DMA，只有业务确实需要并行处理其他事件时再开启队列。这样不必为每个 SPI 分配常驻任务。

```text
提交 ─► 排队 ─► 预检 ─► 选中 CS ─► 运行本段 ─► 收尾 ─┬─► 下一段
         │        │                    │               └─► 最终完成
         │        └─ 预检失败 ─────────┼─────────────────► 发布失败
         │                             └─ 硬件错误、超时、取消 ─► 停止并回收 ─► 发布失败
         └─ 过期、取消 ─► 从队列移除，硬件无动作 ────────────────────────► 发布失败
```

- ISR 记录控制器、代次及事件位，使用专用任务通知或二值信号量唤醒执行任务。通知只负责唤醒，最终状态以事件记录和硬件状态为准。使用专用通知槽或独立信号量，避免覆盖网络任务其他通知。
- 按当前 [FreeRTOSConfig.h](../SOC/SR5E1E3_code/driver_code/FreeRTOSConfig.h#L85)，4 位优先级、库级阈值为 4。调用 `...FromISR` 的 SPI/DMA 中断应使用未移位的逻辑优先级 **4～15**，并核对 NVIC 分组。需要时请求 ISR 退出后切换任务。
- 服务任务在解除硬件占用、释放内部锁后调用用户回调。回调仅做短通知或投递事件，不能阻塞等待同一队列、调用同步取消或递归运行协议栈。队列满立即返回 `BUSY`，拒绝的提交不回调。

### 6.2 完成契约

1. **一次受理，一次完成。** 提交前备好回调上下文，HAL 在请求入队可见前写好票据。高优先级服务任务可能在 `submit` 返回前执行回调。受理后至回调入口，事务描述符、段数组、TX、RX 均由 HAL 使用，应用不得修改 TX 或访问 RX。回调入口交还数据缓冲与描述符，回调上下文需存活至回调退出，结果指针仅在回调期间有效。同步路径在返回时交还，允许使用调用栈上的缓冲。
2. **一个总预算。** 从同步调用或异步提交起计，包含排队、控制器等待、配置、所有段及正常收尾。使用可处理计数回绕的剩余时间计算。零预算不启动。队列按最早截止时间设置唤醒，排队时已过期的请求不能再选中 CS。
3. **取消有明确终点。** `hal_spi_cancel(ticket)` 是任务上下文的同步取消。排队时移除，运行时通知执行者停止，等待硬件静止及该次回调结束才返回。取消胜出则原请求以新增状态 `CANCELLED` 完成。已进入正常完成时等待发布结束并返回 `STATE`，过期票据不影响新请求。
4. **一次收尾。** 完成、错误、超时和取消通过受保护的状态转换竞争唯一收尾权。收尾前复查错误、数据完整性和截止时间。先屏蔽、清除旧硬件事件并确认没有旧 ISR 在途，再绑定下一代请求。仅比较软件代次无法识别硬件中遗留的挂起中断。
5. **部分完成保守统计。** 轮询与 IRQ 按已读出的 RX 帧计数。DMA 正常结束按完整段计数。异常时仅统计确认已写入可交还缓冲的完整帧，或已确认读入丢弃区的帧。无法证明时当前段报 0，之前成功段保留，未执行段为 0。不要使用 TX 已提交量代替完成量。失败时从机可能已有副作用。

### 6.3 错误与超时恢复

发现 `OVR / MODF / FRE`、DMA 传输错误、取消或到期后，先阻止继续供数，关闭相应 SPI 中断与 DMA 请求，停止两路 Stream 并确认 `SxCR.EN=0`。在 CS 仍有效时让 SPI 停钟，必要时复位 SPI。记录错误及进度，清理 DMA 和 SPI 残留状态，撤选 CS，完成 RX 缓存维护，将配置标记为需重装。

**业务超时触发停止流程。** 同步返回或回调时间可能多出一段安全清理时间，必须单独测量并设上限。若无法证明 DMA 已停止，隔离控制器并进入板级故障恢复，禁止把仍可能被 DMA 访问的缓冲交还调用者。复位共享 DMA 控制器前须协调其他使用者。

## 7. 两个器件怎样接入

### 7.1 SPI1 存储器

保留 [FRAM 读写](../SOC/SR5E1E3_code/device_code/fram/spi_fram.c#L55) 的协议边界。每块最多 256 B，块与块之间释放总线。读用 `send_then_recv`，写用一个三段事务。低电平表示 CS 有效。

```text
读操作    ├────────────── 一次事务 ──────────────┤
CS      ──┐                                     ┌──
          └─────────────────────────────────────┘
MOSI       READ + 地址              dummy × N
MISO       丢弃                     数据 × N

写操作    ├──────────────── 一次事务，不可插入其他请求 ────────────────┤
CS      ──┐        ┌────────┐                                       ┌──
          └────────┘        └───────────────────────────────────────┘
MOSI       WREN              WRITE + 地址           数据 × N
段标志     take + release    take                   release
```

写使能后的 CS 上升沿必须保留。若 WREN 成功而后续 WRITE 失败，器件层按具体型号检查写使能状态、执行必要的写保护恢复及读回校验。HAL 不自行重发。

### 7.2 SPI4 网络接口

[现有 LAN8651 适配器](../SOC/SR5E1E3_code/device_code/lan8651/lan8651.c#L22) 通过 [TC6 回调](../SOC/SR5E1E3_code/device_code/lan8651/oa_tc6/oa_tc6_port.c#L88) 同时收发同样长度的缓冲。即使业务只想发送以太网帧，也要解析同期 MISO 上的状态、可用发送额度和可能的接收数据，始终用 `transfer`。

```text
业务任务 ──► 有界网络 TX 队列 ──► 网络服务任务 ◄── LAN8651 外部 IRQ 唤醒
                                    │ 独占 libtc6，调用 TC6_Service
                                    ▼
                          TC6_CB_OnSpiTransaction(pTx, pRx, len)
                                    │
                       短控制段走 FIFO，数据块走双向 DMA
                                    │
                          SPI 已停钟、CS 撤选、RX 可读
                                    ▼
                          TC6_SpiBufferDone(instance, ok)
                                    │
                                    └──► 继续处理发送额度、RX 和待发数据
```

- 建议由一个网络任务持有 libtc6，其他任务通过有界队列交付帧，队列满明确返回忙。网络外部 IRQ 负责唤醒任务，SPI 数据 IRQ 和 DMA 完成 IRQ 分别由 SPI 后端处理。
- 当前 [libtc6 的 currentOp](../SOC/SR5E1E3_code/device_code/lan8651/oa_tc6/libtc6/tc6.c#L799) 限制每实例同时进行一笔 SPI 操作。首版由网络任务同步等待 DMA，等待期间 CPU 可运行其他任务。增加 SPI 队列深度不能让同一实例并行传输多笔 SPI。
- [TC6 的缓冲契约](../SOC/SR5E1E3_code/device_code/lan8651/oa_tc6/libtc6/tc6.h#L343) 允许同步或异步。异步提交被拒绝时返回 `false` 且不调用 Done。已受理时返回 `true`，完成后由网络任务恰好调用一次 `TC6_SpiBufferDone`。失败时在确认 DMA 停止后清理 RX，防止 [完成处理](../SOC/SR5E1E3_code/device_code/lan8651/oa_tc6/libtc6/tc6.c#L1479) 解析旧数据。
- [以太网 TX 回调](../SOC/SR5E1E3_code/device_code/lan8651/oa_tc6/libtc6/tc6.c#L1248) 在组装 SPI 块时即可释放原始帧。分别统计原始帧引用释放、SPI 传输完成、链路发送结果，不能用前者推断后两者。
- [TC6Regs_Init](../SOC/SR5E1E3_code/device_code/lan8651/oa_tc6/libtc6/tc6-regs.c#L200) 内部会同步调用服务函数。初始化阶段使用同步 SPI，避免完成事件依赖正阻塞于初始化的网络任务。后续若启用异步，SPI 回调仅投递事件，网络任务处理完成后再推进协议。

## 8. 实施顺序与验收

| 阶段 | 实施范围 | 通过条件 |
| --- | --- | --- |
| A. 建基线 | 已加入 FIFO 轮询、实际 SCK 查询和进度统计 | 目标板核对帧数和时钟波形，记录帧间空隙及 CPU 占用变化 |
| B. 首版交付 | 工作区已加入可配置的双向 DMA、同步等待、AUTO、资源检查和错误恢复 | 对当前 SPI4 配置确认 68 B 和 544 B 走 DMA，任务可睡眠，网络与 FRAM 并发运行无串扰。切换到 SPI1 配置后重复相同的后端与冲突检查 |
| C. 按需求开放 | SPI 异步队列和取消、独立 SPI 数据 IRQ 继续评估 | 通过下面对应的竞态与性能试验后，才在能力表声明支持 |

**建议的验收矩阵**

| 测试 | 观察点与预期 |
| --- | --- |
| 主机单元测试 | 扩展 [hal_spi_test.c](../test/hal_spi_test.c) 的模拟端口。验证段预检、CS 状态、截止时间回绕、强制后端不降级、AUTO 边界与队列满。当前模拟测试无法验证真实 FIFO 和 DMA |
| AUTO 边界 | 在 DMA 可用时，模拟 9.375 MHz 验证 23 B 轮询、24 B DMA，同一事务两段各 12 B 时先轮询后 DMA。模拟 16 MHz 验证 31 B 轮询、32 B DMA。模拟 DMA 忙时，16 MHz 的 32 B 可回退，9.375 MHz 的 24 B 必须在 CS 前失败 |
| FIFO 与帧宽 | 8 位测 1、2、3、4、5、15、16、17、63、64、65、68、544 B。16 位测合法偶数长度，奇数与错位地址须在 CS 前拒绝。回环校验 TX/RX 顺序及 `8 × length` 个 SCK 周期 |
| 方向与片选 | 单发长包无 `OVR`，单收用 `0x00` 和 `0xFF` 各测一次，三种后端波形一致。FRAM 读一次 CS、写两次 CS，中途无其他请求插入 |
| DMA 与内存 | 模拟第 2 条 Stream 申请失败、不可达地址、缓存行首尾共享、同段地址重叠、计数上限。检查资源回收、邻接变量不被破坏、传输后无旧数据 |
| 故障与竞态 | 注入 TX 先完成、RX 先完成、丢失中断、DMA 错误、SPI 错误、超时与取消同时发生、迟到事件。每笔受理请求只完成一次，返回后缓冲可立即复用，下一笔正常 |
| 系统负载 | SPI4 满负载叠加 SPI1、ADC 和高优先级中断。记录每个后端的调用次数、回退原因、CPU 周期、IRQ 次数、CS 到末位时长、端到端 P50/P99/最大值、网络有效吞吐与错误数 |

用同一时钟、编译优化、报文长度和系统负载对比逐帧轮询、FIFO 轮询、DMA 与可选 IRQ。逻辑分析仪同时采集 CS、SCK、MOSI、MISO。分别测量 CPU 忙时长与总耗时，以满足设备时序和任务截止时间为前提确定轮询与 DMA 的切换点。

## 9. 设计依据

| 资料 | 本方案采用的做法 |
| --- | --- |
| ST RM0483 Rev 6，pp. 613、647–648、1581–1585、1591–1593、1601–1602、1626–1632 | 核对 DMA/DMAMUX、SPI FIFO、数据宽度、DMA 请求与停止时序。寄存器名对照 [SR5E1_SPI.h](../SOC/SR5E1E3_code/SDK/ZFEVB_SR5E1E3/Modules/Platform/MCU/include/sr5e1/SR5E1_SPI.h#L23) 和 [SR5E1_DMA.h](../SOC/SR5E1E3_code/SDK/ZFEVB_SR5E1E3/Modules/Platform/MCU/include/sr5e1/SR5E1_DMA.h#L49) |
| [SDK DMA 描述符](../SOC/SR5E1E3_code/SDK/ZFEVB_SR5E1E3/Modules/Drivers/System/DMA/src/dma.c#L48) 与 [DMAMUX 请求表](../SOC/SR5E1E3_code/SDK/ZFEVB_SR5E1E3/Modules/Drivers/System/DMA/include/dmamux.h#L44) | 核对 Stream、通道及请求 ID |
| [StellarESDK 全双工收发](../SOC/SR5E1E3_code/SDK/ZFEVB_SR5E1E3/Modules/Drivers/Comms/SPI/src/spi.c#L514) | 借鉴固定填充、固定丢弃和 RX 先开。SDK 默认填全 1、会自行操作软件 CS、同步模式忙等且返回请求帧数。BSP 复用底层原语，自行掌握事务和完成条件 |
| [RT-Thread STM32 的 DMA 选择](https://github.com/RT-Thread/rt-thread/blob/efb9590505d9a44125d4746b86f200d97a4e0cc1/bsp/stm32/libraries/HAL_Drivers/drivers/drv_spi.c#L533-L557) 与 [Linux v6.12 BCM2835 的时间估算](https://github.com/torvalds/linux/blob/v6.12/drivers/spi/spi-bcm2835.c#L1090-L1111) | 第 3 节 AUTO 以 RT-Thread STM32 的长度与资源判断为主，借鉴 Linux 按实际 SCK 限制轮询时间的做法 |
| [RT-Thread SPI 接口](https://github.com/RT-Thread/rt-thread/blob/master/components/drivers/include/drivers/dev_spi.h) 与 [Zephyr v4.2 STM32 驱动](https://github.com/zephyrproject-rtos/zephyr/blob/v4.2.0/drivers/spi/spi_ll_stm32.c#L109-L249) | 上层按缓冲区表达方向，控制器驱动处理缺失的方向 |
| [Linux v6.12 SPI core](https://github.com/torvalds/linux/blob/v6.12/drivers/spi/spi.c#L1388-L1429) 与 [STM32H7 驱动](https://github.com/torvalds/linux/blob/v6.12/drivers/spi/spi-stm32.c#L1671-L1695) | 根据控制器能力补齐缺失方向或使用原生单向模式，避免在通用 HAL 强制所有平台占用双向 DMA |

既有 [分层方案](spi-hal-modification-plan.md) 和 [实现参考](spi-hal-implementation-reference.md) 保留作历史背景。本文的当前行为以工作区源码为准，后续实现需同步更新公开头文件、BSP 能力表、器件适配和测试。

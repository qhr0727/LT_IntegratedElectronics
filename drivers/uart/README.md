# UART Drivers

先看 [公共接口](../include/uart.h)，再按数据流查看实现。S32K396 参见 [三路 UART 配置、构建及接入条件](../../docs/S32K396_UART.md)。

| 模块 | 职责 |
| --- | --- |
| [uart_hw.c](uart_hw.c) | 唯一读取板级配置表的文件，按逻辑通道映射硬件实例、引脚、帧格式和 DMA 资源 |
| [uart_registry.c](uart_registry.c) | 逐区间核对 RX、TX 资源是否独占，并提供统计快照 |
| [uart_callbacks.c](uart_callbacks.c) | 用 `userData` 将 UART、DMA 事件转给对应对象，不写收发状态机 |
| [rx/uart_rx.c](rx/uart_rx.c) | 绑定收发共用硬件与本路接收对象，校验任务身份，中转前端停收要求 |
| [rx/uart_rx_frontend.c](rx/uart_rx_frontend.c) | 控制硬件，采集循环 DMA 或逐字符中断数据，写入字节环 |
| [rx/uart_rx_backend.c](rx/uart_rx_backend.c) | 管理启停状态，选取连续段，解析返回后释放空间 |
| [tx/uart_tx.c](tx/uart_tx.c) | 管理静态报文池、双指针队列、发送任务、超时和回收 |

## 对象和资源归属

`UART_RX_DEFINE` 和 `UART_TX_DEFINE` 分别为本路分配运行对象及其静态资源。只注册一个方向时，无须为另一方向声明任务、缓冲区或队列。硬件初始化仍按 Board 表配置 UART 和托管 TX 所需的硬件资源。

注册在调度前串行执行。驱动在创建本方向的内核对象前检查存储区间，包括任务栈、控制块、信号量、队列存储、报文池、字节环和 DMA 区。两段地址即使起点不同，只要有一个字节重叠也会拒绝注册。任务创建成功后才发布绑定。资源结构布局已变化，使用既有宏的工程需重新编译所有调用方。

## 接收缓冲区

每个通道在注册时调用 `ring_buf_init`，将接收对象内的控制块绑定到 `UART_RX_DEFINE` 分配的字节数组。数组的全部容量都可用。默认使用 16 位双圈索引，UART 允许的容量为 1 至 32767 字节。`UART_RX_DEFINE` 在编译期检查容量，手动提供资源时由 `UartRx_Init` 在调用字节环前检查。

需要更大容量时，须为驱动和所有使用方统一定义 `CONFIG_RING_BUFFER_LARGE`，并重新编译。该开关按是否定义判断，定义为 0 也会启用 32 位索引。

- **接收前端**处理 DMA 半程、整轮、IDLE 和逐字符接收时，统一调用 `ring_buf_put`。同优先级中断和临界区内的尾部补查共同构成一个串行写端。写入量小于输入量时，驱动将差额计入 `rxDropped`。
- **接收任务**在临界区内检查状态，用 `ring_buf_get_ptr` 取得一段只读数据。解析在临界区外完成，返回后才调用 `ring_buf_consume`。跨尾数据会分两次交付。
- **停收时**，`UartRx_Stop` 从 RUNNING 转入 STOPPING，同一临界区内撤销采集许可并阻断 UART 接收中断、外设 DMA 请求、DMA 请求路由和接收器。中断故障也走这条阻断路径。已选定的解析段可以完成。
- **停稳后**，接收任务才调用 `ring_buf_reset` 并进入 STOPPED。硬件仍忙时每次让出一个节拍，保留 DMA 缓冲区。若启动中途失败，接收任务同样负责撤销已经使能的部分，故障只计一次。

[RingBuffer](../../data_struct/ringbuffer/ring_buffer.h) 沿用 Empty 的纯头文件实现，依赖 `common` 中的 `project_compiler.h`、`util.h` 和 [project_config.h](../../common/project_config.h)。当前 `CONFIG_SMP=0`，按单核、单写端、单读端使用。编译器屏障不提供跨核同步。发送仍使用报文池和指针队列，保留整条报文的边界。

## 接入示例

选择一块 Board。调度前按需初始化逻辑通道，再分别注册 RX 和 TX。只需要接收时可以省略 TX 资源及注册。下面的示例把同一路的接收任务和解析器写在一个文件中。

```c
#include "uart.h"

enum { CONSOLE = 0 };
UART_RX_DEFINE(consoleRx, 1024, 512);
UART_TX_DEFINE(consoleTx, 4, 384);

static void Parse(void *context, const uint8_t *data, size_t size)
{
    /* 在此同步处理连续段。跨段状态保存在调用方自己的解析器中。 */
    (void)context;
    (void)data;
    (void)size;
}

static void RxTask(void *argument)
{
    for (;;)
    {
        UartRx_Process(CONSOLE, Parse, argument);
    }
}

static bool ConsoleInit(void)
{
    const UartRx_Config rx = {
        .channel = CONSOLE,
        .taskName = "console_rx",
        .priority = 4U,
        .taskEntry = RxTask,
        .taskArgument = NULL
    };
    const UartTx_Config tx = {
        .channel = CONSOLE,
        .taskName = "console_tx",
        .priority = 3U,
        .transferTimeout = 0U
    };
    return Uart_InitHardware(CONSOLE) &&
           UartRx_Init(&consoleRx, &rx) &&
           UartTx_Init(&consoleTx, &tx) &&
           UartRx_Start(CONSOLE);
}

static bool SendFromTask(void)
{
    const uint8_t message[] = { 'O', 'K', '\r', '\n' };
    return UartTx_Submit(CONSOLE, message, sizeof(message), pdMS_TO_TICKS(10U));
}
```

- 调度器启动前调用一次 `ConsoleInit()`。分步注册成功的方向会保留，某一步失败后不要从头重复初始化。调度器启动后才在任务中调用 `SendFromTask()`。
- `UartRx_Start` 只提交请求。等待 `UartRx_GetState` 进入 `UART_RX_RUNNING` 后再让对端发送首包。停收后确认 `UART_RX_STOPPED`，由调用方复位协议解析器，再次启动无需注册。
- 接收字节环满时保留旧数据、丢弃新数据。通过 `Uart_GetStats` 查询丢弃字节数和错误次数。一次解析可能包含部分帧或多帧，IDLE 仅用于及时采集。

## 发送顺序和超时

1. `UartTx_Submit` 取得空闲块，复制最多 256 字节并排入待发队列。返回成功后即可复用调用方缓冲区。提交超时只限制等待空闲块的时间。
2. 发送任务独占当前块。HAL 在受理前返回 `BUSY`、`NOT_READY` 或 `WOULD_BLOCK` 时，恢复到队首，下一节拍重试。回插失败时由任务保留该块。持续忙会阻塞本路后续报文。其他启动错误记为失败并回收。
3. HAL 已受理的报文不重发。任务只接受首次终止通知。等待时间由 `transferTimeout` 指定，0 按波特率估算，禁止 `portMAX_DELAY`，以便漏中断时仍能复核。
4. 超时先调用 `hal_uart_finish_tx`。已确认线路完成则记成功。否则只中止 TX，直到 HAL 确认不再访问报文块。中止或归还暂时失败时仍持有原块，下一节拍继续处理。

## 编译和移植

编译 `drivers/uart` 下全部 7 个 C 文件、`FreeRTOS/Source` 中的内核及移植文件和 `FreeRTOS/config/app_freertos.c`。使用支持 Empty 编译器扩展的 GCC 或 Clang，启用 C11。字节环在头文件内实现，无须额外编译源文件。需要以下头文件目录。

```text
drivers/include
drivers/uart
data_struct/ringbuffer
common
bsp/board/include
bsp/board/board_a        # board_a、board_b、s32k396_empty 三选一
bsp/hal/include
FreeRTOS/config
FreeRTOS/Source/include
FreeRTOS/Source/portable/GCC/ARM_CM7/r0p1
```

| 示例板 | 逻辑通道 | 物理实例 | RX | TX |
| --- | --- | --- | --- | --- |
| board_a | 0 | UART0 | 独立 DMA 1 | 托管 DMA 0 |
| board_a | 1 | UART2 | RX_READY 中断 | 托管中断 |
| board_b | 0 | UART3 | 独立 DMA 5 | 托管 DMA 4 |

- 内核和配置取自 Empty 工程。其单核 Cortex‑M7、320 MHz 和 1 kHz 节拍设置用于当前编译验证。示例板的引脚、时钟、资源和中断优先级仍须按目标硬件核实。
- HAL 必须支持手动 RX 与托管 TX 的组合。RX 中断需支持错误和数据就绪，DMA 路径使用错误和 IDLE，且对应的错误和 IDLE 标志须可清。驱动不直接调用厂商 SDK。
- UART 和 RX DMA 中断采用相同抢占优先级，不能相互抢占。所有会进入 FreeRTOS 的回调都要使用允许调用 `FromISR` 的优先级，包含 HAL 托管的 TX DMA 中断。
- 通过 `UART_DMA_STORAGE` 将 DMA 接收区和 TX 报文池放入 DMA 可访问的非缓存或硬件一致内存。默认宏为空，32 字节对齐本身不能保证缓存一致性。
- RX DMA 循环区为 256 字节。半程、整轮和 IDLE 统一用 `hal_dma_get_stable_remaining` 确认进度，按位置增量采集。IDLE 时保持循环 DMA 运行，接收任务随后补查尾部。同位置的半区通知也不能取消补查。若仍在搬运或采样间计数发生变化，暂不发布该段，等下次通知或一个节拍后再查。
- 需在半缓冲时间内完成采集，预算包括中断延迟和不稳定快照的补查时间。若两次有效快照之间已绕过整圈，单次剩余计数无法识别绕圈，`rxDropped` 也无法反映这类丢失。
- S32K396 已提供 UART 和 DMA HAL，板级启动及链接脚本由目标工程提供。移植到其他平台时需实现对应 HAL。示例中的栈深度和优先级仅供初始评估。

## 驱动回归

[主机用例与运行方法](../../test/uart_drivers/README.md) 覆盖三种配置下的收发、资源重叠和故障时序。[S32K396 回归](../../docs/S32K396_UART.md#可选回归) 另行链接真实 HAL 与 FreeRTOS 内核，执行交叉编译的 ARM 指令。

## 独立验证字节环

从仓库根目录运行。默认和大容量配置各执行 16 万次 FIFO 对照操作，另测 32767 和 65537 字节的双圈回绕。主机支持 pthread 时，独立测试文件在引入工程配置后将 `CONFIG_SMP` 切换为 1，验证双线程传输 4 MiB 数据。正式构建仍使用工程的单核配置。

```sh
cmake -S test/ringbuffer -B tmp/ringbuffer/gcc -G Ninja -DCMAKE_C_COMPILER=gcc -DCMAKE_BUILD_TYPE=Release
cmake --build tmp/ringbuffer/gcc
ctest --test-dir tmp/ringbuffer/gcc -V
```

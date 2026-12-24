# UART RX 接口与实现

BSP 初始化 UART0 至 UART3。[三路 APP 接入说明](UART_APPS.md)列出了任务和解包入口。当前 LabTest 只验证 UART1 收发，以下为 RX 模块的使用约定。每个应用用资源宏预留本路存储，提供 RX 任务入口和解析函数。BSP 初始化 ring、二值信号量并创建接收任务。UART RX 模块负责串口硬件初始化、接收、唤醒、解析调用和异常停收。

新增硬件表以外的串口时，需在 UART 模块中补对应的硬件接入。上层不提供启动函数，DMA 普通回调只用于中断接入，不作为配置查找键。

## 文件分工

```text
./
├─ BSP/uart/
│  ├─ uart.h                  收发公共接口
│  ├─ uart_storage.h          静态资源定义宏与实例存储布局
│  ├─ uart_hw.h/.c             硬件表、初始化、IDLE 阈值及 RX 门控配置
│  ├─ uart_callbacks.c         CT 回调按方向和实例分派
│  ├─ rx/
│  │  ├─ uart_rx.c             RX 注册及公共入口
│  │  ├─ uart_rx_frontend.h/.c 循环 DMA、ISR 采集和重开
│  │  └─ uart_rx_backend.h/.c  启停、任务唤醒、解析与读计数提交
│  └─ tx/                      独立的异步报文发送
├─ APP/
│  ├─ app_freertos/
│  │  ├─ app_freertos.c         FreeRTOS 内核钩子
│  │  └─ freertos_user_config.h FreeRTOS 用户扩展配置
│  ├─ sbus/                   UART3 接收、SBUS 解包和通道数据
│  ├─ jy901s/                 UART0 收发、WIT 解包和传感器数据
│  └─ labs/
│     └─ lab_test.c/.h         实验注册入口和当前实验的静态资源
└─ common/project_config.h    工程全局配置及实验开关
```

上层只包含 `uart.h`。RX 的两个内部头文件声明前后端协作方法；文件私有函数只留在对应 `.c`。CT 回调声明使用实际生成头，不重复维护一份回调声明。`uart_rx.c` 按串口号保存指针，每路状态均在对应 APP 提供的接收对象内。

1. [Hardware_Init](../src/main.c) 完成 DMA 和 DMAMUX 初始化后调用一次 [Uart_InitHardware](../BSP/uart/uart_hw.c)。BSP 遍历已接入的硬件表。每路均先调用 RTD，再设置空闲字符数，此时尚未启动收发。
2. [main](../src/main.c) 依次调用 `Jy901s_Init()`、`Sbus_Init()`，启用 UART1 实验时再调用 `LabTest_Init()`。每个 APP 在自己的初始化函数内准备资源、注册本路、创建任务并提交 `UartRx_Start()`。
3. 调度器启动后，任务中的 Process 开启接收。启动接收和 IDLE 后重开都沿用已配置的阈值。

`APP_TEST_ENABLE` 仅控制测试入口。旧版 RX 实验的协议和校验代码可在基线 `d43ebff` 中查看。[当前综合实验](../tests/uart_duplex/README.md)注册一路 RX 和一路 TX，均绑定 UART1。


## 对象与归属

各 APP 在调度器启动前串行调用 `UartRx_Init(&resources, &config)` 注册本路。BSP 按 `config->uartInstance` 直接索引 `s_rxByInstance[LPUART_INSTANCE_COUNT]`。UART0 和 UART3 分别使用下标 0 和 3，与注册先后无关。

每个串口只能成功注册一次 RX。重复使用已注册的串口号、接收对象、ring 对象或 RX 唤醒信号量时，注册返回 false，已有绑定不变。上层须保证各路 ring 的底层缓冲区互不重叠，RX 唤醒信号量不能兼作 TX 完成信号量。

`UART_RX_DEFINE` 生成静态资源与只读描述。描述中的接收对象包含前端、后端和任务句柄。BSP 在本路任务创建成功后才发布注册关系。

| 部分 | 保存的内容 | 谁维护 |
| --- | --- | --- |
| 前端 | 只读硬件表项指针、DMA 逻辑通道、ring/信号量引用、采集位置、接收许可、内嵌 256 字节 DMA 缓冲 | 前端方法 |
| 后端 | ring/信号量引用、启停状态 | 后端方法 |
| 解析器 | 半包、协议、净荷与业务状态 | 上层解析函数 |

[uart_storage.h](../BSP/uart/uart_storage.h) 提供静态分配所需的完整类型。`UartRx_Init` 初始化本路 ring，创建一个二值信号量，将同一个 ring 和信号量句柄分别传给前后端。前端在 ISR 中写入数据并唤醒任务，后端消费数据并通过前端接口控制启停。

对象内的 256 字节 DMA 缓冲按 32 字节对齐。资源宏将接收对象放入 `.mcal_bss_no_cacheable`，软件 ring 和任务栈位于普通 RAM。资源描述和所指存储必须长期有效，注册后不能清零、复制或移动。

## 公共接口

```c
typedef struct
{
    uint8_t uartInstance;
    const char *taskName;
    UBaseType_t priority;
    TaskFunction_t taskEntry;
    void *taskArgument;
} UartRx_Config;

typedef void (*UartRx_ParseFn)(
    void *context, const uint8_t *data, uint32_t size);

void Uart_InitHardware(void);
bool UartRx_Init(const UartRx_Resources *resources, const UartRx_Config *config);
bool UartRx_Start(uint8_t uartInstance);
bool UartRx_Stop(uint8_t uartInstance);
UartRx_State UartRx_GetState(uint8_t uartInstance);
void UartRx_Process(uint8_t uartInstance,
                    UartRx_ParseFn parse, void *parserContext);
```

配置可为局部变量。任务入口通过 `taskArgument` 接收长期有效的上下文。前后端使用同一路二值信号量，初始为空，启停时复用。

Start/Stop 返回请求是否接受，并给出本路同一个信号量，通过 GetState 确认完成。初始化成功后处于 STOPPED；状态仅有 UNINITIALIZED、STOPPED、STARTING、RUNNING、STOPPING。每路只有一个用户任务调用 Process，解析函数及上下文由本次调用传入，不另设长期绑定接口。

## 硬件映射与接收注册

[收发共用的 s_uartHardware](../BSP/uart/uart_hw.c) 是板级只读表。每项给出 UART 实例、基址、CT 配置引用、RX 门控配置 `rxMux`（DMAMUX 实例、局部通道和请求源）、IDLE 编码以及是否支持 REIR。`Uart_InitHardware()` 遍历整张表完成硬件初始化。各 APP 只注册自己使用的串口和方向。

| UART | CT 的 RxDMAChannel | eDMA 实际目标 | DMAMUX 请求源 | IDLE |
|---|---|---|---|---|
| UART0 | `SA_DMA_LOGIC_CH_0` | eDMA0 CH1 | DMAMUX0 CH1，LPUART0_RECEIVE | 1 字符 |
| UART1 | `SA_DMA_LOGIC_CH_2` | eDMA0 CH0 | DMAMUX0 CH0，LPUART1_RECEIVE | 8 字符 |
| UART2 | `SA_DMA_LOGIC_CH_4` | eDMA0 CH17 | DMAMUX1 CH1，LPUART2_RECEIVE | 8 字符 |
| UART3 | `SA_DMA_LOGIC_CH_6` | eDMA0 CH16 | DMAMUX1 CH0，LPUART3_RECEIVE | 8 字符 |

注册时，前端绑定硬件表项，从 [UART 配置](../generate/src/Lpuart_Uart_Ip_Sa_PBcfg.c) 读取 RX DMA 逻辑通道。启停和 IDLE 重启时，前端复制该表项的 `rxMux`，仅在副本中控制 ENBL 位。DMA 回调只传递中断事件。

修改 CT 路由后，须核对 [eDMA 硬件通道](../generate/src/Dma_Ip_Sa_PBcfg.c) 和 [DMAMUX 配置](../generate/src/Dma_Mux_Ip_PBcfg.c)，同步更新 `rxMux`。其中 Channel 为实例内的局部通道号，ENBL 为 1，TRIG 为 0。注册时不再扫描生成表检查路由冲突。

## 内部接口与调用关系

`uart_rx_frontend.h` 仅供模块内部使用。前端操作直接接收所属对象：

| 接口 | 职责 |
| --- | --- |
| `UartRxFrontend_Init(self, uartInstance, ring, wake)` | 绑定本路硬件表项、RX DMA 通道、ring 和信号量 |
| `UartRxFrontend_Start(self)` | 完成 DMA 接收准备并启动 |
| `UartRxFrontend_BlockRequests(self)` | 接受 Stop 时立即阻断接收，禁止 IDLE 再次放行 |
| `UartRxFrontend_Stop(self)` | 在任务中停稳硬件、丢弃 DMA 尾部并重置采集位置 |
| `UartRxFrontend_HandleInterrupt(self, event, taskWoken)` | 采集并唤醒任务，接收不可继续时返回 `UART_RX_FRONTEND_STOP_REQUIRED` |
| `UartRx_HandleInterrupt(uart, event)` | 按注册关系分派事件，在中断返回前同步异常停收状态并请求调度 |

`uart_rx_backend.h` 的内部接口由 `uart_rx.c` 调用：

| 接口 | 职责 |
| --- | --- |
| `UartRxBackend_Init(self, ring, wake)` | 绑定后端 ring/信号量并建立 STOPPED 状态 |
| `UartRxBackend_RequestStart(self)` | 接受启动请求并给信号量 |
| `UartRxBackend_RequestStop(self, frontend)` | 撤销前端接收许可，接受停止请求并给信号量 |
| `UartRxBackend_RequestStopFromISR(self)` | 前端请求停收时，将 STARTING 或 RUNNING 改为 STOPPING |
| `UartRxBackend_GetState(self)` | 在短临界区中读取状态 |
| `UartRxBackend_Process(self, frontend, parse, context)` | 在任务中完成启停或处理一个 ring 连续段 |

后端通过参数取得本路前端，只调用前端接口，不直接修改其成员，也不长期保存前端指针。前端不引用后端。协议函数仅在 Process 的调用期间使用，不存入底层全局变量。

事件接入口按 UART 号找到本路对象。正常字节通过 ring 和信号量传递。前端已阻断接收时，入口根据本次返回值调用后端的停收接口，无需在前端保存后端指针。

两条启动路径共用前端实现中的私有硬件启动函数，不增加接口或外部启动回调：

- 首次启动：`UartRx_Start(uart)` 提交请求并给信号量 → 用户任务中的 `UartRx_Process()` → `UartRxFrontend_Start(self)` → 内部硬件启动逻辑。
- IDLE 重开：`UartRxFrontend_HandleInterrupt(self, IDLE, &taskWoken)` 补收并通知 → 同一个内部硬件启动逻辑。此时不调用公共异步 Start，也不从 ISR 调用仅供任务使用的前端 Start 入口。

共用的硬件启动逻辑须适用于 ISR 上下文，负责受控地准备循环 DMA 参数并放行接收。RTD `AsyncReceive()` 会设置 DREQ=1，前端在 DMAMUX 关闭期间恢复循环参数，最后放行接收请求。

## 两路初始化示例

[Jy901s_Init](../APP/jy901s/jy901s.c) 和 [Sbus_Init](../APP/sbus/sbus.c) 分别注册 UART0 和 UART3。各自在文件作用域使用一次宏，以下为接收端片段。

```c
/* jy901s.c */
UART_RX_DEFINE(s_jy901sUartRx, 1024U, JY901S_STACK_WORDS);

/* Jy901s_Init 内 */
const UartRx_Config rx = {
    .uartInstance = JY901S_UART_INSTANCE, .taskName = "JY901Rx", .priority = 5U,
    .taskEntry = Jy901s_RxTask, .taskArgument = &s_jy901sRx
};
if (!UartRx_Init(&s_jy901sUartRx, &rx))
{
    return pdFAIL;
}
```

```c
/* sbus.c */
UART_RX_DEFINE(s_sbusUartRx, 512U, SBUS_STACK_WORDS);

/* Sbus_Init 内 */
const UartRx_Config rx = {
    .uartInstance = SBUS_UART_INSTANCE, .taskName = "SbusRx", .priority = 5U,
    .taskEntry = Sbus_RxTask, .taskArgument = &s_sbusRx
};
if (!UartRx_Init(&s_sbusUartRx, &rx))
{
    return pdFAIL;
}
```

JY901S 还注册 UART0 的 TX。各 APP 创建控制任务，保存通知目标后才请求接收。调度器启动后，接收任务在 `UartRx_Process` 内完成硬件启动。

CT 回调的实现见 [uart_callbacks.c](../BSP/uart/uart_callbacks.c)。DMA 回调不带实例参数，由本路回调向 `UartRx_HandleInterrupt()` 传入 UART 号。普通回调传递 `UART_RX_FRONTEND_DMA_PROGRESS`，错误回调传递 `UART_RX_FRONTEND_RX_ERROR`。通用 UART 回调直接使用 RTD 传入的硬件实例号。

两个接收任务各自循环调用 `UartRx_Process`，每次传入本路解包回调和上下文。

```c
/* Jy901s_RxTask */
UartRx_Process(JY901S_UART_INSTANCE, Jy901s_Parse, &s_jy901sRx);

/* Sbus_RxTask */
UartRx_Process(SBUS_UART_INSTANCE, Sbus_Parse, &s_sbusRx);
```

## 信息流与时序

1. UART 接收请求驱动 DMA 写入本路前端的 256 字节缓冲。
2. 半程或整轮中断经 RTD DMA IRQ 进入本路普通回调；事件入口按已注册 UART 号找到前端，前端复制尚未提交的字节到本路 ring。
3. 前端先提交 ring 写计数，再给本路信号量。信号量使任务就绪；解析器不会在 ISR 中运行。
4. 调度到用户任务后，Process 从同一路 ring 获取连续字节，调用该任务传入的解析函数。函数返回表示接收了这段全部字节，再由 Process 提交 ring 读计数。
5. 解析器在自己的 context 中保存半包，解析出净荷后自行处理。

IDLE 使用已确定的顺序：RTD 先收尾停收 → 通用 UART 回调进入前端 → 补收未提交的 DMA 尾部 → 提交 ring 并给信号量 → 前端重新开启一次循环接收 → 退出中断后任务才能获得调度。重开时的循环参数恢复属于前端内部处理；主动 Stop 已撤销接收许可时不再重开。IDLE 不直接调用解析器，也不被模块当作协议帧边界。

Process 先检查启停状态和 ring，无工作才等待信号量，醒来后再次检查。二值信号量只表示需要检查，通知可以合并，不能用通知次数计算字节数。前端只推进写计数，后端只推进读计数；各路 ring、信号量、采集进度和解析器上下文分别独立。

Stop 接受时立即阻断接收和下一次取数。当前已选中的解析数据处理并提交后，Process 完成前端停稳、清空剩余 ring 并进入 STOPPED，不复位解析器。解析函数接收本次全部字节，不能保留输入指针；半包和净荷都由解析器处理。

首次启动和 IDLE 重启均先关闭本路 DMAMUX 请求并确认 DMA 停稳。IDLE 路径还会补收尾部并通知任务。随后调用 RTD AsyncReceive、恢复循环参数、放行 ERQ，最后重新打开 DMAMUX。UART0 的 IDLE 阈值为 1 个字符，UART1 至 UART3 均为 8 个字符。UART1 实验要求段内空闲 ≤ 300 μs，段间空闲 ≥ 2 ms。详见[测试计划](../tests/uart_rx/plan/TEST_PLAN.md)。

### DMAMUX 并发保护

任务启动一路接收时，另一路可能因 IDLE 中断重新开启接收。两者都调用不可重入的 `Dma_Mux_Ip_Init()`。运行时统一由 `UartRxFrontend_SetMux()` 在 OsIf 临界区内更新单路并执行数据同步屏障。等待 DMA 停稳的循环在外部执行。系统启动时的全局 DMAMUX 初始化早于接收注册，不与该路径并发。

任务通过 FreeRTOS 临界区保护首次启动和停收时的请求关断。首次启动时，RTD 退出内层临界区后，任务的外层保护仍持续到循环配置恢复完成。其他模块若在运行时更新 DMAMUX，需要遵守相同的保护约定。

单核下，各路 UART 和 RX DMA 中断使用相同的抢占优先级（当前为 6），互不抢占，且允许调用 FreeRTOS FromISR 接口。采集、通知和 IDLE 重启不再整体屏蔽中断。STM0（优先级 5）可在 DMAMUX、RTD 和 FreeRTOS 的局部临界区之外抢占。更高优先级的中断不得操作接收对象及其硬件。IDLE 恢复时间预算须包含抢占耗时。

## 接收异常时的收尾

- RTD 在同一个 `Uart_EventCallback()` 中分派不同事件。`EVENT_ERROR` 还可能来自发送侧，因此仅在中断中查询 RX 状态并处理已确认的接收错误。主动 Abort 期间的同步错误回调不会再次触发中断处理。
- 接收错误、读取 CITER 失败、CITER 超出缓冲区范围、IDLE 门控或等待 DMA 停稳失败、IDLE 重启失败都会阻断接收。无法确认采集位置时不提交尾部，也不重新开启 DMA。正常 IDLE 已经给过信号量，重启失败时不重复给。分发入口在 ISR 退出前通知后端进入 STOPPING。启动任务仅在状态仍为 STARTING 时发布 RUNNING。
- RX DMA 错误回调直接触发同一停收流程。同一次中断中随后到达的普通 DMA 回调会被忽略。若 RTD 因通道错误拒绝清 ERQ，前端已关闭 DMAMUX、RDMAE 和接收器。任务在 DMA 停稳并完成 Abort 后重试，仍有锁存错误时清除本路错误并再次关闭 ERQ。
- 已选中的解析段允许处理完。任务确认 DMA 停稳、RTD 收尾成功、RE 清零且已成功关闭 ERQ 后，清空剩余 ring 和采集位置并发布 STOPPED。未停稳时保留 STOPPING，延迟一个系统节拍后由任务再次处理。模块不会复位解析器或自动重启。
- 公共状态只描述启停进度，暂不提供故障分类和自动恢复。ring 空间不足时仍只写入能容纳的字节。

## 新增一路串口

以 UART2 为例，当前工程已有 UART2 的硬件表、CT 回调和 DMA 路由。启用前仍要在 CT 中补齐实际引脚复用。

1. 核对 UART2、eDMA0 CH17 和 DMAMUX1 CH1 的接收路径。若需要 TX，再核对 CH19 及 DMAMUX1 CH3。
2. 在应用文件中使用 `UART_RX_DEFINE(s_rx, 1024U, 512U)`，按需添加 `UART_TX_DEFINE(s_tx, 4U, 512U)`。定义解析器和 RX 任务入口。
3. 初始化时配置 `.uartInstance = UART_INSTANCE_2`，传入任务名、优先级、入口和上下文。调用 `UartRx_Init(&s_rx, &rx)`，按需调用 `UartTx_Init(&s_tx, &tx)`。
4. 业务资源就绪后提交 `UartRx_Start(UART_INSTANCE_2)`。RX 任务循环调用 `UartRx_Process(UART_INSTANCE_2, Protocol2_Parse, argument)`。发送命令用 `UartTx_Submit`。
5. 在调度器启动前调用新应用的初始化函数并检查结果。

## 验证方法

从工程根目录执行以下命令。两个主机程序都直接编译当前 BSP，RTD、寄存器和调度行为由模型提供。

```powershell
python -B tests/uart_rx/run_instance_tests.py
python -B tests/uart_rx/run_frontend_current_tests.py
```

第一组覆盖注册、启停、信号量合并、ring 回卷与解析消费。第二组覆盖半程、整轮、IDLE 补收重开、DMA 位置异常、错误停收及中断顺序。主机模型无法测量板上的 IDLE 死区和 DMA 服务延迟。

[历史板测](../tests/uart_rx/README.md)使用接收校验固件。当前 [UART1 综合实验](../tests/uart_duplex/README.md)使用 ULB2 命令握手。

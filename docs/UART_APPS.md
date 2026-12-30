# SBUS 与 JY901S 接入

> S32K396 主仓固件的接线、逻辑通道与测试步骤见 [四路串口和 SW1](S32K396_LAN8651.md#四路串口和-sw1)。下文的 CT 表格及 UART1 台架流程记录原实验工程。

[main](../src/main.c) 先完成硬件初始化，再串行调用 `Jy901s_Init()`、`Sbus_Init()`。开启 `APP_TEST_ENABLE` 时还会调用 `LabTest_Init()`。全部成功后才启动调度器。任何一步失败都停在启动阶段，已注册的方向仍然有效，不能重新执行整套初始化。

## 任务与静态资源

| 应用 | 串口 | RX ring | TX 块数 | RX / TX 任务 | 应用任务 |
| --- | --- | ---: | ---: | --- | --- |
| [JY901S](../APP/jy901s/jy901s.c) | UART0 | 1024 B | 4 | JY901Rx / JY901Tx | JY901Ctrl |
| [SBUS](../APP/sbus/sbus.c) | UART3 | 512 B | 无 | SbusRx | SbusCtrl |
| [LabTest](../APP/labs/lab_test.c) | UART1 | 2048 B | 5 | RX1 / TX1 | LabCtrl、LabPeer |

[串口公共头](../BSP/uart/uart.h)提供 `UART_RX_DEFINE(name, ringBytes, stackWords)` 和 `UART_TX_DEFINE(name, blockCount, stackWords)`。在应用的一个 .c 文件中按方向定义，宏只预留静态空间。BSP 在 `UartRx_Init` 中创建 ring、唤醒信号量和接收任务，在 `UartTx_Init` 中创建指针队列、完成信号量和发送任务。块池每块可提交 1 至 256 字节。接收对象及发送池放在不可缓存 RAM，任务栈和软件队列留在普通 RAM。

APP 选择串口、容量、任务名、优先级和 RX 任务入口。局部配置只在初始化期间读取，`taskArgument` 指向的解码上下文须长期有效。业务任务创建完成后，APP 调用 `UartRx_Start`。接收任务进入 `UartRx_Process` 后才会真正启动硬件。依赖回复的命令要等 RX 进入 `UART_RX_RUNNING`。

## CT 核对表

下表根据 [Pins](../board/Siul2_Port_Ip_Cfg.c)、[LPUART](../generate/src/Lpuart_Uart_Ip_Sa_PBcfg.c)、[eDMA](../generate/src/Dma_Ip_Sa_PBcfg.c) 和 [DMAMUX](../generate/src/Dma_Mux_Ip_PBcfg.c) 整理。每列均按 RX / TX 排列。

| UART | 引脚 | 格式与标称波特率 | 逻辑通道 | eDMA0 硬件通道 | DMAMUX 实例及局部通道 |
| --- | --- | --- | --- | --- | --- |
| 0 | PTB0 / PTB1 | 8N1，9600 | 0 / 1 | 1 / 3 | 0，1 / 3 |
| 1 | PTD0 / PTD1 | 8N1，115200 | 2 / 3 | 0 / 2 | 0，0 / 2 |
| 2 | 当前未分配 | 8N1，115200 | 4 / 5 | 17 / 19 | 1，1 / 3 |
| 3 | PTC20 / PTC19 | 8E2，100000 | 6 / 7 | 16 / 18 | 1，0 / 2 |

UART2 已有硬件表和 DMA 回调，当前没有 APP 注册。UART3 配置了 TX 路由，SBUS 只创建 RX。各路 UART 和 DMA 中断优先级为 6，见 [IntCtrl](../generate/src/IntCtrl_Ip_Cfg.c)。

[project_config.h](../common/project_config.h) 中 `CONFIG_UART3_RX_INVERTED=1` 对应直接接入标准反相信号。接收机已输出正常 UART 极性或板外有反相器时设为 0。RXINV 在 BSP 首次接收前设置，无需软件逐字节取反。

若实物为 SCH_S32K396_EVB Rev 1.0，连接前对照原理图第 2、5 页确认 R54、R46、R47 与板载 LIN 收发器的装配和连接。不要把外设 TX 和 LIN 收发器的 RXD 输出并接。传感器使用逻辑电平端口，共地，确认电平兼容。不要连接 LIN 总线端。

## 从接收到控制任务

两个传感器的 RX、TX 和控制任务栈均为 512 个栈字，优先级分别为 5、3、4。LabTest 使用 640 个栈字。发送任务统一执行 BSP 内的 `UartTx_Task`，每路有独立参数、任务栈和队列。

```text
UART3 → DMA → ring → SbusRx  → Sbus_Parse   → s_sbusRx.latest   → 通知 SbusCtrl
UART0 → DMA → ring → JY901Rx → Jy901s_Parse → s_jy901sRx.latest → 通知 JY901Ctrl
UART0 ← DMA ← JY901Tx ← 发送队列 ← UartTx_Submit ← JY901Ctrl
UART1 ← DMA ← TX1 ← UartTx_Submit ← LabCtrl ← 两个传感器的快照
```

半程、整轮、IDLE 中断只提交新增字节并唤醒 RX 任务。解包回调保留跨段半帧，完整帧才更新净荷。[SBUS](../APP/sbus/sbus_parse.c) 和 [JY901S](../APP/jy901s/jy901s_parse.c) 在接收停稳后丢弃半帧并撤销旧数据有效位，等待 10 ms 后重启。LabTest 保留由实验命令控制启停的方式。

| 调试观察点 | 含义 |
| --- | --- |
| `s_sbusRx.status` | 等待、正常、丢帧、失控或超时。默认帧龄上限为 50 ms。 |
| `s_jy901sRx.latest`、`s_jy901sRx.angleAt` | 最近数据及角度解包时刻。仅有效 0x53 帧刷新姿态，默认上限为 300 ms。 |
| `s_request.state` | 最近一次寄存器读取状态，0x5F 应答等待上限为 200 ms。 |

UART1 上电及实验结束后静默 2 s，空闲时每 200 ms 尝试上报一组状态。实验运行期间暂停状态上报。数据和状态通过各自模块的快照接口读取，两路设备的采样时间可以不同。

## 任务中读取与发送

业务任务只需包含对应的 `sbus.h` 或 `jy901s.h`，由各模块在短临界区内复制净荷和状态。各模块通过 `*_types.h` 与协议代码共享数据类型。编解码接口在 `*_protocol.h` 中声明，解包回调和复位接口在 `*_internal.h` 中声明。

```c
SbusFrame rc;
Jy901sSnapshot imu;

if (Sbus_GetSnapshot(&rc) == SBUS_READY)
{
    /* rc.channels[0] 对应 CH1。 */
}
Jy901s_GetSnapshot(&imu);
if (imu.angleValid)
{
    /* imu.data.angleDeg[0..2] 依次为横滚、俯仰和航向，单位为度。 */
}
```

需要自定义帧龄时可用 `Sbus_Read(&rc, maxAgeTicks)`。只关心已接收的数据类型时用 `Jy901s_Read(&imu.data)`。

SBUS 没有帧校验和。函数检查帧格式、接收机的丢帧与失控标志，以及从解包时刻计算的帧龄。JY901S 各类数据独立更新，validMask 只表示本次启动后曾收到该类型，不能推断各项同时采样或一直在线。

`JY901Ctrl` 首次收到有效角度且尚未发起过读请求时，自动提交一次 `FF AA 27 3D 00`，不解锁、不写配置、不自动重试。0x5F 回包更新 `s_jy901sRx.latest.registerFrames` 和 `registers[0..3]`，对应 0x3D 至 0x40 的横滚、俯仰、航向和温度原始值。看实时姿态用 `angleDeg[0..2]`，它由 0x53 周期帧更新。

如需再次读取，可在任务中调用 `Jy901s_ReadRegisters(0x3DU, pdMS_TO_TICKS(20U))`。20 ms 是等待空闲发送块的上限，返回 true 仅表示入队。0x5F 不带请求地址，有读请求在途时再次提交会返回 false。超时后若立即读其他地址，迟到回包仍有可能被当成下一次响应。

通用指令入口为 `Jy901s_SendCommand(reg, value, timeout)`，每次提交 5 字节。修改配置时由同一任务按维特指引在解锁窗口内发送解锁、目标指令和必要的保存指令。不要把入队成功当作传感器已执行，修改波特率时还需同步 MCU 串口速率。

## Flash 启动与 DMA 状态表

[CT 生成的通道表](../generate/src/Dma_Ip_Sa_PBcfg.c) 中 `Dma_Ip_paxHwChannelStateArrayPB` 有 8 个指针，共 32 字节，每个元素都需要一个初始地址。状态对象本身可以从零开始，指向这些对象的指针必须保留地址值。

1. [Flash 链接脚本](../Project_Settings/Linker_Files/linker_flash_s32k396.ld) 给初始化数据安排两处地址。Flash 里存初值，运行时表在不可缓存 SRAM 的 `0x20460000`。
2. [启动汇编](../Project_Settings/Startup_Code/startup_cm7.s) 上电先清 SRAM 初始化 ECC。随后 [init_data_bss](../Project_Settings/Startup_Code/startup.c) 按复制表把初值从 Flash 搬到 RAM，再清零指定的 BSS。
3. 进入 `main` 后，[Dma_Ip_Init](../RTD/src/Dma_Ip.c) 通过指针找到各通道状态，指针为空时会跳过该通道的初始化。

原链接脚本遗漏 SAF 输入段。链接器把几段可写数据排在 `__text_end` 赋值之前，位置计数器已经进入 RAM，后续 `__sram_data_rom` 和 `__non_cacheable_data_rom` 跟着落入 RAM，启动清零会破坏初值。修复后 SAF 代码和常量归入 Flash，普通数据、BSS、非缓存 BSS 各自归入对应区域，跨复位保留数据位于普通 BSS 前。链接断言检查复制源范围。

复查时在当前构建的 .map 中查 `__ROM_NO_CACHEABLE_START`，它应在程序 Flash 内，具体地址会随代码大小变化。在 `main` 入口查看 `Dma_Ip_paxHwChannelStateArrayPB[4]`，应等于 `&HwChannel4StatePB`。这里的 4 是逻辑通道，实际硬件通道为 eDMA0 CH17。SBUS 使用逻辑通道 6，对应 eDMA0 CH16。

## 验证

在工程根目录运行下列主机测试。测试替代了 RTD、硬件和调度器，实机仍需核对引脚极性、时钟、DMA、中断和实际数据。

```powershell
python -B tests/uart_apps/run_tests.py
python -B tests/uart_rx/run_instance_tests.py
python -B tests/uart_rx/run_frontend_current_tests.py
python -B tests/uart_tx/run_tests.py
python -B tests/uart_duplex/check_protocol.py
```

实机先看 `UartRx_GetState(UART_INSTANCE_0)` 与 `UartRx_GetState(UART_INSTANCE_3)` 是否进入 `UART_RX_RUNNING`，再核对 SBUS 单通道变化与断信号、维特姿态角与上位机对照值、UART0 的读寄存器响应。最后单独复测 UART1 原实验。

参考 [SBUS 帧格式](https://github.com/bolderflight/sbus)、[JY901S 规格](https://wit-motion.cn/proztmz/22.html) 和 [WIT 标准协议](https://wit-motion.gitbook.io/witmotion-sdk/wit-standard-protocol/wit-standard-communication-protocol)。

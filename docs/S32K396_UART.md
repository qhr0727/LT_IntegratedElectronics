# S32K396 UART 移植说明

目标为 Empty 的 S32K396、176 LQFP、M7_0 单核。交付物为 UART、RingBuffer、HAL 和 FreeRTOS 四个静态库。启动文件、系统时钟初始化、MPU 和固件链接脚本由目标工程提供。

- [Board](../bsp/board/s32k396_empty/board_uart_config.h) 仅定义逻辑通道、引脚和默认参数。
- [HAL](../bsp/hal/s32k3/s32k396/) 通过 NXP RTD 7.0.1 的 `S32K39_*.h` 访问寄存器。无需引入 OsIf、SchM 或 FreeRTOS。
- [Drivers](../drivers/uart/README.md) 在 `uart_hw.c` 转换配置，创建 FreeRTOS 收发任务。RX 由驱动管理独立循环 DMA，结合半程、整轮和 IDLE 采集。TX 由 UART HAL 管理 DMA，等线路 TC 后上报发送完成。

## 资源映射

下表中的引脚按 TX、RX 排列，DMA 按 RX、TX 排列。调用 `Uart_InitHardware` 使用第一列的逻辑通道。

| 通道 | 外设 | TX / RX | 格式 | IDLE 字符数 | 逻辑 DMA RX / TX | eDMA0 物理 RX / TX |
| --- | --- | --- | --- | --- | --- | --- |
| 0 | LPUART0 | PTB1 / PTB0 | 9600 8N1 | 1 | 0 / 1 | 1 / 3 |
| 1 | LPUART1 | PTD1 / PTD0 | 115200 8N1 | 8 | 2 / 3 | 0 / 2 |
| 2 | LPUART3 | PTC19 / PTC20 | 100000 8E2，RX 反相 | 8 | 6 / 7 | 16 / 18 |
| 3 | LPUART2 | PTD7 / PTD8 | 115200 8N1 | 8 | 4 / 5 | 17 / 19 |

为保留 SBUS 的逻辑通道 2，LPUART2 使用逻辑通道 3。TX 为 PTD7（MSCR103，ALT2），RX 为 PTD8（MSCR104，IMCR189 ALT9）。DMAMUX1 的通道 1 选 RX 请求 39，通道 3 选 TX 请求 38。与 LPUART3 共享 DMA 中断向量，优先级均为 6。

按下列时钟计算，LPUART1 实际约为 115440 Bd。LPUART2 以 40 MHz、OSR 29、SBR 12 工作，实际约 114943 Bd。8N1 每字符 10 位，耗时 87 µs。最后一个停止位结束后，RX 连续空闲 8 个字符时间（696 µs）触发 IDLE。此移植支持 7、8 数据位，1、2 停止位，无校验、奇校验或偶校验，无硬件流控。Board 还可以描述其他格式，驱动会在初始化时拒绝不支持的组合。

## 接入顺序

1. 按 Empty 配好时钟和分区。FreeRTOS 使用 320 MHz 核心时钟、1 kHz 节拍。LPUART0、1 采用 AIPS_PLAT 80 MHz，LPUART2、3 采用 AIPS_SLOW 40 MHz。时钟变化时同步修改 HAL 编译宏 `S32K396_AIPS_PLAT_HZ`、`S32K396_AIPS_SLOW_HZ`。HAL 检查门控状态，无法由门控位推断实际频率。
2. 启用 SIUL2、所用 LPUART、eDMA0、DMAMUX0/1 及 TCD 0～3、16～19 的时钟。eDMA0 的 HALT、HAE 均须清零。保留 Empty 单核启动对 eDMA 调试冻结的配置。仅在使用非零超时的 HAL 轮询接口时才需 STM0 连续计数，16 MHz 输入、CPS 为 15，计数频率 1 MHz。
3. 将向量表复制到可写 RAM 并设置 `VTOR = 0x20000000`，通过 MSCM 将 IRQ 141～144 和 4、5、12、13 路由至 M7_0。首次绑定前保持这些 NVIC 中断禁用。HAL 安装向量并统一设为优先级 6。DMA 入口使用 `S32_Dma0_Ch*_Ch*_Irq`，由 HAL 通过 RAM 向量表绑定。每对 DMA 通道共享向量，须一起留给本端口。避免在 RTD 中重复初始化这些外设、引脚和中断。
4. 链接脚本将 `.mcal_bss_no_cacheable` 放进 DMA 可访问的非缓存 SRAM，按 Empty 使用 `0x20460000` 至 `0x2046FEFF`。核对链接映射和 MPU 属性。构建目标会将 `UART_DMA_STORAGE` 传给声明收发缓冲的源文件。
5. 按 [驱动示例](../drivers/uart/README.md#接入示例) 在调度前完成硬件初始化、RX/TX 注册和启动请求。调度后等 `UART_RX_RUNNING` 再发首包。若初始化失败，先检查时钟门、VTOR、MSCM、IRQ 和 DMA 通道是否已被其他模块占用。

## 收发时序

- RX 使用手动 UART 和独立循环 DMA。IDLE 时请求保持开启，半区、整轮与 IDLE 均在确认 ACTIVE 清零、两次 CITER 一致且无错误后才采集。IDLE 后任务还会补查末字节。上层解析必须能处理跨段数据。
- 主动停收和中断故障都先阻断本路请求。若 ACTIVE 仍置位，DMA 缓冲区保持占用，后端停留在 STOPPING，等接收任务确认停稳。故障期间禁止重启或清空仍被硬件访问的缓冲区。
- TX 的 DMA 中断只提示复核。普通模式需见到 DONE、ACTIVE 清零并确认没有错误，随后还要等待 UART 的 TC。漏中断时发送任务用相同条件复核，未确认完成才中止 TX。收发共用的 UART 保持另一方向运行。

## 构建

在仓库根目录用 PowerShell 运行。需要 CMake 3.20 及以上版本、Ninja、Arm GNU 工具链和本机的 RTD 设备头文件。

```powershell
$env:S32K3_RTD_ROOT = 'D:\S32_Design_Studio\S32DS\software\PlatformSDK_S32K3\RTD'
cmake -S tools/s32k396 -B tmp/port396/build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build tmp/port396/build
```

已有 ARM GCC 工程可以使用 [CMake 入口](../tools/s32k396/CMakeLists.txt) 并链接 `s32k396_uart`，它会引入 `s32k396_ringbuffer`、`s32k396_hal` 和 `s32k396_freertos`。CPU 参数为 Cortex-M7、Thumb、FPv5-D16、硬浮点。固件只链接一份内核和一份 FreeRTOS 移植。

## 可选回归

沿用上述环境，在本地临时目录安装 Unicorn 后执行。

```powershell
python -m pip install --target tmp/port396/python unicorn==2.1.4
$env:PYTHONPATH = Join-Path (Get-Location).Path 'tmp/port396/python'
cmake -S tools/s32k396 -B tmp/port396/regression -G Ninja -DCMAKE_BUILD_TYPE=Release -DS32K396_UART_TESTS=ON
cmake --build tmp/port396/regression
ctest --test-dir tmp/port396/regression --output-on-failure
```

[测试](../test/s32k396_uart/) 运行交叉编译的 ARM 指令。寄存器测试注入 DMA 进度、错误和中断，检查共享向量、稳定快照、漏中断复核及收发恢复。

集成测试链接真实内核，检查四路初始化、八个静态任务、八个中断向量、DMA 缓冲地址和收发资源隔离。仿真手动选择任务控制块、注入中断和节拍，执行实际接收处理函数和发送任务。用例覆盖 IDLE 与 HALF 同位置后迟到的第 129 字节、停收立即断流、异常后收尾、漏中断复核以及中止忙时保留报文块。仿真未启动调度器，未执行抢占式上下文切换，DMA 数据由测试写入。

`sim.ld` 仅供仿真。实板仍需验证调度器启动、物理引脚波形、DMA 访存和中断时序。建议先测单路回环，再做四路并发和跨半缓冲、整圈的连续收发。LPUART3 的 RX 已反相，回环时需匹配极性。

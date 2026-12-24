# CAN Drivers

从[公共接口](../include/can.h)和[静态资源](../include/can_storage.h)开始。每条逻辑总线由一个 FreeRTOS 分发任务管理接收和故障恢复。发送使用一条软件 FIFO 和一个硬件邮箱，由完成中断续发。

## 与 Empty 的对应关系

| 文件 | 负责的工作 |
| --- | --- |
| [can.c](can.c) | 准备和释放静态资源，保护阻塞调用，生成请求号，读取统计 |
| [can_hw.c](can_hw.c) | 唯一包含 `board_can_config.h` 的源文件，转换物理实例、引脚、协议、速率和过滤规则 |
| [can_callbacks.c](can_callbacks.c) | 核对控制器、端点和请求号，复制一帧、重挂接收、处理溢出和总线事件 |
| [can_rx.c](can_rx.c) | 注册独占队列，发布软件过滤表，启动硬件，分发完整帧，恢复收发 |
| [can_tx.c](can_tx.c) | 检查帧格式，等待容量，装载 MB0，处理完成、失败和续发 |
| [can_internal.h](can_internal.h) | 每路私有状态、静态存储和内部接口 |

保留 Empty 的六个入口和 `CAN_SUBSCRIBER_DEFINE`。应用按逻辑总线号访问，物理实例取自板表。原工程中直接访问 RTD 的部分改为调用通用 HAL。总线诊断使用 `Can_GetStats`。原台架读取 `g_can0` 的测时脚本和电机协议没有移入驱动。

| 所选板表 | 逻辑总线 | 物理实例 | 默认协议和位速率 | 接收端点 |
| --- | ---: | --- | --- | --- |
| s32k396_empty | 0 | CAN0 | 经典 CAN，1 Mbit/s | 20 帧增强 FIFO |
| board_a | 0 | CAN0 | 经典 CAN，500 kbit/s | 20 帧 FIFO |
| board_b | 0 | CAN1 | FD+BRS，500 kbit/s、2 Mbit/s | 20 帧 FIFO |
| board_b | 1 | CAN3 | 经典 CAN，250 kbit/s | 独立接收邮箱 |

Board A、B 用于示例和主机测试。S32K396 的实际引脚、时钟、向量和收发器条件见[移植说明](../../docs/S32K396_CAN.md)。

## 注册与收发

先在调度器启动前串行调用 `Can_Init`，再由每个消费者独立调用 `Can_Subscribe`。以下示例选择标准 ID 0x321。过滤表采用掩码，置 1 的位参与比较。

```c
#include "can.h"

CAN_SUBSCRIBER_DEFINE(monitor, 8U);

static const Can_Filter rules[] = {
    { .can_id = 0x321U, .can_mask = CAN_EFF_FLAG | CAN_RTR_FLAG | CAN_SFF_MASK }
};

Can_Status Monitor_Init(void)
{
    const Can_Config bus = {
        .hwFilters = rules,
        .hwFilterCount = 1U,
        .rxTaskPriority = 5U
    };
    const Can_SubscribeConfig sub = {
        .canInstance = CAN_INSTANCE_0,
        .filters = rules,
        .filterCount = 1U
    };
    const Can_Status result = Can_Init(CAN_INSTANCE_0, &bus);
    return (result == CAN_OK) ? Can_Subscribe(&monitor, &sub) : result;
}

Can_Status Monitor_Read(Can_Frame *frame)
{
    return Can_Read(&monitor, frame, pdMS_TO_TICKS(100U));
}

Can_Status Monitor_Send(void)
{
    const Can_Frame frame = { .can_id = 0x321U, .len = 2U, .data = {0x12U, 0x34U} };
    return Can_Write(CAN_INSTANCE_0, &frame, pdMS_TO_TICKS(10U));
}
```

- `Can_Init` 只准备资源。调度开始后，分发任务调用 `hal_can_start`，再挂接异步接收。对依赖启动顺序的消费者，建议让分发任务优先运行。任务在收发开放前访问会得到 `CAN_NOT_READY`。
- 订阅者使用各自的静态接收队列，每队列一个消费任务。硬件规则在初始化时写入，软件规则表按指针引用。新旧软件规则表均须长期有效，禁止原地改写。
- 硬件规则必须指定 EFF 和 RTR 掩码。扩展 ID 在 `can_id` 中加 `CAN_EFF_FLAG`。驱动只交付数据帧。FIFO 汇集多条硬件规则，水位达到 6 帧时报告积压。独立邮箱每条占一个，最多三个，跨邮箱的重叠规则受 HAL 能力限制。
- 软件规则按 `((id ^ can_id) & can_mask) == 0` 匹配。一个订阅者即使命中多条也只收到一次。`Can_SetFilters(&monitor, NULL, 0U)` 暂停新投递，已排队数据保留。单条 `{0U, 0U}` 接收所有通过硬件过滤的数据帧。
- `Can_Write` 无需订阅。等待只覆盖申请 FIFO 容量，`CAN_OK` 表示已复制。总线仲裁、无 ACK 和硬件重试会延长发送时间。任务不能根据等待时间自行重复提交同一帧。

## 缓冲和故障处理

每路有 32 帧公共接收队列、32 帧发送 FIFO 和最多 8 个订阅者。发送容量包含 MB0 的在途队首。两级接收均采用零等待投递，满时丢弃新帧。公共队列丢弃影响整路，由 `rxDropCount` 统计。单个订阅者队满只增加本订阅对象的 `dropCount`。硬件溢出事件独立计数，不能由此推算丢失的帧数。

- 只有匹配当前端点和非零请求号的终止回调才归还帧。普通总线错误只更新诊断。暂时无法重挂或续发时，由分发任务在有消息时或等待一个节拍后重试。永久拒绝的报文记为失败并归还槽位。
- HAL 的 Bus-Off 事件一次终止所有在途请求。已装载但未确认成功的队首计入 `txFailed`。恢复期间拒绝新写入，恢复后仅续发尚未装载的报文。任务先请求硬件恢复，若硬件不能安全撤销旧发送，则复位并重新启动。
- 复位或重启失败时进入故障态，剩余待发帧计为失败并归还容量，唤醒阻塞的单个队列读者。内部标记不会作为应用帧返回。
- 正常停机前应让调用者退出读写。系统任务调用 `Can_Deinit`，若仍有活跃调用、待发帧、在途帧或正在执行恢复，返回 `CAN_BUSY`。停机取消常驻接收并丢弃未读帧。硬件释放失败可重试。沿用 Empty 的调度前注册约定，调度中不能重新初始化。

## 编译与验证

使用单核 FreeRTOS，开启静态分配、计数信号量、任务删除与挂起，移植层须提供 `xPortIsInsideInterrupt`。同路中断使用相同抢占优先级，并满足 FreeRTOS 调用 FromISR 接口的优先级限制。

S32K396 工程链接 `s32k396_can`。其他工程编译本目录五个 C 文件，加入 `drivers/include`、`common`、`bsp/board/include`、一个 Board 目录、`bsp/hal/include` 和 FreeRTOS 头文件路径，链接相应 HAL 与内核。

默认帧布局与 Empty 一致，16 字节，载荷从偏移 8 开始。启用 `CAN_ENABLE_FD=1` 时所有调用方和驱动统一使用 72 字节布局。S32K396 CMake 可传 `-DCAN_ENABLE_FD=ON`，这只改变帧存储能力，Empty 板表仍是经典 CAN。FD 帧显式设置 `CAN_FRAME_FD`，需要速率切换时再加 `CAN_FRAME_BRS`，`CAN_FRAME_ESI` 仅接收有效。长度使用实际字节数，不补齐非法 DLC。

[主机回归](../../test/can_drivers/README.md)覆盖三个板表及故障注入。[ARM 集成用例](../../test/s32k396_can/check_driver.py)运行实际驱动、内核和 HAL，手动切换任务上下文。[S32K396 实板记录](../../docs/S32K396_CAN.md#s32k396-实板验证)包含内部回环、双适配器外部收发和过滤分发。故障注入和 CAN FD 的结论仍限于主机和仿真。

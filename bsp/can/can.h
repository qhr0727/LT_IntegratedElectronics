/**
 * @file can.h
 * @brief 经典 CAN 的异步发送和多订阅者接收。所有公共接口均禁止在 ISR 中调用。
 */
#ifndef BSP_CAN_H
#define BSP_CAN_H

#include "can_storage.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief 在 APP 的 .c 文件作用域声明一个订阅者及其独占队列存储。
 * @param name 静态资源描述符名称，订阅、读帧和换表时均传入 &name。
 * @param depth 队列能同时保留的完整帧数，必须为正的编译期常量。
 * @note 宏仅预留内存。Can_Subscribe 创建队列，消费任务由 APP 创建。
 */
#define CAN_SUBSCRIBER_DEFINE(name, depth) CAN_SUB_STORAGE_DEFINE(name, depth)

/** @brief CAN 公共接口返回值。调用方可区分参数错误、资源等待及总线状态。 */
typedef enum
{
    CAN_OK = 0,               /**< 当前操作成功。发送成功表示驱动已受理帧副本。 */
    CAN_ERROR,                /**< 底层调用、控制器启停或内部资源状态异常。 */
    CAN_BUSY,                 /**< 当前阶段不允许操作，或 RTD 报告发送 MB 忙。 */
    CAN_TIMEOUT,              /**< 等待期限内未取得帧或发送容量，包括零等待失败。 */
    CAN_INVALID_PARAM,        /**< 实例、资源、帧或过滤规则不符合接口约定。 */
    CAN_NOT_INITIALIZED,      /**< 控制器尚未准备好，或使用了未注册的资源描述符。 */
    CAN_NOT_READY,            /**< 收发尚未开放，或调用上下文不允许访问队列。 */
    CAN_ALREADY_REGISTERED,   /**< 对象、队列控制块或帧存储与已有订阅者重复。 */
    CAN_NO_RESOURCE,          /**< 订阅表已满或静态内核对象创建失败。 */
    CAN_BUS_OFF               /**< 检测到控制器已脱离总线，本次未提交新帧。 */
} Can_Status;

/** @brief 控制器级配置，所有 APP 共用。位时序和 FIFO 容量由芯片及 CT 配置决定。 */
typedef struct
{
    const Can_Filter *hwFilters;     /**< 扩展数据帧规则，掩码须包含 EFF 和 RTR。初始化时同步写入硬件。 */
    size_t hwFilterCount;            /**< 规则条数，当前 CAN0 的 CT 配置要求恰好两条。 */
    UBaseType_t rxTaskPriority;      /**< 公共分发任务的 FreeRTOS 优先级，与 NVIC 中断优先级无关。 */
} Can_Config;

/** @brief 单个 APP 的初始订阅，只能筛选已通过硬件过滤的帧。 */
typedef struct
{
    Can_Instance canInstance;        /**< 绑定的 CAN 控制器，当前仅支持 CAN_INSTANCE_0。 */
    const Can_Filter *filters;       /**< APP 持有的静态只读数组，按指针引用。 */
    size_t filterCount;              /**< 数组元素个数，初始订阅至少一条。 */
} Can_SubscribeConfig;

/**
 * @brief 准备 CAN 控制器、硬件过滤表、收发队列和公共分发任务。
 * @param[in] instance 板级实例，当前只提供 CAN_INSTANCE_0。
 * @param[in] config 控制器配置，函数返回后不再引用该结构或硬件过滤表。
 * @pre 时钟、引脚、OsIf 和中断控制器已初始化，在调度器启动前串行调用。
 * @retval CAN_OK 资源准备完成，可以注册订阅者。调度启动后由 Can0Rx 开启收发。
 * @retval CAN_INVALID_PARAM 实例、任务优先级或硬件过滤配置无效。
 * @retval CAN_BUSY 重复初始化或调用阶段不符。
 * @retval CAN_NO_RESOURCE 队列或任务创建失败。
 * @retval CAN_ERROR CT 配置不匹配、硬件初始化或回滚失败。
 */
Can_Status Can_Init(Can_Instance instance, const Can_Config *config);

/**
 * @brief 在系统任务中停止分发、关闭 CAN0 并解除全部订阅。
 * @param[in] instance 待关闭的控制器，当前仅支持 CAN_INSTANCE_0。
 * @pre 先请求各 APP 停止收发，让正在等待队列的调用正常返回。
 * @retval CAN_OK 硬件和队列已停用，原订阅描述符不再绑定。
 * @retval CAN_BUSY 仍有活跃调用、排队或在途帧，或当前上下文及状态不允许停机。
 * @retval CAN_ERROR RTD 停机失败，保留队列和绑定，允许再次尝试停机。
 * @retval CAN_NOT_INITIALIZED 控制器已关闭或从未初始化。
 * @retval CAN_INVALID_PARAM 实例不受支持。
 * @note 本版只允许调度前初始化和注册，完整反初始化后不能在线重建。
 */
Can_Status Can_Deinit(Can_Instance instance);

/**
 * @brief 由每个 APP 的 Init 独立注册一个接收队列。
 * @param[in] resources CAN_SUBSCRIBER_DEFINE 生成的静态描述符，后续调用须使用同一地址。
 * @param[in] config 可用局部配置结构。过滤数组须静态只读，驱动保存其指针。
 * @pre Can_Init 已成功，调度器尚未启动。
 * @retval CAN_OK 订阅已生效。多条规则同时命中时，本队列只收到一份。
 * @retval CAN_INVALID_PARAM 资源不完整、初始过滤表为空或规则无效。
 * @retval CAN_ALREADY_REGISTERED 资源与已有订阅者重复或存储重叠。
 * @retval CAN_NO_RESOURCE 订阅表已满或队列创建失败。
 * @retval CAN_NOT_INITIALIZED 控制器未进入准备状态。
 * @retval CAN_BUSY 在 ISR 或调度器启动后尝试注册。
 */
Can_Status Can_Subscribe(const Can_SubResources *resources, const Can_SubscribeConfig *config);

/**
 * @brief 从指定 APP 的队列取走最早到达的一帧。
 * @param[in] resources 注册时传入的静态描述符。每个队列由一个任务消费。
 * @param[out] frame 接收完整帧副本。失败时保留原值。
 * @param[in] timeout 等待的 FreeRTOS tick 数。0 立即尝试，portMAX_DELAY 持续等待。
 * @retval CAN_OK 已复制一帧，只有 data[0..len-1] 有效。
 * @retval CAN_TIMEOUT 队列在等待期限内没有可读帧。
 * @retval CAN_NOT_INITIALIZED 控制器已关闭或描述符未注册。
 * @retval CAN_NOT_READY 收发尚未开放或调用上下文不允许读队列。
 * @retval CAN_INVALID_PARAM 描述符或输出指针为空。
 * @retval CAN_ERROR 控制器处于故障状态。
 * @note 需要在线停机的 APP 应使用有限等待或提供退出机制，避免一直持有活跃调用。
 */
Can_Status Can_Read(const Can_SubResources *resources, Can_Frame *frame, TickType_t timeout);

/**
 * @brief 任务将经典 CAN 帧交给共享发送 FIFO，发送方无需订阅。
 * @param[in] instance 发送控制器，当前仅支持 CAN_INSTANCE_0。
 * @param[in] frame 在调用期间保持内容不变。ID 可为标准或带 EFF 标志的扩展 ID。
 * @param[in] timeout 等待 FIFO 容量的最长 tick 数。0 立即尝试，portMAX_DELAY 持续等待。
 * @retval CAN_OK 驱动已接管副本，调用者可以重用 frame，禁止因尚未上总线而重复提交。
 * @retval CAN_TIMEOUT 等待结束时仍未取得 FIFO 槽位。
 * @retval CAN_BUS_OFF 入队前或等待超时后检测到 Bus Off。
 * @retval CAN_BUSY 队首正在恢复，或 RTD 意外报告 MB0 忙。
 * @retval CAN_INVALID_PARAM 实例、ID、载荷长度或帧类型不支持。
 * @retval CAN_NOT_INITIALIZED 控制器未初始化。
 * @retval CAN_NOT_READY 调用上下文不允许发送，或收发尚未开放。
 * @retval CAN_ERROR 控制器故障、首帧启动失败或内部容量状态异常。
 * @note 采用实际入队顺序，只有 MB0 在途。超时不覆盖总线仲裁、重发或对端处理。
 */
Can_Status Can_Write(Can_Instance instance, const Can_Frame *frame, TickType_t timeout);

/**
 * @brief 更换一个订阅者的软件过滤规则，不清空队列，也不修改硬件过滤器。
 * @param[in] resources 原订阅描述符，其他 APP 的规则不受影响。
 * @param[in] filters 新的静态只读数组。传 NULL 并指定 0 条可暂停后续投递。
 * @param[in] filterCount 规则条数。传入一条 {0, 0} 可接收全部通过硬件过滤的帧。
 * @retval CAN_OK 新表已发布，分发任务已取得的旧表快照仍可完成本轮匹配。
 * @retval CAN_INVALID_PARAM 指针与条数不匹配，或存在无效 ID。
 * @retval CAN_NOT_INITIALIZED 控制器已关闭或描述符未注册。
 * @retval CAN_NOT_READY 收发尚未开放或当前上下文不允许换表。
 * @retval CAN_ERROR 控制器处于故障状态。
 * @note 新旧过滤表都必须保持有效，禁止修改正在使用的数组。
 */
Can_Status Can_SetFilters(const Can_SubResources *resources, const Can_Filter *filters,
                          size_t filterCount);

#ifdef __cplusplus
}
#endif
#endif /* BSP_CAN_H */

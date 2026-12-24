/**
 * @file can_storage.h
 * @brief 经典 CAN 帧和订阅者静态存储。APP 通过 can.h 使用。
 */
#ifndef BSP_CAN_STORAGE_H
#define BSP_CAN_STORAGE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "FreeRTOS.h"
#include "queue.h"
#include "project_compiler.h"
#include "util.h"

/** @brief 芯片实例编号。枚举只描述编号，可用实例还取决于板级配置。 */
typedef enum
{
    CAN_INSTANCE_0 = 0,
    CAN_INSTANCE_1,
    CAN_INSTANCE_2,
    CAN_INSTANCE_3,
    CAN_INSTANCE_4,
    CAN_INSTANCE_5,
    CAN_INSTANCE_COUNT
} Can_Instance;

#define CAN_EFF_FLAG  (0x80000000U)     /**< 置位使用 29 位扩展 ID，清零使用 11 位标准 ID。 */
#define CAN_RTR_FLAG  (0x40000000U)     /**< 远程帧标志，本驱动只收发数据帧。 */
#define CAN_ERR_FLAG  (0x20000000U)     /**< 保留的错误标志。内部接收恢复标记使用此位，不投递给 APP。 */
#define CAN_SFF_MASK  (0x000007FFU)     /**< 提取 11 位标准 ID。 */
#define CAN_EFF_MASK  (0x1FFFFFFFU)     /**< 提取 29 位 ID，去掉三个软件标志。 */
#define CAN_MAX_DLEN  (8U)              /**< 经典 CAN 单帧最大有效载荷字节数。 */

/**
 * @brief APP 和两级 FreeRTOS 接收队列共用的经典 CAN 帧，按值复制。
 * @details 沿用 SocketCAN 的 16 字节布局。BSP 在 RTD 缓冲和该结构之间转换，
 *          发送时只把 ID、帧格式、长度和有效载荷交给控制器。
 */
typedef struct
{
    uint32_t can_id;                         /**< bit31 为 EFF，bit30 为 RTR，bit29 为 ERR，低位存放 ID。 */
    uint8_t len;                             /**< 有效字节数，允许 0～8。 */
    uint8_t reserved[3];                     /**< 对齐预留，接收时由 BSP 清零。 */
    ALIGNED(8) uint8_t data[CAN_MAX_DLEN];   /**< 偏移 8 字节。data[0] 对应报文的第一个数据字节。 */
} Can_Frame;

BUILD_ASSERT(sizeof(Can_Frame) == 16U, "CAN frame size");
BUILD_ASSERT(offsetof(Can_Frame, data) == 8U, "CAN payload offset");

/**
 * @brief 过滤规则。仅比较 can_mask 中置 1 的位，帧类型标志也遵循同一规则。
 * @note 例如只比较扩展数据帧的目的地址时，掩码为 CAN_EFF_FLAG | CAN_RTR_FLAG | 0xFFU。
 */
typedef struct
{
    uint32_t can_id;                 /**< 参与匹配的期望 ID 及帧类型标志。 */
    uint32_t can_mask;               /**< 比较位为 1，忽略位为 0。 */
} Can_Filter;

/** @brief 每个订阅者独有的运行对象。APP 通过 Can_Read 和 Can_SetFilters 操作它。 */
typedef struct
{
    Can_Instance instance;           /**< 注册时绑定的控制器。 */
    QueueHandle_t queue;             /**< 分发任务写入、所属 APP 读取的独立队列。 */
    const Can_Filter *filters;       /**< 当前软件规则表，APP 保持其生命周期。 */
    size_t filterCount;              /**< 与 filters 一起更新，0 表示暂停分发。 */
    uint32_t rxCount;                /**< 成功放入该队列的帧数，可能尚未被 APP 读取。 */
    uint32_t dropCount;              /**< 仅统计该订阅者队列已满导致的新帧丢弃。 */
    bool registered;                 /**< 注册完成后置位，控制器关闭时清零。 */
} Can_SubObject;

/** @brief APP 持有的静态资源描述符。注册表保存描述符地址，不可复制后替代原件。 */
typedef struct
{
    Can_SubObject *object;           /**< BSP 维护的可变运行状态。 */
    StaticQueue_t *queueControl;     /**< FreeRTOS 队列控制块，整个订阅期间独占。 */
    Can_Frame *queueStorage;         /**< 实际存储整帧副本的数组。 */
    UBaseType_t queueDepth;          /**< queueStorage 的帧数，传给 xQueueCreateStatic。 */
} Can_SubResources;

/**
 * @brief 为一个订阅者分配运行对象、队列控制块、整帧数组和只读描述符。
 * @param name APP 持有的描述符名称。
 * @param depth 队列深度，单位为帧。仅帧数组就占用 depth × 16 字节。
 */
#define CAN_SUB_STORAGE_DEFINE(name, depth)                                \
    BUILD_ASSERT((depth) > 0U, "CAN queue must hold at least one frame");  \
    static Can_SubObject name##_object;                                    \
    static StaticQueue_t name##_queue;                                     \
    static Can_Frame name##_storage[(depth)];                              \
    static const Can_SubResources name =                                   \
    {                                                                      \
        .object = &name##_object, .queueControl = &name##_queue,           \
        .queueStorage = name##_storage, .queueDepth = (depth)              \
    }

#endif /* BSP_CAN_STORAGE_H */

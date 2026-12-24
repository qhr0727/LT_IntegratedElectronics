/**
 * @file hal_def.h
 * @brief 外设 HAL 的公共类型、返回值和异步调用约定。
 *
 * @par 参数与返回值
 * 除非接口另有说明，指针参数不得为空，失败时不改写输出参数。配置仅在调用期间读取。
 * 参数非法返回 HAL_STATUS_INVALID_PARAM。合法但当前实例或移植层无法实现的组合返回
 * HAL_STATUS_NOT_SUPPORTED，不允许静默改用其他模式。能力查询用于初筛，具体组合由配置接口校验。
 *
 * @par 同步等待
 * timeout_us 是整次调用的等待预算，单位为微秒。0 表示仅检查一次，
 * 不能立即完成时返回 HAL_STATUS_WOULD_BLOCK。非零预算耗尽时返回 HAL_STATUS_TIMEOUT。
 * 移植层使用硬件时基，不依赖系统调度。
 *
 * @par 异步操作与缓冲区
 * 启动成功只表示已受理。启动失败不占用缓冲区，也不产生本次请求的回调。
 * 中断可能在启动函数返回前到达，调用方应预先准备好上下文。
 * 除非接口明确复制数据，终止前调用方不得修改发送数据或访问接收缓冲区。
 * 进度事件不归还整个缓冲区。终止、成功中止或成功复位后，HAL 不再访问原缓冲区，
 * 也不再派发该请求的新事件。中止失败时，不能仅凭返回值判定缓冲区已归还。
 *
 * @par 并发与中断
 * 调用方协调同一实例上的并发访问，HAL 处理操作与硬件中断的竞争。
 * 回调在中断上下文执行，不得阻塞。仅明确标注可在中断或回调中调用的接口允许在此使用。
 * 更换回调、复位或释放实例前须与在执行的回调同步。
 */
#ifndef BSP_HAL_DEF_H
#define BSP_HAL_DEF_H

#include <stdint.h>

/** @brief 外设信号使用的物理引脚，具体复用方式由芯片移植层处理。 */
typedef struct
{
    uint16_t port;              /**< 端口编号，从 0 开始。 */
    uint16_t pin;               /**< 端口内的引脚编号，从 0 开始。 */
} hal_pin_t;

/**
 * @brief 未连接的可选引脚，仅用于 hal_pin_t 的初始化。
 * @note 端口号和引脚号均为 UINT16_MAX 时表示未连接，端口 0 的引脚 0 仍有效。
 */
#define HAL_PIN_UNUSED { .port = UINT16_MAX, .pin = UINT16_MAX }

/** @brief HAL 统一返回值。芯片 SDK 的状态码由移植层转换。 */
typedef enum
{
    HAL_STATUS_OK = 0,          /**< 同步操作成功，或异步请求已受理。 */
    HAL_STATUS_INVALID_PARAM,   /**< 必需指针为空、参数越界或配置组合非法。 */
    HAL_STATUS_NOT_SUPPORTED,   /**< 参数合法，当前硬件或移植层无法支持。 */
    HAL_STATUS_BUSY,            /**< 实例、传输方向或其他所需资源正被占用。 */
    HAL_STATUS_NOT_READY,       /**< 当前状态不允许该操作，例如尚未注册回调。 */
    HAL_STATUS_ERROR,           /**< 其他硬件或 SDK 错误。 */
    HAL_STATUS_TIMEOUT,         /**< 有限等待时间已耗尽。 */
    HAL_STATUS_WOULD_BLOCK,     /**< 当前无法立即完成，如 FIFO 空或无可用发送空间。 */
} hal_status_t;

#endif /* BSP_HAL_DEF_H */

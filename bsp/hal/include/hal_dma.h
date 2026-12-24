/**
 * @file hal_dma.h
 * @brief 独立 DMA 通道的配置、传输、进度查询和中断事件。
 *
 * @par 通道归属
 * 逻辑通道号由调用方指定，移植层负责映射实际控制器、通道和请求路由。
 * 外设自动管理的 DMA 通道和直接通过本接口申请的通道共用同一套占用检查。
 * 每条通道同一时刻只有一个所有者，不允许重复初始化或从外部中止他人的传输。
 *
 * @par 手动外设传输
 * 关闭外设的 DMA 请求，配置通道并启动传输，最后使能外设请求。
 * 停止时先禁止外设请求。DMA 完成仅表示搬运结束，外设可能仍在发送。
 *
 * @par 内存约束
 * 调用方提供 DMA 可访问、按搬运宽度对齐的缓冲区。非一致性缓存平台上，
 * 调用方负责交接前后的缓存维护，循环缓冲区须按实际交接区域隔离缓存行。
 * @see hal_def.h
 */
#ifndef BSP_HAL_DMA_H
#define BSP_HAL_DMA_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "hal_def.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief 由 HAL 管理的不透明 DMA 通道句柄。 */
typedef struct hal_dma hal_dma_t;

/** @brief 外设数据端点，由对应外设的 HAL 提供，调用方无需解析请求路由。 */
typedef struct
{
    uintptr_t address;          /**< 外设发送或接收数据寄存器地址。 */
    uint32_t request;           /**< 与该地址及传输方向配对的 DMA 请求源编号。 */
} hal_dma_endpoint_t;

/** @brief 数据搬运方向。 */
typedef enum
{
    HAL_DMA_MEMORY_TO_MEMORY = 0,  /**< 内存复制，由软件启动。 */
    HAL_DMA_MEMORY_TO_PERIPHERAL,  /**< 从内存读取，写入外设。 */
    HAL_DMA_PERIPHERAL_TO_MEMORY,  /**< 从外设读取，写入内存。 */
} hal_dma_direction_t;

/** @brief 传输模式。 */
typedef enum
{
    HAL_DMA_MODE_NORMAL = 0,   /**< 完成指定数量的搬运后停止。 */
    HAL_DMA_MODE_CIRCULAR,     /**< 每轮完成后自动回到起始位置，直到停止或出错。 */
} hal_dma_mode_t;

/** @brief 每个数据元素的字节数，源与目的采用相同宽度。 */
typedef enum
{
    HAL_DMA_WIDTH_8  = 1U,     /**< 每次搬运 1 字节。 */
    HAL_DMA_WIDTH_16 = 2U,     /**< 每次搬运 2 字节。 */
    HAL_DMA_WIDTH_32 = 4U,     /**< 每次搬运 4 字节。 */
} hal_dma_width_t;

/** @brief 通道支持的功能。支持单项功能不保证任意组合都可用。 */
typedef struct
{
    bool memory_to_memory;      /**< 支持内存复制。 */
    bool memory_to_peripheral;  /**< 支持向外设发送。 */
    bool peripheral_to_memory;  /**< 支持从外设接收。 */
    bool circular;              /**< 支持硬件循环搬运。 */
    bool half_event;            /**< 支持半传输事件。 */
    bool remaining;             /**< 支持在传输期间读取剩余元素数。 */
    bool width_8;               /**< 支持 8 位元素。 */
    bool width_16;              /**< 支持 16 位元素。 */
    bool width_32;              /**< 支持 32 位元素。 */
    size_t max_count;           /**< 单轮最多搬运的元素数。 */
} hal_dma_capabilities_t;

/**
 * @brief 通道的固定配置。内存地址逐元素递增，外设地址固定。
 * @note 内存复制忽略 peripheral。启用半传输通知时每轮元素数必须为偶数。
 */
typedef struct
{
    hal_dma_direction_t direction;  /**< 搬运方向。 */
    hal_dma_mode_t mode;            /**< 单次或循环模式。 */
    hal_dma_width_t width;          /**< 单个元素的搬运宽度。 */
    hal_dma_endpoint_t peripheral;  /**< 外设端点，须与方向及宽度匹配。 */
    uint8_t irq_priority;           /**< 中断优先级，范围由目标芯片决定。 */
    bool notify_half;               /**< 是否在每轮完成一半时通知调用方。 */
} hal_dma_config_t;

/**
 * @brief 单次请求使用的内存区和每轮搬运量。
 * @note 每个有效内存区至少容纳 count 个元素。内存复制的源区和目标区不得重叠。
 */
typedef struct
{
    const void *src;            /**< 内存源地址，从外设接收时填 NULL。 */
    void *dst;                  /**< 内存目标地址，向外设发送时填 NULL。 */
    size_t count;               /**< 每轮元素数，必须大于 0，单位由 width 决定。 */
} hal_dma_transfer_t;

/** @brief 通道状态。 */
typedef enum
{
    HAL_DMA_STATE_IDLE = 0,     /**< 已初始化，尚未配置。 */
    HAL_DMA_STATE_READY,        /**< 配置有效，可以启动。 */
    HAL_DMA_STATE_RUNNING,      /**< 搬运中或等待外设请求。 */
    HAL_DMA_STATE_COMPLETE,     /**< 单次搬运完成，可提交下一笔。 */
    HAL_DMA_STATE_ERROR,        /**< 传输故障且已停止，重新配置后可启动。 */
} hal_dma_state_t;

/** @brief DMA 错误位，可按位或组合。 */
enum
{
    HAL_DMA_ERR_READ     = 1U << 0,  /**< 读取源地址失败。 */
    HAL_DMA_ERR_WRITE    = 1U << 1,  /**< 写入目标地址失败。 */
    HAL_DMA_ERR_REQUEST  = 1U << 2,  /**< 请求源或路由异常。 */
    HAL_DMA_ERR_TRANSFER = 1U << 3,  /**< 其他搬运错误。 */
};

/** @brief 通道状态快照。 */
typedef struct
{
    hal_dma_state_t state;      /**< 当前状态。 */
    uint32_t errors;            /**< HAL_DMA_ERR_* 位掩码，重新配置或新传输受理后清零。 */
} hal_dma_status_t;

/** @brief 通道回调事件。 */
typedef enum
{
    HAL_DMA_EVENT_HALF,         /**< 本轮前半区已搬运完成。 */
    HAL_DMA_EVENT_COMPLETE,     /**< 单次请求已结束，或循环模式下本轮已完成。 */
    HAL_DMA_EVENT_ERROR,        /**< 发生传输故障，通道已停止。 */
    HAL_DMA_EVENT_ERROR_PENDING, /**< 故障已阻断新请求，缓冲区仍由 DMA 持有。 */
} hal_dma_event_t;

/**
 * @brief 在中断中报告 DMA 事件。不得在此阻塞或销毁通道。
 * @param[in] handle    产生事件的通道。
 * @param[in] event     事件类型。
 * @param[in] errors    错误位掩码，仅错误事件非零。
 * @param[in] user_data 注册时传入的上下文，可为 NULL。
 * @note 循环模式下 HALF 和 COMPLETE 仅标记进度。可在硬件再次访问前处理已搬运区，
 *       处理超时可能导致覆盖。ERROR_PENDING 只通知一次，须由任务调用 hal_dma_stop
 *       确认停稳，不能立即复用缓冲区或等待第二个错误回调。
 */
typedef void (*hal_dma_callback_t)(hal_dma_t *handle,
                                   hal_dma_event_t event,
                                   uint32_t errors,
                                   void *user_data);

/**
 * @brief 查询逻辑通道能力，初始化前可用。
 * @param[in]  channel 逻辑通道号。
 * @param[out] caps    支持的方向、模式、宽度和计数上限。
 * @return HAL_STATUS_OK 表示查询成功，通道不存在时返回 HAL_STATUS_INVALID_PARAM。
 */
hal_status_t hal_dma_get_capabilities(uint16_t channel, hal_dma_capabilities_t *caps);

/**
 * @brief 独占申请一条逻辑通道，初始状态为 HAL_DMA_STATE_IDLE。
 * @param[in]  channel 逻辑通道号。
 * @param[out] handle  成功时写入通道句柄。
 * @retval HAL_STATUS_OK   申请成功。
 * @retval HAL_STATUS_BUSY 通道已被其他调用方或外设占用。
 */
hal_status_t hal_dma_init(uint16_t channel, hal_dma_t **handle);

/**
 * @brief 注销回调并释放通道。
 * @param[in] handle 已初始化的通道句柄。
 * @retval HAL_STATUS_OK   已释放，原句柄失效。
 * @retval HAL_STATUS_BUSY 仍有传输或回调正在执行。
 */
hal_status_t hal_dma_deinit(hal_dma_t *handle);

/**
 * @brief 配置空闲通道，成功后进入 HAL_DMA_STATE_READY。
 * @param[in] handle 已初始化的通道句柄。
 * @param[in] config 通道配置，外设端点由外设 HAL 提供。
 * @retval HAL_STATUS_OK            配置完成。
 * @retval HAL_STATUS_BUSY          正在传输或执行回调。
 * @retval HAL_STATUS_NOT_SUPPORTED 不支持该请求源、方向、模式或宽度的组合。
 */
hal_status_t hal_dma_config_channel(hal_dma_t *handle, const hal_dma_config_t *config);

/**
 * @brief 启动一次搬运或开始循环搬运。未注册回调时可轮询通道状态。
 * @param[in] handle   已配置的通道句柄。
 * @param[in] transfer 仅在调用时读取描述符，实际内存区须在传输期间保持有效。
 * @retval HAL_STATUS_OK            已受理，外设传输还需对应的硬件请求。
 * @retval HAL_STATUS_NOT_READY     尚未配置，或上一次出错后尚未重新配置。
 * @retval HAL_STATUS_BUSY          通道正在传输。
 * @retval HAL_STATUS_INVALID_PARAM 地址、对齐、元素数或方向与缓冲区不匹配。
 */
hal_status_t hal_dma_start(hal_dma_t *handle, const hal_dma_transfer_t *transfer);

/**
 * @brief 非阻塞地禁止本通道接收新请求。允许在中断及本通道的回调中调用。
 * @param[in] handle 已初始化的通道句柄。
 * @retval HAL_STATUS_OK 已断开请求，在途搬运仍可能访问缓冲区。
 * @retval HAL_STATUS_NOT_READY 通道无活动搬运。
 * @note 不释放缓冲区，不等待硬件停稳。调用方还须关闭外设请求并在任务中调用 hal_dma_stop。
 */
hal_status_t hal_dma_block_requests(hal_dma_t *handle);

/**
 * @brief 尝试停止当前搬运，保留配置和回调。
 * @param[in] handle 已配置的通道句柄。
 * @retval HAL_STATUS_OK        已停止访问内存并回到就绪态，不再报告本次事件。
 * @retval HAL_STATUS_BUSY      仍有在途访问或回调。保留原缓冲区，稍后重试。
 * @retval HAL_STATUS_NOT_READY 没有进行中的传输，可查询最终状态。
 * @note 停止失败不归还缓冲区。外设传输须先禁止对应的 DMA 请求。
 */
hal_status_t hal_dma_stop(hal_dma_t *handle);

/**
 * @brief 查询状态和错误位，不清除错误。可在回调中调用。
 * @param[in]  handle 已初始化的通道句柄。
 * @param[out] status 成功时写入同一时刻的状态和错误位。
 * @return HAL_STATUS_OK 表示快照有效，故障状态由 status 给出。
 */
hal_status_t hal_dma_get_status(const hal_dma_t *handle, hal_dma_status_t *status);

/**
 * @brief 读取当前轮次尚未搬运的元素数。可在回调中调用。
 * @param[in]  handle    已配置的通道句柄。
 * @param[out] remaining 范围为 0 至本轮元素总数，单位为元素。
 * @retval HAL_STATUS_OK            已取得快照，单次完成后读数为 0。
 * @retval HAL_STATUS_NOT_READY     当前无传输或已中止，且无完成结果。
 * @retval HAL_STATUS_NOT_SUPPORTED 硬件无法提供该计数。
 * @note 循环重装时读数可能从 0 跳回总数，单次快照不能推断已经过的轮数。
 */
hal_status_t hal_dma_get_remaining(const hal_dma_t *handle, size_t *remaining);

/**
 * @brief 非阻塞地复核 DMA 剩余量。允许在中断和回调中调用。
 * @param[in]  handle 已配置的通道句柄。
 * @param[out] remaining 成功时写入当前轮次的剩余元素数。
 * @retval HAL_STATUS_OK 已取得稳定快照，单次完成后为 0。
 * @retval HAL_STATUS_BUSY 仍有在途搬运或取样期间计数变化，稍后重试。
 * @retval HAL_STATUS_ERROR 已检测到搬运故障。
 * @retval HAL_STATUS_NOT_READY 无活动搬运或完成结果。
 * @note 不关闭正常的循环请求。快照只反映采样时刻，后续新请求仍可推进搬运。
 */
hal_status_t hal_dma_get_stable_remaining(const hal_dma_t *handle, size_t *remaining);

/**
 * @brief 注册或替换空闲通道的事件回调。
 * @param[in] handle    已初始化的通道句柄。
 * @param[in] callback  非空事件回调。
 * @param[in] user_data 可选上下文，须保持有效直至回调更换、注销或通道释放成功。
 * @return HAL_STATUS_OK 表示生效，传输或回调执行期间返回 HAL_STATUS_BUSY。
 */
hal_status_t hal_dma_register_callback(hal_dma_t *handle,
                                       hal_dma_callback_t callback,
                                       void *user_data);

/**
 * @brief 注销空闲通道的事件回调，保留通道配置。
 * @param[in] handle 已初始化的通道句柄。
 * @return HAL_STATUS_OK 表示已注销，传输或回调执行期间返回 HAL_STATUS_BUSY。
 */
hal_status_t hal_dma_unregister_callback(hal_dma_t *handle);

#ifdef __cplusplus
}
#endif

#endif /* BSP_HAL_DMA_H */

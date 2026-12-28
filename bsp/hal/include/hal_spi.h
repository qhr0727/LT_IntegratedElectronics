/**
 * @file hal_spi.h
 * @brief SPI 物理实例配置与全双工异步事务。
 *
 * @par 传输模型
 * 一次请求共用时钟和片选，发送和接收字节数相同。TX/RX 分别选择中断或 DMA 搬运方式，
 * 选择 DMA 时由 HAL 独占指定通道，调用方不得另行操作该通道。
 *
 * @par 多片选
 * 每个物理控制器只初始化一次。init 绑定首个设备并装载其配置。共享控制器时用 add_device
 * 预先绑定其他片选，select_device 在所有片选无效时装载目标设备的通信参数。片选只在
 * transfer_async 受理后有效。调用方须串行化选择、传输及终止处理的整个过程。
 *
 * @par 异步缓冲区
 * 提交前须注册回调。受理后保持发送区不变、接收区独占，两区不可重叠。
 * 返回 HAL_STATUS_OK 仅表示受理，结果由一次回调报告。终止或成功中止前不得修改 TX、
 * 访问 RX 或释放缓冲区。启动失败不产生回调，不占用调用方的缓冲区。
 *
 * @par 并发
 * 调用方串行化同一实例的任务访问。回调在中断上下文执行，
 * 仅 hal_spi_get_status() 可在回调中调用。
 * @see hal_def.h
 */
#ifndef BSP_HAL_SPI_H
#define BSP_HAL_SPI_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "hal_def.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief SPI 实例的不透明句柄，由 HAL 静态分配和回收。 */
typedef struct hal_spi hal_spi_t;

/** @brief 该方向不分配托管 DMA 通道，通道 0 有效。 */
#define HAL_SPI_DMA_NONE (-1)

/** @brief 控制器角色，决定时钟和片选的归属。 */
typedef enum
{
    HAL_SPI_ROLE_MASTER = 0,    /**< 主机，输出 SCK 并控制片选。 */
    HAL_SPI_ROLE_SLAVE          /**< 从机，接收 SCK，片选由对端控制。 */
} hal_spi_role_t;

/** @brief 时钟模式，枚举值高位为 CPOL，低位为 CPHA。 */
typedef enum
{
    HAL_SPI_MODE_0 = 0,        /**< CPOL 为 0，CPHA 为 0。 */
    HAL_SPI_MODE_1,            /**< CPOL 为 0，CPHA 为 1。 */
    HAL_SPI_MODE_2,            /**< CPOL 为 1，CPHA 为 0。 */
    HAL_SPI_MODE_3             /**< CPOL 为 1，CPHA 为 1。 */
} hal_spi_mode_t;

/** @brief 帧内位序。 */
typedef enum
{
    HAL_SPI_MSB_FIRST = 0,      /**< 高位先移出。 */
    HAL_SPI_LSB_FIRST          /**< 低位先移出。 */
} hal_spi_bit_order_t;

/** @brief 单个方向的搬运方式，TX/RX 分别选择。 */
typedef enum
{
    HAL_SPI_TRANSFER_INTERRUPT = 0, /**< 托管中断。 */
    HAL_SPI_TRANSFER_DMA            /**< 托管 DMA，由 HAL 独占指定通道。 */
} hal_spi_transfer_t;

/** @brief 帧格式。 */
typedef struct
{
    uint8_t data_bits;             /**< 每帧有效位数。 */
    hal_spi_bit_order_t bit_order; /**< 帧内位序。 */
} hal_spi_frame_config_t;

/** @brief 单个实例的资源与通信参数。 */
typedef struct
{
    hal_pin_t sck_pin;                    /**< SCK 时钟引脚。 */
    hal_pin_t miso_pin;                   /**< 主机输入或从机输出引脚。 */
    hal_pin_t mosi_pin;                   /**< 主机输出或从机输入引脚。 */
    hal_pin_t cs_pin;                      /**< 片选引脚。 */
    int16_t tx_dma_channel;               /**< 托管发送 DMA 的逻辑通道号，中断方式填 HAL_SPI_DMA_NONE。 */
    int16_t rx_dma_channel;               /**< 托管接收 DMA 的逻辑通道号，中断方式填 HAL_SPI_DMA_NONE。 */
    uint8_t irq_priority;                 /**< SPI 和所属 DMA 采用相同优先级。 */
    hal_spi_transfer_t tx_transfer;       /**< 发送搬运方式。 */
    hal_spi_transfer_t rx_transfer;       /**< 接收搬运方式。 */
    hal_spi_role_t role;                  /**< 控制器角色。 */
    hal_spi_mode_t mode;                  /**< 时钟模式。 */
    hal_spi_frame_config_t frame;         /**< 帧格式。 */
    bool cs_active_high;                  /**< 片选有效电平，true 为高有效。 */
    uint16_t dummy_data;                  /**< 无发送缓冲时输出的帧值。 */
    uint32_t max_hz;                      /**< SCK 请求上限，单位 Hz，必须大于 0。 */
} hal_spi_config_t;

/** @brief 同一控制器上可切换的从设备参数。片选引脚和极性在绑定时确定。 */
typedef struct
{
    hal_pin_t cs_pin;
    hal_spi_mode_t mode;
    hal_spi_frame_config_t frame;
    uint32_t max_hz;        /**< SCK 上限，单位 Hz。 */
    uint16_t dummy_data;    /**< 无发送缓冲时的填充值。 */
    bool cs_active_high;
} hal_spi_device_config_t;

/** @brief 实例能力，初始化前可查询。掩码第 n 位表示支持枚举值 n，data_bits_mask 按实际位数索引。 */
typedef struct
{
    uint32_t role_mask;          /**< 支持的控制器角色。 */
    uint32_t mode_mask;          /**< 支持的时钟模式。 */
    uint32_t data_bits_mask;     /**< 支持的数据位数。 */
    uint32_t bit_order_mask;     /**< 支持的位序。 */
    uint32_t tx_transfer_mask;   /**< 支持的发送方式。 */
    uint32_t rx_transfer_mask;   /**< 支持的接收方式。 */
    bool cs_active_high;         /**< 支持高有效片选。 */
    size_t max_transfer_bytes;   /**< 单次请求的最大字节数。 */
} hal_spi_capabilities_t;

/** @brief 实例的传输状态。初始化和复位后为空闲，终态保持至下次受理。 */
typedef enum
{
    HAL_SPI_STATE_IDLE = 0,          /**< 尚未传输。 */
    HAL_SPI_STATE_BUSY,              /**< 正在传输。 */
    HAL_SPI_STATE_COMPLETE,          /**< 正常完成。 */
    HAL_SPI_STATE_ABORTED,           /**< 已中止。 */
    HAL_SPI_STATE_ERROR,             /**< 传输故障需要复位，释放失败需要重试释放。 */
    HAL_SPI_STATE_ERROR_PENDING      /**< 仍须在任务中中止或复位。 */
} hal_spi_state_t;

/** @brief 错误原因，可按位或组合。 */
enum
{
    HAL_SPI_ERR_OVERRUN    = 1U << 0, /**< 接收溢出。 */
    HAL_SPI_ERR_MODE_FAULT = 1U << 1, /**< 模式错误。 */
    HAL_SPI_ERR_FRAME      = 1U << 2, /**< 帧格式错误。 */
    HAL_SPI_ERR_TX_DMA     = 1U << 3, /**< 发送 DMA 错误。 */
    HAL_SPI_ERR_RX_DMA     = 1U << 4, /**< 接收 DMA 错误。 */
    HAL_SPI_ERR_TIMEOUT    = 1U << 5, /**< 传输超时。 */
    HAL_SPI_ERR_TRANSFER   = 1U << 6  /**< 其他硬件传输故障。 */
};

/** @brief 传输进度快照。 */
typedef struct
{
    hal_spi_state_t state;   /**< 当前或最近一次传输的状态。 */
    size_t transferred;     /**< 已确认收到的完整字节数。 */
    uint32_t errors;        /**< HAL_SPI_ERR_* 位，无错误为 0。 */
} hal_spi_status_t;

/** @brief 异步传输终止事件，每笔请求只通知一次。 */
typedef enum
{
    HAL_SPI_EVENT_COMPLETE,     /**< 收发完成，线路已空闲且已撤销片选。 */
    HAL_SPI_EVENT_ERROR,        /**< 硬件错误，缓冲区已归还。 */
    HAL_SPI_EVENT_ERROR_PENDING /**< 禁止复用缓冲区，任务须调用 abort 或 reset。 */
} hal_spi_event_t;

/** @brief 事件快照。 */
typedef struct
{
    hal_spi_event_t event;  /**< 事件类型。 */
    size_t transferred;     /**< 已确认收到的完整字节数。 */
    uint32_t errors;        /**< HAL_SPI_ERR_* 位，无错误为 0。 */
} hal_spi_event_info_t;

/**
 * @brief 在中断上下文通知一次事件，禁止阻塞。
 * @param[in] handle    产生事件的实例。
 * @param[in] info      仅在回调期间有效的事件快照。
 * @param[in] user_data 注册时提供的上下文。
 * @note ERROR_PENDING 后不等待第二次通知，任务须调用 abort 或 reset。
 */
typedef void (*hal_spi_callback_t)(hal_spi_t *handle,
                                   const hal_spi_event_info_t *info,
                                   void *user_data);

/**
 * @brief 查询实例能力，初始化前可用。具体引脚、速率和搬运组合由 init 校验。
 * @param[in]  instance SPI 物理实例号。
 * @param[out] caps     实例能力。
 * @return 成功返回 HAL_STATUS_OK，实例无效返回 HAL_STATUS_INVALID_PARAM。
 */
hal_status_t hal_spi_get_capabilities(uint16_t instance, hal_spi_capabilities_t *caps);

/**
 * @brief 申请物理控制器和指定 DMA，复制配置。成功时片选无效。
 * @param[in]  instance SPI 物理实例号。
 * @param[in]  config   初始配置，仅在本次调用期间读取。引脚、速率和搬运组合在此校验。
 * @param[out] handle   成功时取得的实例句柄。
 * @return 成功返回 HAL_STATUS_OK。参数非法返回 HAL_STATUS_INVALID_PARAM，已占用返回 HAL_STATUS_BUSY，
 *         合法但无法实现的配置返回 HAL_STATUS_NOT_SUPPORTED，时钟或引脚未就绪返回 HAL_STATUS_NOT_READY。
 */
hal_status_t hal_spi_init(uint16_t instance, const hal_spi_config_t *config, hal_spi_t **handle);

/**
 * @brief 独占额外片选并置为无效电平，校验通信参数，保留当前选中设备及总线配置。
 * @return 片选已绑定、资源耗尽或控制器忙返回 HAL_STATUS_BUSY。合法但无法支持的配置
 *         返回 HAL_STATUS_NOT_SUPPORTED。各片选可用的极性还受具体引脚限制。
 */
hal_status_t hal_spi_add_device(hal_spi_t *handle, const hal_spi_device_config_t *device);

/**
 * @brief 空闲时选择已绑定的片选并同时应用 mode、frame、max_hz 和 dummy_data。
 * @note 调用方保留各设备的通信参数，每次选择提供完整参数。本操作不产生片选脉冲。
 * @return 未绑定或极性不符返回 HAL_STATUS_INVALID_PARAM，传输中返回 HAL_STATUS_BUSY。
 */
hal_status_t hal_spi_select_device(hal_spi_t *handle, const hal_spi_device_config_t *device);

/**
 * @brief 空闲时释放非当前设备的片选。当前设备须先切换到其他设备，最后一路用 deinit 释放。
 * @return 未绑定返回 HAL_STATUS_INVALID_PARAM，当前设备或控制器忙返回 HAL_STATUS_BUSY。
 */
hal_status_t hal_spi_remove_device(hal_spi_t *handle, hal_pin_t cs_pin);

/**
 * @brief 空闲时释放控制器、所有片选、回调和 DMA。成功后原句柄失效。
 * @param[in] handle 已初始化的实例。
 * @return 成功返回 HAL_STATUS_OK。仍有在途访问或回调时返回 HAL_STATUS_BUSY。
 * @note 若释放 DMA 或片选时失败并进入 ERROR，只能重试 deinit，不能复位后继续传输。
 */
hal_status_t hal_spi_deinit(hal_spi_t *handle);

/**
 * @brief 停止在途请求并复位硬件，保留最近生效的配置和回调，状态回到空闲。
 * @param[in] handle 已初始化的实例。
 * @return 成功返回 HAL_STATUS_OK，归还缓冲区且不再通知旧请求。回调执行中返回 HAL_STATUS_BUSY。
 * @note 失败时不得复用在途缓冲区，可再次尝试复位。
 */
hal_status_t hal_spi_reset(hal_spi_t *handle);

/**
 * @brief 仅空闲时修改 SCK 上限，选取不超过上限的最快分频。
 * @param[in] handle 已初始化的实例。
 * @param[in] max_hz SCK 请求上限，单位 Hz，必须大于 0。
 * @return 成功返回 HAL_STATUS_OK。传输中返回 HAL_STATUS_BUSY，无法实现返回 HAL_STATUS_NOT_SUPPORTED。
 */
hal_status_t hal_spi_set_baudrate(hal_spi_t *handle, uint32_t max_hz);

/**
 * @brief 查询按当前时钟和分频值计算的实际 SCK。
 * @param[in]  handle    已初始化的实例。
 * @param[out] actual_hz 实际 SCK，单位 Hz。
 * @return 成功返回 HAL_STATUS_OK。
 */
hal_status_t hal_spi_get_baudrate(const hal_spi_t *handle, uint32_t *actual_hz);

/**
 * @brief 空闲时同时更新 CPOL 和 CPHA。
 * @param[in] handle 已初始化的实例。
 * @param[in] mode   时钟模式。
 * @return 成功返回 HAL_STATUS_OK。传输中返回 HAL_STATUS_BUSY，模式不受支持返回 HAL_STATUS_NOT_SUPPORTED。
 */
hal_status_t hal_spi_set_mode(hal_spi_t *handle, hal_spi_mode_t mode);

/**
 * @brief 空闲时更新帧宽及位序。
 * @param[in] handle 已初始化的实例。
 * @param[in] frame  帧格式，仅在本次调用期间读取。
 * @return 成功返回 HAL_STATUS_OK。传输中返回 HAL_STATUS_BUSY，帧格式不受支持返回 HAL_STATUS_NOT_SUPPORTED。
 */
hal_status_t hal_spi_config_frame(hal_spi_t *handle, const hal_spi_frame_config_t *frame);

/**
 * @brief 复制当前配置，max_hz 为请求上限。
 * @param[in]  handle 已初始化的实例。
 * @param[out] config 配置副本。
 * @return 成功返回 HAL_STATUS_OK。
 */
hal_status_t hal_spi_get_config(const hal_spi_t *handle, hal_spi_config_t *config);

/**
 * @brief 空闲时注册唯一回调。
 * @param[in] handle    已初始化的实例。
 * @param[in] callback 非空回调。
 * @param[in] user_data 可为 NULL，否则保持有效至成功注销或释放实例。
 * @return 成功返回 HAL_STATUS_OK。已注册或传输中返回 HAL_STATUS_BUSY。
 */
hal_status_t hal_spi_register_callback(hal_spi_t *handle, hal_spi_callback_t callback,
                                       void *user_data);

/**
 * @brief 注销回调。成功返回后不再访问原上下文。
 * @param[in] handle 已初始化的实例。
 * @return 成功返回 HAL_STATUS_OK。仍在传输或回调执行中返回 HAL_STATUS_BUSY。
 */
hal_status_t hal_spi_unregister_callback(hal_spi_t *handle);

/**
 * @brief 发起一个完整 CS 周期，需先注册回调。
 * @param[in]  handle 已初始化的实例。
 * @param[in]  tx     发送区，NULL 时发送 dummy_data。
 * @param[out] rx     接收区，NULL 时仍读走数据。
 * @param[in]  length 请求字节数，必须大于 0 且不超过 max_transfer_bytes。
 * @return 受理返回 HAL_STATUS_OK。参数非法返回 HAL_STATUS_INVALID_PARAM，传输中返回 HAL_STATUS_BUSY，
 *         未注册回调或实例处于 ERROR 返回 HAL_STATUS_NOT_READY，硬件错误标志已置位返回 HAL_STATUS_ERROR。
 * @note 发送和接收区不可重叠。返回 OK 仅表示受理。终止或成功中止前不得修改 TX、访问 RX 或释放缓冲区。
 *       启动失败不产生回调，不占用调用方的缓冲区。等待预算由调用方管理。
 */
hal_status_t hal_spi_transfer_async(hal_spi_t *handle, const void *tx, void *rx, size_t length);

/**
 * @brief 查询传输状态快照，允许在回调中调用。DMA 进度以已确认交付的字节数为准。
 * @param[in]  handle 已初始化的实例。
 * @param[out] status 状态快照。
 * @return 成功返回 HAL_STATUS_OK。
 */
hal_status_t hal_spi_get_status(const hal_spi_t *handle, hal_spi_status_t *status);

/**
 * @brief 取消在途请求，不产生终止回调。成功后缓冲区已归还，状态置为 ABORTED。
 * @param[in] handle 已初始化的实例。
 * @return 成功返回 HAL_STATUS_OK。无在途请求返回 HAL_STATUS_NOT_READY，回调执行中返回 HAL_STATUS_BUSY。
 * @note 返回 HAL_STATUS_ERROR 时保留缓冲区，稍后重试。
 */
hal_status_t hal_spi_abort(hal_spi_t *handle);

#ifdef __cplusplus
}
#endif
#endif /* BSP_HAL_SPI_H */

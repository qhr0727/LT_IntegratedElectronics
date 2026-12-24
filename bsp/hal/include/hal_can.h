/**
 * @file hal_can.h
 * @brief 经典 CAN 与 CAN FD 的控制器、硬件消息缓冲区（MB）和 FIFO 接口。
 *
 * @par 配置顺序
 * hal_can_init() 后处于停止态。先配置 MB、FIFO，再设置过滤规则和事件通知，最后调用 hal_can_start()。
 * 更改参数、资源和回调限停止态，中断开关可在运行中操作。端点编号从 0 开始，收发资源可能共享硬件空间。
 * 所有索引均为 HAL 逻辑索引，不要求与硬件寄存器编号相同。
 *
 * @par 异步请求
 * 发送和异步接收未注册回调时返回 HAL_STATUS_NOT_READY。
 * 调用方在提交前选定非零 tag，同一实例上未结束的请求不能重用 tag。
 * 必须等旧请求及针对该请求的中止操作均结束后才能复用 tag。
 * 终止事件、成功中止或复位前，发送帧须保持不变，接收帧不得访问。启动失败不接管帧。
 * 每个 MB 和每个接收 FIFO 各允许一笔在途请求，发送 FIFO 可按空位接受多笔。
 * 控制器未运行、总线关闭或恢复中，收发返回 HAL_STATUS_NOT_READY。只监听时禁止发送。
 * 数据区超过端点容量的发送返回 HAL_STATUS_INVALID_PARAM，过长接收帧丢弃并报告错误。
 * 仅标明中断可用的函数允许在中断中调用。参数与返回值通则见 hal_def.h。
 *
 * @par 接收方式
 * 同一接收端点可立即读出已有帧，也可预先提交一笔异步请求。两种操作不得竞争同一帧。
 * HAL_CAN_EVENT_RX_AVAILABLE 只表示有帧可取，HAL_CAN_EVENT_FIFO_WATERMARK 仅报告水位。
 * 只有 HAL_CAN_EVENT_RX_COMPLETE 表示本次异步接收已向调用方交付完整帧。
 */
#ifndef BSP_HAL_CAN_H
#define BSP_HAL_CAN_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "hal_def.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief 由 HAL 静态管理的 CAN 控制器句柄。 */
typedef struct hal_can hal_can_t;

#define HAL_CAN_STD_ID_MAX  0x7FFU      /**< 11 位标准标识符上限。 */
#define HAL_CAN_EXT_ID_MAX  0x1FFFFFFFU /**< 29 位扩展标识符上限。 */
#define HAL_CAN_DATA_MAX    64U         /**< 最大数据字节数。 */

/** @brief FIFO 不使用 DMA。逻辑通道 0 有效。 */
#define HAL_CAN_DMA_NONE (-1)

/**
 * @name 常用 CAN 位速率
 * @brief 单位为 bit/s，可指定其他受支持的数值。
 * @{
 */
#define HAL_CAN_BITRATE_UNUSED   0U      /**< 不切换速率，仅用于 data_bitrate。 */
#define HAL_CAN_BITRATE_100K     100000U
#define HAL_CAN_BITRATE_125K     125000U
#define HAL_CAN_BITRATE_250K     250000U
#define HAL_CAN_BITRATE_500K     500000U
#define HAL_CAN_BITRATE_800K     800000U
#define HAL_CAN_BITRATE_1M       1000000U
#define HAL_CAN_BITRATE_2M       2000000U
#define HAL_CAN_BITRATE_4M       4000000U
#define HAL_CAN_BITRATE_5M       5000000U
#define HAL_CAN_BITRATE_8M       8000000U
/** @} */

/** @brief 允许的帧格式范围，FD 模式也接受经典帧。 */
typedef enum
{
    HAL_CAN_CLASSIC = 0, /**< 仅经典 CAN。 */
    HAL_CAN_FD,          /**< 允许不切换速率的 FD 帧。 */
    HAL_CAN_FD_BRS,      /**< 另允许数据段切换速率的 FD 帧。 */
} hal_can_protocol_t;

/** @brief 控制器工作模式。 */
typedef enum
{
    HAL_CAN_MODE_NORMAL = 0,  /**< 正常收发。 */
    HAL_CAN_MODE_LISTEN_ONLY, /**< 只监听，不发送、不应答。 */
    HAL_CAN_MODE_LOOPBACK,    /**< 内部回环。 */
} hal_can_mode_t;

/** @brief 标识符格式，独立于 ID 数值大小。 */
typedef enum
{
    HAL_CAN_ID_STANDARD = 0, /**< 11 位。 */
    HAL_CAN_ID_EXTENDED,     /**< 29 位。 */
} hal_can_id_type_t;

/** @brief 单帧格式。 */
typedef enum
{
    HAL_CAN_FRAME_CLASSIC_DATA = 0, /**< 经典数据帧。 */
    HAL_CAN_FRAME_CLASSIC_REMOTE,   /**< 经典远程帧。 */
    HAL_CAN_FRAME_FD,               /**< FD 数据帧，不切换速率。 */
    HAL_CAN_FRAME_FD_BRS,           /**< FD 数据帧，数据段切换速率。 */
} hal_can_frame_type_t;

/** @brief 单帧报文。经典帧长度为 0 至 8，FD 另允许 12、16、20、24、32、48、64。 */
typedef struct
{
    uint32_t id;                    /**< 纯标识符，不附加控制位。 */
    hal_can_id_type_t id_type;      /**< 标识符格式。 */
    hal_can_frame_type_t type;      /**< 帧格式，须符合控制器协议。 */
    uint8_t len;                    /**< 实际字节数，远程帧表示请求长度，HAL 负责编解码 DLC。 */
    bool esi;                       /**< 仅接收 FD 帧时有效，发送时由硬件决定。 */
    uint8_t data[HAL_CAN_DATA_MAX]; /**< 远程帧忽略此域。禁止自动补齐或截断。 */
    bool timestamp_valid;           /**< 收到此帧时是否取得有效硬件时间戳，发送时忽略。 */
    uint32_t timestamp;             /**< 接收时间戳原始计数，按 hal_can_get_timestamp() 返回的时基解释。 */
} hal_can_frame_t;

/**
 * @brief 每个 MB 或 FIFO 元素预留的数据容量，单位为字节。
 * @note 单帧实际长度由 hal_can_frame_t 的 len 给出。芯片可能只支持其中部分容量。
 */
typedef enum
{
    HAL_CAN_PAYLOAD_8 = 8U,    /**< 8 字节。 */
    HAL_CAN_PAYLOAD_12 = 12U,  /**< 12 字节。 */
    HAL_CAN_PAYLOAD_16 = 16U,  /**< 16 字节。 */
    HAL_CAN_PAYLOAD_20 = 20U,  /**< 20 字节。 */
    HAL_CAN_PAYLOAD_24 = 24U,  /**< 24 字节。 */
    HAL_CAN_PAYLOAD_32 = 32U,  /**< 32 字节。 */
    HAL_CAN_PAYLOAD_48 = 48U,  /**< 48 字节。 */
    HAL_CAN_PAYLOAD_64 = 64U,  /**< 64 字节。 */
} hal_can_payload_size_t;

/** @brief 初始化前可查的单项上限。各项不一定同时可用，最终以配置结果为准。 */
typedef struct
{
    hal_can_protocol_t max_protocol; /**< 支持的最高协议。 */
    uint32_t mode_mask;             /**< 工作模式掩码，按 1U 左移 hal_can_mode_t 枚举值编码。 */
    uint16_t rx_buffer_count;       /**< 接收 MB 上限。 */
    uint16_t tx_buffer_count;       /**< 发送 MB 上限。 */
    uint16_t rx_fifo_count;         /**< 接收 FIFO 上限，0 表示不支持。 */
    uint16_t tx_fifo_count;         /**< 发送 FIFO 上限，0 表示不支持。 */
    uint16_t filter_count;          /**< 可寻址的验收规则数。 */
    bool rx_fifo_watermark;         /**< 支持接收 FIFO 水位通知。 */
    bool rx_timestamp;              /**< 支持接收帧硬件时间戳和时基查询。 */
    bool error_counters;            /**< 支持读取 TEC 和 REC。 */
    bool rx_fifo_dma;               /**< 支持接收 FIFO 异步 DMA。 */
    bool tx_fifo_abort;             /**< 支持按 tag 取消单笔 FIFO 发送。 */
} hal_can_capabilities_t;

/** @brief 初始化参数。位时序计算、采样点和时钟适配由移植层处理。 */
typedef struct
{
    hal_pin_t tx_pin;            /**< 控制器发送引脚。 */
    hal_pin_t rx_pin;            /**< 控制器接收引脚。 */
    uint8_t irq_priority;        /**< 中断优先级。 */
    hal_can_mode_t mode;         /**< 初始工作模式。 */
    hal_can_protocol_t protocol; /**< 允许的协议范围。 */
    uint32_t nominal_bitrate;    /**< 仲裁段位速率，单位 bit/s，必须大于 0。 */
    uint32_t data_bitrate;       /**< 数据段位速率，单位 bit/s，仅 HAL_CAN_FD_BRS 时须大于 0，其余填 0。 */
    bool enable_rx_timestamp;    /**< 请求硬件捕获接收时间戳，不支持时初始化失败。 */
} hal_can_config_t;

/** @brief 接收时间戳使用的递增硬件计数器快照。 */
typedef struct
{
    uint32_t ticks;          /**< 当前计数，和接收帧的 timestamp 使用同一时基。 */
    uint32_t frequency_hz;   /**< 每秒计数次数，必须大于 0。 */
    uint8_t counter_bits;    /**< 有效位数，取 1 至 32。计数达到上限后回绕。 */
} hal_can_timestamp_t;

/** @brief 硬件资源类别，控制器本身用于总线级事件。 */
typedef enum
{
    HAL_CAN_CONTROLLER = 0, /**< 控制器本身。 */
    HAL_CAN_RX_BUFFER,      /**< 独立接收 MB。 */
    HAL_CAN_TX_BUFFER,      /**< 独立发送 MB。 */
    HAL_CAN_RX_FIFO,        /**< 硬件接收 FIFO。 */
    HAL_CAN_TX_FIFO,        /**< 硬件发送 FIFO。 */
} hal_can_endpoint_type_t;

/** @brief 过滤目的地、事件来源或中止目标，类型与索引共同定位资源。 */
typedef struct
{
    hal_can_endpoint_type_t type; /**< 资源类别。 */
    uint16_t index;               /**< 类别内索引，控制器事件固定为 0。 */
} hal_can_endpoint_t;

/** @brief 验收规则的 ID 比较方式。 */
typedef enum
{
    HAL_CAN_FILTER_MASK = 0, /**< 掩码位 1 参与比较，0 忽略。 */
    HAL_CAN_FILTER_EXACT,    /**< 精确匹配，忽略 mask。 */
} hal_can_filter_type_t;

/** @brief 先匹配标识符格式，再比较 ID。掩码规则要求 (rx_id & mask) == (id & mask)。 */
typedef struct
{
    hal_can_id_type_t id_type;         /**< 标准或扩展格式。 */
    uint32_t id;                       /**< 参与比较的 ID，须在所选位宽内。 */
    uint32_t mask;                     /**< 比较掩码，须在所选位宽内。 */
    hal_can_filter_type_t filter_type; /**< 匹配方式。 */
    hal_can_endpoint_t destination;    /**< 已配置的接收 MB 或接收 FIFO。 */
} hal_can_filter_t;

/** @brief 硬件 FIFO 配置。不启用软件队列，水位通知默认为关闭。 */
typedef struct
{
    uint16_t depth;                      /**< 容量，单位为帧，大于 0。 */
    hal_can_payload_size_t payload_size; /**< 每个 FIFO 元素的数据容量。 */
    int16_t dma_channel;                 /**< 接收 DMA 逻辑通道号，禁用或发送时填 HAL_CAN_DMA_NONE。 */
} hal_can_fifo_config_t;

/** @brief 单个硬件 MB 的状态。 */
typedef enum
{
    HAL_CAN_BUFFER_DISABLED = 0, /**< 尚未配置。 */
    HAL_CAN_BUFFER_IDLE,         /**< 已配置且空闲。 */
    HAL_CAN_BUFFER_BUSY,         /**< 一笔异步收发尚未结束。 */
    HAL_CAN_BUFFER_RX_READY,     /**< 已有一帧可立即读取。 */
} hal_can_buffer_status_t;

/** @brief 控制器错误状态与恢复进度。 */
typedef enum
{
    HAL_CAN_BUS_ERROR_ACTIVE = 0, /**< 主动错误。 */
    HAL_CAN_BUS_ERROR_PASSIVE,    /**< 被动错误。 */
    HAL_CAN_BUS_OFF,              /**< 总线关闭。 */
    HAL_CAN_BUS_RECOVERING,       /**< 正在恢复。 */
} hal_can_bus_state_t;

/** @brief 事件值兼作状态位。BUS_OFF、BUS_ERROR、RECOVERED 来源为控制器，其他来自相应端点。 */
typedef enum
{
    HAL_CAN_EVENT_TX_COMPLETE    = 1U << 0,  /**< 控制器确认发送完成。 */
    HAL_CAN_EVENT_RX_COMPLETE    = 1U << 1,  /**< 异步接收完成，接收帧有效。 */
    HAL_CAN_EVENT_TX_ERROR       = 1U << 2,  /**< 发送终止，自动重发中的错误除外。 */
    HAL_CAN_EVENT_RX_ERROR       = 1U << 3,  /**< 接收终止，接收帧无效。 */
    HAL_CAN_EVENT_BUS_OFF        = 1U << 4,  /**< 终止全部在途请求并归还帧，不再逐笔通知。 */
    HAL_CAN_EVENT_BUS_ERROR      = 1U << 5,  /**< 诊断事件，不终止请求。 */
    HAL_CAN_EVENT_RECOVERED      = 1U << 6,  /**< 控制器已退出总线关闭状态。 */
    HAL_CAN_EVENT_RX_AVAILABLE   = 1U << 7,  /**< 接收 MB 或 FIFO 中有帧可读。 */
    HAL_CAN_EVENT_FIFO_WATERMARK = 1U << 8,  /**< 接收 FIFO 已达到设定水位。 */
    HAL_CAN_EVENT_RX_OVERRUN     = 1U << 9,  /**< 硬件接收溢出，可能丢帧。 */
    HAL_CAN_EVENT_TX_FIFO_SPACE  = 1U << 10, /**< 发送 FIFO 有空位。 */
} hal_can_event_t;

/** @brief 附加错误位，可按位或组合。 */
enum
{
    HAL_CAN_ERR_BIT        = 1U << 0, /**< 位错误。 */
    HAL_CAN_ERR_STUFF      = 1U << 1, /**< 位填充错误。 */
    HAL_CAN_ERR_FORM       = 1U << 2, /**< 格式错误。 */
    HAL_CAN_ERR_ACK        = 1U << 3, /**< 应答错误。 */
    HAL_CAN_ERR_CRC        = 1U << 4, /**< CRC 错误。 */
    HAL_CAN_ERR_RX_OVERRUN = 1U << 5, /**< 接收溢出。 */
    HAL_CAN_ERR_CONTROLLER = 1U << 6, /**< 其他控制器错误。 */
    HAL_CAN_ERR_DMA        = 1U << 7, /**< 接收 DMA 错误。 */
};

/** @brief 每次回调只报告一个事件。 */
typedef struct
{
    hal_can_event_t event;     /**< 本次事件。 */
    hal_can_endpoint_t source; /**< 事件所属端点。 */
    uint32_t tag;              /**< 单笔终止事件携带提交时的 tag，其余事件为 0。 */
    uint32_t errors;           /**< HAL_CAN_ERR_* 位集合，无附加错误时为 0。 */
} hal_can_event_info_t;

/**
 * @brief 在中断上下文报告事件，禁止阻塞。回调可能早于提交函数返回，终止事件回调前已归还帧。
 * @note BUS_OFF 归还全部在途帧，未完成的接收数据无效。恢复完成后须重新提交。
 * @param[in] handle    产生事件的控制器。
 * @param[in] info      事件快照，仅在回调期间有效。
 * @param[in] user_data 注册时提供的可选上下文。
 */
typedef void (*hal_can_callback_t)(hal_can_t *handle,
                                   const hal_can_event_info_t *info,
                                   void *user_data);

/**
 * @brief 查询移植层支持的硬件能力，初始化前可调用。
 * @param[in]  instance 物理控制器实例号。
 * @param[out] caps     控制器能力。
 * @return HAL_STATUS_OK 表示查询成功，实例不存在返回 HAL_STATUS_INVALID_PARAM。
 */
hal_status_t hal_can_get_capabilities(uint16_t instance, hal_can_capabilities_t *caps);

/**
 * @brief 配置控制器并进入停止态。默认拒收未匹配的帧，关闭可选通知。
 * @param[in]  instance 物理控制器实例号。
 * @param[in]  config   初始配置，仅调用期间读取。
 * @param[out] handle   成功时返回静态句柄。
 * @return 成功返回 HAL_STATUS_OK。已占用返回 HAL_STATUS_BUSY，无法实现的合法配置返回 HAL_STATUS_NOT_SUPPORTED。
 */
hal_status_t hal_can_init(uint16_t instance, const hal_can_config_t *config, hal_can_t **handle);

/**
 * @brief 释放已停止的控制器、回调及占用的 DMA 资源。
 * @param[in] handle 控制器句柄。
 * @return HAL_STATUS_OK 表示原句柄失效，仍运行或回调未结束返回 HAL_STATUS_BUSY。
 */
hal_status_t hal_can_deinit(hal_can_t *handle);

/**
 * @brief 复位并终止全部请求。成功后保留配置和回调，清空硬件队列并回到停止态。
 * @param[in] handle     控制器句柄。
 * @param[in] timeout_us 最长等待微秒数，0 仅检查一次。
 * @return HAL_STATUS_OK 表示已归还全部帧，无迟到回调。超时返回 HAL_STATUS_TIMEOUT。
 * @note 失败时不得假定已归还帧，可再次尝试复位。
 */
hal_status_t hal_can_reset(hal_can_t *handle, uint32_t timeout_us);

/**
 * @brief 使配置生效并启动控制器。
 * @param[in] handle     控制器句柄。
 * @param[in] timeout_us 最长等待微秒数，0 仅检查一次。
 * @return HAL_STATUS_OK 表示已运行，等待超时返回 HAL_STATUS_TIMEOUT。
 */
hal_status_t hal_can_start(hal_can_t *handle, uint32_t timeout_us);

/**
 * @brief 停止空闲控制器，保留配置，丢弃未读取的硬件接收帧。
 * @param[in] handle     控制器句柄。
 * @param[in] timeout_us 最长等待微秒数，0 仅检查一次。
 * @return 成功返回 HAL_STATUS_OK。仍有在途请求或正在恢复返回 HAL_STATUS_BUSY，等待超时返回 HAL_STATUS_TIMEOUT。
 */
hal_status_t hal_can_stop(hal_can_t *handle, uint32_t timeout_us);

/**
 * @brief 设置控制器工作模式。
 * @param[in] handle 控制器句柄。
 * @param[in] mode   正常、只监听或内部回环。
 * @return 成功返回 HAL_STATUS_OK。非停止态返回 HAL_STATUS_BUSY，模式不受支持返回 HAL_STATUS_NOT_SUPPORTED。
 */
hal_status_t hal_can_set_mode(hal_can_t *handle, hal_can_mode_t mode);

/**
 * @brief 同时设置仲裁段和数据段位速率，保持协议不变。
 * @param[in] handle          控制器句柄。
 * @param[in] nominal_bitrate 仲裁段 bit/s，必须大于 0。
 * @param[in] data_bitrate    数据段 bit/s，仅 HAL_CAN_FD_BRS 时大于 0，其余填 0。
 * @return 成功返回 HAL_STATUS_OK。组合非法返回 HAL_STATUS_INVALID_PARAM，时钟无法实现返回 HAL_STATUS_NOT_SUPPORTED。
 */
hal_status_t hal_can_set_bitrate(hal_can_t *handle,
                                 uint32_t nominal_bitrate,
                                 uint32_t data_bitrate);

/**
 * @brief 查询实际配置的两段位速率。
 * @param[in]  handle          控制器句柄。
 * @param[out] nominal_bitrate 仲裁段 bit/s。
 * @param[out] data_bitrate    数据段 bit/s，未启用 BRS 时为 0。
 * @return HAL_STATUS_OK 表示两项结果均有效。
 */
hal_status_t hal_can_get_bitrate(const hal_can_t *handle,
                                 uint32_t *nominal_bitrate,
                                 uint32_t *data_bitrate);

/**
 * @brief 设置或替换一条验收规则。多条规则命中时，最小索引优先。
 * @param[in] handle 控制器句柄。
 * @param[in] index  规则索引，小于 filter_count。
 * @param[in] filter 规则和目的端点，仅调用期间读取。
 * @return 成功返回 HAL_STATUS_OK。无法实现指定匹配、优先级或路由返回 HAL_STATUS_NOT_SUPPORTED，不得放宽条件。
 */
hal_status_t hal_can_config_filter(hal_can_t *handle,
                                   uint16_t index,
                                   const hal_can_filter_t *filter);

/**
 * @brief 设置指定标识符格式的未命中处理方式。
 * @param[in] handle      控制器句柄。
 * @param[in] id_type     标准或扩展标识符。
 * @param[in] destination 已配置的接收端点，NULL 表示丢弃。
 * @return HAL_STATUS_OK 表示设置成功，无法实现时返回 HAL_STATUS_NOT_SUPPORTED。
 */
hal_status_t hal_can_config_global_filter(hal_can_t *handle,
                                          hal_can_id_type_t id_type,
                                          const hal_can_endpoint_t *destination);

/**
 * @brief 停用一条规则，后续可重新配置该索引。
 * @param[in] handle 控制器句柄。
 * @param[in] index  规则索引，小于 filter_count。
 * @return HAL_STATUS_OK 表示规则已停用，索引越界返回 HAL_STATUS_INVALID_PARAM。
 */
hal_status_t hal_can_disable_filter(hal_can_t *handle, uint16_t index);

/**
 * @brief 为接收分配硬件 MB，须另配过滤路由。
 * @param[in] handle       控制器句柄。
 * @param[in] index        接收 MB 索引。
 * @param[in] payload_size 每个 MB 的数据容量，单位为字节。
 * @return 成功返回 HAL_STATUS_OK。资源冲突返回 HAL_STATUS_BUSY，容量不受支持返回 HAL_STATUS_NOT_SUPPORTED。
 */
hal_status_t hal_can_config_rx_buffer(hal_can_t *handle,
                                      uint16_t index,
                                      hal_can_payload_size_t payload_size);

/**
 * @brief 为发送分配硬件 MB。
 * @param[in] handle       控制器句柄。
 * @param[in] index        发送 MB 索引。
 * @param[in] payload_size 每个 MB 的数据容量，单位为字节。
 * @return 成功返回 HAL_STATUS_OK。资源冲突返回 HAL_STATUS_BUSY，容量不受支持返回 HAL_STATUS_NOT_SUPPORTED。
 */
hal_status_t hal_can_config_tx_buffer(hal_can_t *handle,
                                      uint16_t index,
                                      hal_can_payload_size_t payload_size);

/**
 * @brief 向指定 MB 提交一帧异步发送，可在中断中调用。
 * @param[in] handle 控制器句柄。
 * @param[in] index  发送 MB 索引。
 * @param[in] frame  待发帧，终止前须保持有效且不变。
 * @param[in] tag    由调用方指定的非零请求标识。
 * @return 已受理返回 HAL_STATUS_OK，MB 忙或 tag 冲突返回 HAL_STATUS_BUSY。
 */
hal_status_t hal_can_send_buffer(hal_can_t *handle,
                                 uint16_t index,
                                 const hal_can_frame_t *frame,
                                 uint32_t tag);

/**
 * @brief 立即取走接收 MB 已缓存的一帧，不提交请求，不产生完成回调。可在中断中调用。
 * @param[in]  handle 控制器句柄。
 * @param[in]  index  接收 MB 索引。
 * @param[out] frame  成功时取出的完整帧。
 * @return 成功返回 HAL_STATUS_OK。无帧返回 HAL_STATUS_WOULD_BLOCK，存在异步请求返回 HAL_STATUS_BUSY。
 */
hal_status_t hal_can_read_rx_buffer(hal_can_t *handle, uint16_t index, hal_can_frame_t *frame);

/**
 * @brief 向接收 MB 提交一次异步接收，已有帧时可立即完成。可在中断中调用。
 * @param[in]  handle 控制器句柄。
 * @param[in]  index  接收 MB 索引。
 * @param[out] frame  接收帧，只有 RX_COMPLETE 时内容有效。
 * @param[in]  tag    由调用方指定的非零请求标识。
 * @return 已受理返回 HAL_STATUS_OK，MB 忙或 tag 冲突返回 HAL_STATUS_BUSY。
 */
hal_status_t hal_can_receive_buffer(hal_can_t *handle,
                                    uint16_t index,
                                    hal_can_frame_t *frame,
                                    uint32_t tag);

/**
 * @brief 查询单个 MB 的状态，不清除标志。可在中断中调用。
 * @param[in]  handle 控制器句柄。
 * @param[in]  buffer 接收或发送 MB。
 * @param[out] status 当前状态。
 * @return HAL_STATUS_OK 表示查询成功，非 MB 端点返回 HAL_STATUS_INVALID_PARAM。
 */
hal_status_t hal_can_get_buffer_status(const hal_can_t *handle,
                                       hal_can_endpoint_t buffer,
                                       hal_can_buffer_status_t *status);

/**
 * @brief 按端点和 tag 中止一笔收发，无法撤回已上总线的帧。
 * @param[in] handle     控制器句柄。
 * @param[in] endpoint   原提交的 MB 或 FIFO。
 * @param[in] tag        待中止请求的原始标识。
 * @param[in] timeout_us 最长等待微秒数，0 仅检查一次。
 * @return 成功返回 HAL_STATUS_OK。未匹配返回 HAL_STATUS_NOT_READY，无法单笔取消返回 HAL_STATUS_NOT_SUPPORTED。
 * @note 成功后无该请求的迟到回调。超时返回 HAL_STATUS_TIMEOUT，不得据此复用帧。
 */
hal_status_t hal_can_abort_transfer(hal_can_t *handle,
                                    hal_can_endpoint_t endpoint,
                                    uint32_t tag,
                                    uint32_t timeout_us);

/**
 * @brief 配置接收 FIFO。启用 DMA 时由 CAN HAL 独占申请，调用方不得另行申请。
 * @param[in] handle 控制器句柄。
 * @param[in] index  接收 FIFO 索引。
 * @param[in] config 硬件 FIFO 参数，仅调用期间读取。
 * @return 成功返回 HAL_STATUS_OK。资源冲突返回 HAL_STATUS_BUSY，深度或 DMA 方式不受支持返回 HAL_STATUS_NOT_SUPPORTED。
 * @note 更换配置成功后释放不再使用的 DMA 通道，配置失败保留旧配置。
 */
hal_status_t hal_can_config_rx_fifo(hal_can_t *handle,
                                    uint16_t index,
                                    const hal_can_fifo_config_t *config);

/**
 * @brief 配置发送 FIFO，dma_channel 必须为 HAL_CAN_DMA_NONE。
 * @param[in] handle 控制器句柄。
 * @param[in] index  发送 FIFO 索引。
 * @param[in] config 硬件 FIFO 参数，仅调用期间读取。
 * @return 成功返回 HAL_STATUS_OK。资源冲突返回 HAL_STATUS_BUSY，不支持独立硬件发送 FIFO 返回 HAL_STATUS_NOT_SUPPORTED。
 */
hal_status_t hal_can_config_tx_fifo(hal_can_t *handle,
                                    uint16_t index,
                                    const hal_can_fifo_config_t *config);

/**
 * @brief 设置接收 FIFO 水位，独立于新帧可读事件。
 * @param[in] handle 控制器句柄。
 * @param[in] index  接收 FIFO 索引。
 * @param[in] frames 达到该帧数时触发，0 禁用水位检测。
 * @return 成功返回 HAL_STATUS_OK。超过深度返回 HAL_STATUS_INVALID_PARAM，阈值无法实现返回 HAL_STATUS_NOT_SUPPORTED。
 */
hal_status_t hal_can_set_fifo_watermark(hal_can_t *handle, uint16_t index, uint16_t frames);

/**
 * @brief 立即弹出最早的一帧，不提交请求，不产生完成回调。可在中断中调用。
 * @param[in]  handle 控制器句柄。
 * @param[in]  index  接收 FIFO 索引。
 * @param[out] frame  成功时取出的完整帧。
 * @return 成功返回 HAL_STATUS_OK。无帧返回 HAL_STATUS_WOULD_BLOCK，异步接收在途返回 HAL_STATUS_BUSY。
 * @note 专用 DMA 模式下若无法直接读，返回 HAL_STATUS_NOT_SUPPORTED。
 */
hal_status_t hal_can_read_rx_fifo(hal_can_t *handle, uint16_t index, hal_can_frame_t *frame);

/**
 * @brief 向接收 FIFO 提交一次异步接收，按配置使用中断或 DMA。可在中断中调用。
 * @param[in]  handle 控制器句柄。
 * @param[in]  index  接收 FIFO 索引。
 * @param[out] frame  接收帧，只有 RX_COMPLETE 时内容有效。
 * @param[in]  tag    由调用方指定的非零请求标识。
 * @return 已受理返回 HAL_STATUS_OK，FIFO 已有接收请求或 tag 冲突返回 HAL_STATUS_BUSY。
 * @note 每笔只写入一帧。若硬件 DMA 只能按水位批量搬运且无法满足单帧约束，则返回
 *       HAL_STATUS_NOT_SUPPORTED。禁止将多帧直接写入单帧接收区。 */
hal_status_t hal_can_receive_fifo(hal_can_t *handle,
                                  uint16_t index,
                                  hal_can_frame_t *frame,
                                  uint32_t tag);

/**
 * @brief 查询当前硬件接收 FIFO 中的帧数，不弹出数据。可在中断中调用。
 * @param[in]  handle 控制器句柄。
 * @param[in]  index  接收 FIFO 索引。
 * @param[out] level  读取时的帧数。
 * @return HAL_STATUS_OK 表示查询成功，无法获知精确数量返回 HAL_STATUS_NOT_SUPPORTED。
 */
hal_status_t hal_can_get_rx_fifo_level(const hal_can_t *handle, uint16_t index, uint16_t *level);

/**
 * @brief 向硬件发送 FIFO 提交一帧，发送结果由带 tag 的终止事件报告。可在中断中调用。
 * @param[in] handle 控制器句柄。
 * @param[in] index  发送 FIFO 索引。
 * @param[in] frame  待发帧，终止前须保持有效且不变。
 * @param[in] tag    由调用方指定的非零请求标识。
 * @return 已受理返回 HAL_STATUS_OK，无空位返回 HAL_STATUS_WOULD_BLOCK，tag 冲突返回 HAL_STATUS_BUSY。
 */
hal_status_t hal_can_write_tx_fifo(hal_can_t *handle,
                                   uint16_t index,
                                   const hal_can_frame_t *frame,
                                   uint32_t tag);

/**
 * @brief 查询当前硬件发送 FIFO 空位，不预留空间。可在中断中调用。
 * @param[in]  handle     控制器句柄。
 * @param[in]  index      发送 FIFO 索引。
 * @param[out] free_slots 尚可容纳的帧数。
 * @return HAL_STATUS_OK 表示查询成功，无法获知精确数量返回 HAL_STATUS_NOT_SUPPORTED。
 */
hal_status_t hal_can_get_tx_fifo_free(const hal_can_t *handle,
                                      uint16_t index,
                                      uint16_t *free_slots);

/**
 * @brief 开启可选通知，可读、空位和水位通知不消费数据。可在中断中调用。
 * @param[in] handle 控制器句柄。
 * @param[in] source 控制器或已配置的 MB、FIFO 端点。
 * @param[in] events 该端点的 HAL_CAN_EVENT_* 位集合。
 * @return 成功返回 HAL_STATUS_OK。无回调返回 HAL_STATUS_NOT_READY，事件与端点不匹配返回 HAL_STATUS_INVALID_PARAM。
 * @note 单笔终止和 BUS_OFF 由 HAL 自动管理，不允许通过通知掩码修改。
 *       无法独立通知的事件返回 HAL_STATUS_NOT_SUPPORTED。 */
hal_status_t hal_can_enable_interrupt(hal_can_t *handle,
                                      hal_can_endpoint_t source,
                                      uint32_t events);

/**
 * @brief 屏蔽指定端点的可选通知，不中止请求、不清标志。可在中断中调用。
 * @param[in] handle 控制器句柄。
 * @param[in] source 控制器或已配置的 MB、FIFO 端点。
 * @param[in] events 该端点的 HAL_CAN_EVENT_* 位集合。
 * @return HAL_STATUS_OK 表示屏蔽生效，含强制事件返回 HAL_STATUS_INVALID_PARAM。
 */
hal_status_t hal_can_disable_interrupt(hal_can_t *handle,
                                       hal_can_endpoint_t source,
                                       uint32_t events);

/**
 * @brief 读取端点状态快照，保留已锁存的事件。可在中断中调用。
 * @param[in]  handle 控制器句柄。
 * @param[in]  source 控制器或已配置的 MB、FIFO 端点。
 * @param[out] flags  HAL_CAN_EVENT_* 位集合。
 * @return HAL_STATUS_OK 表示查询成功。
 * @note RX_AVAILABLE、FIFO_WATERMARK、TX_FIFO_SPACE、BUS_OFF 为只读状态，其余为锁存位。
 */
hal_status_t hal_can_get_status_flags(const hal_can_t *handle,
                                      hal_can_endpoint_t source,
                                      uint32_t *flags);

/**
 * @brief 清除指定锁存位，不清错误详情，不影响回调和请求。可在中断中调用。
 * @param[in] handle 控制器句柄。
 * @param[in] source 控制器或已配置的 MB、FIFO 端点。
 * @param[in] events 该端点的 HAL_CAN_EVENT_* 位集合。
 * @return 成功返回 HAL_STATUS_OK。含只读位或无效位返回 HAL_STATUS_INVALID_PARAM，整组不清除。
 */
hal_status_t hal_can_clear_status_flags(hal_can_t *handle,
                                        hal_can_endpoint_t source,
                                        uint32_t events);

/**
 * @brief 注册或更换唯一的控制器事件回调。
 * @param[in] handle    控制器句柄。
 * @param[in] callback  非空事件回调。
 * @param[in] user_data 可为 NULL，有效期至更换、注销或释放成功。
 * @return HAL_STATUS_OK 表示注册成功，仍在运行或回调中返回 HAL_STATUS_BUSY。
 */
hal_status_t hal_can_register_callback(hal_can_t *handle,
                                       hal_can_callback_t callback,
                                       void *user_data);

/**
 * @brief 注销回调并关闭可选通知。
 * @param[in] handle 控制器句柄。
 * @return HAL_STATUS_OK 表示可释放原上下文，仍在运行或回调中返回 HAL_STATUS_BUSY。
 */
hal_status_t hal_can_unregister_callback(hal_can_t *handle);

/**
 * @brief 读取当前时间戳计数及其时基，允许在中断中调用。
 * @param[in]  handle    已启动的控制器。
 * @param[out] timestamp 硬件计数及其频率、有效位数。
 * @return 成功返回 HAL_STATUS_OK。未启用返回 HAL_STATUS_NOT_READY，不支持返回 HAL_STATUS_NOT_SUPPORTED。
 * @note 计数可在控制器停止或复位时重置，不可跨启动周期直接比较。
 */
hal_status_t hal_can_get_timestamp(const hal_can_t *handle, hal_can_timestamp_t *timestamp);

/**
 * @brief 查询总线状态，不清错误。可在中断中调用。
 * @param[in]  handle 控制器句柄。
 * @param[out] state  错误状态或恢复进度。
 * @return HAL_STATUS_OK 表示查询成功，控制器未启动返回 HAL_STATUS_NOT_READY。
 */
hal_status_t hal_can_get_bus_state(const hal_can_t *handle, hal_can_bus_state_t *state);

/**
 * @brief 查询自上次清除以来的错误位，不改变总线状态。可在中断中调用。
 * @param[in]  handle 控制器句柄。
 * @param[out] errors 锁存的 HAL_CAN_ERR_* 位集合。
 * @return HAL_STATUS_OK 表示查询成功，无错误时为 0。
 */
hal_status_t hal_can_get_error_status(const hal_can_t *handle, uint32_t *errors);

/**
 * @brief 清除已锁存的错误位，不改变错误计数，不触发恢复。可在中断中调用。
 * @param[in] handle 控制器句柄。
 * @param[in] errors 要清除的 HAL_CAN_ERR_* 位集合。
 * @return HAL_STATUS_OK 表示清除完成，未知位返回 HAL_STATUS_INVALID_PARAM。
 */
hal_status_t hal_can_clear_error_status(hal_can_t *handle, uint32_t errors);

/**
 * @brief 读取控制器当前错误计数。可在中断中调用。
 * @param[in]  handle    控制器句柄。
 * @param[out] tx_errors 发送错误计数 TEC。
 * @param[out] rx_errors 接收错误计数 REC。
 * @return HAL_STATUS_OK 表示两项有效，硬件无法提供时返回 HAL_STATUS_NOT_SUPPORTED。
 */
hal_status_t hal_can_get_error_counters(const hal_can_t *handle,
                                        uint16_t *tx_errors,
                                        uint16_t *rx_errors);

/**
 * @brief 请求退出总线关闭状态并限时等待，不重发旧请求。
 * @param[in] handle     控制器句柄。
 * @param[in] timeout_us 最长等待微秒数，0 表示发起或查询后立即返回。
 * @return 本次恢复成功返回 HAL_STATUS_OK，入口状态既非总线关闭也非恢复中返回 HAL_STATUS_NOT_READY。
 * @note 恢复中再次调用仅等待。超时返回 HAL_STATUS_TIMEOUT，不取消硬件恢复，可查询总线状态。
 */
hal_status_t hal_can_busoff_recovery(hal_can_t *handle, uint32_t timeout_us);

#ifdef __cplusplus
}
#endif

#endif /* BSP_HAL_CAN_H */

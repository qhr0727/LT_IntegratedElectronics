/**
 * @file    hal_can.h
 * @brief   CAN 控制器硬件抽象层（HAL）对外接口
 * @details 提供 CAN/CAN-FD 控制器初始化、配置、收发、过滤器、状态查询和事件通知接口。
 *          HAL 通过内部 BSP 适配层主动调用底层 CAN API，本接口不要求 BSP
 *          包含或调用 HAL。应用和器件驱动只依赖本接口。
 * @note    CAN 控制器句柄由 HAL 创建和维护。应用须通过 hal_can_open() 获取句柄，
 *          不得自行构造或修改句柄内部状态。
 *          发送和接收帧的 length 字段以字节为单位，DLC 编码由 HAL 负责转换。
 */
#ifndef HAL_CAN_H_
#define HAL_CAN_H_

#include <FreeRTOS.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define HAL_CAN_CLASSIC_MAX_DATA_LEN 8U
#define HAL_CAN_MAX_DATA_LEN         64U
#define HAL_CAN_FILTER_ID_INVALID    UINT16_MAX

typedef struct hal_can hal_can_t;

/**
 * @brief CAN HAL 错误码
 */
typedef enum
{
    HAL_CAN_OK = 0,                    /**< 操作成功 */
    HAL_CAN_ERROR_INVALID = -1,        /**< 参数非法或空指针 */
    HAL_CAN_ERROR_STATE = -2,          /**< 控制器当前状态不允许该操作 */
    HAL_CAN_ERROR_BUSY = -3,           /**< 硬件发送邮箱或内部资源忙 */
    HAL_CAN_ERROR_TIMEOUT = -4,        /**< 操作超时 */
    HAL_CAN_ERROR_NOT_SUPPORTED = -5,  /**< 当前控制器不支持该功能 */
    HAL_CAN_ERROR_IO = -6,             /**< 硬件操作失败 */
    HAL_CAN_ERROR_NO_DATA = -7,        /**< 非阻塞接收时没有可读帧 */
    HAL_CAN_ERROR_BUS_OFF = -8,        /**< 控制器处于 Bus-Off 状态 */
    HAL_CAN_ERROR_OVERFLOW = -9        /**< 接收缓冲或硬件 FIFO 溢出 */
} hal_can_result_t;

/**
 * @brief HAL 管理的逻辑 CAN 控制器编号
 * @details 编号只表示当前 BSP 暴露给 HAL 的控制器实例，不等同于 MCU
 *          寄存器地址或 SDK 句柄。HAL 内部负责将编号映射到 BSP 实例。
 */
typedef enum
{
    HAL_CAN_INSTANCE_0 = 0,
    HAL_CAN_INSTANCE_1,
    HAL_CAN_INSTANCE_COUNT
} hal_can_instance_t;

/**
 * @brief CAN 控制器工作模式
 */
typedef enum
{
    HAL_CAN_MODE_NORMAL = 0,          /**< 正常收发模式 */
    HAL_CAN_MODE_LISTEN_ONLY,         /**< 只监听总线，不发送 ACK 或数据 */
    HAL_CAN_MODE_LOOPBACK,            /**< 内部回环测试模式 */
    HAL_CAN_MODE_LISTEN_LOOPBACK      /**< 静默回环测试模式 */
} hal_can_mode_t;

/**
 * @brief CAN 标识符类型
 */
typedef enum
{
    HAL_CAN_ID_STANDARD = 0,          /**< 11 位标准标识符 */
    HAL_CAN_ID_EXTENDED = 1           /**< 29 位扩展标识符 */
} hal_can_id_type_t;

/**
 * @brief CAN 帧类型
 */
typedef enum
{
    HAL_CAN_FRAME_DATA = 0,           /**< 数据帧 */
    HAL_CAN_FRAME_REMOTE = 1          /**< 远程帧，仅适用于经典 CAN */
} hal_can_frame_type_t;

/**
 * @brief CAN 接收 FIFO 编号
 */
typedef enum
{
    HAL_CAN_RX_FIFO_0 = 0,            /**< 接收 FIFO 0 */
    HAL_CAN_RX_FIFO_1 = 1             /**< 接收 FIFO 1 */
} hal_can_rx_fifo_t;

/**
 * @brief CAN 帧标志位
 */
typedef enum
{
    HAL_CAN_FRAME_FLAG_FD  = 1U << 0, /**< CAN-FD 帧 */
    HAL_CAN_FRAME_FLAG_BRS = 1U << 1, /**< CAN-FD 位速率切换 */
    HAL_CAN_FRAME_FLAG_ESI = 1U << 2  /**< CAN-FD 错误状态指示 */
} hal_can_frame_flag_t;

/**
 * @brief CAN 位时序参数
 * @details use_custom_timing 为 true 时使用该结构；具体可用范围由控制器能力决定。
 */
typedef struct
{
    uint16_t prescaler;   /**< 波特率预分频值 */
    uint16_t seg1;        /**< 位时序段 1，单位为 TQ */
    uint16_t seg2;        /**< 位时序段 2，单位为 TQ */
    uint8_t sjw;          /**< 同步跳转宽度，单位为 TQ */
    uint8_t ssp_offset;   /**< CAN-FD 次级采样点偏移，经典 CAN 填 0 */
} hal_can_bit_timing_t;

/**
 * @brief CAN 控制器配置
 * @details use_custom_timing 为 false 时，HAL 根据 bitrate 字段计算位时序。
 *          CAN-FD 字段仅在 enable_fd 为 true 时生效。
 */
typedef struct
{
    hal_can_mode_t mode;                   /**< 控制器工作模式 */
    uint32_t nominal_bitrate_bps;          /**< 仲裁阶段波特率，单位 bit/s，必须非 0 */
    uint32_t data_bitrate_bps;             /**< CAN-FD 数据阶段波特率，FD 关闭时忽略 */
    bool enable_fd;                        /**< 是否启用 CAN-FD */
    bool enable_brs;                       /**< 是否启用 CAN-FD 位速率切换 */
    bool use_custom_timing;                /**< 是否使用下方自定义位时序 */
    hal_can_bit_timing_t nominal_timing;   /**< 仲裁阶段或经典 CAN 位时序 */
    hal_can_bit_timing_t data_timing;      /**< CAN-FD 数据阶段位时序 */
    uint16_t rx_queue_depth;               /**< HAL 软件接收队列深度，单位为帧，必须非 0 */
} hal_can_config_t;

/**
 * @brief CAN 帧
 * @details length 表示数据字节数或远程帧请求的数据长度，不是原始 DLC 编码。
 *          经典 CAN 最大 8 字节，CAN-FD 最大 64 字节。远程帧不携带 data 负载。
 *          接收时 rx_fifo 和 filter_id 由 HAL 填写。发送时这两个字段忽略。
 */
typedef struct
{
    uint32_t id;                    /**< CAN 标识符，范围由 id_type 决定 */
    hal_can_id_type_t id_type;      /**< 标准或扩展标识符 */
    hal_can_frame_type_t type;      /**< 数据帧或远程帧 */
    uint8_t flags;                  /**< hal_can_frame_flag_t 标志组合 */
    uint8_t length;                 /**< 数据长度，单位为字节 */
    uint8_t data[HAL_CAN_MAX_DATA_LEN]; /**< 帧数据，最大 64 字节 */
    hal_can_rx_fifo_t rx_fifo;      /**< 接收该帧的 FIFO，发送时忽略 */
    uint16_t filter_id;             /**< 匹配的 HAL 过滤器 ID，未知时为 HAL_CAN_FILTER_ID_INVALID */
} hal_can_frame_t;

/**
 * @brief CAN 过滤器匹配模式
 */
typedef enum
{
    HAL_CAN_FILTER_MASK = 0,        /**< 掩码模式，按 id 和 mask 匹配 */
    HAL_CAN_FILTER_LIST = 1         /**< 列表模式，按 ids 数组中的 ID 匹配 */
} hal_can_filter_mode_t;

/**
 * @brief CAN 过滤器帧类型选择
 */
typedef enum
{
    HAL_CAN_FILTER_FRAME_ANY = 0,   /**< 接收数据帧和远程帧 */
    HAL_CAN_FILTER_FRAME_DATA,      /**< 只接收数据帧 */
    HAL_CAN_FILTER_FRAME_REMOTE     /**< 只接收远程帧 */
} hal_can_filter_frame_t;

/**
 * @brief CAN 接收过滤器
 * @details 掩码模式使用 id 和 mask。mask 中为 1 的位必须与 id 对应位相同。
 *          列表模式使用 ids 和 id_count。ids 只需在 hal_can_set_filter() 调用期间有效。
 */
typedef struct
{
    hal_can_filter_mode_t mode;      /**< 掩码匹配或列表匹配 */
    hal_can_id_type_t id_type;       /**< 过滤标准 ID 或扩展 ID */
    hal_can_filter_frame_t frame;    /**< 过滤数据帧、远程帧或两者 */
    hal_can_rx_fifo_t rx_fifo;       /**< 匹配帧应进入的接收 FIFO */
    uint32_t id;                     /**< 掩码模式的目标 ID */
    uint32_t mask;                   /**< 掩码模式的匹配掩码 */
    const uint32_t *ids;             /**< 列表模式的 ID 数组 */
    size_t id_count;                 /**< 列表模式的 ID 数量 */
} hal_can_filter_t;

/**
 * @brief CAN 控制器状态
 */
typedef enum
{
    HAL_CAN_STATE_UNINITIALIZED = 0, /**< 尚未初始化 */
    HAL_CAN_STATE_STOPPED,           /**< 已初始化但未启动 */
    HAL_CAN_STATE_RUNNING,           /**< 正常运行 */
    HAL_CAN_STATE_ERROR_WARNING,     /**< 错误警告状态 */
    HAL_CAN_STATE_ERROR_PASSIVE,     /**< 错误被动状态 */
    HAL_CAN_STATE_BUS_OFF            /**< Bus-Off 状态 */
} hal_can_state_t;

/**
 * @brief 最近一次 CAN 总线错误类型
 */
typedef enum
{
    HAL_CAN_BUS_ERROR_NONE = 0,      /**< 无错误 */
    HAL_CAN_BUS_ERROR_BIT_STUFF,     /**< 位填充错误 */
    HAL_CAN_BUS_ERROR_FORMAT,        /**< 帧格式错误 */
    HAL_CAN_BUS_ERROR_ACK,           /**< ACK 错误 */
    HAL_CAN_BUS_ERROR_BIT,            /**< 位错误 */
    HAL_CAN_BUS_ERROR_CRC,            /**< CRC 错误 */
    HAL_CAN_BUS_ERROR_OTHER           /**< 其他控制器错误 */
} hal_can_bus_error_t;

/**
 * @brief CAN 状态和统计信息
 */
typedef struct
{
    hal_can_state_t state;           /**< 当前控制器状态 */
    hal_can_bus_error_t last_error;  /**< 最近一次总线错误 */
    uint16_t rx_error_count;         /**< 接收错误计数器 REC */
    uint16_t tx_error_count;         /**< 发送错误计数器 TEC */
    uint32_t rx_frames;              /**< 成功接收帧数 */
    uint32_t tx_frames;              /**< 成功发送帧数 */
    uint32_t rx_dropped;             /**< 因硬件或软件缓冲区溢出丢弃的帧数 */
    uint32_t tx_failed;              /**< 发送失败帧数 */
} hal_can_status_t;

/**
 * @brief CAN 控制器能力
 */
typedef struct
{
    bool fd_supported;               /**< 是否支持 CAN-FD */
    bool brs_supported;              /**< 是否支持 CAN-FD 位速率切换 */
    uint8_t rx_fifo_count;           /**< 接收 FIFO 数量 */
    uint16_t filter_count;           /**< 可用过滤器数量 */
    uint8_t tx_mailbox_count;        /**< 硬件发送邮箱数量 */
    uint32_t max_nominal_bitrate_bps; /**< 最大仲裁阶段波特率 */
    uint32_t max_data_bitrate_bps;   /**< 最大 CAN-FD 数据阶段波特率 */
} hal_can_capabilities_t;

/**
 * @brief CAN 异步事件类型
 */
typedef enum
{
    HAL_CAN_EVENT_RX_FRAME = 0,      /**< 收到一帧，frame 参数指向该帧 */
    HAL_CAN_EVENT_TX_COMPLETE,       /**< 一帧发送完成，frame 参数为 NULL */
    HAL_CAN_EVENT_TX_ERROR,          /**< 一帧发送失败，frame 参数为 NULL */
    HAL_CAN_EVENT_RX_OVERFLOW,       /**< 接收 FIFO 或软件队列溢出 */
    HAL_CAN_EVENT_ERROR_WARNING,     /**< 进入错误警告状态 */
    HAL_CAN_EVENT_ERROR_PASSIVE,     /**< 进入错误被动状态 */
    HAL_CAN_EVENT_BUS_OFF,           /**< 进入 Bus-Off 状态 */
    HAL_CAN_EVENT_ERROR              /**< 其他 CAN 控制器错误 */
} hal_can_event_t;

/**
 * @brief CAN 异步事件回调
 * @param[in] can       产生事件的控制器
 * @param[in] event     事件类型
 * @param[in] frame     接收事件对应的帧；其他事件为 NULL
 * @param[in] user_data 注册回调时传入的用户参数
 * @warning 回调由 hal_can_service() 在调用者上下文执行，不得阻塞过久；
 *          frame 只在回调期间有效。BSP 中断服务函数不得直接调用 HAL。
 */
typedef void (*hal_can_event_callback_t)(hal_can_t *can,
                                         hal_can_event_t event,
                                         const hal_can_frame_t *frame,
                                         void *user_data);

/**
 * @brief 获取一个由 HAL 管理的 CAN 控制器句柄
 * @details HAL 内部保存句柄及其状态，BSP 只由 HAL 通过内部适配接口调用。
 *          成功获取句柄后，仍需调用 hal_can_init() 完成控制器配置。
 * @param[in]  instance 逻辑 CAN 控制器编号
 * @param[out] can      HAL 句柄输出指针，不可为 NULL
 * @retval HAL_CAN_OK 获取成功
 * @retval HAL_CAN_ERROR_INVALID instance 或 can 参数非法
 * @retval HAL_CAN_ERROR_NOT_SUPPORTED 当前平台没有该控制器实例
 */
hal_can_result_t hal_can_open(hal_can_instance_t instance, hal_can_t **can);

/**
 * @brief 初始化 CAN 控制器
 * @details 应用配置并准备 HAL 管理的接收资源，初始化后控制器处于 STOPPED 状态。
 * @param[in]  can    由 hal_can_open() 返回的 HAL 控制器句柄
 * @param[in] config 控制器配置，调用返回后 HAL 不保留该指针
 * @retval HAL_CAN_OK 初始化成功
 * @retval HAL_CAN_ERROR_INVALID 句柄或配置为空，或参数不合法
 * @retval HAL_CAN_ERROR_NOT_SUPPORTED 配置包含控制器不支持的功能
 * @return 其余错误码表示硬件初始化或资源准备失败
 * @see hal_can_start
 */
hal_can_result_t hal_can_init(hal_can_t *can, const hal_can_config_t *config);

/**
 * @brief 更新 CAN 控制器配置
 * @details 仅允许在 STOPPED 状态调用。成功后配置立即生效。
 * @param[in] can    已初始化的 CAN 控制器句柄
 * @param[in] config 新配置
 * @retval HAL_CAN_OK 配置成功
 * @retval HAL_CAN_ERROR_INVALID 句柄或配置为空，或参数不合法
 * @retval HAL_CAN_ERROR_STATE 控制器未初始化或仍在运行
 * @retval HAL_CAN_ERROR_NOT_SUPPORTED 控制器不支持请求的配置
 * @return 其余错误码表示硬件配置失败
 * @see hal_can_init
 */
hal_can_result_t hal_can_configure(hal_can_t *can, const hal_can_config_t *config);

/**
 * @brief 启动 CAN 收发
 * @details 启动控制器和接收中断。控制器必须已初始化且处于 STOPPED 状态。
 * @param[in] can 已初始化的 CAN 控制器句柄
 * @retval HAL_CAN_OK 启动成功
 * @retval HAL_CAN_ERROR_INVALID can 为空
 * @retval HAL_CAN_ERROR_STATE 控制器未初始化或状态不允许启动
 * @return 其余错误码表示硬件启动失败
 * @see hal_can_stop
 */
hal_can_result_t hal_can_start(hal_can_t *can);

/**
 * @brief 停止 CAN 收发
 * @details 停止控制器和接收中断，但保留初始化配置及已注册回调。
 * @param[in] can 已初始化的 CAN 控制器句柄
 * @retval HAL_CAN_OK 停止成功
 * @retval HAL_CAN_ERROR_INVALID can 为空
 * @retval HAL_CAN_ERROR_STATE 控制器未初始化
 * @return 其余错误码表示硬件停止失败
 * @see hal_can_start
 */
hal_can_result_t hal_can_stop(hal_can_t *can);

/**
 * @brief 反初始化 CAN 控制器
 * @details 停止控制器并释放 HAL 管理的队列和资源。之后需重新调用 hal_can_init()。
 * @param[in] can 已初始化的 CAN 控制器句柄
 * @retval HAL_CAN_OK 反初始化成功
 * @retval HAL_CAN_ERROR_INVALID can 为空
 * @retval HAL_CAN_ERROR_STATE 控制器尚未初始化
 * @return 其余错误码表示硬件关闭或资源释放失败
 * @see hal_can_init
 */
hal_can_result_t hal_can_deinit(hal_can_t *can);

/**
 * @brief 阻塞发送一帧 CAN 消息
 * @details 等待发送完成或超时。timeout_ticks 使用 FreeRTOS tick，
 *          可使用 pdMS_TO_TICKS() 从毫秒转换。portMAX_DELAY 表示永久等待。
 *          timeout_ticks 为 0 时立即返回，不等待硬件邮箱。
 * @param[in] can        已启动的 CAN 控制器句柄
 * @param[in] frame      待发送帧，不可为 NULL
 * @param[in] timeout_ticks 最长等待时间，单位为 FreeRTOS tick
 * @retval HAL_CAN_OK 帧发送完成
 * @retval HAL_CAN_ERROR_INVALID 句柄或帧为空，或帧参数不合法
 * @retval HAL_CAN_ERROR_BUSY 发送邮箱忙且 timeout_ticks 为 0
 * @retval HAL_CAN_ERROR_TIMEOUT 在超时时间内未完成发送
 * @retval HAL_CAN_ERROR_BUS_OFF 控制器处于 Bus-Off 状态
 * @return 其余错误码表示硬件发送失败
 * @see hal_can_try_send
 */
hal_can_result_t hal_can_send(hal_can_t *can,
                              const hal_can_frame_t *frame,
                              TickType_t timeout_ticks);

/**
 * @brief 非阻塞提交一帧 CAN 消息
 * @details 立即尝试把帧提交到硬件发送邮箱。返回成功表示硬件已接受该帧，
 *          不代表帧已在总线上发送完成；完成状态通过事件回调报告。
 * @param[in] can   已启动的 CAN 控制器句柄
 * @param[in] frame 待发送帧，不可为 NULL
 * @retval HAL_CAN_OK 帧已提交到硬件
 * @retval HAL_CAN_ERROR_INVALID 句柄或帧为空，或帧参数不合法
 * @retval HAL_CAN_ERROR_BUSY 当前没有可用发送邮箱
 * @retval HAL_CAN_ERROR_BUS_OFF 控制器处于 Bus-Off 状态
 * @return 其余错误码表示硬件提交失败
 * @see hal_can_send
 */
hal_can_result_t hal_can_try_send(hal_can_t *can, const hal_can_frame_t *frame);

/**
 * @brief 阻塞接收一帧 CAN 消息
 * @details 从 HAL 接收队列取帧。timeout_ticks 使用 FreeRTOS tick，
 *          可使用 pdMS_TO_TICKS() 从毫秒转换。portMAX_DELAY 表示永久等待。
 *          timeout_ticks 为 0 时立即返回。
 * @param[in]  can        已启动的 CAN 控制器句柄
 * @param[out] frame      接收帧的缓冲区，不可为 NULL
 * @param[in]  timeout_ticks 最长等待时间，单位为 FreeRTOS tick
 * @retval HAL_CAN_OK 成功取到一帧
 * @retval HAL_CAN_ERROR_INVALID 句柄或帧缓冲区为空
 * @retval HAL_CAN_ERROR_TIMEOUT 在超时时间内没有收到帧
 * @retval HAL_CAN_ERROR_STATE 控制器未启动
 * @return 其余错误码表示接收失败
 * @see hal_can_try_receive
 */
hal_can_result_t hal_can_receive(hal_can_t *can,
                                 hal_can_frame_t *frame,
                                 TickType_t timeout_ticks);

/**
 * @brief 非阻塞接收一帧 CAN 消息
 * @details 立即从 HAL 接收队列取帧，不等待新帧到达。
 * @param[in]  can   已启动的 CAN 控制器句柄
 * @param[out] frame 接收帧的缓冲区，不可为 NULL
 * @retval HAL_CAN_OK 成功取到一帧
 * @retval HAL_CAN_ERROR_INVALID 句柄或帧缓冲区为空
 * @retval HAL_CAN_ERROR_NO_DATA 当前没有可读帧
 * @retval HAL_CAN_ERROR_STATE 控制器未启动
 * @return 其余错误码表示接收失败
 * @see hal_can_receive
 */
hal_can_result_t hal_can_try_receive(hal_can_t *can, hal_can_frame_t *frame);

/**
 * @brief 添加一条接收过滤器
 * @details 过滤器 ID 由 HAL 分配。列表模式下，ids 数组只需在本次调用期间有效，
 *          HAL 必须在返回前复制或编程其内容。
 * @param[in]  can       已初始化的 CAN 控制器句柄
 * @param[in]  filter    过滤器配置，不可为 NULL
 * @param[out] filter_id 成功时返回分配的过滤器 ID，不可为 NULL
 * @retval HAL_CAN_OK 过滤器设置成功
 * @retval HAL_CAN_ERROR_INVALID 句柄、配置或输出指针为空，或配置不合法
 * @retval HAL_CAN_ERROR_NOT_SUPPORTED 控制器不支持该过滤器模式或目标 FIFO
 * @retval HAL_CAN_ERROR_BUSY 没有可用硬件过滤器资源
 * @return 其余错误码表示硬件过滤器配置失败
 * @see hal_can_clear_filter
 */
hal_can_result_t hal_can_set_filter(hal_can_t *can,
                                    const hal_can_filter_t *filter,
                                    uint16_t *filter_id);

/**
 * @brief 删除指定接收过滤器
 * @param[in] can       已初始化的 CAN 控制器句柄
 * @param[in] filter_id 由 hal_can_set_filter() 返回的过滤器 ID
 * @retval HAL_CAN_OK 过滤器已删除
 * @retval HAL_CAN_ERROR_INVALID can 为空或 filter_id 无效
 * @retval HAL_CAN_ERROR_STATE 控制器未初始化
 * @return 其余错误码表示硬件过滤器更新失败
 * @see hal_can_set_filter
 */
hal_can_result_t hal_can_clear_filter(hal_can_t *can, uint16_t filter_id);

/**
 * @brief 删除所有接收过滤器
 * @param[in] can 已初始化的 CAN 控制器句柄
 * @retval HAL_CAN_OK 所有过滤器已删除
 * @retval HAL_CAN_ERROR_INVALID can 为空
 * @retval HAL_CAN_ERROR_STATE 控制器未初始化
 * @return 其余错误码表示硬件过滤器更新失败
 * @see hal_can_set_filter
 */
hal_can_result_t hal_can_clear_all_filters(hal_can_t *can);

/**
 * @brief 获取 CAN 控制器状态和统计信息
 * @param[in]  can    已初始化的 CAN 控制器句柄
 * @param[out] status 状态输出缓冲区，不可为 NULL
 * @retval HAL_CAN_OK 状态读取成功
 * @retval HAL_CAN_ERROR_INVALID 句柄或输出缓冲区为空
 * @retval HAL_CAN_ERROR_STATE 控制器未初始化
 * @return 其余错误码表示状态读取失败
 * @see hal_can_get_capabilities
 */
hal_can_result_t hal_can_get_status(hal_can_t *can, hal_can_status_t *status);

/**
 * @brief 获取 CAN 控制器能力
 * @param[in]  can          CAN 控制器句柄
 * @param[out] capabilities 能力输出缓冲区，不可为 NULL
 * @retval HAL_CAN_OK 能力读取成功
 * @retval HAL_CAN_ERROR_INVALID 句柄或输出缓冲区为空
 * @retval HAL_CAN_ERROR_NOT_SUPPORTED 平台未实现能力查询
 * @return 其余错误码表示查询失败
 * @see hal_can_get_status
 */
hal_can_result_t hal_can_get_capabilities(hal_can_t *can,
                                          hal_can_capabilities_t *capabilities);

/**
 * @brief 设置 CAN 异步事件回调
 * @details callback 为 NULL 时注销回调。回调由 hal_can_service() 在调用者上下文执行，
 *          必须保持短小且不可阻塞。
 * @param[in] can       已初始化的 CAN 控制器句柄
 * @param[in] callback  事件回调；NULL 表示注销
 * @param[in] user_data 回调用户参数
 * @retval HAL_CAN_OK 回调设置成功
 * @retval HAL_CAN_ERROR_INVALID can 为空
 * @retval HAL_CAN_ERROR_STATE 控制器未初始化
 * @return 其余错误码表示回调设置失败
 * @see hal_can_event_callback_t
 */
hal_can_result_t hal_can_set_event_callback(hal_can_t *can,
                                            hal_can_event_callback_t callback,
                                            void *user_data);

/**
 * @brief 主动处理 CAN 控制器的待处理事件
 * @details HAL 调用内部 BSP 接口读取 BSP 已缓存的接收帧和硬件状态，
 *          然后在当前调用上下文派发事件回调。BSP 中断服务函数只负责
 *          清除硬件状态并把事件放入 BSP 自己的缓存，不得反向调用 HAL。
 * @param[in] can 由 hal_can_open() 返回的 HAL 控制器句柄
 * @retval HAL_CAN_OK 处理完成
 * @retval HAL_CAN_ERROR_INVALID can 为空
 * @retval HAL_CAN_ERROR_STATE 控制器尚未初始化
 * @return 其余错误码表示读取 BSP 事件失败
 * @see hal_can_set_event_callback
 */
hal_can_result_t hal_can_service(hal_can_t *can);

#ifdef __cplusplus
}
#endif

#endif /* HAL_CAN_H_ */



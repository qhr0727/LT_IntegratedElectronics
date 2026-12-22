/**
 * @file    hal_uart.h
 * @brief   UART 硬件抽象层（HAL）对外接口
 * @details 提供 UART 实例管理、配置、字节流收发、状态查询和事件通知接口。
 *          UART 实例由 HAL 管理，应用通过 hal_uart_open() 获取句柄。
 *          RX/TX 的轮询、中断或 DMA 方式可分别配置，DMA 通道和中断细节
 *          由 HAL 内部的 BSP 适配层管理。
 * @note    阻塞接口的超时参数使用 FreeRTOS TickType_t。可使用
 *          pdMS_TO_TICKS() 将毫秒转换为 tick，使用 portMAX_DELAY 表示永久等待。
 *          阻塞接口应从 FreeRTOS 任务上下文调用，不得从 ISR 调用。
 */
#ifndef HAL_UART_H_
#define HAL_UART_H_

#include <FreeRTOS.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief HAL 管理的逻辑 UART 控制器编号
 * @details 编号由平台映射到具体 UART 外设。它不表示寄存器地址或 BSP 句柄。
 */
typedef enum
{
    HAL_UART_INSTANCE_0 = 0, /**< 第一个 UART 实例 */
    HAL_UART_INSTANCE_1,     /**< 第二个 UART 实例 */
    HAL_UART_INSTANCE_2,     /**< 第三个 UART 实例 */
    HAL_UART_INSTANCE_COUNT  /**< UART 实例数量 */
} hal_uart_instance_t;

/**
 * @brief UART HAL 操作结果
 */
typedef enum
{
    HAL_UART_OK = 0,                    /**< 操作成功 */
    HAL_UART_ERROR_INVALID = -1,        /**< 参数非法或空指针 */
    HAL_UART_ERROR_STATE = -2,          /**< 当前状态不允许该操作 */
    HAL_UART_ERROR_BUSY = -3,           /**< 资源忙或发送缓冲区无可用空间 */
    HAL_UART_ERROR_TIMEOUT = -4,        /**< 操作超时 */
    HAL_UART_ERROR_NOT_SUPPORTED = -5,  /**< 当前实例不支持请求的功能 */
    HAL_UART_ERROR_IO = -6,             /**< 硬件或底层传输失败 */
    HAL_UART_ERROR_NO_DATA = -7,        /**< 非阻塞读取时没有可读数据 */
    HAL_UART_ERROR_OVERFLOW = -8        /**< 接收数据因缓冲区溢出而丢失 */
} hal_uart_result_t;

/**
 * @brief HAL 管理的 UART 句柄
 * @details 句柄内容由 HAL 创建和维护。应用不得自行构造或修改其内部状态。
 */
typedef struct hal_uart hal_uart_t;

/**
 * @brief UART 控制器状态
 */
typedef enum
{
    HAL_UART_STATE_UNINITIALIZED = 0, /**< 尚未初始化 */
    HAL_UART_STATE_STOPPED,           /**< 已初始化但未启动 */
    HAL_UART_STATE_RUNNING,           /**< UART 正在运行 */
    HAL_UART_STATE_ERROR              /**< UART 处于错误状态 */
} hal_uart_state_t;

/**
 * @brief UART 数据位配置
 */
typedef enum
{
    HAL_UART_DATA_BITS_5 = 0, /**< 5 个数据位 */
    HAL_UART_DATA_BITS_6,     /**< 6 个数据位 */
    HAL_UART_DATA_BITS_7,     /**< 7 个数据位 */
    HAL_UART_DATA_BITS_8,     /**< 8 个数据位 */
    HAL_UART_DATA_BITS_9      /**< 9 个数据位 */
} hal_uart_data_bits_t;

/**
 * @brief UART 奇偶校验配置
 */
typedef enum
{
    HAL_UART_PARITY_NONE = 0, /**< 无校验 */
    HAL_UART_PARITY_EVEN,     /**< 偶校验 */
    HAL_UART_PARITY_ODD       /**< 奇校验 */
} hal_uart_parity_t;

/**
 * @brief UART 停止位配置
 */
typedef enum
{
    HAL_UART_STOP_BITS_1 = 0,   /**< 1 个停止位 */
    HAL_UART_STOP_BITS_0P5,     /**< 0.5 个停止位 */
    HAL_UART_STOP_BITS_2,       /**< 2 个停止位 */
    HAL_UART_STOP_BITS_1P5      /**< 1.5 个停止位 */
} hal_uart_stop_bits_t;

/**
 * @brief UART 硬件流控配置
 */
typedef enum
{
    HAL_UART_FLOW_CONTROL_NONE = 0, /**< 不使用硬件流控 */
    HAL_UART_FLOW_CONTROL_RTS,       /**< 使用 RTS */
    HAL_UART_FLOW_CONTROL_CTS,       /**< 使用 CTS */
    HAL_UART_FLOW_CONTROL_RTS_CTS    /**< 使用 RTS 和 CTS */
} hal_uart_flow_control_t;

/**
 * @brief UART 单方向传输方式
 * @details RX 与 TX 分别配置。DMA 模式由硬件 DMA 和相应中断完成传输，
 *          DMA 通道、请求号及中断配置由 HAL 内部管理。
 */
typedef enum
{
    HAL_UART_TRANSFER_POLLING = 0, /**< 轮询硬件状态 */
    HAL_UART_TRANSFER_INTERRUPT,   /**< 使用 UART 中断 */
    HAL_UART_TRANSFER_DMA           /**< 使用 DMA 传输 */
} hal_uart_transfer_mode_t;

/**
 * @brief UART 传输方向
 */
typedef enum
{
    HAL_UART_DIRECTION_RX = 0, /**< 接收方向 */
    HAL_UART_DIRECTION_TX,     /**< 发送方向 */
    HAL_UART_DIRECTION_BOTH    /**< 收发两个方向 */
} hal_uart_direction_t;

/**
 * @brief UART 控制器配置
 * @details rx_buffer_size 和 tx_buffer_size 是 HAL 管理的软件字节缓冲区大小。
 *          对应方向配置为中断或 DMA 时，缓冲区大小必须大于 0。
 *          使用轮询方式时可以将对应缓冲区大小设为 0。
 */
typedef struct
{
    uint32_t baud_rate_bps;                 /**< 波特率，单位 bit/s，必须非 0 */
    hal_uart_data_bits_t data_bits;         /**< 数据位数 */
    hal_uart_parity_t parity;               /**< 奇偶校验方式 */
    hal_uart_stop_bits_t stop_bits;         /**< 停止位数 */
    hal_uart_flow_control_t flow_control;   /**< 硬件流控方式 */
    hal_uart_transfer_mode_t rx_mode;       /**< RX 传输方式 */
    hal_uart_transfer_mode_t tx_mode;       /**< TX 传输方式 */
    size_t rx_buffer_size;                  /**< HAL 接收缓冲区容量，单位字节 */
    size_t tx_buffer_size;                  /**< HAL 发送缓冲区容量，单位字节 */
} hal_uart_config_t;

/**
 * @brief UART 控制器状态和统计信息
 */
typedef struct
{
    hal_uart_state_t state;         /**< 当前控制器状态 */
    size_t rx_available_bytes;      /**< 当前可读取的字节数 */
    size_t tx_pending_bytes;        /**< 当前等待发送的字节数 */
    uint32_t rx_bytes;              /**< 累计接收字节数 */
    uint32_t tx_bytes;              /**< 累计发送字节数 */
    uint32_t rx_dropped_bytes;      /**< 因接收缓冲区溢出而丢弃的字节数 */
    uint32_t tx_failed_bytes;       /**< 发送失败的字节数 */
    uint32_t parity_errors;         /**< 奇偶校验错误计数 */
    uint32_t framing_errors;        /**< 帧格式错误计数 */
    uint32_t overrun_errors;        /**< 接收溢出错误计数 */
} hal_uart_status_t;

/**
 * @brief UART 控制器能力
 * @details supported_*_mask 中，位 N 表示对应枚举值 N 受支持。
 */
typedef struct
{
    uint32_t max_baud_rate_bps;     /**< 支持的最大波特率 */
    uint32_t supported_data_bits_mask; /**< 支持的数据位枚举掩码 */
    uint32_t supported_parity_mask; /**< 支持的奇偶校验枚举掩码 */
    uint32_t supported_stop_bits_mask; /**< 支持的停止位枚举掩码 */
    uint32_t supported_flow_control_mask; /**< 支持的硬件流控枚举掩码 */
    size_t hw_rx_fifo_size;         /**< 硬件 RX FIFO 容量，单位字节 */
    size_t hw_tx_fifo_size;         /**< 硬件 TX FIFO 容量，单位字节 */
    bool supports_rx_dma;           /**< 是否支持 RX DMA */
    bool supports_tx_dma;           /**< 是否支持 TX DMA */
} hal_uart_capabilities_t;

/**
 * @brief UART 异步事件类型
 */
typedef enum
{
    HAL_UART_EVENT_RX_DATA = 0, /**< 新接收数据已进入 HAL 接收缓冲区 */
    HAL_UART_EVENT_RX_IDLE,     /**< UART 检测到接收线路空闲 */
    HAL_UART_EVENT_TX_COMPLETE, /**< 一批发送数据已完成 */
    HAL_UART_EVENT_RX_OVERFLOW, /**< 接收数据因缓冲区溢出而丢失 */
    HAL_UART_EVENT_ERROR        /**< 发生 UART 或 DMA 错误 */
} hal_uart_event_t;

/**
 * @brief UART 异步事件附加信息
 * @details size 对 RX_DATA 表示新增接收字节数，对 TX_COMPLETE 表示完成发送字节数。
 *          其他事件中 size 为 0。result 在 ERROR 事件中说明错误原因。
 */
typedef struct
{
    size_t size;                   /**< 与事件相关的字节数 */
    hal_uart_result_t result;      /**< 事件结果或错误原因 */
} hal_uart_event_info_t;

/**
 * @brief UART 异步事件回调
 * @param[in] uart      产生事件的 UART 控制器
 * @param[in] event     事件类型
 * @param[in] info      事件附加信息，仅在回调期间有效
 * @param[in] user_data 设置回调时传入的用户参数
 * @warning 回调由 hal_uart_service() 在调用者上下文执行，需保持短小且不可阻塞。
 *          BSP 中断服务函数不得直接调用应用回调。
 */
typedef void (*hal_uart_event_callback_t)(hal_uart_t *uart,
                                          hal_uart_event_t event,
                                          const hal_uart_event_info_t *info,
                                          void *user_data);

/**
 * @brief 获取一个由 HAL 管理的 UART 控制器句柄
 * @param[in]  instance 逻辑 UART 控制器编号
 * @param[out] uart     HAL 句柄输出指针，不可为 NULL
 * @retval HAL_UART_OK 获取成功
 * @retval HAL_UART_ERROR_INVALID instance 或 uart 参数非法
 * @retval HAL_UART_ERROR_NOT_SUPPORTED 当前平台没有该 UART 实例
 */
hal_uart_result_t hal_uart_open(hal_uart_instance_t instance, hal_uart_t **uart);

/**
 * @brief 初始化 UART 控制器
 * @details HAL 复制配置并准备软件缓冲区。初始化完成后控制器处于 STOPPED 状态。
 * @param[in] uart   由 hal_uart_open() 返回的句柄
 * @param[in] config UART 配置，调用返回后 HAL 不保留该指针
 * @retval HAL_UART_OK 初始化成功
 * @retval HAL_UART_ERROR_INVALID 句柄或配置为空，或配置参数非法
 * @retval HAL_UART_ERROR_NOT_SUPPORTED 当前实例不支持请求的传输方式或配置
 * @return 其余错误码表示硬件初始化或资源准备失败
 * @see hal_uart_start
 */
hal_uart_result_t hal_uart_init(hal_uart_t *uart, const hal_uart_config_t *config);

/**
 * @brief 更新 UART 配置
 * @details 仅允许在 STOPPED 状态调用。成功后配置立即生效。
 * @param[in] uart   已初始化的 UART 句柄
 * @param[in] config 新配置
 * @retval HAL_UART_OK 配置成功
 * @retval HAL_UART_ERROR_INVALID 句柄或配置为空，或配置参数非法
 * @retval HAL_UART_ERROR_STATE UART 未初始化或仍在运行
 * @retval HAL_UART_ERROR_NOT_SUPPORTED 当前实例不支持请求的配置
 * @return 其余错误码表示硬件配置失败
 */
hal_uart_result_t hal_uart_configure(hal_uart_t *uart, const hal_uart_config_t *config);

/**
 * @brief 启动 UART 收发
 * @details 根据 RX/TX 传输模式启用轮询、中断或 DMA 路径。
 * @param[in] uart 已初始化且处于 STOPPED 状态的 UART 句柄
 * @retval HAL_UART_OK 启动成功
 * @retval HAL_UART_ERROR_INVALID uart 为空
 * @retval HAL_UART_ERROR_STATE UART 未初始化或状态不允许启动
 * @return 其余错误码表示硬件启动失败
 * @see hal_uart_stop
 */
hal_uart_result_t hal_uart_start(hal_uart_t *uart);

/**
 * @brief 停止 UART 收发
 * @details 停止 UART 中断和 DMA 收发路径，同时保留配置及已注册回调。
 * @param[in] uart 已初始化的 UART 句柄
 * @retval HAL_UART_OK 停止成功
 * @retval HAL_UART_ERROR_INVALID uart 为空
 * @retval HAL_UART_ERROR_STATE UART 尚未初始化
 * @return 其余错误码表示硬件停止失败
 * @see hal_uart_start
 */
hal_uart_result_t hal_uart_stop(hal_uart_t *uart);

/**
 * @brief 反初始化 UART 控制器
 * @details 停止 UART 并释放 HAL 管理的缓冲区和资源。之后需重新调用 hal_uart_init()。
 * @param[in] uart 已初始化的 UART 句柄
 * @retval HAL_UART_OK 反初始化成功
 * @retval HAL_UART_ERROR_INVALID uart 为空
 * @retval HAL_UART_ERROR_STATE UART 尚未初始化
 * @return 其余错误码表示硬件关闭或资源释放失败
 */
hal_uart_result_t hal_uart_deinit(hal_uart_t *uart);

/**
 * @brief 阻塞写入 UART 字节流
 * @details 等待所有请求字节发送完成或超时。timeout_ticks 使用 FreeRTOS tick，
 *          可传 portMAX_DELAY 表示永久等待。written 返回实际完成发送的字节数。
 *          size 为 0 时返回 HAL_UART_OK 且 written 为 0。
 * @param[in]  uart          已启动的 UART 句柄
 * @param[in]  data          待发送数据，不可为 NULL
 * @param[in]  size          请求发送的字节数
 * @param[in]  timeout_ticks 最长等待时间，单位为 FreeRTOS tick
 * @param[out] written       实际完成发送的字节数，不可为 NULL
 * @retval HAL_UART_OK 所有请求字节均已发送
 * @retval HAL_UART_ERROR_INVALID 句柄、数据或输出指针非法
 * @retval HAL_UART_ERROR_TIMEOUT 超时，written 可小于 size
 * @retval HAL_UART_ERROR_STATE UART 未启动
 * @return 其余错误码表示发送失败
 * @see hal_uart_try_write
 */
hal_uart_result_t hal_uart_write(hal_uart_t *uart,
                                 const uint8_t *data,
                                 size_t size,
                                 TickType_t timeout_ticks,
                                 size_t *written);

/**
 * @brief 非阻塞提交 UART 字节流
 * @details 尽可能将数据复制到 HAL 管理的发送缓冲区并立即返回。
 *          accepted 返回已接受的字节数，数据缓冲区可在函数返回后复用。
 *          发送完成通过 HAL_UART_EVENT_TX_COMPLETE 事件报告。
 * @param[in]  uart     已启动的 UART 句柄
 * @param[in]  data     待发送数据，不可为 NULL
 * @param[in]  size     请求发送的字节数
 * @param[out] accepted 已复制到 HAL 发送缓冲区的字节数，不可为 NULL
 * @retval HAL_UART_OK 至少有一个字节已被接受，或 size 为 0
 * @retval HAL_UART_ERROR_BUSY 当前没有可用发送空间
 * @retval HAL_UART_ERROR_INVALID 句柄、数据或输出指针非法
 * @retval HAL_UART_ERROR_STATE UART 未启动
 * @retval HAL_UART_ERROR_NOT_SUPPORTED 当前配置未启用 TX 软件缓冲区
 * @return 其余错误码表示发送提交失败
 * @see hal_uart_write
 */
hal_uart_result_t hal_uart_try_write(hal_uart_t *uart,
                                     const uint8_t *data,
                                     size_t size,
                                     size_t *accepted);

/**
 * @brief 阻塞读取 UART 字节流
 * @details 等待至少一个字节到达或超时。收到数据后最多读取 capacity 个当前可用字节。
 *          timeout_ticks 使用 FreeRTOS tick，可传 portMAX_DELAY 表示永久等待。
 *          capacity 必须大于 0。
 * @param[in]  uart          已启动的 UART 句柄
 * @param[out] data          接收数据缓冲区，不可为 NULL
 * @param[in]  capacity      data 缓冲区容量，单位字节
 * @param[in]  timeout_ticks 最长等待时间，单位为 FreeRTOS tick
 * @param[out] received      实际读取的字节数，不可为 NULL
 * @retval HAL_UART_OK 成功读取至少一个字节
 * @retval HAL_UART_ERROR_TIMEOUT 超时且没有读到数据
 * @retval HAL_UART_ERROR_INVALID 句柄、数据或输出指针非法
 * @retval HAL_UART_ERROR_STATE UART 未启动
 * @return 其余错误码表示读取失败
 * @see hal_uart_try_read
 */
hal_uart_result_t hal_uart_read(hal_uart_t *uart,
                                uint8_t *data,
                                size_t capacity,
                                TickType_t timeout_ticks,
                                size_t *received);

/**
 * @brief 非阻塞读取 UART 字节流
 * @details 立即读取当前可用数据，最多读取 capacity 个字节。
 *          capacity 必须大于 0，且当前配置必须启用 RX 软件缓冲区。
 * @param[in]  uart     已启动的 UART 句柄
 * @param[out] data     接收数据缓冲区，不可为 NULL
 * @param[in]  capacity data 缓冲区容量，单位字节
 * @param[out] received 实际读取的字节数，不可为 NULL
 * @retval HAL_UART_OK 成功读取至少一个字节
 * @retval HAL_UART_ERROR_NO_DATA 当前没有可读数据
 * @retval HAL_UART_ERROR_INVALID 句柄、数据或输出指针非法
 * @retval HAL_UART_ERROR_STATE UART 未启动
 * @retval HAL_UART_ERROR_NOT_SUPPORTED 当前配置未启用 RX 软件缓冲区
 * @return 其余错误码表示读取失败
 * @see hal_uart_read
 */
hal_uart_result_t hal_uart_try_read(hal_uart_t *uart,
                                    uint8_t *data,
                                    size_t capacity,
                                    size_t *received);

/**
 * @brief 清理 UART 收发缓冲区
 * @details RX 方向丢弃尚未读取的数据。TX 方向等待待发送数据排空。
 *          BOTH 同时执行 RX 清理和 TX 排空。
 * @param[in] uart          已启动的 UART 句柄
 * @param[in] direction     需要处理的传输方向
 * @param[in] timeout_ticks TX 排空最长等待时间，单位为 FreeRTOS tick
 * @retval HAL_UART_OK 缓冲区处理完成
 * @retval HAL_UART_ERROR_TIMEOUT TX 缓冲区未能在超时前排空
 * @retval HAL_UART_ERROR_INVALID 句柄或 direction 非法
 * @retval HAL_UART_ERROR_STATE UART 未启动
 * @return 其余错误码表示缓冲区处理失败
 */
hal_uart_result_t hal_uart_flush(hal_uart_t *uart,
                                 hal_uart_direction_t direction,
                                 TickType_t timeout_ticks);

/**
 * @brief 获取 UART 控制器状态和统计信息
 * @param[in]  uart   已初始化的 UART 句柄
 * @param[out] status 状态输出缓冲区，不可为 NULL
 * @retval HAL_UART_OK 状态读取成功
 * @retval HAL_UART_ERROR_INVALID 句柄或输出缓冲区为空
 * @retval HAL_UART_ERROR_STATE UART 尚未初始化
 */
hal_uart_result_t hal_uart_get_status(hal_uart_t *uart, hal_uart_status_t *status);

/**
 * @brief 获取 UART 控制器能力
 * @param[in]  uart         UART 句柄
 * @param[out] capabilities 能力输出缓冲区，不可为 NULL
 * @retval HAL_UART_OK 能力读取成功
 * @retval HAL_UART_ERROR_INVALID 句柄或输出缓冲区为空
 * @retval HAL_UART_ERROR_NOT_SUPPORTED 平台未实现能力查询
 */
hal_uart_result_t hal_uart_get_capabilities(hal_uart_t *uart,
                                            hal_uart_capabilities_t *capabilities);

/**
 * @brief 设置 UART 异步事件回调
 * @details callback 为 NULL 时注销回调。回调在 hal_uart_service() 的调用者上下文执行。
 * @param[in] uart      已初始化的 UART 句柄
 * @param[in] callback  事件回调，NULL 表示注销
 * @param[in] user_data 回调用户参数
 * @retval HAL_UART_OK 回调设置成功
 * @retval HAL_UART_ERROR_INVALID uart 为空
 * @retval HAL_UART_ERROR_STATE UART 尚未初始化
 * @see hal_uart_event_callback_t
 */
hal_uart_result_t hal_uart_set_event_callback(hal_uart_t *uart,
                                              hal_uart_event_callback_t callback,
                                              void *user_data);

/**
 * @brief 主动处理 UART 待处理事件
 * @details HAL 收集 BSP 已缓存的 RX 数据和硬件状态，然后在当前调用上下文
 *          派发事件回调。应用应在任务或主循环中定期调用此函数。
 *          BSP ISR 负责清除硬件状态并缓存数据或事件，不直接调用应用回调。
 * @param[in] uart 由 hal_uart_open() 返回的 UART 句柄
 * @retval HAL_UART_OK 待处理事件已处理
 * @retval HAL_UART_ERROR_INVALID uart 为空
 * @retval HAL_UART_ERROR_STATE UART 尚未初始化
 * @return 其余错误码表示读取 BSP 事件失败
 * @see hal_uart_set_event_callback
 */
hal_uart_result_t hal_uart_service(hal_uart_t *uart);

#ifdef __cplusplus
}
#endif

#endif /* HAL_UART_H_ */

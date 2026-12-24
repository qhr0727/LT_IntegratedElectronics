/**
 * @file hal_uart.h
 * @brief UART 实例配置、托管收发与手动硬件访问。
 *
 * @par 数据格式
 * 所有长度、进度、剩余量均按字符计。5～8 位使用 uint8_t 数组，9 位使用自然对齐的
 * uint16_t 数组，每个元素存一个字符，低位有效，发送时高位填零。缓冲区长度必须大于 0。
 * DMA 缓冲区还须满足地址可达性和对齐要求。缓存维护规则见 hal_dma.h。
 *
 * @par 传输所有权
 * 每个方向初始化时选定一种方式。轮询使用同步接口，中断和 DMA 使用异步接口。
 * 托管时由 HAL 操作数据寄存器、中断及 DMA。调用方不得重复启动对应 DMA 通道。
 * 手动方式由调用方控制该方向的收发器、中断和 DMA 请求，不能提交托管传输。
 * 同方向最多一笔请求。仅在实例支持全双工时允许同时收发。方式不匹配时返回
 * HAL_STATUS_NOT_SUPPORTED。未特别注明的函数只允许在非中断上下文调用。
 *
 * @par 异步缓冲区
 * 提交前须注册回调。受理后保持发送区不变、接收区独占。进入终止回调时，或中止、复位成功返回时，
 * 当前缓冲区已归还。续接成功时立即归还上一段。查询进度和收到半满通知时仍不可复用缓冲区。
 * @see hal_def.h
 */
#ifndef BSP_HAL_UART_H
#define BSP_HAL_UART_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "hal_def.h"
#include "hal_dma.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief UART 实例的不透明句柄，由 HAL 静态分配和回收。 */
typedef struct hal_uart hal_uart_t;

/**
 * @name 常用 UART 波特率
 * @brief 单位为 Bd，也可使用实例支持的其他正整数值。
 * @{
 */
#define HAL_UART_BAUD_1200     1200U
#define HAL_UART_BAUD_2400     2400U
#define HAL_UART_BAUD_4800     4800U
#define HAL_UART_BAUD_9600     9600U
#define HAL_UART_BAUD_19200    19200U
#define HAL_UART_BAUD_38400    38400U
#define HAL_UART_BAUD_57600    57600U
#define HAL_UART_BAUD_115200   115200U
#define HAL_UART_BAUD_230400   230400U
#define HAL_UART_BAUD_460800   460800U
#define HAL_UART_BAUD_921600   921600U
#define HAL_UART_BAUD_1000000  1000000U
/** @} */

/** @brief 该方向不分配托管 DMA 通道，通道 0 有效。 */
#define HAL_UART_DMA_NONE (-1)

/** @brief 每字符的有效数据位数，不含起始、校验及停止位。 */
typedef enum
{
    HAL_UART_DATA_BITS_5 = 5U,   /**< 5 个数据位。 */
    HAL_UART_DATA_BITS_6 = 6U,   /**< 6 个数据位。 */
    HAL_UART_DATA_BITS_7 = 7U,   /**< 7 个数据位。 */
    HAL_UART_DATA_BITS_8 = 8U,   /**< 8 个数据位。 */
    HAL_UART_DATA_BITS_9 = 9U,   /**< 9 个数据位。 */
} hal_uart_data_bits_t;

/** @brief 停止位选项。枚举值仅标识选项。 */
typedef enum
{
    HAL_UART_STOP_BITS_1 = 1U,   /**< 1 位。 */
    HAL_UART_STOP_BITS_2 = 2U,   /**< 2 位。 */
    HAL_UART_STOP_BITS_0P5,      /**< 0.5 位。 */
    HAL_UART_STOP_BITS_1P5,      /**< 1.5 位。 */
} hal_uart_stop_bits_t;

/** @brief 硬件流控，方向以本端为准。 */
typedef enum
{
    HAL_UART_FLOW_NONE = 0,   /**< 关闭流控。 */
    HAL_UART_FLOW_RTS,        /**< 输出 RTS 控制对端发送。 */
    HAL_UART_FLOW_CTS,        /**< 根据 CTS 输入控制本端发送。 */
    HAL_UART_FLOW_RTS_CTS,    /**< 同时使用 RTS 和 CTS。 */
} hal_uart_flow_control_t;

/** @brief UART 校验方式。 */
typedef enum
{
    HAL_UART_PARITY_NONE = 0, /**< 无校验。 */
    HAL_UART_PARITY_EVEN,     /**< 偶校验。 */
    HAL_UART_PARITY_ODD,      /**< 奇校验。 */
} hal_uart_parity_t;

/** @brief 选择单个传输方向。 */
typedef enum
{
    HAL_UART_TX = 0, /**< 发送。 */
    HAL_UART_RX,     /**< 接收。 */
} hal_uart_direction_t;

/** @brief 各方向独立选择传输方式，实例可限制允许的组合。 */
typedef enum
{
    HAL_UART_TRANSFER_POLLING = 0, /**< 托管轮询。 */
    HAL_UART_TRANSFER_INTERRUPT,   /**< 托管中断。 */
    HAL_UART_TRANSFER_DMA,         /**< 托管 DMA。 */
    HAL_UART_TRANSFER_MANUAL,      /**< 手动访问，初始关闭收发器、中断及 DMA 请求。 */
} hal_uart_transfer_t;

/** @brief 接收结束条件。收满与空闲同时出现时按收满处理。 */
typedef enum
{
    HAL_UART_RX_EXACT = 0,   /**< 仅收满时正常结束。 */
    HAL_UART_RX_UNTIL_IDLE,  /**< 收满或当前段已收到数据后检测到线路空闲。 */
} hal_uart_rx_mode_t;

/** @brief 单个实例的资源与通信参数。未连接的可选引脚填 HAL_PIN_UNUSED。 */
typedef struct
{
    hal_pin_t tx_pin;                       /**< 发送引脚。 */
    hal_pin_t rx_pin;                       /**< 接收引脚。 */
    hal_pin_t rts_pin;                      /**< RTS 输出，启用时必填。 */
    hal_pin_t cts_pin;                      /**< CTS 输入，启用时必填。 */
    int16_t tx_dma_channel;                 /**< 托管发送 DMA 的非负逻辑通道号，其他方式填 HAL_UART_DMA_NONE。 */
    int16_t rx_dma_channel;                 /**< 托管接收 DMA 的非负逻辑通道号，其他方式填 HAL_UART_DMA_NONE。 */
    uint8_t irq_priority;                   /**< UART 中断优先级，取值范围由移植层决定。 */
    uint32_t baudrate;                      /**< 请求波特率，单位 Bd，必须大于 0。 */
    hal_uart_data_bits_t data_bits;         /**< 有效数据位数。 */
    hal_uart_stop_bits_t stop_bits;         /**< 停止位。 */
    hal_uart_parity_t parity;               /**< 校验方式。 */
    hal_uart_flow_control_t flow_control;   /**< 硬件流控。 */
    hal_uart_transfer_t tx_transfer;        /**< 发送方式。 */
    hal_uart_transfer_t rx_transfer;        /**< 接收方式。 */
    bool rx_inverted;                       /**< 接收端反相，false 为正常极性。 */
    uint8_t idle_chars;                     /**< 检测空闲的字符时间数，0 选择硬件默认值。 */
} hal_uart_config_t;

/** @brief 可选能力，按位或组合。 */
enum
{
    HAL_UART_CAP_FULL_DUPLEX = 1U << 0, /**< 允许同时收发。 */
    HAL_UART_CAP_RX_IDLE     = 1U << 1, /**< 支持按空闲结束接收。 */
    HAL_UART_CAP_RX_HALF     = 1U << 2, /**< 支持异步半满通知。 */
    HAL_UART_CAP_TX_CHAIN    = 1U << 3, /**< 支持续接发送缓冲区。 */
    HAL_UART_CAP_RX_CHAIN    = 1U << 4, /**< 支持续接接收缓冲区。 */
    HAL_UART_CAP_MANUAL_DMA  = 1U << 5, /**< 允许取得 DMA 端点并控制硬件请求。 */
};

/** @brief 实例能力。各选项掩码以 1U 左移对应枚举值表示。组合限制在初始化或提交时检查。 */
typedef struct
{
    uint32_t data_bits_mask;    /**< 支持的数据位。 */
    uint32_t stop_bits_mask;    /**< 支持的停止位。 */
    uint32_t parity_mask;       /**< 支持的校验方式。 */
    uint32_t flow_control_mask; /**< 支持的流控方式。 */
    uint32_t tx_transfer_mask;  /**< 支持的发送方式。 */
    uint32_t rx_transfer_mask;  /**< 支持的接收方式。 */
    uint32_t features;          /**< HAL_UART_CAP_* 位。 */
    uint32_t interrupt_mask;    /**< 可手动使能中断的 HAL_UART_FLAG_* 位。 */
    uint32_t clearable_mask;    /**< 可手动清除的 HAL_UART_FLAG_* 位。 */
} hal_uart_capabilities_t;

/** @brief 手动方式的状态标志及对应中断源，可按位或组合。 */
enum
{
    HAL_UART_FLAG_TX_READY    = 1U << 0, /**< 发送寄存器可写。 */
    HAL_UART_FLAG_TX_COMPLETE = 1U << 1, /**< 线路发送完成。 */
    HAL_UART_FLAG_RX_READY    = 1U << 2, /**< 有数据可读。 */
    HAL_UART_FLAG_RX_IDLE     = 1U << 3, /**< 线路空闲。 */
    HAL_UART_FLAG_RX_ERROR    = 1U << 4, /**< 接收错误。 */
};

/** @brief 错误原因，可按位或组合。 */
enum
{
    HAL_UART_ERR_PARITY   = 1U << 0, /**< 校验错误。 */
    HAL_UART_ERR_FRAMING  = 1U << 1, /**< 帧格式错误。 */
    HAL_UART_ERR_NOISE    = 1U << 2, /**< 接收噪声。 */
    HAL_UART_ERR_OVERRUN  = 1U << 3, /**< 接收溢出。 */
    HAL_UART_ERR_TRANSFER = 1U << 4, /**< DMA 或其他硬件传输故障。 */
};

/** @brief 托管方向的当前状态。初始化和复位后为空闲，终态保持至下次受理。 */
typedef enum
{
    HAL_UART_STATE_IDLE = 0,   /**< 尚未传输。 */
    HAL_UART_STATE_BUSY,       /**< 正在传输。 */
    HAL_UART_STATE_COMPLETE,   /**< 正常完成。 */
    HAL_UART_STATE_RX_IDLE,    /**< 因线路空闲提前结束接收。 */
    HAL_UART_STATE_ABORTED,    /**< 已中止。 */
    HAL_UART_STATE_TIMEOUT,    /**< 轮询超时。 */
    HAL_UART_STATE_ERROR,      /**< 传输错误。 */
} hal_uart_state_t;

/** @brief 托管方向的进度快照，续接后从新段重新计数。 */
typedef struct
{
    hal_uart_state_t state; /**< 当前或最近一次传输的状态。 */
    size_t count;           /**< 已交给发送硬件或已写入接收区的字符数。 */
    uint32_t errors;        /**< HAL_UART_ERR_* 位，无错误为 0。 */
} hal_uart_status_t;

/** @brief 托管异步传输的事件，以及手动中断通知。 */
typedef enum
{
    HAL_UART_EVENT_TX_COMPLETE, /**< 终止，最后一个停止位已发出。 */
    HAL_UART_EVENT_RX_COMPLETE, /**< 终止，最后一段已收满。 */
    HAL_UART_EVENT_RX_IDLE,     /**< 终止，当前段因空闲提前结束。 */
    HAL_UART_EVENT_TX_ERROR,    /**< 终止，发送失败。 */
    HAL_UART_EVENT_RX_ERROR,    /**< 终止，接收失败。 */
    HAL_UART_EVENT_TX_EMPTY,    /**< 续接窗口，发送段已交给硬件，线路可能仍忙。 */
    HAL_UART_EVENT_RX_FULL,     /**< 续接窗口，当前段已收满。 */
    HAL_UART_EVENT_RX_HALF,     /**< 进度通知，长度至少为 2 时达到一半，奇数向上取整。 */
    HAL_UART_EVENT_IRQ,         /**< 手动中断，调用方处理数据或清除标志。 */
} hal_uart_event_t;

/** @brief 事件快照，接收出错时写入的数据可能无效。 */
typedef struct
{
    hal_uart_event_t event; /**< 事件类型。 */
    size_t count;           /**< 当前段计数，含义同 hal_uart_status_t。手动中断时为 0。 */
    uint32_t errors;        /**< HAL_UART_ERR_* 位，无错误为 0。 */
    uint32_t flags;         /**< 仅手动中断时报告已使能且触发的 HAL_UART_FLAG_* 位。 */
} hal_uart_event_info_t;

/**
 * @brief 在中断上下文通知事件，禁止阻塞。终止回调可立即重新提交异步请求。
 * @param[in] handle    产生事件的实例。
 * @param[in] info      仅在回调内有效的事件快照。
 * @param[in] user_data 注册时提供的上下文。
 * @note 支持续接时，TX_EMPTY 或 RX_FULL 中仅允许成功续接一次，未续接则正常结束。
 *       支持 RX_HALF 时，每段至多通知一次。通知和续接均不产生额外终止事件。
 *       移植层须等对应方向可接受下一次请求后再派发终止事件，不得在底层仍忙时直接转发完成回调。
 */
typedef void (*hal_uart_callback_t)(hal_uart_t *handle,
                                    const hal_uart_event_info_t *info,
                                    void *user_data);

/**
 * @brief 查询静态能力，初始化前可用。
 * @param[in]  instance     UART 物理实例号。
 * @param[out] capabilities 实例能力。
 * @return 成功返回 HAL_STATUS_OK，实例无效返回 HAL_STATUS_INVALID_PARAM。
 */
hal_status_t hal_uart_get_capabilities(uint16_t instance, hal_uart_capabilities_t *capabilities);

/**
 * @brief 配置实例并取得句柄，暂不启动收发。
 * @param[in]  instance UART 物理实例号。
 * @param[in]  config   仅在本次调用期间读取。缺少所需引脚或通道属于参数错误。
 * @param[out] handle   成功时取得的实例句柄。
 * @return 成功返回 HAL_STATUS_OK，资源占用返回 HAL_STATUS_BUSY，组合不支持返回 HAL_STATUS_NOT_SUPPORTED。
 */
hal_status_t hal_uart_init(uint16_t instance,
                           const hal_uart_config_t *config,
                           hal_uart_t **handle);

/**
 * @brief 释放空闲实例及托管资源，成功后原句柄失效。
 * @param[in] handle 已初始化的实例。
 * @return 成功返回 HAL_STATUS_OK。仍有传输、回调、手动中断或 DMA 请求时返回 HAL_STATUS_BUSY。
 */
hal_status_t hal_uart_deinit(hal_uart_t *handle);

/**
 * @brief 停止托管传输并复位，保留配置和回调，手动方向恢复初始关闭状态。
 * @param[in] handle 已初始化的实例。调用方应先关闭手动 DMA 请求并停止外部 DMA。
 * @return 成功时返回 HAL_STATUS_OK，归还缓冲区且不再通知旧请求。回调执行中返回 HAL_STATUS_BUSY。
 */
hal_status_t hal_uart_reset(hal_uart_t *handle);

/**
 * @brief 在两个方向均空闲时更新波特率。
 * @param[in] handle   已初始化的实例。
 * @param[in] baudrate 请求波特率，单位 Bd，必须大于 0。
 * @return 成功返回 HAL_STATUS_OK。线路忙或传输中返回 HAL_STATUS_BUSY，无法配置时返回 HAL_STATUS_NOT_SUPPORTED。
 */
hal_status_t hal_uart_set_baudrate(hal_uart_t *handle, uint32_t baudrate);

/**
 * @brief 读取根据当前时钟和分频值计算的实际波特率。
 * @param[in]  handle   已初始化的实例。
 * @param[out] baudrate 实际波特率，单位 Bd，取最接近的整数。
 * @return 成功返回 HAL_STATUS_OK，无法确定时返回 HAL_STATUS_NOT_SUPPORTED。
 */
hal_status_t hal_uart_get_baudrate(const hal_uart_t *handle, uint32_t *baudrate);

/**
 * @brief 复制当前配置，包括最近一次成功设置的请求波特率。
 * @param[in]  handle 已初始化的实例。
 * @param[out] config 配置副本。
 * @return 成功返回 HAL_STATUS_OK。
 */
hal_status_t hal_uart_get_config(const hal_uart_t *handle, hal_uart_config_t *config);

/**
 * @brief 注册实例共用的事件回调。
 * @param[in] handle    已初始化的实例。
 * @param[in] callback  非空回调。
 * @param[in] user_data 可为 NULL，否则保持有效至成功注销或释放实例。
 * @return 成功返回 HAL_STATUS_OK。已注册、传输中或回调执行中返回 HAL_STATUS_BUSY。
 */
hal_status_t hal_uart_register_callback(hal_uart_t *handle,
                                        hal_uart_callback_t callback,
                                        void *user_data);

/**
 * @brief 注销事件回调。成功返回后不再访问原上下文。
 * @param[in] handle 已初始化的实例。
 * @return 成功返回 HAL_STATUS_OK。正在传输、执行回调或仍有手动中断使能时返回 HAL_STATUS_BUSY。
 */
hal_status_t hal_uart_unregister_callback(hal_uart_t *handle);

/**
 * @brief 轮询发送，无回调。成功时最后一个停止位已发出。
 * @param[in]  handle     使用轮询发送的实例。
 * @param[in]  data       发送区。
 * @param[in]  size       请求字符数。
 * @param[out] sent       已交给硬件的字符数，一旦开始搬运，超时或出错时也写入，线路上仍可能有数据。
 * @param[in]  timeout_us 整笔请求的超时，单位微秒，0 仅检查一次。
 * @return 完成返回 HAL_STATUS_OK，超时返回 HAL_STATUS_TIMEOUT。返回时不再访问发送区。
 * @note 等待预算为 0 且不能立即完成时返回 HAL_STATUS_WOULD_BLOCK，sent 仍报告已交给硬件的字符数。
 */
hal_status_t hal_uart_send_sync(hal_uart_t *handle,
                                const void *data,
                                size_t size,
                                size_t *sent,
                                uint32_t timeout_us);

/**
 * @brief 轮询接收，无回调。收满或满足空闲结束条件均为成功。
 * @param[in]  handle     使用轮询接收的实例。
 * @param[out] data       接收区。
 * @param[in]  size       容量，单位字符。
 * @param[in]  mode       接收结束条件。
 * @param[out] received   实际写入的字符数，一旦开始搬运，超时或出错时也写入。
 * @param[in]  timeout_us 整笔请求的超时，单位微秒，0 仅检查一次。
 * @return 完成返回 HAL_STATUS_OK，超时返回 HAL_STATUS_TIMEOUT。返回时不再访问接收区。
 * @note 等待预算为 0 且不能立即完成时返回 HAL_STATUS_WOULD_BLOCK，received 仍报告已接收的字符数。
 */
hal_status_t hal_uart_receive_sync(hal_uart_t *handle,
                                   void *data,
                                   size_t size,
                                   hal_uart_rx_mode_t mode,
                                   size_t *received,
                                   uint32_t timeout_us);

/**
 * @brief 启动中断或 DMA 发送，允许在终止回调内调用。
 * @param[in] handle 已初始化的实例。
 * @param[in] data   首段发送区。
 * @param[in] size   首段字符数。
 * @return 受理返回 HAL_STATUS_OK，未注册回调返回 HAL_STATUS_NOT_READY，发送中返回 HAL_STATUS_BUSY。
 */
hal_status_t hal_uart_send_async(hal_uart_t *handle, const void *data, size_t size);

/**
 * @brief 启动中断或 DMA 接收，允许在终止回调内调用。
 * @param[in]  handle 已初始化的实例。
 * @param[out] data   首段接收区。
 * @param[in]  size   首段容量，单位字符。
 * @param[in]  mode   所有续接段沿用的结束条件。
 * @return 受理返回 HAL_STATUS_OK，未注册回调返回 HAL_STATUS_NOT_READY，接收中返回 HAL_STATUS_BUSY。
 */
hal_status_t hal_uart_receive_async(hal_uart_t *handle,
                                    void *data,
                                    size_t size,
                                    hal_uart_rx_mode_t mode);

/**
 * @brief 在任务中复核托管异步发送的硬件终态，用于等待通知超时后的确认。
 * @param[in] handle 已初始化的实例。
 * @retval HAL_STATUS_OK 本段已经全部交给硬件且线路发送完毕。同步归还缓冲区，不再派发本次回调。
 * @retval HAL_STATUS_BUSY 仍在搬运或线路未发送完毕。
 * @retval HAL_STATUS_ERROR 检测到传输错误，仍须中止发送或等待错误终止事件。
 * @retval HAL_STATUS_NOT_READY 无活动异步发送。若中断已终止传输，按原回调结果处理。
 * @note 仅成功时同步结束本次传输。此接口不等待、不重发、不推进未提交的字节。
 */
hal_status_t hal_uart_finish_tx(hal_uart_t *handle);

/**
 * @brief 中止异步发送。已交给硬件的字符仍可能发出。
 * @param[in]  handle 已初始化的实例。
 * @param[out] sent   当前段已交给硬件的字符数，不需要时可传 NULL。
 * @return 成功返回 HAL_STATUS_OK，无活动异步发送返回 HAL_STATUS_NOT_READY。
 * @note 无法保证精确计数时，若 sent 非空则返回 HAL_STATUS_NOT_SUPPORTED，不中止传输。
 */
hal_status_t hal_uart_abort_tx(hal_uart_t *handle, size_t *sent);

/**
 * @brief 中止异步接收。
 * @param[in]  handle   已初始化的实例。
 * @param[out] received 当前段已写入的字符数，不需要时可传 NULL。
 * @return 成功返回 HAL_STATUS_OK，无活动异步接收返回 HAL_STATUS_NOT_READY。
 * @note 无法保证精确计数时，若 received 非空则返回 HAL_STATUS_NOT_SUPPORTED，不中止传输。
 */
hal_status_t hal_uart_abort_rx(hal_uart_t *handle, size_t *received);

/**
 * @brief 仅在本实例的 TX_EMPTY 中断回调内续接下一段发送。
 * @param[in] handle 产生事件的实例。
 * @param[in] data   下一段发送区。
 * @param[in] size   下一段字符数。
 * @return 受理返回 HAL_STATUS_OK，窗口外调用返回 HAL_STATUS_NOT_READY，已续接返回 HAL_STATUS_BUSY。
 */
hal_status_t hal_uart_set_tx_buffer(hal_uart_t *handle, const void *data, size_t size);

/**
 * @brief 仅在本实例的 RX_FULL 中断回调内续接下一段接收。
 * @param[in]  handle 产生事件的实例。
 * @param[out] data   下一段接收区。
 * @param[in]  size   下一段容量，单位字符。
 * @return 受理返回 HAL_STATUS_OK，窗口外调用返回 HAL_STATUS_NOT_READY，已续接返回 HAL_STATUS_BUSY。
 */
hal_status_t hal_uart_set_rx_buffer(hal_uart_t *handle, void *data, size_t size);

/**
 * @brief 查询托管发送状态，允许在中断中调用。
 * @param[in]  handle 已初始化的实例。
 * @param[out] status 发送快照。剩余量为零时线路仍可能忙。
 * @return 成功返回 HAL_STATUS_OK，手动方向返回 HAL_STATUS_NOT_SUPPORTED。
 */
hal_status_t hal_uart_get_tx_status(const hal_uart_t *handle, hal_uart_status_t *status);

/**
 * @brief 查询托管接收状态，允许在中断中调用。
 * @param[in]  handle 已初始化的实例。
 * @param[out] status 接收快照。
 * @return 成功返回 HAL_STATUS_OK，手动方向返回 HAL_STATUS_NOT_SUPPORTED。
 */
hal_status_t hal_uart_get_rx_status(const hal_uart_t *handle, hal_uart_status_t *status);

/**
 * @brief 查询当前托管发送段进度，允许在中断中调用。
 * @param[in]  handle    已初始化的实例。
 * @param[out] remaining 尚未交给发送硬件的字符数。
 * @return 成功返回 HAL_STATUS_OK。无活动请求返回 HAL_STATUS_NOT_READY，无法可靠读取时返回 HAL_STATUS_NOT_SUPPORTED。
 */
hal_status_t hal_uart_get_tx_remaining(const hal_uart_t *handle, size_t *remaining);

/**
 * @brief 查询当前托管接收段进度，允许在中断中调用。
 * @param[in]  handle    已初始化的实例。
 * @param[out] remaining 尚未写入接收区的字符数。
 * @return 成功返回 HAL_STATUS_OK。无活动请求返回 HAL_STATUS_NOT_READY，无法可靠读取时返回 HAL_STATUS_NOT_SUPPORTED。
 */
hal_status_t hal_uart_get_rx_remaining(const hal_uart_t *handle, size_t *remaining);

/**
 * @name 手动控制
 * @brief 仅操作配置为 HAL_UART_TRANSFER_MANUAL 的方向。涉及托管方向时返回 HAL_STATUS_NOT_SUPPORTED。
 * @note 使能 DMA 请求前先配置并启动外部 DMA，停止时先关闭请求，再停 DMA。
 *       同方向 DMA 活动时禁止 CPU 读写数据寄存器或使能数据就绪中断。
 * @{
 */

/**
 * @brief 打开发送器。
 * @param[in] handle 手动发送实例。
 * @return 成功返回 HAL_STATUS_OK。
 */
hal_status_t hal_uart_enable_tx(hal_uart_t *handle);

/**
 * @brief 关闭发送器。
 * @param[in] handle 手动发送实例。
 * @return 成功返回 HAL_STATUS_OK。未发完、发送中断或 DMA 请求未关闭时返回 HAL_STATUS_BUSY。
 */
hal_status_t hal_uart_disable_tx(hal_uart_t *handle);

/**
 * @brief 打开接收器。
 * @param[in] handle 手动接收实例。
 * @return 成功返回 HAL_STATUS_OK。
 */
hal_status_t hal_uart_enable_rx(hal_uart_t *handle);

/**
 * @brief 非阻塞地关闭接收器，允许在中断中调用。
 * @param[in] handle 手动接收实例。
 * @return 成功返回 HAL_STATUS_OK。中断或 DMA 请求未关闭、接收器未停稳时返回 HAL_STATUS_BUSY。
 */
hal_status_t hal_uart_disable_rx(hal_uart_t *handle);

/**
 * @brief 非阻塞写入一个字符，允许在中断中调用。
 * @param[in] handle 已打开发送器的实例。
 * @param[in] data   低位有效，超出所选数据位范围的值非法。
 * @return 已写入返回 HAL_STATUS_OK，暂不可写返回 HAL_STATUS_WOULD_BLOCK。
 */
hal_status_t hal_uart_write_data(hal_uart_t *handle, uint16_t data);

/**
 * @brief 非阻塞读取一个字符，允许在中断中调用。
 * @param[in]  handle 已打开接收器的实例。
 * @param[out] data   低位有效，其余位清零。
 * @return 已读取返回 HAL_STATUS_OK，暂无数据返回 HAL_STATUS_WOULD_BLOCK。
 */
hal_status_t hal_uart_read_data(hal_uart_t *handle, uint16_t *data);

/**
 * @brief 使能手动中断，允许在中断中调用。
 * @param[in] handle 已注册回调的实例。
 * @param[in] mask   interrupt_mask 内的非零标志组合。
 * @return 成功返回 HAL_STATUS_OK。未注册回调返回 HAL_STATUS_NOT_READY，与 DMA 冲突返回 HAL_STATUS_BUSY。
 */
hal_status_t hal_uart_enable_interrupt(hal_uart_t *handle, uint32_t mask);

/**
 * @brief 屏蔽指定手动中断，允许在中断中调用。
 * @param[in] handle 已初始化的实例。
 * @param[in] mask   interrupt_mask 内的非零标志组合。
 * @return 成功返回 HAL_STATUS_OK。
 */
hal_status_t hal_uart_disable_interrupt(hal_uart_t *handle, uint32_t mask);

/**
 * @brief 读取手动方向的硬件状态，允许在中断中调用。
 * @param[in]  handle 已初始化的实例。
 * @param[out] flags  HAL_UART_FLAG_* 标志快照，包含未使能中断的标志。
 * @return 成功返回 HAL_STATUS_OK。
 */
hal_status_t hal_uart_get_status_flags(const hal_uart_t *handle, uint32_t *flags);

/**
 * @brief 清除手动方向的可清标志，允许在中断中调用。
 * @param[in] handle 已初始化的实例。
 * @param[in] mask   clearable_mask 内的非零标志组合。
 * @return 成功返回 HAL_STATUS_OK。包含不可清标志时返回 HAL_STATUS_NOT_SUPPORTED，不清除其他位。
 */
hal_status_t hal_uart_clear_status_flags(hal_uart_t *handle, uint32_t mask);

/**
 * @brief 查询手动 DMA 端点。5～8 位字符使用 8 位搬运，9 位字符使用 16 位搬运。
 * @param[in]  handle    已初始化的实例。
 * @param[in]  direction TX 为 DMA 目的端，RX 为 DMA 源端。
 * @param[out] endpoint  对应数据寄存器地址和请求源，有效期至复位或释放实例。
 * @return 成功返回 HAL_STATUS_OK，无法提供符合所需宽度的端点时返回 HAL_STATUS_NOT_SUPPORTED。
 */
hal_status_t hal_uart_get_dma_endpoint(const hal_uart_t *handle,
                                       hal_uart_direction_t direction,
                                       hal_dma_endpoint_t *endpoint);

/**
 * @brief 打开指定方向的硬件 DMA 请求，不启动 DMA 通道。
 * @param[in] handle    已打开对应收发器的实例。
 * @param[in] direction 手动传输方向。
 * @return 成功返回 HAL_STATUS_OK，与数据就绪中断冲突返回 HAL_STATUS_BUSY。
 */
hal_status_t hal_uart_enable_dma_request(hal_uart_t *handle, hal_uart_direction_t direction);

/**
 * @brief 非阻塞地关闭后续硬件 DMA 请求，允许在中断中调用。
 * @note 在途数据须由调用方通过 DMA 接口确认。
 * @param[in] handle    已初始化的实例。
 * @param[in] direction 手动传输方向。
 * @return 成功返回 HAL_STATUS_OK。
 */
hal_status_t hal_uart_disable_dma_request(hal_uart_t *handle, hal_uart_direction_t direction);

/** @} */

#ifdef __cplusplus
}
#endif

#endif /* BSP_HAL_UART_H */

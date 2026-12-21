/**
 * @file    landtower_hal_spi.h
 * @brief   同步 SPI 硬件抽象层（HAL）对外接口
 * @details 提供总线注册、设备挂载、参数配置与同步数据收发接口。
 *          所有缓冲区均为借用语义：仅在调用期间由 HAL 使用，调用返回后
 *          HAL 不再访问，缓冲区归调用者所有。
 * @note    返回 int 的接口统一使用 ::hal_spi_error_t 错误码：
 *          0 表示成功，负值表示失败。
 */
#ifndef HAL_LANDTOWER_HAL_SPI_H_
#define HAL_LANDTOWER_HAL_SPI_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct hal_spi_bus hal_spi_bus_t;
typedef struct hal_spi_device hal_spi_device_t;
typedef struct hal_spi_message hal_spi_message_t;
typedef struct hal_spi_ops hal_spi_ops_t;

/**
 * @brief SPI 统一错误码
 */
typedef enum
{
    HAL_SPI_OK = 0,                   /**< 操作成功 */
    HAL_SPI_ERROR_INVALID = -1,       /**< 参数非法（空指针、长度为 0、配置越界等） */
    HAL_SPI_ERROR_NOT_SUPPORTED = -2, /**< 平台不支持该操作或配置 */
    HAL_SPI_ERROR_BUSY = -3,          /**< 总线忙，获取总线锁失败 */
    HAL_SPI_ERROR_TIMEOUT = -4,       /**< 操作超时（含等待总线锁的时间） */
    HAL_SPI_ERROR_IO = -5,            /**< 平台底层传输失败 */
    HAL_SPI_ERROR_STATE = -6          /**< 对象状态错误（如设备未挂载、总线未注册） */
} hal_spi_error_t;

/**
 * @brief SPI 工作模式（时钟极性 CPOL 与相位 CPHA 的组合）
 */
typedef enum
{
    HAL_SPI_MODE_0 = 0, /**< CPOL = 0, CPHA = 0 */
    HAL_SPI_MODE_1 = 1, /**< CPOL = 0, CPHA = 1 */
    HAL_SPI_MODE_2 = 2, /**< CPOL = 1, CPHA = 0 */
    HAL_SPI_MODE_3 = 3  /**< CPOL = 1, CPHA = 1 */
} hal_spi_mode_t;

/**
 * @brief SPI 角色
 */
typedef enum
{
    HAL_SPI_ROLE_MASTER = 0, /**< 主机 */
    HAL_SPI_ROLE_SLAVE = 1   /**< 从机（是否支持由平台决定） */
} hal_spi_role_t;

/**
 * @brief SPI 设备配置参数
 */
typedef struct
{
    hal_spi_mode_t mode; /**< SPI 工作模式，见 ::hal_spi_mode_t */
    hal_spi_role_t role; /**< 主/从角色，见 ::hal_spi_role_t */
    uint8_t data_width;  /**< 数据位宽，仅支持 8 和 16（比特） */
    bool lsb_first;      /**< true：低位先行；false：高位先行 */
    bool cs_active_high; /**< true：片选高电平有效；false：低电平有效 */
    uint32_t max_hz;     /**< 最大时钟频率（Hz），必须非 0 */
} hal_spi_config_t;

/**
 * @brief SPI 消息段描述符（单链表节点）
 * @details 多个消息段通过 next 串联成链表，由 ::hal_spi_transfer_message
 *          按链表顺序在一次总线锁内执行。
 */
struct hal_spi_message
{
    const void *send_buf; /**< 发送缓冲区；为 NULL 时发送全 0 填充数据 */
    void *recv_buf;       /**< 接收缓冲区；为 NULL 时丢弃收到的数据 */
    /**
     * 数据长度（字节），必须非 0。位宽为 16 时必须为偶数，且缓冲区
     * 内容为按 2 字节对齐、本机字节序存放的 uint16_t 字。
     */
    size_t length;
    const hal_spi_message_t *next; /**< 下一消息段；NULL 表示链表结束 */
    bool cs_take;    /**< 本段开始前拉有效片选（不可对已有效的片选重复拉有效） */
    bool cs_release; /**< 本段结束后释放片选 */
};

/**
 * @brief 平台移植回调接口
 * @details 返回 int 的回调须返回 0 或负的 ::hal_spi_error_t 错误码；
 *          负错误码由 HAL 原样透传，正返回值统一映射为 ::HAL_SPI_ERROR_IO。
 *          configure()、transfer()、set_cs() 在持有总线锁的情况下被调用，
 *          回调内严禁再次调用本 HAL 的任何接口（不可重入）。
 */
struct hal_spi_ops
{
    /**
     * @brief 按配置初始化 SPI 控制器
     * @param[in] bus        总线对象
     * @param[in] config     目标配置
     * @param[in] timeout_ms 剩余超时时间（毫秒）
     * @retval 0  成功
     * @retval <0 失败，见 ::hal_spi_error_t
     */
    int (*configure)(hal_spi_bus_t *bus, const hal_spi_config_t *config,
                     uint32_t timeout_ms);
    /**
     * @brief 执行一次全双工传输
     * @param[in]  bus        总线对象
     * @param[in]  send_buf   发送缓冲区；NULL 表示发送全 0 填充数据
     * @param[out] recv_buf   接收缓冲区；NULL 表示丢弃接收数据
     * @param[in]  length     传输字节数
     * @param[in]  timeout_ms 剩余超时时间（毫秒）
     * @retval 0  成功
     * @retval <0 失败，见 ::hal_spi_error_t
     * @warning 传输出错时，平台必须在返回前停止外设/DMA 对缓冲区的访问。
     */
    int (*transfer)(hal_spi_bus_t *bus, const void *send_buf, void *recv_buf,
                    size_t length, uint32_t timeout_ms);
    /**
     * @brief 设置片选电平
     * @param[in] device   设备对象
     * @param[in] asserted true：拉有效片选；false：释放片选
     * @retval 0  成功
     * @retval <0 失败，见 ::hal_spi_error_t
     */
    int (*set_cs)(hal_spi_device_t *device, bool asserted);
    /**
     * @brief 获取总线锁
     * @param[in] bus        总线对象
     * @param[in] timeout_ms 最长等待时间（毫秒）
     * @retval 0  成功
     * @retval <0 失败，见 ::hal_spi_error_t
     */
    int (*lock)(hal_spi_bus_t *bus, uint32_t timeout_ms);
    /**
     * @brief 释放总线锁
     * @param[in] bus 总线对象
     */
    void (*unlock)(hal_spi_bus_t *bus);
    /**
     * @brief 获取毫秒级单调时钟
     * @param[in] bus 总线对象
     * @return 当前时间（毫秒）。时钟必须单调递增，且在任意 API 被调用时
     *         （包括系统启动阶段）均可用。
     */
    uint32_t (*get_time_ms)(hal_spi_bus_t *bus);
};

/**
 * @brief SPI 总线对象
 * @note 由 ::hal_spi_bus_register 初始化，成员由 HAL 内部维护，
 *       调用者不应直接修改。
 */
struct hal_spi_bus
{
    const char *name;                /**< 总线名称（调用者提供，需长期有效） */
    const hal_spi_ops_t *ops;        /**< 平台回调接口 */
    void *user_data;                 /**< 平台私有数据，供回调通过 bus->user_data 取用 */
    hal_spi_config_t current_config; /**< 控制器当前生效的配置 */
    bool current_config_valid;       /**< current_config 是否有效 */
    bool registered;                 /**< 总线是否已注册 */
};

/**
 * @brief SPI 设备对象（挂在总线上的一个片选设备）
 * @note 由 ::hal_spi_device_attach 初始化，成员由 HAL 内部维护，
 *       调用者不应直接修改。
 */
struct hal_spi_device
{
    const char *name;        /**< 设备名称（调用者提供，需长期有效） */
    hal_spi_bus_t *bus;      /**< 所属总线 */
    void *cs_user_data;      /**< 片选私有数据，供平台 set_cs 回调取用 */
    hal_spi_config_t config; /**< 设备当前配置，由 ::hal_spi_configure 写入 */
    bool attached;           /**< 是否已挂载到总线 */
    bool configured;         /**< 是否已成功配置 */
};

/**
 * @brief 注册一条 SPI 总线
 * @param[out] bus       总线对象，存储期必须覆盖整个使用期间
 * @param[in]  name      总线名称字符串，需长期有效
 * @param[in]  ops       平台回调接口，所有成员必须非 NULL，需长期有效
 * @param[in]  user_data 平台私有数据，可为 NULL
 * @retval HAL_SPI_OK 注册成功
 * @retval HAL_SPI_ERROR_INVALID bus/name/ops 为 NULL，或 ops 中存在空回调
 * @pre 必须在平台串行化初始化阶段调用
 * @warning 不支持对正在使用中的总线重复注册
 * @see hal_spi_device_attach
 */
int hal_spi_bus_register(hal_spi_bus_t *bus, const char *name,
                         const hal_spi_ops_t *ops, void *user_data);

/**
 * @brief 将一个设备挂载到已注册的总线
 * @param[out] device       设备对象，存储期必须覆盖整个使用期间
 * @param[in]  name         设备名称字符串，需长期有效
 * @param[in]  bus          目标总线，必须先通过 ::hal_spi_bus_register 注册
 * @param[in]  cs_user_data 片选私有数据，可为 NULL
 * @retval HAL_SPI_OK 挂载成功
 * @retval HAL_SPI_ERROR_INVALID device/name/bus 为 NULL，或总线未注册
 * @pre 必须在平台串行化初始化阶段调用
 * @note 挂载后还需调用 ::hal_spi_configure 完成配置才能收发数据
 * @warning 不支持对正在使用中的设备重复挂载
 * @see hal_spi_configure
 */
int hal_spi_device_attach(hal_spi_device_t *device, const char *name,
                          hal_spi_bus_t *bus, void *cs_user_data);

/**
 * @brief 配置设备 SPI 参数并立即生效
 * @details 在总线锁保护下立即应用配置，并按设备保存；配置失败时保留
 *          该设备上一次的有效配置。成功后片选处于释放状态。
 * @param[in] device     已挂载的设备
 * @param[in] config     配置参数；mode/role 必须合法，data_width 仅支持
 *                       8/16，max_hz 必须非 0
 * @param[in] timeout_ms 超时时间（毫秒），必须非 0，覆盖等锁与整个配置过程
 * @retval HAL_SPI_OK 配置成功
 * @retval HAL_SPI_ERROR_STATE 设备未挂载或所属总线未注册
 * @retval HAL_SPI_ERROR_INVALID config 非法或 timeout_ms 为 0
 * @retval HAL_SPI_ERROR_BUSY 获取总线锁失败
 * @retval HAL_SPI_ERROR_TIMEOUT 超时
 * @retval HAL_SPI_ERROR_IO 平台配置失败
 * @note 平台实际支持的角色、位序、速率与位宽由平台决定，不支持的配置
 *       可能返回 ::HAL_SPI_ERROR_NOT_SUPPORTED
 * @warning 阻塞接口，必须在平台锁支持的上下文中调用
 */
int hal_spi_configure(hal_spi_device_t *device,
                      const hal_spi_config_t *config, uint32_t timeout_ms);

/**
 * @brief 单次全双工同步传输（自动拉有效并释放片选）
 * @details 整个操作独占总线，返回前释放片选。
 * @param[in]  device     已挂载且已配置的设备
 * @param[in]  send_buf   发送缓冲区；NULL 表示发送全 0 填充数据
 * @param[out] recv_buf   接收缓冲区；NULL 表示丢弃接收数据；
 *                        两者可同时为 NULL，仅产生时钟
 * @param[in]  length     传输字节数，必须非 0；位宽为 16 时必须为偶数
 * @param[in]  timeout_ms 超时时间（毫秒），必须非 0，覆盖等锁与整个传输过程
 * @retval HAL_SPI_OK 传输成功
 * @retval HAL_SPI_ERROR_INVALID 设备未就绪、timeout_ms 为 0、长度为 0，
 *         或位宽为 16 时长度非偶数/缓冲区未按 2 字节对齐
 * @retval HAL_SPI_ERROR_BUSY 获取总线锁失败
 * @retval HAL_SPI_ERROR_TIMEOUT 超时
 * @retval HAL_SPI_ERROR_IO 平台传输失败
 * @note 缓冲区在调用返回前必须保持有效且内容不被修改（借用语义）
 * @warning 出错时可能已发生部分数据写出，HAL 不会回滚
 * @warning 阻塞接口，必须在平台锁支持的上下文中调用
 * @see hal_spi_transfer_message
 */
int hal_spi_transfer(hal_spi_device_t *device, const void *send_buf,
                     void *recv_buf, size_t length, uint32_t timeout_ms);

/**
 * @brief 只发送数据（丢弃接收内容）
 * @param[in] device     已挂载且已配置的设备
 * @param[in] buf        发送缓冲区；NULL 表示发送全 0 填充数据
 * @param[in] length     发送字节数，必须非 0
 * @param[in] timeout_ms 超时时间（毫秒），必须非 0
 * @return HAL_SPI_OK 成功；失败返回负错误码，触发条件同 ::hal_spi_transfer
 * @see hal_spi_transfer
 */
int hal_spi_send(hal_spi_device_t *device, const void *buf,
                 size_t length, uint32_t timeout_ms);

/**
 * @brief 只接收数据（发送全 0 填充数据以产生时钟）
 * @param[in]  device     已挂载且已配置的设备
 * @param[out] buf        接收缓冲区，不可为 NULL
 * @param[in]  length     接收字节数，必须非 0
 * @param[in]  timeout_ms 超时时间（毫秒），必须非 0
 * @retval HAL_SPI_OK 接收成功
 * @retval HAL_SPI_ERROR_INVALID buf 为 NULL
 * @return 其余错误码及触发条件同 ::hal_spi_transfer
 * @see hal_spi_transfer
 */
int hal_spi_recv(hal_spi_device_t *device, void *buf,
                 size_t length, uint32_t timeout_ms);

/**
 * @brief 先发送后接收，两段之间保持片选有效
 * @details 等价于两段消息链表：第一段只发不收，第二段只收不发；
 *          片选在第一段前拉有效、第二段后释放，全程独占总线。
 * @param[in]  device      已挂载且已配置的设备
 * @param[in]  send_buf    发送缓冲区，不可为 NULL
 * @param[in]  send_length 发送字节数，必须非 0
 * @param[out] recv_buf    接收缓冲区，不可为 NULL
 * @param[in]  recv_length 接收字节数，必须非 0
 * @param[in]  timeout_ms  超时时间（毫秒），必须非 0，覆盖整个复合操作
 * @retval HAL_SPI_OK 收发成功
 * @retval HAL_SPI_ERROR_INVALID send_buf/recv_buf 为 NULL
 * @return 其余错误码及触发条件同 ::hal_spi_transfer_message
 * @see hal_spi_transfer_message
 */
int hal_spi_send_then_recv(hal_spi_device_t *device,
                           const void *send_buf, size_t send_length,
                           void *recv_buf, size_t recv_length,
                           uint32_t timeout_ms);

/**
 * @brief 连续发送两段数据，两段之间保持片选有效
 * @details 等价于两段消息链表：两段均只发不收；片选在第一段前拉有效、
 *          第二段后释放，全程独占总线。
 * @param[in] device        已挂载且已配置的设备
 * @param[in] first_buf     第一段发送缓冲区，不可为 NULL
 * @param[in] first_length  第一段字节数，必须非 0
 * @param[in] second_buf    第二段发送缓冲区，不可为 NULL
 * @param[in] second_length 第二段字节数，必须非 0
 * @param[in] timeout_ms    超时时间（毫秒），必须非 0，覆盖整个复合操作
 * @retval HAL_SPI_OK 发送成功
 * @retval HAL_SPI_ERROR_INVALID first_buf/second_buf 为 NULL
 * @return 其余错误码及触发条件同 ::hal_spi_transfer_message
 * @see hal_spi_transfer_message
 */
int hal_spi_send_then_send(hal_spi_device_t *device,
                           const void *first_buf, size_t first_length,
                           const void *second_buf, size_t second_length,
                           uint32_t timeout_ms);

/**
 * @brief 按链表顺序执行一组消息段（一次总线锁内完成）
 * @details 链表须满足：非空且不成环；每段长度非 0；首段必须 cs_take，
 *          末段必须 cs_release；中间段可保持片选有效，也可释放后由后续
 *          段重新拉有效；不允许对已有效的片选重复拉有效，也不允许在
 *          片选无效时传输。
 * @param[in] device     已挂载且已配置的设备
 * @param[in] message    消息段链表头；描述符与缓冲区在调用返回前必须
 *                       保持有效且不被修改
 * @param[in] timeout_ms 超时时间（毫秒），必须非 0，覆盖等锁与全部消息段
 * @retval HAL_SPI_OK 全部消息段执行成功
 * @retval HAL_SPI_ERROR_INVALID 设备未就绪、链表为空/成环/违反片选规则、
 *         段长度为 0，或位宽为 16 时长度非偶数/缓冲区未按 2 字节对齐
 * @retval HAL_SPI_ERROR_BUSY 获取总线锁失败
 * @retval HAL_SPI_ERROR_TIMEOUT 超时
 * @retval HAL_SPI_ERROR_IO 平台传输或片选操作失败
 * @note 若控制器当前配置与设备配置不一致，会先自动重新配置再传输
 * @note 任何错误路径上，只要曾尝试拉有效片选，都会尝试释放片选；
 *       平台必须保证释放可靠后总线才能复用
 * @warning 出错时可能已发生部分数据写出，HAL 不会回滚
 * @warning 阻塞接口，必须在平台锁支持的上下文中调用
 * @see hal_spi_message
 */
int hal_spi_transfer_message(hal_spi_device_t *device,
                             const hal_spi_message_t *message,
                             uint32_t timeout_ms);

#endif /* HAL_LANDTOWER_HAL_SPI_H_ */
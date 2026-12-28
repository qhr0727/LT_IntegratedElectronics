/**
 * @file hal_gpio.h
 * @brief 独立 GPIO 与外部中断。
 *
 * @par 引脚所有权
 * 每个句柄独占一个物理引脚，同一引脚重复绑定返回 HAL_STATUS_BUSY。复用引脚仍由相应的外设 HAL 管理，
 * 已配置为复用功能、硬件锁定或安全逻辑控制的引脚不予接管。初始化时保存引脚原始状态，释放时恢复。
 *
 * @par 电平操作
 * 电平均为物理电平，不解释设备有效极性。写、读、翻转和查询锁存值允许在中断中调用。
 * 写操作只修改输出锁存值，开漏输出时引脚实际电平由外部电路决定，须用 read 采样。
 *
 * @par 外部中断
 * 中断线按引脚编号分配，同一编号的引脚共用一条中断线。部分中断线共享中断向量，
 * 共享向量上的引脚须使用相同优先级。回调在清除本线挂起标志后于中断上下文执行，
 * 不得阻塞或释放句柄。同一引脚的管理操作由调用方串行化。
 * @see hal_def.h
 */
#ifndef BSP_HAL_GPIO_H
#define BSP_HAL_GPIO_H

#include <stdbool.h>
#include "hal_def.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief 独立 GPIO 的不透明句柄，由 HAL 静态分配和回收。 */
typedef struct hal_gpio hal_gpio_t;

/** @brief 引脚方向。 */
typedef enum
{
    HAL_GPIO_INPUT = 0,  /**< 输入。 */
    HAL_GPIO_OUTPUT      /**< 输出。 */
} hal_gpio_direction_t;

/** @brief 上下拉方式。 */
typedef enum
{
    HAL_GPIO_PULL_NONE = 0, /**< 无上下拉。 */
    HAL_GPIO_PULL_UP,       /**< 上拉。 */
    HAL_GPIO_PULL_DOWN      /**< 下拉。 */
} hal_gpio_pull_t;

/** @brief 输出驱动类型，仅输出方向有效。 */
typedef enum
{
    HAL_GPIO_PUSH_PULL = 0, /**< 推挽。 */
    HAL_GPIO_OPEN_DRAIN     /**< 开漏。 */
} hal_gpio_output_type_t;

/** @brief 输出边沿速度档位，由移植层映射到硬件档位。 */
typedef enum
{
    HAL_GPIO_SPEED_LOW = 0,       /**< 低速。 */
    HAL_GPIO_SPEED_MEDIUM,        /**< 中速。 */
    HAL_GPIO_SPEED_HIGH,          /**< 高速。 */
    HAL_GPIO_SPEED_VERY_HIGH     /**< 极高速。 */
} hal_gpio_speed_t;

/** @brief 引脚电平，为物理电平，不解释设备有效极性。 */
typedef enum
{
    HAL_GPIO_LOW = 0,       /**< 低电平。 */
    HAL_GPIO_HIGH           /**< 高电平。 */
} hal_gpio_level_t;

/** @brief 外部中断触发边沿。 */
typedef enum
{
    HAL_GPIO_TRIGGER_RISING = 0,  /**< 上升沿。 */
    HAL_GPIO_TRIGGER_FALLING,     /**< 下降沿。 */
    HAL_GPIO_TRIGGER_BOTH         /**< 双边沿。 */
} hal_gpio_trigger_t;

/** @brief 单个引脚的配置。 */
typedef struct
{
    hal_gpio_direction_t direction;    /**< 引脚方向。 */
    hal_gpio_pull_t pull;              /**< 上下拉方式。 */
    hal_gpio_output_type_t type;       /**< 输出类型。 */
    hal_gpio_speed_t speed;            /**< 输出边沿速度。 */
    hal_gpio_level_t initial_level;   /**< 初始化为输出或从输入切换为输出时预装载。 */
} hal_gpio_config_t;

/** @brief 外部中断配置。 */
typedef struct
{
    hal_gpio_trigger_t trigger; /**< 触发边沿。 */
    uint8_t irq_priority;       /**< 未移位的中断优先级。 */
} hal_gpio_interrupt_config_t;

/** @brief 引脚能力，初始化前可查询。每个掩码的位号对应相应枚举值，触发掩码为 0 表示不支持外部中断。 */
typedef struct
{
    uint32_t direction_mask;   /**< 支持的引脚方向。 */
    uint32_t pull_mask;        /**< 支持的上下拉方式。 */
    uint32_t output_type_mask; /**< 支持的输出类型。 */
    uint32_t speed_mask;       /**< 支持的速度档位。 */
    uint32_t trigger_mask;     /**< 支持的触发边沿。 */
} hal_gpio_capabilities_t;

/**
 * @brief 在中断上下文通知引脚边沿事件，禁止阻塞。
 * @param[in] handle  产生事件的引脚。
 * @param[in] context 注册时提供的上下文。
 * @note 在 HAL 清除本线挂起标志后调用，不得释放句柄。
 */
typedef void (*hal_gpio_callback_t)(hal_gpio_t *handle, void *context);

/**
 * @brief 查询引脚能力，不占用引脚。
 * @param[in]  pin  物理引脚。
 * @param[out] caps 引脚能力。
 * @return 成功返回 HAL_STATUS_OK，引脚编号无效返回 HAL_STATUS_INVALID_PARAM，
 *         移植层保留给通信总线的引脚返回 HAL_STATUS_NOT_SUPPORTED。
 */
hal_status_t hal_gpio_get_capabilities(hal_pin_t pin, hal_gpio_capabilities_t *caps);

/**
 * @brief 初始化独立 GPIO 并取得句柄，配置立即生效。
 * @param[in]  pin    物理引脚。
 * @param[in]  config 引脚配置，仅在本次调用期间读取。
 * @param[out] handle 成功时取得的句柄。
 * @return 成功返回 HAL_STATUS_OK。参数非法返回 HAL_STATUS_INVALID_PARAM，保留给通信总线的引脚返回
 *         HAL_STATUS_NOT_SUPPORTED，引脚已绑定、句柄耗尽或引脚处于复用功能、硬件锁定、安全逻辑控制时
 *         返回 HAL_STATUS_BUSY，端口时钟无法打开返回 HAL_STATUS_ERROR。
 */
hal_status_t hal_gpio_init(hal_pin_t pin, const hal_gpio_config_t *config, hal_gpio_t **handle);

/**
 * @brief 关闭中断、解除回调并释放引脚，恢复初始化时保存的引脚状态。
 * @param[in] handle 已初始化的句柄。
 * @return 成功返回 HAL_STATUS_OK，句柄无效返回 HAL_STATUS_INVALID_PARAM。
 * @note 成功后不得再使用原句柄。
 */
hal_status_t hal_gpio_deinit(hal_gpio_t *handle);

/**
 * @brief 更新引脚配置，不改变物理引脚。
 * @param[in] handle 已初始化的句柄。
 * @param[in] config 新配置，仅在本次调用期间读取。
 * @return 成功返回 HAL_STATUS_OK，参数非法返回 HAL_STATUS_INVALID_PARAM，中断已使能返回 HAL_STATUS_BUSY。
 * @note 输出到输出保持当前锁存值。中断使能期间须先禁用中断；改为输出时释放中断线并恢复原路由。
 */
hal_status_t hal_gpio_set_config(hal_gpio_t *handle, const hal_gpio_config_t *config);

/**
 * @brief 复制最近成功应用的引脚配置。
 * @param[in]  handle 已初始化的句柄。
 * @param[out] config 配置副本。
 * @return 成功返回 HAL_STATUS_OK，句柄无效返回 HAL_STATUS_INVALID_PARAM。
 * @note 写电平及翻转不会修改副本中的 initial_level。
 */
hal_status_t hal_gpio_get_config(const hal_gpio_t *handle, hal_gpio_config_t *config);

/**
 * @brief 为输入引脚配置外部中断，不使能中断，不注册回调。
 * @param[in] handle 已初始化的句柄，须为输入方向。
 * @param[in] config 中断配置，仅在本次调用期间读取。
 * @return 成功返回 HAL_STATUS_OK。参数非法返回 HAL_STATUS_INVALID_PARAM，非输入方向返回
 *         HAL_STATUS_NOT_READY，中断已使能、中断线被其他引脚占用或已被其他模块屏蔽返回
 *         HAL_STATUS_BUSY，SYSCFG 时钟无法打开返回 HAL_STATUS_ERROR。
 * @note 配置时中断须处于关闭状态。配置成功后仍须注册回调并使能中断。
 */
hal_status_t hal_gpio_config_interrupt(hal_gpio_t *handle,
                                       const hal_gpio_interrupt_config_t *config);

/**
 * @brief 写输出锁存值，允许在中断中调用。
 * @param[in] handle 已初始化的句柄，须为输出方向。
 * @param[in] level  目标电平，为物理电平，不解释设备有效极性。
 * @return 成功返回 HAL_STATUS_OK。参数非法返回 HAL_STATUS_INVALID_PARAM，非输出方向返回 HAL_STATUS_NOT_READY。
 */
hal_status_t hal_gpio_write(hal_gpio_t *handle, hal_gpio_level_t level);

/**
 * @brief 采样物理引脚电平，允许在中断中调用。
 * @param[in]  handle 已初始化的句柄，方向不限。
 * @param[out] level  采样电平。
 * @return 成功返回 HAL_STATUS_OK，句柄无效返回 HAL_STATUS_INVALID_PARAM。
 * @note 包括开漏输出释放后的实际电平。
 */
hal_status_t hal_gpio_read(const hal_gpio_t *handle, hal_gpio_level_t *level);

/**
 * @brief 按输出锁存值翻转，允许在中断中调用。
 * @param[in] handle 已初始化的句柄，须为输出方向。
 * @return 成功返回 HAL_STATUS_OK。句柄无效返回 HAL_STATUS_INVALID_PARAM，非输出方向返回 HAL_STATUS_NOT_READY。
 * @note 依据输出锁存值翻转，不用输入电平推断当前输出。
 */
hal_status_t hal_gpio_toggle(hal_gpio_t *handle);

/**
 * @brief 查询输出锁存值，允许在中断中调用。
 * @param[in]  handle 已初始化的句柄，须为输出方向。
 * @param[out] level  输出锁存值。
 * @return 成功返回 HAL_STATUS_OK。参数非法返回 HAL_STATUS_INVALID_PARAM，非输出方向返回 HAL_STATUS_NOT_READY。
 */
hal_status_t hal_gpio_get_output(const hal_gpio_t *handle, hal_gpio_level_t *level);

/**
 * @brief 使能本引脚的外部中断，重复调用无副作用。
 * @param[in] handle 已配置中断并注册回调的句柄。
 * @return 成功或已使能返回 HAL_STATUS_OK。句柄无效返回 HAL_STATUS_INVALID_PARAM，未配置中断或未注册回调
 *         返回 HAL_STATUS_NOT_READY，共享向量已按其他优先级运行或向量无法分配返回 HAL_STATUS_BUSY。
 * @note 使能前丢弃本线挂起标志。共享向量上的引脚须使用相同优先级。
 */
hal_status_t hal_gpio_enable_interrupt(hal_gpio_t *handle);

/**
 * @brief 屏蔽本引脚的中断，重复调用无副作用。
 * @param[in] handle 已配置中断的句柄。
 * @return 成功返回 HAL_STATUS_OK。句柄无效返回 HAL_STATUS_INVALID_PARAM，未配置中断返回 HAL_STATUS_NOT_READY。
 * @note 仅屏蔽本引脚，保留中断配置和回调。本组已无其他使能引脚时释放中断向量。
 */
hal_status_t hal_gpio_disable_interrupt(hal_gpio_t *handle);

/**
 * @brief 注册或更换本引脚的回调。
 * @param[in] handle   已初始化的句柄。
 * @param[in] callback 非空回调。
 * @param[in] context  可为 NULL，否则保持有效至更换、注销或释放句柄。
 * @return 成功返回 HAL_STATUS_OK。参数非法返回 HAL_STATUS_INVALID_PARAM，中断已使能返回 HAL_STATUS_BUSY。
 */
hal_status_t hal_gpio_register_callback(hal_gpio_t *handle, hal_gpio_callback_t callback,
                                        void *context);

/**
 * @brief 注销回调。成功返回后不再访问原上下文。
 * @param[in] handle 已初始化的句柄。
 * @return 成功返回 HAL_STATUS_OK。句柄无效返回 HAL_STATUS_INVALID_PARAM，中断已使能返回 HAL_STATUS_BUSY。
 */
hal_status_t hal_gpio_unregister_callback(hal_gpio_t *handle);

/**
 * @brief 读取已配置中断线的硬件挂起位，不清除标志。
 * @param[in]  handle  已配置中断的句柄。
 * @param[out] pending 挂起标志快照。
 * @return 成功返回 HAL_STATUS_OK。句柄无效返回 HAL_STATUS_INVALID_PARAM，未配置中断返回 HAL_STATUS_NOT_READY。
 */
hal_status_t hal_gpio_get_interrupt_status(const hal_gpio_t *handle, bool *pending);

/**
 * @brief 清除本线挂起位。
 * @param[in] handle 已配置中断的句柄。
 * @return 成功返回 HAL_STATUS_OK。句柄无效返回 HAL_STATUS_INVALID_PARAM，未配置中断返回 HAL_STATUS_NOT_READY。
 * @note 仅清除本线挂起位，不影响共享向量上的其他引脚。
 */
hal_status_t hal_gpio_clear_interrupt_status(hal_gpio_t *handle);

#ifdef __cplusplus
}
#endif
#endif /* BSP_HAL_GPIO_H */

/**
 * @file gpio_driver.h
 * @brief 独立 GPIO 逻辑通道。头文件名避开单板 SDK 的 gpio.h。
 */
#ifndef DRIVERS_GPIO_DRIVER_H
#define DRIVERS_GPIO_DRIVER_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum
{
    GPIO_OK = 0,
    GPIO_ERROR,
    GPIO_BUSY,
    GPIO_INVALID_PARAM,
    GPIO_NOT_INITIALIZED,
    GPIO_NOT_READY,
    GPIO_NOT_SUPPORTED
} Gpio_Status;

/** 中断上下文执行，仅做通知或其他非阻塞操作。 */
typedef void (*Gpio_Callback)(void);
/** 多路可复用同一回调。channel 为逻辑通道号，context 由调用者提供。 */
typedef void (*Gpio_EdgeCallback)(uint16_t channel, void *context);

typedef enum
{
    GPIO_PULL_NONE = 0,
    GPIO_PULL_UP,
    GPIO_PULL_DOWN
} Gpio_Pull;

typedef enum
{
    GPIO_SPEED_LOW = 0,
    GPIO_SPEED_MEDIUM,
    GPIO_SPEED_HIGH,
    GPIO_SPEED_VERY_HIGH
} Gpio_Speed;

/** 通道电气配置。物理引脚、中断触发沿和优先级由板表固定。 */
typedef struct
{
    bool output;       /**< true 输出，false 输入。 */
    Gpio_Pull pull;
    bool openDrain;    /**< 输出时 true 开漏，false 推挽。 */
    Gpio_Speed speed;  /**< 输出边沿速度。 */
    bool initialHigh;  /**< 切入输出时预装载的电平。当前锁存值用 Gpio_GetOutput 查询。 */
} Gpio_Config;

/**
 * 按板表绑定通道。有中断的输入须传入回调，其他通道传 NULL。
 * 使能前调用者须备好通知资源，回调可能在函数返回前到达。
 * 同一通道的初始化、释放、配置读写和中断开关由调用者串行执行，禁止在 ISR 中调用。
 * 重配与释放前须协调其他使用此引脚的任务和中断。
 */
Gpio_Status Gpio_InitHardware(uint16_t channel, Gpio_Callback callback);
/** 与 Gpio_InitHardware 二选一。context 可为空，其指向的对象须保持有效至成功释放通道。 */
Gpio_Status Gpio_InitHardwareEx(uint16_t channel, Gpio_EdgeCallback callback, void *context);
Gpio_Status Gpio_DeinitHardware(uint16_t channel);

/** 查询当前生效的电气配置，失败保持输出参数原值。 */
Gpio_Status Gpio_GetConfig(uint16_t channel, Gpio_Config *config);
/**
 * 仅板表允许的普通通道能变更方向。中断输入改配前须禁用中断，完成后由调用方重新使能。
 * 从输出改为输出保留当前锁存值。变更仅在本次绑定期间生效。
 */
Gpio_Status Gpio_SetConfig(uint16_t channel, const Gpio_Config *config);

/** 高电平为 true。读取引脚实际电平，失败保持输出参数原值。 */
Gpio_Status Gpio_Read(uint16_t channel, bool *high);
/** 仅限输出。读回锁存值，可与实际引脚电平不同。 */
Gpio_Status Gpio_GetOutput(uint16_t channel, bool *high);
Gpio_Status Gpio_Write(uint16_t channel, bool high);
Gpio_Status Gpio_Toggle(uint16_t channel);

Gpio_Status Gpio_EnableInterrupt(uint16_t channel);
Gpio_Status Gpio_DisableInterrupt(uint16_t channel);

#ifdef __cplusplus
}
#endif
#endif /* DRIVERS_GPIO_DRIVER_H */

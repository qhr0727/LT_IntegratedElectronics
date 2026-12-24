/**
 * @file filter.h
 * @brief 提供无动态内存的轻量标量滤波算法。
 *
 * @par EMA调用示例
 * @code
 * filter_ema_f32_t filter;
 * float output;
 *
 * if (filter_ema_init_f32(&filter, 0.1F) == FILTER_STATUS_OK)
 * {
 *     (void)filter_ema_f32(&filter, input, &output);
 * }
 * @endcode
 *
 * @par 滑动平均调用示例
 * @code
 * float state[8];
 * filter_moving_average_f32_t filter;
 * float output;
 *
 * if (filter_moving_average_init_f32(&filter,
 *                                    state,
 *                                    sizeof(state) / sizeof(state[0])) ==
 *     FILTER_STATUS_OK)
 * {
 *     (void)filter_moving_average_f32(&filter, input, &output);
 * }
 * @endcode
 */

#ifndef HORIZONTAL_COMMON_FILTER_H_
#define HORIZONTAL_COMMON_FILTER_H_

/*==================================================================================================
*                                         INCLUDE FILES
* 1) system and project includes
* 2) needed interfaces from external units
* 3) internal and external interfaces from this unit
==================================================================================================*/

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/*==================================================================================================
*                               SOURCE FILE VERSION INFORMATION
==================================================================================================*/

/*==================================================================================================
*                                      FILE VERSION CHECKS
==================================================================================================*/

/*==================================================================================================
*                                           CONSTANT-LIKE DEFINES
==================================================================================================*/

/*==================================================================================================
*                                       FUNCTION-LIKE DEFINES(MACROS)
==================================================================================================*/

/*==================================================================================================
*                                             ENUMS
==================================================================================================*/

/** @brief 滤波模块公共状态。 */
typedef enum
{
    FILTER_STATUS_OK = 0,
    FILTER_STATUS_INVALID_ARGUMENT,
    FILTER_STATUS_INVALID_PARAMETER,
    FILTER_STATUS_NOT_INITIALIZED
} filter_status_t;

/*==================================================================================================
*                                 STRUCTURES AND OTHER TYPEDEFS
==================================================================================================*/

/** @brief 一阶指数移动平均滤波实例。 */
typedef struct
{
    float alpha;
    float state;
    bool initialized;
    bool has_state;
} filter_ema_f32_t;

/** @brief 滑动平均滤波实例，状态数组由调用方提供。 */
typedef struct
{
    float *state;
    size_t length;
    size_t index;
    size_t count;
    float sum;
    bool initialized;
} filter_moving_average_f32_t;

/*==================================================================================================
*                                 GLOBAL VARIABLE DECLARATIONS
==================================================================================================*/

/*==================================================================================================
*                                     FUNCTION PROTOTYPES
==================================================================================================*/

/**
 * @brief 初始化一阶指数移动平均滤波实例。
 * @param instance 待初始化的有效实例指针。
 * @param alpha 新输入权重，有效范围为(0, 1]。
 * @return 成功返回FILTER_STATUS_OK；参数无效时返回对应错误状态。
 * @note 首个输入样本直接建立初始状态，不会从0开始产生启动过渡。
 */
filter_status_t filter_ema_init_f32(filter_ema_f32_t *instance, float alpha);

/**
 * @brief 使用指定值重置EMA滤波状态。
 * @param instance 已完成初始化的有效实例指针。
 * @param initial_value 新的滤波状态值。
 * @return 成功返回FILTER_STATUS_OK；实例无效或未初始化时返回错误状态。
 */
filter_status_t filter_ema_reset_f32(filter_ema_f32_t *instance,
                                     float initial_value);

/**
 * @brief 输入一个样本并计算EMA滤波结果。
 * @param instance 已完成初始化的有效实例指针。
 * @param input 当前输入样本。
 * @param output 保存滤波结果的有效指针。
 * @return 成功返回FILTER_STATUS_OK；实例或输出无效时返回错误状态。
 */
filter_status_t filter_ema_f32(filter_ema_f32_t *instance,
                               float input,
                               float *output);

/**
 * @brief 初始化滑动平均滤波实例。
 * @param instance 待初始化的有效实例指针。
 * @param state 调用方提供的有效状态数组。
 * @param length 状态数组元素数量，必须大于0。
 * @return 成功返回FILTER_STATUS_OK；参数无效时返回对应错误状态。
 * @note 初始化会将state数组清零；启动阶段使用当前已收到样本数量计算平均值。
 */
filter_status_t filter_moving_average_init_f32(
    filter_moving_average_f32_t *instance,
    float *state,
    size_t length);

/**
 * @brief 清空滑动平均滤波历史状态。
 * @param instance 已完成初始化的有效实例指针。
 * @return 成功返回FILTER_STATUS_OK；实例无效或未初始化时返回错误状态。
 */
filter_status_t filter_moving_average_reset_f32(
    filter_moving_average_f32_t *instance);

/**
 * @brief 输入一个样本并计算当前滑动平均值。
 * @param instance 已完成初始化的有效实例指针。
 * @param input 当前输入样本。
 * @param output 保存滤波结果的有效指针。
 * @return 成功返回FILTER_STATUS_OK；实例或输出无效时返回错误状态。
 */
filter_status_t filter_moving_average_f32(
    filter_moving_average_f32_t *instance,
    float input,
    float *output);

/**
 * @brief 计算三个浮点输入的中值。
 * @param value0 第一个输入值。
 * @param value1 第二个输入值。
 * @param value2 第三个输入值。
 * @return 三个输入按数值排序后的中间值。
 */
float filter_median3_f32(float value0, float value1, float value2);

/**
 * @brief 计算五个浮点输入的中值。
 * @param value0 第一个输入值。
 * @param value1 第二个输入值。
 * @param value2 第三个输入值。
 * @param value3 第四个输入值。
 * @param value4 第五个输入值。
 * @return 五个输入按数值排序后的中间值。
 */
float filter_median5_f32(float value0,
                         float value1,
                         float value2,
                         float value3,
                         float value4);

#ifdef __cplusplus
}
#endif

#endif /* HORIZONTAL_COMMON_FILTER_H_ */
